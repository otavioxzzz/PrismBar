using System.ComponentModel;
using System.Numerics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Navigation;
using PrismBar.App.ViewModels;
using PrismBar.Contracts;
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

    private MainViewModel? _subscribedViewModel;

    public AppearancePage()
    {
        InitializeComponent();
        NavigationCacheMode = NavigationCacheMode.Required;
        Unloaded += OnPageUnloaded;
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
    }

    private void OnPageUnloaded(object sender, RoutedEventArgs e) => DetachViewModel();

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

            PreviewCapsuleOuter.Background = LiquidGlassPreview.CreateFillBrush(mode, opacity);
            PreviewCapsuleOuter.BorderBrush = LiquidGlassPreview.CreateSpecularBrush(mode, intensity);
            PreviewCapsuleOuter.BorderThickness = new Thickness(LiquidGlassPreview.SpecularStrokeThickness);
            PreviewCapsuleOuter.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius);

            // Internal convex lens: #42FFFFFF top smoothing to #00FFFFFF.
            PreviewCapsuleLens.Background = LiquidGlassPreview.CreateConvexLensBrush(intensity);
            PreviewCapsuleLens.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewCapsuleLens.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);

            // Pointer specular reflection: centered preview glow scaled by intensity.
            PreviewCapsulePointer.Background = LiquidGlassPreview.CreatePointerHighlightBrush(0.5, intensity, 1.0);
            PreviewCapsulePointer.Margin = new Thickness(LiquidGlassPreview.InnerBevelInset);
            PreviewCapsulePointer.CornerRadius = new CornerRadius(LiquidGlassCapsuleRadius - LiquidGlassPreview.InnerBevelInset);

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
            return;
        }

        PreviewTrayCapsule.Visibility = Visibility.Collapsed;
        PreviewCapsuleLens.Background = new SolidColorBrush(TransparentColor);
        PreviewCapsulePointer.Background = new SolidColorBrush(TransparentColor);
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
