using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using PrismBar.App.ViewModels;
using Windows.Graphics;

namespace PrismBar.App;

public sealed partial class MainWindow : Window
{
    private bool _allowClose;

    public MainWindow(MainViewModel viewModel)
    {
        ViewModel = viewModel ?? throw new ArgumentNullException(nameof(viewModel));
        InitializeComponent();

        Title = "PrismBar — Configurações";
        AppWindow.Resize(new SizeInt32(940, 780));
        AppWindow.Closing += OnAppWindowClosing;

        var iconPath = Path.Combine(AppContext.BaseDirectory, "Assets", "PrismBar.ico");
        if (File.Exists(iconPath))
        {
            AppWindow.SetIcon(iconPath);
        }
    }

    public MainViewModel ViewModel { get; }

    public void ShowAndActivate()
    {
        if (AppWindow.Presenter is OverlappedPresenter presenter &&
            presenter.State == OverlappedPresenterState.Minimized)
        {
            presenter.Restore();
        }

        AppWindow.Show();
        Activate();
    }

    public void ForceClose()
    {
        _allowClose = true;
        Close();
    }

    private void OnAppWindowClosing(AppWindow sender, AppWindowClosingEventArgs args)
    {
        if (_allowClose)
        {
            return;
        }

        // Closing the settings window only hides it; PrismBar keeps running in the tray.
        args.Cancel = true;
        AppWindow.Hide();
    }
}
