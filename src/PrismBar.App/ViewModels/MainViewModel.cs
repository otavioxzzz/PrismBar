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
        new(PrismModeIds.Default, "Padrão do Windows", "Restaura a aparência original da barra de tarefas."),
        new(PrismModeIds.Transparent, "Transparente", "Remove o fundo sólido e aplica um tingimento discreto."),
        new(PrismModeIds.Acrylic, "Acrílico", "Aplica um fundo acrílico com desfoque e tingimento configuráveis."),
        new(PrismModeIds.Mica, "Mica", "Usa o material Mica do Windows 11 (requer 22H2 ou mais recente)."),
    ];

    [ObservableProperty]
    private string _selectedMode = PrismModeIds.Default;

    [ObservableProperty]
    private string _tintColor = "#202020";

    [ObservableProperty]
    private double _tintOpacity = 0.65;

    [ObservableProperty]
    private double _blurRadius = 24;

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

    public string BlurRadiusText => BlurRadius.ToString("0", CultureInfo.InvariantCulture);

    public bool IsNotBusy => !IsBusy;

    public void ShowNotice(string message, InfoBarSeverity severity) => ShowStatus(message, severity);

    partial void OnSelectedModeChanged(string value) => OnPropertyChanged(nameof(SelectedModeDescription));

    partial void OnTintOpacityChanged(double value) => OnPropertyChanged(nameof(TintOpacityText));

    partial void OnBlurRadiusChanged(double value) => OnPropertyChanged(nameof(BlurRadiusText));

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
                BlurRadius = Math.Round(BlurRadius, 1),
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
        BlurRadius = Math.Clamp(settings.Taskbar.BlurRadius, 0.0, 64.0);
        OnPropertyChanged(nameof(SelectedModeDescription));
        OnPropertyChanged(nameof(TintOpacityText));
        OnPropertyChanged(nameof(BlurRadiusText));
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
