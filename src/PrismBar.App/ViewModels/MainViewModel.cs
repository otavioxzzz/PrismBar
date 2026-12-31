using System.Reflection;
using System.Text.Json;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using PrismBar.App.Services;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.ViewModels;

public sealed partial class MainViewModel : ObservableObject
{
    private const string DefaultTintColor = "#202020";

    private static readonly string[] QuickModeIds =
    [
        PrismModeIds.Clear,
        PrismModeIds.Blur,
        PrismModeIds.Acrylic,
        PrismModeIds.LiquidGlassLight,
        PrismModeIds.LiquidGlassDark,
    ];

    private readonly CoreClient _core;
    private readonly StartupRegistrationService _startupRegistration;
    private readonly DispatcherQueue _dispatcher;
    private PrismSettings _currentSettings;
    private bool _syncingColor;
    private bool _syncingOpacity;
    private bool _syncingSpecular;
    private bool _syncingStartWithWindows;
    private bool _syncingBehavior;
    private bool _behaviorApplyPending;
    private int _engineAbiVersion = CoreClient.SupportedAbiVersion;

    public MainViewModel(
        CoreClient core,
        PrismSettings initialSettings,
        string? startupNotice,
        EngineStatePayload? initialState = null,
        string? engineError = null,
        string? settingsPath = null,
        StartupRegistrationService? startupRegistration = null)
    {
        _core = core ?? throw new ArgumentNullException(nameof(core));
        ArgumentNullException.ThrowIfNull(initialSettings);
        _startupRegistration = startupRegistration ?? new StartupRegistrationService();
        _dispatcher = DispatcherQueue.GetForCurrentThread()
            ?? throw new InvalidOperationException("MainViewModel must be created on the UI thread.");
        _currentSettings = initialSettings;

        SettingsFilePath = settingsPath ?? Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "PrismBar",
            "settings.json");
        VersionText = BuildVersionText();

        Modes = CreateModes();
        QuickModes = Modes
            .Where(mode => QuickModeIds.Contains(mode.Id, StringComparer.Ordinal))
            .ToArray();
        TintPresets = CreateTintPresets();

        ApplySettingsToForm(initialSettings);
        LoadStartWithWindowsState();
        _core.EventReceived += OnCoreEvent;

        if (initialState is not null)
        {
            UpdateStateDiagnostics(initialState);
        }
        else
        {
            SetEngineUnavailable(engineError);
        }

