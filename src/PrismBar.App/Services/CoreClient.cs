using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.Json;
using PrismBar.Contracts;

namespace PrismBar.App.Services;

/// <summary>Error returned by a native IPC command (ok == false).</summary>
public sealed class CoreOperationException : Exception
{
    public CoreOperationException(string code, string message, int nativeHResult)
        : base($"{code}: {message}")
    {
        Code = code;
        NativeHResult = nativeHResult;
    }

    public string Code { get; }

    public int NativeHResult { get; }
}

/// <summary>
/// Managed client for PrismBar.Core.dll. All communication goes through the typed
/// in-memory IPC bus (prism_core_ipc_send); there is no polling and no file watch.
/// </summary>
public sealed class CoreClient : IDisposable
{
    private const string LibraryName = "PrismBar.Core";
    public const int SupportedAbiVersion = 1;

    private readonly object _gate = new();
    private readonly NativeEventCallback _eventCallback;
    private IntPtr _handle;
    private bool _disposed;

    static CoreClient()
    {
        NativeLibrary.SetDllImportResolver(typeof(CoreClient).Assembly, ResolveLibrary);
    }

    public CoreClient()
    {
        _eventCallback = OnNativeEvent;
    }

    /// <summary>Raised synchronously on the native thread that produced the event.</summary>
    public event Action<IpcEnvelope>? EventReceived;

    public void Initialize(string settingsPath)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(settingsPath);

        lock (_gate)
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
            if (_handle != IntPtr.Zero)
            {
                throw new InvalidOperationException("PrismBar.Core is already initialized.");
            }

            var abiVersion = prism_core_abi_version();
            if (abiVersion != SupportedAbiVersion)
            {
                throw new InvalidOperationException(
                    $"Unsupported PrismBar.Core ABI version {abiVersion}; expected {SupportedAbiVersion}.");
            }

            _handle = prism_core_create(settingsPath);
            if (_handle == IntPtr.Zero)
            {
                throw new InvalidOperationException("Unable to initialize PrismBar.Core.");
            }

