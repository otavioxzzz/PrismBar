using System.Diagnostics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Navigation;
using PrismBar.App.ViewModels;

namespace PrismBar.App.Views;

public sealed partial class AboutPage : Page
{
    public AboutPage()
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

    private void OnOpenSettingsFolderClick(object sender, RoutedEventArgs e)
    {
        try
        {
            var path = ViewModel?.SettingsFilePath;
            if (string.IsNullOrWhiteSpace(path))
            {
                return;
            }

            var arguments = File.Exists(path)
                ? $"/select,\"{path}\""
                : $"\"{Path.GetDirectoryName(path)}\"";
            Process.Start(new ProcessStartInfo("explorer.exe", arguments) { UseShellExecute = true });
        }
        catch
        {
            // Opening Explorer is best-effort and must never crash the settings window.
        }
    }
}
