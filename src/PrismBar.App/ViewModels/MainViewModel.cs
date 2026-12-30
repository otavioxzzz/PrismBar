using System.Globalization;
using System.Text.Json;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml.Controls;
using PrismBar.App.Services;
using PrismBar.Contracts;

namespace PrismBar.App.ViewModels;

public sealed record ModeOption(string Id, string DisplayName, string Description);

public sealed partial class MainViewModel : ObservableObject
{
    private readonly CoreClient _core;
    private readonly DispatcherQueue _dispatcher;
    private PrismSettings _currentSettings;

    public IReadOnlyList<ModeOption> Modes { get; } =
    [
        new(PrismModeIds.Default, "Default", "Restaura a aparência original da barra de tarefas."),
        new(PrismModeIds.Clear, "Clear", "Aplica um pincel transparente no fundo da barra de tarefas."),
        new(PrismModeIds.Blur, "Blur", "Aplica AcrylicBrush com BackgroundSource::Backdrop para desfocar, sem tinta."),
        new(PrismModeIds.Acrylic, "Acrylic", "Aplica AcrylicBrush com BackgroundSource::Backdrop e a tinta configurável."),
    ];

    [ObservableProperty]
    private string _selectedMode = PrismModeIds.Default;

    [ObservableProperty]
    private string _tintColor = "#202020";

    [ObservableProperty]
    private double _tintOpacity = 0.65;

    [ObservableProperty]
    private string _statusMessage = string.Empty;

    [ObservableProperty]
    private bool _isStatusOpen;

    [ObservableProperty]
    private InfoBarSeverity _statusSeverity = InfoBarSeverity.Informational;

    [ObservableProperty]
    private bool _isBusy;

    public MainViewModel(CoreClient core, PrismSettings initialSettings, string? startupNotice)
    {
        _core = core ?? throw new ArgumentNullException(nameof(core));
        ArgumentNullException.ThrowIfNull(initialSettings);
        _dispatcher = DispatcherQueue.GetForCurrentThread()
            ?? throw new InvalidOperationException("MainViewModel must be created on the UI thread.");
        _currentSettings = initialSettings;

        ApplySettingsToForm(initialSettings);
        _core.EventReceived += OnCoreEvent;

        if (!string.IsNullOrWhiteSpace(startupNotice))
        {
            ShowStatus(startupNotice, InfoBarSeverity.Warning);
        }
        else
        {
            ShowStatus("PrismBar está em execução na bandeja do sistema.", InfoBarSeverity.Informational);
        }
    }

    public string SelectedModeDescription =>
        Modes.FirstOrDefault(mode => string.Equals(mode.Id, SelectedMode, StringComparison.Ordinal))?.Description
        ?? string.Empty;

    public string TintOpacityText => TintOpacity.ToString("0.00", CultureInfo.InvariantCulture);

    public bool IsNotBusy => !IsBusy;

    public void ShowNotice(string message, InfoBarSeverity severity) => ShowStatus(message, severity);

    partial void OnSelectedModeChanged(string value) => OnPropertyChanged(nameof(SelectedModeDescription));

    partial void OnTintOpacityChanged(double value) => OnPropertyChanged(nameof(TintOpacityText));

    partial void OnIsBusyChanged(bool value)
    {
        OnPropertyChanged(nameof(IsNotBusy));
        ApplyCommand.NotifyCanExecuteChanged();
        RestoreCommand.NotifyCanExecuteChanged();
    }

    private bool CanApply() => !IsBusy;

    private bool CanRestore() => !IsBusy;

    [RelayCommand(CanExecute = nameof(CanApply))]
    private async Task ApplyAsync()
    {
        IsBusy = true;
        try
        {
            var settings = BuildSettings();
            var errors = PrismSettingsValidator.Validate(settings);
            if (errors.Count > 0)
            {
                ShowStatus(string.Join(" ", errors), InfoBarSeverity.Error);
                return;
            }

            var state = await Task.Run(() => _core.ApplySettings(settings));
            _currentSettings = settings;
            if (!string.IsNullOrWhiteSpace(state.LastError))
            {
                ShowStatus($"Modo aplicado com avisos: {state.LastError}", InfoBarSeverity.Warning);
            }
            else
            {
                ShowStatus($"Modo '{DisplayNameFor(settings.ActiveMode)}' aplicado e salvo.", InfoBarSeverity.Success);
            }
        }
        catch (Exception ex)
        {
            ShowStatus($"Não foi possível aplicar: {ex.Message}", InfoBarSeverity.Error);
        }
        finally
        {
            IsBusy = false;
        }
    }

