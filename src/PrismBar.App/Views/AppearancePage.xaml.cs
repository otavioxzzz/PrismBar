using System.ComponentModel;
using System.Diagnostics;
using System.Numerics;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Navigation;
using PrismBar.App.ViewModels;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.Views;

public sealed partial class AppearancePage : Page
{
    // Keep these recipes in sync with src/PrismBar.Core/xaml_tap/xaml_tap_protocol.h.
    private const double BlurTintOpacityScale = 0.65;
    private const double BlurTintLuminosityOpacityScale = 0.55;
    private const double AcrylicTintOpacityScale = 0.45;
    private const double AcrylicTintLuminosityOpacityScale = 0.18;
    private const double LiquidGlassCapsuleRadius = 22.0;
    private const byte AcrylicStrokeAlpha = 0x24;

    private static readonly Color TransparentColor = ColorHex.FromArgb(0, 0, 0, 0);

    private const double PreviewCapsuleFallbackWidth = 344.0;
    private const double PreviewTrayFallbackWidth = 186.0;
    private const double PreviewPillLeft = 11.0;
    private const double PreviewPillTop = 3.0;
    private const double PreviewPillWidth = 46.0;
    private const double PreviewPillHeight = 38.0;

    private MainViewModel? _subscribedViewModel;
    private DispatcherQueueTimer? _pointerTimer;
    private long _lastPointerTick;
    private double _pointerFocus = 0.5;
    private double _pointerTargetFocus = 0.5;
    private double _pointerY = 0.5;
    private double _pointerTargetY = 0.5;
    private double _pointerOpacity;
    private double _pointerTargetOpacity;

    public AppearancePage()
    {
        InitializeComponent();
        NavigationCacheMode = NavigationCacheMode.Required;
        Unloaded += OnPageUnloaded;
        _pointerTimer = DispatcherQueue.CreateTimer();
        _pointerTimer.Interval = TimeSpan.FromMilliseconds(16);
        _pointerTimer.IsRepeating = true;
        _pointerTimer.Tick += OnPointerTimerTick;
    }

    public MainViewModel ViewModel { get; private set; } = null!;

    protected override void OnNavigatedTo(NavigationEventArgs e)
    {
        base.OnNavigatedTo(e);
        if (e.Parameter is MainViewModel viewModel)
        {
            ViewModel = viewModel;
            AttachViewModel(viewModel);
        }
        Bindings.Update();
    }

    protected override void OnNavigatedFrom(NavigationEventArgs e)
    {
        base.OnNavigatedFrom(e);
        DetachViewModel();
        StopPointerTimer();
    }

    private void OnPageUnloaded(object sender, RoutedEventArgs e)
    {
        DetachViewModel();
        StopPointerTimer();
    }

    private void AttachViewModel(MainViewModel viewModel)
    {
        if (ReferenceEquals(_subscribedViewModel, viewModel))
        {
            UpdatePreview();
            return;
        }

        DetachViewModel();
        _subscribedViewModel = viewModel;
        _subscribedViewModel.PropertyChanged += OnViewModelPropertyChanged;
        UpdatePreview();
    }

    private void DetachViewModel()
    {
        if (_subscribedViewModel is null)
        {
            return;
        }

        _subscribedViewModel.PropertyChanged -= OnViewModelPropertyChanged;
        _subscribedViewModel = null;
    }

