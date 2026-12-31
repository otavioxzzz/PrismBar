using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;

namespace PrismBar.App.ViewModels;

public sealed partial class ModeOption : ObservableObject
{
    public ModeOption(
        string id,
        string displayName,
        string description,
        Brush previewBackground,
        Brush previewTaskbar,
        Action<string> select,
        Func<string, Task> quickApply)
    {
        ArgumentNullException.ThrowIfNull(select);
        ArgumentNullException.ThrowIfNull(quickApply);
        Id = id;
        DisplayName = displayName;
        Description = description;
        PreviewBackground = previewBackground;
        PreviewTaskbar = previewTaskbar;
        SelectCommand = new RelayCommand(() => select(Id));
        QuickApplyCommand = new AsyncRelayCommand(() => quickApply(Id));
    }

    public string Id { get; }

    public string DisplayName { get; }

    public string Description { get; }

    public Brush PreviewBackground { get; }

    public Brush PreviewTaskbar { get; }

    public double PreviewTaskbarHeight { get; init; } = 10;

    public Thickness PreviewTaskbarMargin { get; init; } = new(0);

    public HorizontalAlignment PreviewTaskbarAlignment { get; init; } = HorizontalAlignment.Stretch;

    public CornerRadius PreviewTaskbarCornerRadius { get; init; } = new(0, 0, 5, 5);

    public Brush PreviewTaskbarBorder { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Thickness PreviewTaskbarBorderThickness { get; init; } = new(0);

    public Brush PreviewTaskbarBevel { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Brush PreviewTaskbarBevelBorder { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Thickness PreviewTaskbarBevelMargin { get; init; } = new(0);

    public Thickness PreviewTaskbarBevelThickness { get; init; } = new(0);

    public CornerRadius PreviewTaskbarBevelCornerRadius { get; init; } = new(0);

    public Brush PreviewTaskbarPill { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Brush PreviewTaskbarPillBorder { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Brush PreviewTaskbarPillGlow { get; init; } = new SolidColorBrush(ColorHex.FromArgb(0, 0, 0, 0));

    public Thickness PreviewTaskbarPillBorderThickness { get; init; } = new(0);

    public Visibility PreviewTaskbarPillVisibility { get; init; } = Visibility.Collapsed;

    public IRelayCommand SelectCommand { get; }

    public IAsyncRelayCommand QuickApplyCommand { get; }

    [ObservableProperty]
    private bool _isSelected;

    public Visibility SelectionBorderVisibility => IsSelected ? Visibility.Visible : Visibility.Collapsed;

    partial void OnIsSelectedChanged(bool value) => OnPropertyChanged(nameof(SelectionBorderVisibility));
}