    /// <summary>
    /// Reapplies the active visual mode after Explorer restarts (TaskbarCreated).
    /// The native engine still believes the previous mode is active, so it is
    /// applied again through the normal transactional command path.
    /// </summary>
    public async Task ReapplyAfterExplorerRestartAsync()
    {
        if (IsBusy)
        {
            return;
        }

        IsBusy = true;
        try
        {
            var state = await Task.Run(() => _core.GetState());
            if (!state.Applied ||
                string.Equals(state.ActiveMode, PrismModeIds.Default, StringComparison.Ordinal) ||
                !_currentSettings.Behavior.FollowExplorerRestarts)
            {
                return;
            }

            var settings = _currentSettings with { ActiveMode = state.ActiveMode };
            var applied = await Task.Run(() => _core.ApplySettings(settings));
            _currentSettings = settings;
            if (!string.IsNullOrWhiteSpace(applied.LastError))
            {
                ShowStatus($"Modo reaplicado com avisos: {applied.LastError}", InfoBarSeverity.Warning);
            }
            else
            {
                ShowStatus(
                    $"Modo '{DisplayNameFor(settings.ActiveMode)}' reaplicado após reinício do Explorer.",
                    InfoBarSeverity.Informational);
            }
        }
        catch (Exception ex)
        {
            ShowStatus($"Não foi possível reaplicar após o reinício do Explorer: {ex.Message}", InfoBarSeverity.Warning);
        }
        finally
        {
            IsBusy = false;
        }
    }

    [RelayCommand(CanExecute = nameof(CanRestore))]
    private async Task RestoreAsync()
    {
        IsBusy = true;
        try
        {
            var state = await Task.Run(() => _core.Restore());
            ShowStatus(
                state.Applied ? "A barra de tarefas foi restaurada." : "A barra de tarefas está no padrão do Windows.",
                InfoBarSeverity.Success);
        }
        catch (Exception ex)
        {
            ShowStatus($"Não foi possível restaurar: {ex.Message}", InfoBarSeverity.Error);
        }
        finally
        {
            IsBusy = false;
        }
    }

    private PrismSettings BuildSettings()
    {
        return _currentSettings with
        {
            ActiveMode = SelectedMode,
            Taskbar = _currentSettings.Taskbar with
            {
                TintColor = TintColor.Trim(),
                TintOpacity = Math.Round(TintOpacity, 3),
            },
            Behavior = _currentSettings.Behavior with { RestoreOnExit = true },
        };
    }

    private void ApplySettingsToForm(PrismSettings settings)
    {
        SelectedMode = PrismModeIds.All.Contains(settings.ActiveMode, StringComparer.Ordinal)
            ? settings.ActiveMode
            : PrismModeIds.Default;
        TintColor = settings.Taskbar.TintColor;
        TintOpacity = Math.Clamp(settings.Taskbar.TintOpacity, 0.0, 1.0);
        OnPropertyChanged(nameof(SelectedModeDescription));
        OnPropertyChanged(nameof(TintOpacityText));
    }

    private void OnCoreEvent(IpcEnvelope envelope)
    {
        if (!string.Equals(envelope.Kind, IpcKinds.Event, StringComparison.Ordinal) || envelope.Payload is not { } payload)
        {
            return;
        }

        if (string.Equals(envelope.Name, IpcEventNames.StateChanged, StringComparison.Ordinal))
        {
            EngineStatePayload? state;
            try
            {
                state = payload.Deserialize<EngineStatePayload>(PrismJson.Options);
            }
            catch (JsonException)
            {
                return;
            }

            if (state is null)
            {
                return;
            }

            _ = _dispatcher.TryEnqueue(() =>
            {
                if (IsBusy)
                {
                    return;
                }

                ShowStatus(
                    state.Applied
                        ? $"Estado atualizado: modo '{DisplayNameFor(state.ActiveMode)}'."
                        : "A barra de tarefas está no padrão do Windows.",
                    state.Applied ? InfoBarSeverity.Informational : InfoBarSeverity.Success);
            });
        }
        else if (string.Equals(envelope.Name, IpcEventNames.Error, StringComparison.Ordinal))
        {
            IpcError? error;
            try
            {
                error = payload.Deserialize<IpcError>(PrismJson.Options);
            }
            catch (JsonException)
            {
                return;
            }

            if (error is null)
            {
                return;
            }

            _ = _dispatcher.TryEnqueue(() =>
            {
                if (!IsBusy)
                {
                    ShowStatus($"{error.Code}: {error.Message}", InfoBarSeverity.Error);
                }
            });
        }
    }

    private void ShowStatus(string message, InfoBarSeverity severity)
    {
        StatusMessage = message;
        StatusSeverity = severity;
        IsStatusOpen = true;
    }

    private string DisplayNameFor(string modeId)
    {
        return Modes.FirstOrDefault(mode => string.Equals(mode.Id, modeId, StringComparison.Ordinal))?.DisplayName
            ?? modeId;
    }
}