    private void OnViewModelPropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName is nameof(MainViewModel.SelectedMode)
            or nameof(MainViewModel.TintColor)
            or nameof(MainViewModel.TintOpacity)
            or nameof(MainViewModel.SpecularIntensity)
            or nameof(MainViewModel.TrayCapsule)
            or nameof(MainViewModel.PreviewSummary))
        {
            UpdatePreview();
        }
    }

    private void UpdatePreview()
    {
        if (_subscribedViewModel is null)
        {
            return;
        }

        var mode = _subscribedViewModel.SelectedMode;
        var tint = _subscribedViewModel.TintColorValue;
        var opacity = Math.Clamp(_subscribedViewModel.TintOpacity, 0.0, 1.0);
        var intensity = Math.Clamp(_subscribedViewModel.SpecularIntensity, 0.0, 1.0);
        var liquidGlass = PrismModeIds.IsLiquidGlass(mode);

        if (liquidGlass)
        {
            // The base taskbar becomes transparent so the floating capsule can
            // own the visual without a square background leaking at its ends.
            PreviewTaskbarBar.Background = new SolidColorBrush(TransparentColor);
            PreviewTaskbarBar.BorderBrush = new SolidColorBrush(TransparentColor);

            var capsuleWidth = PreviewCapsule.ActualWidth > 0.0
                ? PreviewCapsule.ActualWidth
                : PreviewCapsuleFallbackWidth;
            var trayWidth = PreviewTrayCapsule.ActualWidth > 0.0
                ? PreviewTrayCapsule.ActualWidth
                : PreviewTrayFallbackWidth;

            // Vibrance composition layer behind the acrylic capsule.
            PreviewCapsuleVibrance.Background = LiquidGlassPreview.CreateVibranceBrush(mode, intensity);
            PreviewCapsuleVibrance.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius);

            PreviewCapsuleOuter.Background = LiquidGlassPreview.CreateFillBrush(mode, opacity);
            PreviewCapsuleOuter.BorderBrush = LiquidGlassPreview.CreateSpecularBrush(mode, intensity);
            PreviewCapsuleOuter.BorderThickness = new Thickness(LiquidGlassPreview.SpecularStrokeThickness);
            PreviewCapsuleOuter.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius);

            // Internal convex lens: #42FFFFFF top smoothing to #00FFFFFF.
            PreviewCapsuleLens.Background = LiquidGlassPreview.CreateConvexLensBrush(intensity);
            PreviewCapsuleLens.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewCapsuleLens.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);

            // Peripheral refraction bands: luminous compression in the first 8 px.
            var refractionMargin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            var refractionRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);
            PreviewCapsuleRefractionLeft.Margin = refractionMargin;
            PreviewCapsuleRefractionRight.Margin = refractionMargin;
            PreviewTrayRefractionLeft.Margin = refractionMargin;
            PreviewTrayRefractionRight.Margin = refractionMargin;
            PreviewCapsuleRefractionLeft.CornerRadius = refractionRadius;
            PreviewCapsuleRefractionRight.CornerRadius = refractionRadius;
            PreviewTrayRefractionLeft.CornerRadius = refractionRadius;
            PreviewTrayRefractionRight.CornerRadius = refractionRadius;
            PreviewCapsuleRefractionLeft.Background = LiquidGlassPreview.CreateRefractionBrush(
                mode, rightEdge: false, intensity, capsuleWidth);
            PreviewCapsuleRefractionRight.Background = LiquidGlassPreview.CreateRefractionBrush(
                mode, rightEdge: true, intensity, capsuleWidth);
            PreviewTrayRefractionLeft.Background = LiquidGlassPreview.CreateRefractionBrush(
                mode, rightEdge: false, intensity, trayWidth);
            PreviewTrayRefractionRight.Background = LiquidGlassPreview.CreateRefractionBrush(
                mode, rightEdge: true, intensity, trayWidth);

            // High-definition micro edge glints on the capsule arcs.
            PreviewCapsuleGlintUpperLeft.Background = LiquidGlassPreview.CreateGlintBrush(true, intensity);
            PreviewCapsuleGlintLowerRight.Background = LiquidGlassPreview.CreateGlintBrush(false, intensity);
            PreviewCapsuleGlintUpperLeft.Margin = LiquidGlassPreview.ComputeGlintMargin(
                capsuleWidth,
                PreviewCapsule.Height,
                LiquidGlassCapsuleRadius,
                LiquidGlassPreview.CapsuleGlintLength,
                LiquidGlassPreview.GlintThickness,
                lowerRight: false);
            PreviewCapsuleGlintLowerRight.Margin = LiquidGlassPreview.ComputeGlintMargin(
                capsuleWidth,
                PreviewCapsule.Height,
                LiquidGlassCapsuleRadius,
                LiquidGlassPreview.CapsuleGlintLength,
                LiquidGlassPreview.GlintThickness,
                lowerRight: true);
            PreviewCapsuleGlintUpperLeft.Visibility = Visibility.Visible;
            PreviewCapsuleGlintLowerRight.Visibility = Visibility.Visible;

            // Pointer-driven inner depth and specular reflection.
            PreviewCapsulePointer.Margin = refractionMargin;
            PreviewCapsulePointer.CornerRadius = refractionRadius;
            PreviewCapsuleDepth.Margin = refractionMargin;
            PreviewCapsuleDepth.CornerRadius = refractionRadius;
            UpdatePointerVisuals(mode, intensity);

            // Inner bevel: Width/Height - 3.6, Margin +1.8 px, radius (Height - 3.6) / 2.
            PreviewCapsuleBevel.Background = LiquidGlassPreview.CreateInnerBevelFillBrush();
            PreviewCapsuleBevel.BorderBrush = LiquidGlassPreview.CreateInnerBevelStrokeBrush();
            PreviewCapsuleBevel.BorderThickness = new Thickness(LiquidGlassPreview.InnerBevelStrokeThickness);
            PreviewCapsuleBevel.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewCapsuleBevel.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);

            // Inner crystal pill around the active (first) icon.
            PreviewActivePill.Background = LiquidGlassPreview.CreatePillFillBrush(mode);
            PreviewActivePill.BorderBrush = LiquidGlassPreview.CreatePillStrokeBrush();
            PreviewActivePill.BorderThickness = new Thickness(LiquidGlassPreview.PillStrokeThickness);
            PreviewActivePill.CornerRadius = new CornerRadius(PreviewActivePill.Height / 2.0);
            PreviewActivePillGlow.Background = LiquidGlassPreview.CreatePillHighlightBrush();
            PreviewActivePillGlow.CornerRadius = new CornerRadius(
                Math.Max(0.0, (PreviewActivePill.Height / 2.0) - LiquidGlassPreview.PillHighlightInset));
            PreviewActivePill.Visibility = Visibility.Visible;

            var pillUpperLeft = LiquidGlassPreview.ComputeGlintMargin(
                PreviewPillWidth,
                PreviewPillHeight,
                PreviewPillHeight / 2.0,
                LiquidGlassPreview.PillGlintLength,
                LiquidGlassPreview.PillGlintThickness,
                lowerRight: false);
            var pillLowerRight = LiquidGlassPreview.ComputeGlintMargin(
                PreviewPillWidth,
                PreviewPillHeight,
                PreviewPillHeight / 2.0,
                LiquidGlassPreview.PillGlintLength,
                LiquidGlassPreview.PillGlintThickness,
                lowerRight: true);
            PreviewPillGlintUpperLeft.Background = LiquidGlassPreview.CreateGlintBrush(true, intensity);
            PreviewPillGlintLowerRight.Background = LiquidGlassPreview.CreateGlintBrush(false, intensity);
            PreviewPillGlintUpperLeft.Margin = new Thickness(
                pillUpperLeft.Left + PreviewPillLeft,
                pillUpperLeft.Top + PreviewPillTop,
                0.0,
                0.0);
            PreviewPillGlintLowerRight.Margin = new Thickness(
                pillLowerRight.Left + PreviewPillLeft,
                pillLowerRight.Top + PreviewPillTop,
                0.0,
                0.0);
            PreviewPillGlintUpperLeft.Visibility = Visibility.Visible;
            PreviewPillGlintLowerRight.Visibility = Visibility.Visible;

            PreviewCapsuleOuter.Shadow = new ThemeShadow();
            PreviewCapsuleOuter.Translation = new Vector3(0.0f, 0.0f, (float)LiquidGlassPreview.ElevationZ);

            // Secondary floating capsule wrapping the tray/clock cluster.
            PreviewTrayCapsule.Visibility = _subscribedViewModel.TrayCapsule
                ? Visibility.Visible
                : Visibility.Collapsed;
            PreviewTrayOuter.Background = LiquidGlassPreview.CreateFillBrush(mode, opacity);
            PreviewTrayOuter.BorderBrush = LiquidGlassPreview.CreateSpecularBrush(mode, intensity);
            PreviewTrayOuter.BorderThickness = new Thickness(LiquidGlassPreview.SpecularStrokeThickness);
            PreviewTrayOuter.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius);
            PreviewTrayLens.Background = LiquidGlassPreview.CreateConvexLensBrush(intensity);
            PreviewTrayLens.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewTrayLens.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);
            PreviewTrayBevel.Background = LiquidGlassPreview.CreateInnerBevelFillBrush();
            PreviewTrayBevel.BorderBrush = LiquidGlassPreview.CreateInnerBevelStrokeBrush();
            PreviewTrayBevel.BorderThickness = new Thickness(LiquidGlassPreview.InnerBevelStrokeThickness);
            PreviewTrayBevel.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewTrayBevel.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);

            PreviewTrayGlintUpperLeft.Background = LiquidGlassPreview.CreateGlintBrush(true, intensity);
            PreviewTrayGlintLowerRight.Background = LiquidGlassPreview.CreateGlintBrush(false, intensity);
            PreviewTrayGlintUpperLeft.Margin = LiquidGlassPreview.ComputeGlintMargin(
                trayWidth,
                PreviewTrayCapsule.Height,
                LiquidGlassCapsuleRadius,
                LiquidGlassPreview.TrayGlintLength,
                LiquidGlassPreview.GlintThickness,
                lowerRight: false);
            PreviewTrayGlintLowerRight.Margin = LiquidGlassPreview.ComputeGlintMargin(
                trayWidth,
                PreviewTrayCapsule.Height,
                LiquidGlassCapsuleRadius,
                LiquidGlassPreview.TrayGlintLength,
                LiquidGlassPreview.GlintThickness,
                lowerRight: true);
            PreviewTrayGlintUpperLeft.Visibility = Visibility.Visible;
            PreviewTrayGlintLowerRight.Visibility = Visibility.Visible;
            return;
        }

        StopPointerTimer();
        _pointerOpacity = 0.0;
        _pointerTargetOpacity = 0.0;
        _pointerFocus = 0.5;
        _pointerTargetFocus = 0.5;
        _pointerY = 0.5;
        _pointerTargetY = 0.5;

        PreviewTrayCapsule.Visibility = Visibility.Collapsed;
        PreviewCapsuleVibrance.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleRefractionLeft.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleRefractionRight.Background = new SolidColorBrush(TransparentColor);
        PreviewTrayRefractionLeft.Background = new SolidColorBrush(TransparentColor);
        PreviewTrayRefractionRight.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleLens.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsulePointer.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsulePointer.Visibility = Visibility.Collapsed;
        PreviewCapsuleDepth.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleDepth.Visibility = Visibility.Collapsed;
        PreviewCapsuleGlintUpperLeft.Visibility = Visibility.Collapsed;
        PreviewCapsuleGlintLowerRight.Visibility = Visibility.Collapsed;
        PreviewPillGlintUpperLeft.Visibility = Visibility.Collapsed;
        PreviewPillGlintLowerRight.Visibility = Visibility.Collapsed;
        PreviewTrayGlintUpperLeft.Visibility = Visibility.Collapsed;
        PreviewTrayGlintLowerRight.Visibility = Visibility.Collapsed;
        PreviewCapsuleBevel.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleBevel.BorderBrush = new SolidColorBrush(TransparentColor);
        PreviewCapsuleBevel.BorderThickness = new Thickness(0);
        PreviewCapsuleBevel.Margin = new Thickness(0);
        PreviewCapsuleBevel.CornerRadius = new CornerRadius(0);
        PreviewActivePill.Background = new SolidColorBrush(TransparentColor);
        PreviewActivePill.BorderBrush = new SolidColorBrush(TransparentColor);
        PreviewActivePill.BorderThickness = new Thickness(0);
        PreviewActivePillGlow.Background = new SolidColorBrush(TransparentColor);
        PreviewActivePill.Visibility = Visibility.Collapsed;
        PreviewCapsuleOuter.Shadow = null;
        PreviewCapsuleOuter.Translation = Vector3.Zero;
        PreviewTaskbarBar.Background = CreateTaskbarBrush(mode, tint, opacity);
        PreviewTaskbarBar.BorderBrush = mode switch
        {
            PrismModeIds.Clear => new SolidColorBrush(TransparentColor),
            PrismModeIds.Blur => new SolidColorBrush(TransparentColor),
            PrismModeIds.Default => new SolidColorBrush(ColorHex.FromArgb(0x1F, 255, 255, 255)),
            PrismModeIds.Acrylic => new SolidColorBrush(CreateAcrylicStrokeColor(tint)),
            _ => new SolidColorBrush(TransparentColor),
        };

        PreviewCapsuleOuter.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsuleOuter.BorderBrush = new SolidColorBrush(TransparentColor);
        PreviewCapsuleOuter.BorderThickness = new Thickness(0);
        PreviewCapsuleOuter.CornerRadius = new CornerRadius(0);
    }

    private void OnPreviewCapsuleSizeChanged(object sender, SizeChangedEventArgs e) => UpdatePreview();

    private void OnPreviewTraySizeChanged(object sender, SizeChangedEventArgs e) => UpdatePreview();

    private void OnPreviewCapsulePointerMoved(object sender, PointerRoutedEventArgs e)
    {
        if (_subscribedViewModel is null)
        {
            return;
        }

        var mode = _subscribedViewModel.SelectedMode;
        if (!PrismModeIds.IsLiquidGlass(mode))
        {
            return;
        }

        var width = PreviewCapsule.ActualWidth;
        var height = PreviewCapsule.ActualHeight;
        if (width <= 0.0 || height <= 0.0)
        {
            return;
        }

        var point = e.GetCurrentPoint(PreviewCapsule).Position;
        var x = Math.Clamp(point.X / width, 0.0, 1.0);
        var y = Math.Clamp(point.Y / height, 0.0, 1.0);
        var intensity = Math.Clamp(_subscribedViewModel.SpecularIntensity, 0.0, 1.0);
        _pointerTargetFocus = x;
        _pointerTargetY = y;
        _pointerTargetOpacity = intensity > 0.0 ? 1.0 : 0.0;
        if (_pointerOpacity < 0.01)
        {
            _pointerFocus = x;
            _pointerY = y;
        }

        StartPointerTimer();
        UpdatePointerVisuals(mode, intensity);
    }

    private void OnPreviewCapsulePointerExited(object sender, PointerRoutedEventArgs e)
    {
        _pointerTargetOpacity = 0.0;
        if (_subscribedViewModel is not null && PrismModeIds.IsLiquidGlass(_subscribedViewModel.SelectedMode))
        {
            StartPointerTimer();
        }
    }

    private void StartPointerTimer()
    {
        if (_pointerTimer is null)
        {
            return;
        }

        if (!_pointerTimer.IsRunning)
        {
            _lastPointerTick = Stopwatch.GetTimestamp();
            _pointerTimer.Start();
        }
    }

    private void StopPointerTimer()
    {
        if (_pointerTimer is not null && _pointerTimer.IsRunning)
        {
            _pointerTimer.Stop();
        }
    }

    private void OnPointerTimerTick(DispatcherQueueTimer sender, object args)
    {
        if (_subscribedViewModel is null)
        {
            StopPointerTimer();
            return;
        }

        var now = Stopwatch.GetTimestamp();
        var deltaMs = _lastPointerTick > 0
            ? Stopwatch.GetElapsedTime(_lastPointerTick, now).TotalMilliseconds
            : 16.0;
        _lastPointerTick = now;
        var mode = _subscribedViewModel.SelectedMode;
        if (!PrismModeIds.IsLiquidGlass(mode))
        {
            StopPointerTimer();
            return;
        }

        _pointerFocus = SmoothToward(_pointerFocus, _pointerTargetFocus, deltaMs);
        _pointerY = SmoothToward(_pointerY, _pointerTargetY, deltaMs);
        _pointerOpacity = SmoothToward(_pointerOpacity, _pointerTargetOpacity, deltaMs);
        if (Math.Abs(_pointerFocus - _pointerTargetFocus) < 0.001)
        {
            _pointerFocus = _pointerTargetFocus;
        }
        if (Math.Abs(_pointerY - _pointerTargetY) < 0.001)
        {
            _pointerY = _pointerTargetY;
        }
        if (Math.Abs(_pointerOpacity - _pointerTargetOpacity) < 0.004)
        {
            _pointerOpacity = _pointerTargetOpacity;
        }

        UpdatePointerVisuals(mode, Math.Clamp(_subscribedViewModel.SpecularIntensity, 0.0, 1.0));
        if (_pointerOpacity == _pointerTargetOpacity &&
            _pointerFocus == _pointerTargetFocus &&
            _pointerY == _pointerTargetY)
        {
            StopPointerTimer();
        }
    }

    private static double SmoothToward(double current, double target, double deltaMs)
    {
        if (!double.IsFinite(deltaMs) || deltaMs <= 0.0)
        {
            return current;
        }

        var blend = 1.0 - Math.Exp(-deltaMs / LiquidGlassPreview.PointerSmoothingMs);
        return current + ((target - current) * blend);
    }

    private void UpdatePointerVisuals(string mode, double intensity)
    {
        if (!PrismModeIds.IsLiquidGlass(mode))
        {
            PreviewCapsulePointer.Visibility = Visibility.Collapsed;
            PreviewCapsuleDepth.Visibility = Visibility.Collapsed;
            return;
        }

        var visible = _pointerOpacity > 0.004 && intensity > 0.0;
        PreviewCapsulePointer.Background = LiquidGlassPreview.CreatePointerHighlightBrush(
            _pointerFocus,
            intensity,
            _pointerOpacity);
        PreviewCapsulePointer.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        PreviewCapsuleDepth.Background = LiquidGlassPreview.CreateDepthGlowBrush(
            _pointerFocus,
            intensity,
            _pointerOpacity,
            _pointerY);
        PreviewCapsuleDepth.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
    }

    private static Brush CreateTaskbarBrush(string mode, Color tint, double opacity)
    {
        return mode switch
        {
            PrismModeIds.Clear => new SolidColorBrush(TransparentColor),
            PrismModeIds.Blur => CreateAcrylicBrush(
                tint,
                opacity,
                BlurTintOpacityScale,
                BlurTintLuminosityOpacityScale),
            PrismModeIds.Acrylic => CreateAcrylicBrush(
                tint,
                opacity,
                AcrylicTintOpacityScale,
                AcrylicTintLuminosityOpacityScale),
            _ => new SolidColorBrush(ColorHex.FromArgb(0xCC, 0x20, 0x20, 0x20)),
        };
    }

    private static AcrylicBrush CreateAcrylicBrush(
        Color tint,
        double sliderOpacity,
        double tintOpacityScale,
        double tintLuminosityOpacityScale)
    {
        var slider = double.IsFinite(sliderOpacity) ? Math.Clamp(sliderOpacity, 0.0, 1.0) : 0.0;
        var effectiveOpacity = slider * tintOpacityScale;
        var effectiveLuminosityOpacity = slider * tintLuminosityOpacityScale;
        var fallbackAlpha = (byte)Math.Round(effectiveOpacity * 255.0, MidpointRounding.AwayFromZero);

        return new AcrylicBrush
        {
            TintColor = ColorHex.FromArgb(255, tint.R, tint.G, tint.B),
            TintOpacity = effectiveOpacity,
            TintLuminosityOpacity = effectiveLuminosityOpacity,
            FallbackColor = ColorHex.FromArgb(fallbackAlpha, tint.R, tint.G, tint.B),
        };
    }

    private static Color CreateAcrylicStrokeColor(Color tint)
    {
        var red = tint.R / 255.0;
        var green = tint.G / 255.0;
        var blue = tint.B / 255.0;
        var luminance = (0.2126 * red) + (0.7152 * green) + (0.0722 * blue);
        return luminance >= 0.5
            ? ColorHex.FromArgb(AcrylicStrokeAlpha, 0, 0, 0)
            : ColorHex.FromArgb(AcrylicStrokeAlpha, 255, 255, 255);
    }
}