        if (!string.IsNullOrWhiteSpace(startupNotice))
        {
            ShowStatus(startupNotice, InfoBarSeverity.Warning);
        }
    }

    public event Action<string>? NavigationRequested;

    public event EventHandler? ShutdownRequested;

    public IReadOnlyList<ModeOption> Modes { get; }

    public IReadOnlyList<ModeOption> QuickModes { get; }

    public IReadOnlyList<TintPresetOption> TintPresets { get; }

    public IReadOnlyList<MonitorScopeOption> MonitorScopeOptions { get; } =
    [
        new(MonitorScopes.All, "Todos os monitores"),
        new(MonitorScopes.Primary, "Somente o monitor principal"),
    ];

    public string SettingsFilePath { get; }

    public string VersionText { get; }

    [ObservableProperty]
    private string _selectedMode = PrismModeIds.Default;

    [ObservableProperty]
    private string _tintColor = DefaultTintColor;

    [ObservableProperty]
    private Color _tintColorValue = ColorHex.FromArgb(255, 0x20, 0x20, 0x20);

    [ObservableProperty]
    private Brush _tintColorSwatchBrush = new SolidColorBrush(ColorHex.FromArgb(255, 0x20, 0x20, 0x20));

    [ObservableProperty]
    private double _tintOpacity = 0.65;

    [ObservableProperty]
    private double _tintOpacityPercent = 65;

    [ObservableProperty]
    private double _specularIntensity = 1.0;

    [ObservableProperty]
    private double _specularIntensityPercent = 100;

    [ObservableProperty]
    private bool _trayCapsule = true;

    [ObservableProperty]
    private bool _applyOnStartup = true;

    [ObservableProperty]
    private bool _followExplorerRestarts = true;

    [ObservableProperty]
    private bool _startWithWindows;

    [ObservableProperty]
    private string _selectedMonitorScope = MonitorScopes.All;

    [ObservableProperty]
    private string _statusMessage = string.Empty;

    [ObservableProperty]
    private bool _isStatusOpen;

    [ObservableProperty]
    private InfoBarSeverity _statusSeverity = InfoBarSeverity.Informational;

    [ObservableProperty]
    private bool _isBusy;

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(EngineAvailableVisibility))]
    [NotifyPropertyChangedFor(nameof(EngineUnavailableVisibility))]
    [NotifyPropertyChangedFor(nameof(FooterStatusTitle))]
    [NotifyPropertyChangedFor(nameof(FooterStatusDotHealthyVisibility))]
    [NotifyPropertyChangedFor(nameof(FooterStatusDotFallbackVisibility))]
    private bool _engineAvailable;

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(XamlBridgeAvailableVisibility))]
    [NotifyPropertyChangedFor(nameof(XamlBridgeFallbackVisibility))]
    [NotifyPropertyChangedFor(nameof(FooterStatusDotHealthyVisibility))]
    [NotifyPropertyChangedFor(nameof(FooterStatusDotFallbackVisibility))]
    private bool _xamlBridgeAvailable;

    [ObservableProperty]
    private string _engineStatusDetail = "Verificando o motor nativo...";

    [ObservableProperty]
    private string _xamlBridgeStatusDetail = "Verificando a ponte XAML Diagnostics...";

    [ObservableProperty]
    private string _activeModeText = "—";

    public Visibility EngineAvailableVisibility => EngineAvailable ? Visibility.Visible : Visibility.Collapsed;

    public Visibility EngineUnavailableVisibility => EngineAvailable ? Visibility.Collapsed : Visibility.Visible;

    public Visibility XamlBridgeAvailableVisibility => XamlBridgeAvailable ? Visibility.Visible : Visibility.Collapsed;

    public Visibility XamlBridgeFallbackVisibility => XamlBridgeAvailable ? Visibility.Collapsed : Visibility.Visible;

    public string FooterStatusTitle => EngineAvailable ? "Motor ativo" : "Motor indisponível";

    public Visibility FooterStatusDotHealthyVisibility =>
        EngineAvailable && XamlBridgeAvailable ? Visibility.Visible : Visibility.Collapsed;

    public Visibility FooterStatusDotFallbackVisibility =>
        EngineAvailable && XamlBridgeAvailable ? Visibility.Collapsed : Visibility.Visible;

    public string TintOpacityText => $"{Math.Round(TintOpacityPercent, MidpointRounding.AwayFromZero):0}%";

    public string SpecularIntensityText =>
        $"{Math.Round(SpecularIntensityPercent, MidpointRounding.AwayFromZero):0}%";

    public Visibility IsLiquidGlassVisibility =>
        PrismModeIds.IsLiquidGlass(SelectedMode) ? Visibility.Visible : Visibility.Collapsed;

    public string PreviewSummary => PrismModeIds.IsLiquidGlass(SelectedMode)
        ? $"{DisplayNameFor(SelectedMode)} · {Math.Round(TintOpacityPercent, MidpointRounding.AwayFromZero):0}% · Brilho {Math.Round(SpecularIntensityPercent, MidpointRounding.AwayFromZero):0}%"
        : $"{DisplayNameFor(SelectedMode)} · {TintColor} · {Math.Round(TintOpacityPercent, MidpointRounding.AwayFromZero):0}%";

    public bool IsNotBusy => !IsBusy;

    public void ShowNotice(string message, InfoBarSeverity severity) => ShowStatus(message, severity);

    partial void OnSelectedModeChanged(string value)
    {
        SyncModeSelections();
        OnPropertyChanged(nameof(IsLiquidGlassVisibility));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnTintColorChanged(string value)
    {
        if (_syncingColor)
        {
            return;
        }

        var normalized = ColorHex.Normalize(value);
        if (normalized is null || !ColorHex.TryParse(normalized, out var color))
        {
            return;
        }

        _syncingColor = true;
        try
        {
            if (!string.Equals(TintColor, normalized, StringComparison.Ordinal))
            {
                TintColor = normalized;
            }
            if (!TintColorValue.Equals(color))
            {
                TintColorValue = color;
            }
            TintColorSwatchBrush = new SolidColorBrush(color);
        }
        finally
        {
            _syncingColor = false;
        }

        UpdateTintPresetSelection();
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnTintColorValueChanged(Color value)
    {
        if (_syncingColor)
        {
            return;
        }

        var hex = ColorHex.ToHex(value);
        _syncingColor = true;
        try
        {
            if (!string.Equals(TintColor, hex, StringComparison.Ordinal))
            {
                TintColor = hex;
            }
            TintColorSwatchBrush = new SolidColorBrush(value);
        }
        finally
        {
            _syncingColor = false;
        }

        UpdateTintPresetSelection();
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnTintOpacityPercentChanged(double value)
    {
        if (_syncingOpacity)
        {
            return;
        }

        var opacity = Math.Round(Math.Clamp(value, 0.0, 100.0) / 100.0, 2, MidpointRounding.AwayFromZero);
        if (Math.Abs(TintOpacity - opacity) > 0.0001)
        {
            TintOpacity = opacity;
        }
        OnPropertyChanged(nameof(TintOpacityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnTintOpacityChanged(double value)
    {
        if (_syncingOpacity)
        {
            return;
        }

        var percent = Math.Round(Math.Clamp(value, 0.0, 1.0) * 100.0, MidpointRounding.AwayFromZero);
        if (Math.Abs(TintOpacityPercent - percent) > 0.001)
        {
            TintOpacityPercent = percent;
        }
        OnPropertyChanged(nameof(TintOpacityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnSpecularIntensityPercentChanged(double value)
    {
        if (_syncingSpecular)
        {
            return;
        }

        var intensity = Math.Round(Math.Clamp(value, 0.0, 100.0) / 100.0, 2, MidpointRounding.AwayFromZero);
        if (Math.Abs(SpecularIntensity - intensity) > 0.0001)
        {
            SpecularIntensity = intensity;
        }
        OnPropertyChanged(nameof(SpecularIntensityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnSpecularIntensityChanged(double value)
    {
        if (_syncingSpecular)
        {
            return;
        }

        var percent = Math.Round(Math.Clamp(value, 0.0, 1.0) * 100.0, MidpointRounding.AwayFromZero);
        if (Math.Abs(SpecularIntensityPercent - percent) > 0.001)
        {
            SpecularIntensityPercent = percent;
        }
        OnPropertyChanged(nameof(SpecularIntensityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnTrayCapsuleChanged(bool value)
    {
        OnPropertyChanged(nameof(PreviewSummary));
    }

    partial void OnApplyOnStartupChanged(bool value)
    {
        if (_syncingBehavior)
        {
            return;
        }

        QueueBehaviorApply();
    }

    partial void OnFollowExplorerRestartsChanged(bool value)
    {
        if (_syncingBehavior)
        {
            return;
        }

        QueueBehaviorApply();
    }

    partial void OnSelectedMonitorScopeChanged(string value)
    {
        if (_syncingBehavior || string.IsNullOrWhiteSpace(value))
        {
            return;
        }

        QueueBehaviorApply();
    }

    partial void OnStartWithWindowsChanged(bool value)
    {
        if (_syncingStartWithWindows)
        {
            return;
        }

        try
        {
            _startupRegistration.SetEnabled(value);
            ShowStatus(
                value
                    ? "O PrismBar foi adicionado à inicialização do Windows."
                    : "O PrismBar foi removido da inicialização do Windows.",
                InfoBarSeverity.Success);
        }
        catch (Exception ex)
        {
            _syncingStartWithWindows = true;
            try
            {
                StartWithWindows = !value;
            }
            finally
            {
                _syncingStartWithWindows = false;
            }

            ShowStatus(
                $"Não foi possível configurar a inicialização com o Windows: {ex.Message}",
                InfoBarSeverity.Error);
        }
    }

    private void LoadStartWithWindowsState()
    {
        bool enabled;
        try
        {
            enabled = _startupRegistration.IsEnabled();
        }
        catch (Exception)
        {
            enabled = false;
        }

        _syncingStartWithWindows = true;
        try
        {
            StartWithWindows = enabled;
        }
        finally
        {
            _syncingStartWithWindows = false;
        }
    }

    partial void OnIsBusyChanged(bool value)
    {
        OnPropertyChanged(nameof(IsNotBusy));
        ApplyCommand.NotifyCanExecuteChanged();
        RestoreCommand.NotifyCanExecuteChanged();

        if (!value && _behaviorApplyPending)
        {
            _ = _dispatcher.TryEnqueue(() => _ = ApplyPendingBehaviorChangeAsync());
        }
    }

    private bool CanApply() => !IsBusy;

    private bool CanRestore() => !IsBusy;

    [RelayCommand]
    private void Navigate(string? destination)
    {
        if (string.IsNullOrWhiteSpace(destination))
        {
            return;
        }

        NavigationRequested?.Invoke(destination);
    }

    [RelayCommand]
    private void RequestShutdown() => ShutdownRequested?.Invoke(this, EventArgs.Empty);

    private async Task QuickApplyModeAsync(string modeId)
    {
        if (IsBusy ||
            string.IsNullOrWhiteSpace(modeId) ||
            !IsKnownMode(modeId))
        {
            return;
        }

        SelectedMode = modeId;
        await ApplyAsync();
    }

    [RelayCommand(CanExecute = nameof(CanApply))]
    private Task ApplyAsync() => ApplySettingsAsync();

    private void QueueBehaviorApply()
    {
        _behaviorApplyPending = true;
        if (!IsBusy)
        {
            _ = ApplyPendingBehaviorChangeAsync();
        }
    }

    private async Task ApplyPendingBehaviorChangeAsync()
    {
        if (IsBusy || !_behaviorApplyPending)
        {
            return;
        }

        _behaviorApplyPending = false;
        await ApplySettingsAsync("Comportamento atualizado e salvo em settings.json.");
    }

    private async Task ApplySettingsAsync(string? successMessage = null)
    {
        if (IsBusy)
        {
            return;
        }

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
            UpdateStateDiagnostics(state);
            if (!string.IsNullOrWhiteSpace(state.LastError))
            {
                ShowStatus($"Modo aplicado com avisos: {state.LastError}", InfoBarSeverity.Warning);
            }
            else
            {
                ShowStatus(
                    successMessage ?? $"Modo '{DisplayNameFor(settings.ActiveMode)}' aplicado e salvo.",
                    InfoBarSeverity.Success);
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
                UpdateStateDiagnostics(state);
                return;
            }

            var settings = _currentSettings with { ActiveMode = state.ActiveMode };
            var applied = await Task.Run(() => _core.ApplySettings(settings));
            _currentSettings = settings;
            UpdateStateDiagnostics(applied);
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
            UpdateStateDiagnostics(state);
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

    [RelayCommand]
    private async Task RefreshDiagnosticsAsync()
    {
        try
        {
            var (ping, state) = await Task.Run(() =>
            {
                var pingPayload = _core.Ping();
                var statePayload = _core.GetState();
                return (pingPayload, statePayload);
            });

            _engineAbiVersion = ping.AbiVersion;
            if (!ping.Pong)
            {
                SetEngineUnavailable("O motor nativo não respondeu ao comando de verificação.");
                return;
            }

            UpdateStateDiagnostics(state);
        }
        catch (Exception ex)
        {
            SetEngineUnavailable($"Não foi possível consultar o motor nativo: {ex.Message}");
        }
    }

    private PrismSettings BuildSettings()
    {
        return _currentSettings with
        {
            ActiveMode = SelectedMode,
            Taskbar = _currentSettings.Taskbar with
            {
                MonitorScope = SelectedMonitorScope,
                TintColor = ColorHex.Normalize(TintColor) ?? TintColor.Trim(),
                TintOpacity = Math.Round(Math.Clamp(TintOpacity, 0.0, 1.0), 3),
            },
            LiquidGlass = _currentSettings.LiquidGlass with
            {
                SpecularIntensity = Math.Round(Math.Clamp(SpecularIntensity, 0.0, 1.0), 2),
                TrayCapsule = TrayCapsule,
            },
            Behavior = _currentSettings.Behavior with
            {
                ApplyOnStartup = ApplyOnStartup,
                FollowExplorerRestarts = FollowExplorerRestarts,
                RestoreOnExit = true,
            },
        };
    }

    private void ApplySettingsToForm(PrismSettings settings)
    {
        var mode = PrismModeIds.All.Contains(settings.ActiveMode, StringComparer.Ordinal)
            ? settings.ActiveMode
            : PrismModeIds.Default;
        SelectedMode = mode;
        SyncModeSelections();

        SetFormColor(ColorHex.Normalize(settings.Taskbar.TintColor) ?? DefaultTintColor);
        SetFormOpacity(settings.Taskbar.TintOpacity);
        SetFormSpecular(settings.LiquidGlass.SpecularIntensity);
        TrayCapsule = settings.LiquidGlass.TrayCapsule;

        _syncingBehavior = true;
        try
        {
            ApplyOnStartup = settings.Behavior.ApplyOnStartup;
            FollowExplorerRestarts = settings.Behavior.FollowExplorerRestarts;
            SelectedMonitorScope = MonitorScopes.AllValues.Contains(settings.Taskbar.MonitorScope, StringComparer.Ordinal)
                ? settings.Taskbar.MonitorScope
                : MonitorScopes.All;
        }
        finally
        {
            _syncingBehavior = false;
        }

        OnPropertyChanged(nameof(IsLiquidGlassVisibility));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    private void SetFormColor(string hex)
    {
        var normalized = ColorHex.Normalize(hex);
        if (normalized is null || !ColorHex.TryParse(normalized, out var color))
        {
            return;
        }

        _syncingColor = true;
        try
        {
            TintColor = normalized;
            TintColorValue = color;
            TintColorSwatchBrush = new SolidColorBrush(color);
        }
        finally
        {
            _syncingColor = false;
        }

        UpdateTintPresetSelection();
        OnPropertyChanged(nameof(PreviewSummary));
    }

    private void SetFormOpacity(double opacity)
    {
        var clamped = Math.Clamp(opacity, 0.0, 1.0);
        _syncingOpacity = true;
        try
        {
            TintOpacity = clamped;
            TintOpacityPercent = Math.Round(clamped * 100.0, MidpointRounding.AwayFromZero);
        }
        finally
        {
            _syncingOpacity = false;
        }

        OnPropertyChanged(nameof(TintOpacityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    private void SetFormSpecular(double intensity)
    {
        var clamped = Math.Clamp(intensity, 0.0, 1.0);
        _syncingSpecular = true;
        try
        {
            SpecularIntensity = clamped;
            SpecularIntensityPercent = Math.Round(clamped * 100.0, MidpointRounding.AwayFromZero);
        }
        finally
        {
            _syncingSpecular = false;
        }

        OnPropertyChanged(nameof(SpecularIntensityText));
        OnPropertyChanged(nameof(PreviewSummary));
    }

    private void SyncModeSelections()
    {
        foreach (var mode in Modes)
        {
            mode.IsSelected = string.Equals(mode.Id, SelectedMode, StringComparison.Ordinal);
        }
    }

    private void UpdateTintPresetSelection()
    {
        foreach (var preset in TintPresets)
        {
            preset.IsSelected = string.Equals(preset.Hex, TintColor, StringComparison.OrdinalIgnoreCase);
        }
    }

    private void SelectMode(string id) => SelectedMode = id;

    private void SelectTintPreset(string hex) => SetFormColor(hex);

    private static bool IsKnownMode(string id) => PrismModeIds.All.Contains(id, StringComparer.Ordinal);

    private ModeOption[] CreateModes()
    {
        var wallpaper = CreateModePreviewWallpaper();
        return
        [
            new ModeOption(
                PrismModeIds.Default,
                "Default",
                "Restaura a aparência original da barra de tarefas do Windows.",
                wallpaper,
                new SolidColorBrush(ColorHex.FromArgb(0xCC, 0x20, 0x20, 0x20)),
                SelectMode,
                QuickApplyModeAsync),
            new ModeOption(
                PrismModeIds.Clear,
                "Clear",
                "Deixa o fundo da barra totalmente transparente.",
                wallpaper,
                new SolidColorBrush(ColorHex.FromArgb(0x00, 0xFF, 0xFF, 0xFF)),
                SelectMode,
                QuickApplyModeAsync),
            new ModeOption(
                PrismModeIds.Blur,
                "Blur",
                "Vidro fosco colorido que suaviza o papel de parede.",
                wallpaper,
                new SolidColorBrush(ColorHex.FromArgb(0xE6, 0x20, 0x20, 0x20)),
                SelectMode,
                QuickApplyModeAsync),
            new ModeOption(
                PrismModeIds.Acrylic,
                "Acrylic",
                "Vidro cristalino translúcido com brilho de borda.",
                wallpaper,
                new SolidColorBrush(ColorHex.FromArgb(0x99, 0x6C, 0x4C, 0xE0)),
                SelectMode,
                QuickApplyModeAsync),
            new ModeOption(
                PrismModeIds.LiquidGlassLight,
                "Liquid Glass (Claro)",
                "Cápsula flutuante de cristal claro inspirada no iOS.",
                wallpaper,
                LiquidGlassPreview.CreateFillBrush(PrismModeIds.LiquidGlassLight, 0.65),
                SelectMode,
                QuickApplyModeAsync)
            {
                PreviewTaskbarHeight = 14,
                PreviewTaskbarMargin = new Thickness(6, 0, 6, 4),
                PreviewTaskbarAlignment = HorizontalAlignment.Center,
                PreviewTaskbarCornerRadius = new CornerRadius(7),
                PreviewTaskbarBorder = LiquidGlassPreview.CreateSpecularBrush(PrismModeIds.LiquidGlassLight),
                PreviewTaskbarBorderThickness = new Thickness(LiquidGlassPreview.SpecularStrokeThickness),
                PreviewTaskbarBevel = LiquidGlassPreview.CreateInnerBevelFillBrush(),
                PreviewTaskbarBevelBorder = LiquidGlassPreview.CreateInnerBevelStrokeBrush(),
                PreviewTaskbarBevelMargin = new Thickness(LiquidGlassPreview.InnerBevelInset),
                PreviewTaskbarBevelThickness = new Thickness(LiquidGlassPreview.InnerBevelStrokeThickness),
                PreviewTaskbarBevelCornerRadius = new CornerRadius(7.0 - LiquidGlassPreview.InnerBevelInset),
                PreviewTaskbarPill = LiquidGlassPreview.CreatePillFillBrush(PrismModeIds.LiquidGlassLight),
                PreviewTaskbarPillBorder = LiquidGlassPreview.CreatePillStrokeBrush(),
                PreviewTaskbarPillGlow = LiquidGlassPreview.CreatePillHighlightBrush(),
                PreviewTaskbarPillBorderThickness = new Thickness(LiquidGlassPreview.PillStrokeThickness),
                PreviewTaskbarPillVisibility = Visibility.Visible,
            },
            new ModeOption(
                PrismModeIds.LiquidGlassDark,
                "Liquid Glass (Escuro)",
                "Cápsula flutuante de vidro fumê inspirada no iOS.",
                wallpaper,
                LiquidGlassPreview.CreateFillBrush(PrismModeIds.LiquidGlassDark, 0.65),
                SelectMode,
                QuickApplyModeAsync)
            {
                PreviewTaskbarHeight = 14,
                PreviewTaskbarMargin = new Thickness(6, 0, 6, 4),
                PreviewTaskbarAlignment = HorizontalAlignment.Center,
                PreviewTaskbarCornerRadius = new CornerRadius(7),
                PreviewTaskbarBorder = LiquidGlassPreview.CreateSpecularBrush(PrismModeIds.LiquidGlassDark),
                PreviewTaskbarBorderThickness = new Thickness(LiquidGlassPreview.SpecularStrokeThickness),
                PreviewTaskbarBevel = LiquidGlassPreview.CreateInnerBevelFillBrush(),
                PreviewTaskbarBevelBorder = LiquidGlassPreview.CreateInnerBevelStrokeBrush(),
                PreviewTaskbarBevelMargin = new Thickness(LiquidGlassPreview.InnerBevelInset),
                PreviewTaskbarBevelThickness = new Thickness(LiquidGlassPreview.InnerBevelStrokeThickness),
                PreviewTaskbarBevelCornerRadius = new CornerRadius(7.0 - LiquidGlassPreview.InnerBevelInset),
                PreviewTaskbarPill = LiquidGlassPreview.CreatePillFillBrush(PrismModeIds.LiquidGlassDark),
                PreviewTaskbarPillBorder = LiquidGlassPreview.CreatePillStrokeBrush(),
                PreviewTaskbarPillGlow = LiquidGlassPreview.CreatePillHighlightBrush(),
                PreviewTaskbarPillBorderThickness = new Thickness(LiquidGlassPreview.PillStrokeThickness),
                PreviewTaskbarPillVisibility = Visibility.Visible,
            },
        ];
    }

    private List<TintPresetOption> CreateTintPresets()
    {
        var presets = new (string Name, string Hex)[]
        {
            ("Vidro Escuro", "#202020"),
            ("Gelo", "#E8EEF5"),
            ("Prisma Roxo", "#6C4CE0"),
            ("Azul Meia-Noite", "#163A66"),
        };

        var options = new List<TintPresetOption>(presets.Length);
        foreach (var (name, hex) in presets)
        {
            _ = ColorHex.TryParse(hex, out var color);
            options.Add(new TintPresetOption(name, hex, new SolidColorBrush(color), SelectTintPreset));
        }
        return options;
    }

    private static LinearGradientBrush CreateModePreviewWallpaper()
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0, 0),
            EndPoint = new Point(1, 1),
        };
        brush.GradientStops.Add(new GradientStop
        {
            Color = ColorHex.FromArgb(255, 0x1B, 0x3A, 0x6B),
            Offset = 0.0,
        });
        brush.GradientStops.Add(new GradientStop
        {
            Color = ColorHex.FromArgb(255, 0x5B, 0x3E, 0xA6),
            Offset = 0.55,
        });
        brush.GradientStops.Add(new GradientStop
        {
            Color = ColorHex.FromArgb(255, 0xC9, 0x5F, 0xA6),
            Offset = 1.0,
        });
        return brush;
    }

    private static string BuildVersionText()
    {
        var assembly = typeof(MainViewModel).Assembly;
        var informational = assembly.GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion;
        var version = informational?.Split('+')[0];
        if (string.IsNullOrWhiteSpace(version))
        {
            version = assembly.GetName().Version?.ToString(3) ?? "1.0.0";
        }
        return $"Versão {version}";
    }

    private void UpdateStateDiagnostics(EngineStatePayload state)
    {
        EngineAvailable = true;
        XamlBridgeAvailable = state.XamlAvailable;
        var isDefault = string.Equals(state.ActiveMode, PrismModeIds.Default, StringComparison.Ordinal);
        ActiveModeText = state.Applied && !isDefault ? DisplayNameFor(state.ActiveMode) : "Padrão do Windows";
        EngineStatusDetail = $"PrismBar.Core.dll em execução no processo do aplicativo · ABI {_engineAbiVersion}.";
        XamlBridgeStatusDetail = state.XamlAvailable
            ? "XAML Diagnostics conectado à barra de tarefas do Explorer."
            : "XAML Diagnostics indisponível; os modos usam o caminho de compatibilidade DWM/User32.";
    }

    private void SetEngineUnavailable(string? error)
    {
        EngineAvailable = false;
        XamlBridgeAvailable = false;
        ActiveModeText = "Indisponível";
        EngineStatusDetail = string.IsNullOrWhiteSpace(error)
            ? "O motor nativo PrismBar.Core não está disponível."
            : error;
        XamlBridgeStatusDetail = "Não foi possível consultar a ponte XAML Diagnostics.";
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
                UpdateStateDiagnostics(state);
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
