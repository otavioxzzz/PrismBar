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
            PrismModeIds.Default => new SolidColorBrush(ColorHex.FromArgb(0x1F, 255, 255, 255)),
            _ => new SolidColorBrush(ColorHex.FromArgb(0x2E, 255, 255, 255)),
        };
    }

    private static Brush CreateTaskbarBrush(string mode, Color tint, double opacity)
    {
        return mode switch
        {
            PrismModeIds.Clear => new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0)),
            PrismModeIds.Blur => CreateAcrylicBrush(tint, 0.0, blurOnly: true),
            PrismModeIds.Acrylic => CreateAcrylicBrush(tint, opacity, blurOnly: false),
            _ => new SolidColorBrush(ColorHex.FromArgb(0xCC, 0x20, 0x20, 0x20)),
        };
    }

    private static AcrylicBrush CreateAcrylicBrush(Color tint, double opacity, bool blurOnly)
    {
        var effectiveOpacity = blurOnly ? 0.0 : Math.Clamp(opacity, 0.0, 1.0);
        var fallbackAlpha = blurOnly
            ? (byte)0
            : (byte)Math.Max(0x80, (int)Math.Round(effectiveOpacity * 255.0));

        return new AcrylicBrush
        {
            TintColor = ColorHex.FromArgb(255, tint.R, tint.G, tint.B),
            TintOpacity = effectiveOpacity,
            TintLuminosityOpacity = effectiveOpacity,
            FallbackColor = ColorHex.FromArgb(fallbackAlpha, tint.R, tint.G, tint.B),
        };
    }
}
