using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Navigation;
using PrismBar.App.ViewModels;

namespace PrismBar.App.Views;

public sealed partial class HomePage : Page
{
    public HomePage()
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
        }
        Bindings.Update();

        if (ViewModel is not null && ViewModel.RefreshDiagnosticsCommand.CanExecute(null))
        {
            _ = ViewModel.RefreshDiagnosticsCommand.ExecuteAsync(null);
        }
    }
}
