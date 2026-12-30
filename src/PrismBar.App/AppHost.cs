using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using PrismBar.App.Services;
using PrismBar.App.Tray;
using PrismBar.App.ViewModels;
using PrismBar.Contracts;

namespace PrismBar.App;

/// <summary>
/// Composition root for the single WinUI 3 app: settings bootstrap, native core,
/// tray icon, and the hidden settings window. Shutdown always restores the taskbar.
/// </summary>
internal sealed class AppHost : IDisposable
{
    private readonly SettingsService _settingsService = new();
    private readonly CoreClient _core = new();
    private MainWindow? _window;
    private MainViewModel? _viewModel;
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
            _settingsService.SettingsPath);
        _window = new MainWindow(_viewModel);

        try
        {
            _tray = new TrayIcon("PrismBar", Path.Combine(AppContext.BaseDirectory, "Assets", "PrismBar.ico"));
            _tray.OpenRequested += (_, _) => _window?.ShowAndActivate();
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

        // Always present the settings window on launch; closing it hides it to the tray.
        _window.ShowAndActivate();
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

        try
        {
            _window?.ForceClose();
        }
        catch
        {
        }
        _window = null;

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

    private void Exit()
    {
        Shutdown();
        Application.Current.Exit();
    }

    private void OnProcessExit(object? sender, EventArgs e)
    {
        Shutdown();
    }
}