            if (prism_core_set_event_callback(_handle, _eventCallback, IntPtr.Zero) != 0)
            {
                prism_core_destroy(_handle);
                _handle = IntPtr.Zero;
                throw new InvalidOperationException("Unable to register the PrismBar.Core event callback.");
            }
        }
    }

    public PingPayload Ping()
    {
        return ReadPayload<PingPayload>(SendCommand(IpcCommandNames.Ping, null));
    }

    public EngineStatePayload GetState()
    {
        return ReadPayload<EngineStatePayload>(SendCommand(IpcCommandNames.GetState, null));
    }

    public EngineStatePayload ApplySettings(PrismSettings settings)
    {
        ArgumentNullException.ThrowIfNull(settings);
        var payload = JsonSerializer.SerializeToElement(settings, PrismJson.Options);
        return ReadPayload<EngineStatePayload>(SendCommand(IpcCommandNames.ApplySettings, payload));
    }

    public EngineStatePayload Restore()
    {
        return ReadPayload<EngineStatePayload>(SendCommand(IpcCommandNames.Restore, null));
    }

    public void Dispose()
    {
        lock (_gate)
        {
            if (_disposed)
            {
                return;
            }
            _disposed = true;

            if (_handle != IntPtr.Zero)
            {
                _ = prism_core_restore_and_shutdown(_handle);
                prism_core_destroy(_handle);
                _handle = IntPtr.Zero;
            }
        }
    }

    private IpcEnvelope SendCommand(string name, JsonElement? payload)
    {
        var request = new IpcEnvelope
        {
            Kind = IpcKinds.Command,
            Name = name,
            RequestId = Guid.NewGuid().ToString("N"),
            Payload = payload,
        };
        var requestJson = JsonSerializer.Serialize(request, PrismJson.Options);
        var requestPtr = Marshal.StringToCoTaskMemUTF8(requestJson);
        try
        {
            lock (_gate)
            {
                ObjectDisposedException.ThrowIf(_disposed, this);
                if (_handle == IntPtr.Zero)
                {
                    throw new InvalidOperationException("PrismBar.Core is not initialized.");
                }

                var transport = prism_core_ipc_send(_handle, requestPtr, out var responsePtr);
                if (transport != 0 || responsePtr == IntPtr.Zero)
                {
                    throw new InvalidOperationException($"PrismBar.Core IPC transport failed (0x{transport:X8}).");
                }

                string responseJson;
                try
                {
                    responseJson = Marshal.PtrToStringUTF8(responsePtr) ?? string.Empty;
                }
                finally
                {
                    prism_core_free_string(responsePtr);
                }

                var response = JsonSerializer.Deserialize<IpcEnvelope>(responseJson, PrismJson.Options)
                    ?? throw new InvalidOperationException("PrismBar.Core returned an empty IPC response.");

                if (response.Ok != true)
                {
                    throw new CoreOperationException(
                        response.Error?.Code ?? "UnknownError",
                        response.Error?.Message ?? "Core operation failed.",
                        response.Error?.NativeHResult ?? 0);
                }

                return response;
            }
        }
        finally
        {
            Marshal.FreeCoTaskMem(requestPtr);
        }
    }

    private static T ReadPayload<T>(IpcEnvelope response)
        where T : class
    {
        if (response.Payload is not { } payload)
        {
            throw new InvalidOperationException("PrismBar.Core response did not include a payload.");
        }

        return payload.Deserialize<T>(PrismJson.Options)
            ?? throw new InvalidOperationException("PrismBar.Core returned an invalid payload.");
    }

    private void OnNativeEvent(IntPtr eventJsonUtf8, IntPtr userData)
    {
        try
        {
            if (eventJsonUtf8 == IntPtr.Zero)
            {
                return;
            }

            var json = Marshal.PtrToStringUTF8(eventJsonUtf8);
            if (string.IsNullOrEmpty(json))
            {
                return;
            }

            var envelope = JsonSerializer.Deserialize<IpcEnvelope>(json, PrismJson.Options);
            if (envelope is not null)
            {
                EventReceived?.Invoke(envelope);
            }
        }
        catch
        {
            // Managed exceptions must never unwind through the native callback boundary.
        }
    }

    private static IntPtr ResolveLibrary(string libraryName, Assembly assembly, DllImportSearchPath? searchPath)
    {
        if (!string.Equals(libraryName, LibraryName, StringComparison.Ordinal))
        {
            return IntPtr.Zero;
        }

        var candidates = new List<string>();
        var configuredPath = Environment.GetEnvironmentVariable("PRISMBAR_CORE_PATH");
        if (!string.IsNullOrWhiteSpace(configuredPath))
        {
            candidates.Add(configuredPath);
        }

        var runtimeIdentifier = RuntimeInformation.ProcessArchitecture switch
        {
            Architecture.Arm64 => "win-arm64",
            _ => "win-x64",
        };

        candidates.Add(Path.Combine(AppContext.BaseDirectory, LibraryName + ".dll"));
        candidates.Add(Path.Combine(AppContext.BaseDirectory, "runtimes", runtimeIdentifier, "native", LibraryName + ".dll"));

        foreach (var candidate in candidates)
        {
            if (File.Exists(candidate) && NativeLibrary.TryLoad(candidate, assembly, searchPath, out var handle))
            {
                return handle;
            }
        }

        return IntPtr.Zero;
    }

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate void NativeEventCallback(IntPtr eventJsonUtf8, IntPtr userData);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern uint prism_core_abi_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern IntPtr prism_core_create([MarshalAs(UnmanagedType.LPWStr)] string settingsPath);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern void prism_core_destroy(IntPtr core);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern int prism_core_set_event_callback(
        IntPtr core, NativeEventCallback callback, IntPtr userData);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern int prism_core_ipc_send(
        IntPtr core, IntPtr requestJsonUtf8, out IntPtr responseJsonUtf8);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern void prism_core_free_string(IntPtr value);

    [DllImport(LibraryName, CallingConvention = CallingConvention.StdCall, ExactSpelling = true)]
    private static extern int prism_core_restore_and_shutdown(IntPtr core);
}
