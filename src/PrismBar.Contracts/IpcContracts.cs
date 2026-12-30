using System.Text.Json;
using System.Text.Json.Serialization;

namespace PrismBar.Contracts;

/// <summary>Protocol constants for the in-memory IPC bus.</summary>
public static class IpcProtocol
{
    public const string Version = "prismbar.ipc/1";
}

public static class IpcKinds
{
    public const string Command = "command";
    public const string Response = "response";
    public const string Event = "event";
}

public static class IpcCommandNames
{
    public const string Ping = "ping";
    public const string GetState = "getState";
    public const string ApplySettings = "applySettings";
    public const string Restore = "restore";
}

public static class IpcEventNames
{
    public const string StateChanged = "stateChanged";
    public const string Error = "error";
}

/// <summary>Typed envelope exchanged with PrismBar.Core over the in-memory IPC bus.</summary>
public sealed record IpcEnvelope
{
    [JsonPropertyName("protocol")]
    public string Protocol { get; init; } = IpcProtocol.Version;

    [JsonPropertyName("kind")]
    public string Kind { get; init; } = string.Empty;

    [JsonPropertyName("name")]
    public string Name { get; init; } = string.Empty;

    [JsonPropertyName("requestId")]
    public string? RequestId { get; init; }

    [JsonPropertyName("ok")]
    public bool? Ok { get; init; }

    [JsonPropertyName("payload")]
    public JsonElement? Payload { get; init; }

    [JsonPropertyName("error")]
    public IpcError? Error { get; init; }
}

/// <summary>Structured error returned by the native engine.</summary>
public sealed record IpcError
{
    [JsonPropertyName("code")]
    public string Code { get; init; } = string.Empty;

    [JsonPropertyName("message")]
    public string Message { get; init; } = string.Empty;

    [JsonPropertyName("hresult")]
    public int NativeHResult { get; init; }
}

/// <summary>Snapshot of the native engine state.</summary>
public sealed record EngineStatePayload
{
    [JsonPropertyName("activeMode")]
    public string ActiveMode { get; init; } = PrismModeIds.Default;

    [JsonPropertyName("applied")]
    public bool Applied { get; init; }

    [JsonPropertyName("xamlAvailable")]
    public bool XamlAvailable { get; init; }

    [JsonPropertyName("lastError")]
    public string? LastError { get; init; }
}

/// <summary>Response payload for the <c>ping</c> command.</summary>
public sealed record PingPayload
{
    [JsonPropertyName("pong")]
    public bool Pong { get; init; }

    [JsonPropertyName("abiVersion")]
    public int AbiVersion { get; init; }
}
