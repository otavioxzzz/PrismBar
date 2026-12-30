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
        Action<string> select)
    {
        ArgumentNullException.ThrowIfNull(select);
        Id = id;
        DisplayName = displayName;
        Description = description;
        PreviewBackground = previewBackground;
        PreviewTaskbar = previewTaskbar;
        SelectCommand = new RelayCommand(() => select(Id));
    }

    public string Id { get; }

    public string DisplayName { get; }

    public string Description { get; }

    public Brush PreviewBackground { get; }

    public Brush PreviewTaskbar { get; }

    public IRelayCommand SelectCommand { get; }

    [ObservableProperty]
    private bool _isSelected;

    public Visibility SelectionBorderVisibility => IsSelected ? Visibility.Visible : Visibility.Collapsed;

    partial void OnIsSelectedChanged(bool value) => OnPropertyChanged(nameof(SelectionBorderVisibility));
}
