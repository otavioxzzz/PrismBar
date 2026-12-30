using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;

namespace PrismBar.App.ViewModels;

public sealed partial class TintPresetOption : ObservableObject
{
    public TintPresetOption(string name, string hex, Brush swatchBrush, Action<string> select)
    {
        ArgumentNullException.ThrowIfNull(select);
        Name = name;
        Hex = hex;
        SwatchBrush = swatchBrush;
        SelectCommand = new RelayCommand(() => select(Hex));
    }

    public string Name { get; }

    public string Hex { get; }

    public Brush SwatchBrush { get; }

    public IRelayCommand SelectCommand { get; }

    [ObservableProperty]
    private bool _isSelected;

    public Visibility SelectionBorderVisibility => IsSelected ? Visibility.Visible : Visibility.Collapsed;

    partial void OnIsSelectedChanged(bool value) => OnPropertyChanged(nameof(SelectionBorderVisibility));
}
