using System.Runtime.InteropServices;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using PrismBar.App.Services;
using PrismBar.App.Tray;
using PrismBar.App.ViewModels;
using PrismBar.Contracts;

namespace PrismBar.App;

/// <summary>
/// Composition root for the single WinUI 3 app: settings bootstrap, native core,
/// tray icon, and the on-demand settings window. Closing the settings window
/// releases its visual tree and memory; clicking the tray icon recreates it.
/// Shutdown always restores the taskbar.
/// </summary>
internal sealed class AppHost : IDisposable
{
    private readonly SettingsService _settingsService = new();
    private readonly StartupRegistrationService _startupRegistration = new();
    private readonly CoreClient _core = new();
    private MainWindow? _window;
    private MainViewModel? _viewModel;
    private DispatcherQueue? _dispatcher;
    private TrayIcon? _tray;
    private bool _shutdown;
    private bool _processExitHooked;

    public void Start()
    {
        AppDomain.CurrentDomain.ProcessExit += OnProcessExit;
        _processExitHooked = true;

        var load = _settingsService.LoadOrCreate();
        var settings = load.Settings;
        string? startupNotice = load.Warning;
        var startupFailed = false;
        EngineStatePayload? initialState = null;
        string? engineError = null;

        try
        {
            _core.Initialize(_settingsService.SettingsPath);
            var state = _core.GetState();
            initialState = state;
            if (!string.IsNullOrWhiteSpace(state.LastError))
            {
                startupNotice = state.LastError;
            }
        }
        catch (Exception ex)
        {
            engineError = $"Falha ao iniciar o motor nativo: {ex.Message}";
            startupNotice = engineError;
            startupFailed = true;
        }

        _viewModel = new MainViewModel(
            _core,
            settings,
            startupNotice,
            initialState,
            engineError,
            _settingsService.SettingsPath,
            _startupRegistration);
        _viewModel.ShutdownRequested += OnShutdownRequested;
        _dispatcher = DispatcherQueue.GetForCurrentThread()
            ?? throw new InvalidOperationException("AppHost must be started on the UI thread.");

        try
        {
            _tray = new TrayIcon("PrismBar", Path.Combine(AppContext.BaseDirectory, "Assets", "PrismBar.ico"));
            _tray.OpenRequested += (_, _) => ShowOrCreateWindow();
            _tray.RestoreRequested += (_, _) =>
            {
                if (_viewModel?.RestoreCommand.CanExecute(null) == true)
                {
                    _ = _viewModel.RestoreCommand.ExecuteAsync(null);
                }
            };
            _tray.ExitRequested += (_, _) => Exit();
            _tray.TaskbarCreated += (_, _) =>
            {
                if (!_shutdown && _viewModel is not null)
                {
                    _ = _viewModel.ReapplyAfterExplorerRestartAsync();
                }
            };
        }
        catch (Exception ex)
        {
            startupFailed = true;
            startupNotice = (string.IsNullOrWhiteSpace(startupNotice) ? string.Empty : startupNotice + " ")
                + $"Falha ao criar o ícone da bandeja: {ex.Message}";
        }

        if (!string.IsNullOrWhiteSpace(startupNotice))
        {
            _viewModel.ShowNotice(startupNotice, startupFailed ? InfoBarSeverity.Error : InfoBarSeverity.Warning);
        }

        // Always present the settings window on launch; closing it releases the
        // window while the tray keeps the app running, and the tray recreates it.
        EnsureWindow().ShowAndActivate();
    }

    public void Dispose() => Shutdown();

    public void Shutdown()
    {
        if (_shutdown)
        {
            return;
        }
        _shutdown = true;

        if (_processExitHooked)
        {
            AppDomain.CurrentDomain.ProcessExit -= OnProcessExit;
            _processExitHooked = false;
        }

        if (_viewModel is not null)
        {
            _viewModel.ShutdownRequested -= OnShutdownRequested;
        }

        var window = _window;
        _window = null;
        if (window is not null)
        {
            window.Closed -= OnWindowClosed;
            try
            {
                window.ForceClose();
            }
            catch
            {
            }
        }

        try
        {
            _tray?.Dispose();
        }
        catch
        {
        }
        _tray = null;

        try
        {
            // CoreClient.Dispose calls prism_core_restore_and_shutdown and frees the handle.
            _core.Dispose();
        }
        catch
        {
        }
    }

    private MainWindow EnsureWindow()
    {
        if (_window is not null)
        {
            return _window;
        }

        if (_viewModel is null)
        {
            throw new InvalidOperationException("The main view model is not initialized.");
        }

        var window = new MainWindow(_viewModel);
        window.Closed += OnWindowClosed;
        _window = window;
        return window;
    }

    private void ShowOrCreateWindow()
    {
        if (_shutdown || _viewModel is null)
        {
            return;
        }

        try
        {
            EnsureWindow().ShowAndActivate();
        }
        catch (Exception ex)
        {
            _viewModel.ShowNotice(
                $"Falha ao abrir a janela de configurações: {ex.Message}",
                InfoBarSeverity.Error);
        }
    }

    private void OnWindowClosed(object sender, WindowEventArgs args)
    {
        if (sender is MainWindow window)
        {
            window.Closed -= OnWindowClosed;
            if (ReferenceEquals(_window, window))
            {
                _window = null;
            }
        }

        if (_shutdown)
        {
            return;
        }

        // Defer collection until the native close call has unwound so the
        // visual tree can be released safely.
        if (_dispatcher is null || !_dispatcher.TryEnqueue(DispatcherQueuePriority.Low, ReleaseClosedWindowMemory))
        {
            ReleaseClosedWindowMemory();
        }
    }

    private void ReleaseClosedWindowMemory()
    {
        if (_shutdown || _window is not null)
        {
            return;
        }

        try
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
        }
        catch
        {
        }

        try
        {
            // Trim the working set so the released visual tree is returned to the OS.
            _ = SetProcessWorkingSetSize(GetCurrentProcess(), new IntPtr(-1), new IntPtr(-1));
        }
        catch
        {
        }
    }

    private void OnShutdownRequested(object? sender, EventArgs e) => Exit();

    private void Exit()
    {
        Shutdown();
        Application.Current.Exit();
    }

    private void OnProcessExit(object? sender, EventArgs e)
    {
        Shutdown();
    }

    [DllImport("kernel32.dll")]
    private static extern IntPtr GetCurrentProcess();

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool SetProcessWorkingSetSize(
        IntPtr hProcess,
        IntPtr dwMinimumWorkingSetSize,
        IntPtr dwMaximumWorkingSetSize);
}
