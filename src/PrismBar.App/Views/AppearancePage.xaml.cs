using System.ComponentModel;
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
    private const double BlurTintOpacityMin = 0.15;
    private const double BlurTintOpacityMax = 0.90;
    private const double BlurTintLuminosityOpacity = 0.80;
    private const double AcrylicTintOpacityMin = 0.08;
    private const double AcrylicTintOpacityMax = 0.55;
    private const double AcrylicTintLuminosityOpacity = 0.20;
    private const byte AcrylicStrokeAlpha = 0x24;

    private MainViewModel? _subscribedViewModel;

    public AppearancePage()
    {
        InitializeComponent();
        NavigationCacheMode = NavigationCacheMode.Required;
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

    private void AttachViewModel(MainViewModel viewModel)
    {
        if (ReferenceEquals(_subscribedViewModel, viewModel))
        {
            UpdatePreview();
            return;
        }

        if (_subscribedViewModel is not null)
        {
            _subscribedViewModel.PropertyChanged -= OnViewModelPropertyChanged;
        }

        _subscribedViewModel = viewModel;
        _subscribedViewModel.PropertyChanged += OnViewModelPropertyChanged;
        UpdatePreview();
    }

    private void OnViewModelPropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName is nameof(MainViewModel.SelectedMode)
            or nameof(MainViewModel.TintColor)
            or nameof(MainViewModel.TintOpacity)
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

        PreviewTaskbarBar.Background = CreateTaskbarBrush(mode, tint, opacity);
        PreviewTaskbarBar.BorderBrush = mode switch
        {
            PrismModeIds.Clear => new SolidColorBrush(ColorHex.FromArgb(0, 255, 255, 255)),
            PrismModeIds.Blur => new SolidColorBrush(ColorHex.FromArgb(0, 255, 255, 255)),
            PrismModeIds.Default => new SolidColorBrush(ColorHex.FromArgb(0x1F, 255, 255, 255)),
            PrismModeIds.Acrylic => new SolidColorBrush(CreateAcrylicStrokeColor(tint)),
            _ => new SolidColorBrush(ColorHex.FromArgb(0, 255, 255, 255)),
        };
    }

    private static Brush CreateTaskbarBrush(string mode, Color tint, double opacity)
    {
        return mode switch
        {
            PrismModeIds.Clear => new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0)),
            PrismModeIds.Blur => CreateAcrylicBrush(
                tint,
                opacity,
                BlurTintOpacityMin,
                BlurTintOpacityMax,
                BlurTintLuminosityOpacity,
                minimumFallbackAlpha: 0),
            PrismModeIds.Acrylic => CreateAcrylicBrush(
                tint,
                opacity,
                AcrylicTintOpacityMin,
                AcrylicTintOpacityMax,
                AcrylicTintLuminosityOpacity,
                minimumFallbackAlpha: 0x80),
            _ => new SolidColorBrush(ColorHex.FromArgb(0xCC, 0x20, 0x20, 0x20)),
        };
    }

    private static AcrylicBrush CreateAcrylicBrush(
        Color tint,
        double sliderOpacity,
        double tintOpacityMin,
        double tintOpacityMax,
        double tintLuminosityOpacity,
        int minimumFallbackAlpha)
    {
        var slider = Math.Clamp(sliderOpacity, 0.0, 1.0);
        var effectiveOpacity = tintOpacityMin + ((tintOpacityMax - tintOpacityMin) * slider);
        var computedFallbackAlpha = (int)Math.Round(effectiveOpacity * 255.0, MidpointRounding.AwayFromZero);
        var fallbackAlpha = (byte)Math.Max(minimumFallbackAlpha, computedFallbackAlpha);

        return new AcrylicBrush
        {
            TintColor = ColorHex.FromArgb(255, tint.R, tint.G, tint.B),
            TintOpacity = effectiveOpacity,
            TintLuminosityOpacity = tintLuminosityOpacity,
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
