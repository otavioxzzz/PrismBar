using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using PrismBar.App.ViewModels;
using PrismBar.App.Views;
using Windows.Graphics;

namespace PrismBar.App;

public sealed partial class MainWindow : Window
{
    private const int DefaultWidth = 1120;
    private const int DefaultHeight = 780;
    private const int MinimumWidth = 900;
    private const int MinimumHeight = 600;

    private readonly List<string> _history = [];
    private bool _allowClose;
    private bool _suppressNavigation;
    private string? _currentPageTag;

    public MainWindow(MainViewModel viewModel)
    {
        ViewModel = viewModel ?? throw new ArgumentNullException(nameof(viewModel));
        InitializeComponent();

        Title = "PrismBar — Configurações";
        ConfigureWindow();
        AppWindow.Closing += OnAppWindowClosing;

        var iconPath = Path.Combine(AppContext.BaseDirectory, "Assets", "PrismBar.ico");
        if (File.Exists(iconPath))
        {
            AppWindow.SetIcon(iconPath);
        }

        NavView.SelectedItem = AppearanceNavItem;
        if (_currentPageTag is null)
        {
            NavigateTo("appearance");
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

    private void ConfigureWindow()
    {
        ExtendsContentIntoTitleBar = true;
        SetTitleBar(TitleBarDragRegion);
        AppWindow.TitleBar.PreferredHeightOption = TitleBarHeightOption.Tall;

        var displayArea = DisplayArea.GetFromWindowId(AppWindow.Id, DisplayAreaFallback.Primary);
        if (displayArea is not null)
        {
            var workArea = displayArea.WorkArea;
            var width = Math.Min(DefaultWidth, workArea.Width);
            var height = Math.Min(DefaultHeight, workArea.Height);
            if (workArea.Width >= MinimumWidth + 80)
            {
                width = Math.Min(DefaultWidth, workArea.Width - 80);
            }
            if (workArea.Height >= MinimumHeight + 80)
            {
                height = Math.Min(DefaultHeight, workArea.Height - 80);
            }

            AppWindow.Resize(new SizeInt32(width, height));
            AppWindow.Move(new PointInt32(
                workArea.X + Math.Max(0, (workArea.Width - width) / 2),
                workArea.Y + Math.Max(0, (workArea.Height - height) / 2)));
        }

        if (AppWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.PreferredMinimumWidth = MinimumWidth;
            presenter.PreferredMinimumHeight = MinimumHeight;
        }
    }

    private void OnNavSelectionChanged(NavigationView sender, NavigationViewSelectionChangedEventArgs args)
    {
        if (_suppressNavigation)
        {
            return;
        }

        if (args.SelectedItemContainer?.Tag is not string tag)
        {
            return;
        }

        if (string.Equals(tag, _currentPageTag, StringComparison.Ordinal))
        {
            return;
        }

        if (_currentPageTag is not null)
        {
            _history.Add(_currentPageTag);
        }

        NavigateTo(tag);
        UpdateBackButton();
    }

    private void OnBackButtonClick(object sender, RoutedEventArgs e)
    {
        if (_history.Count == 0)
        {
            return;
        }

        var tag = _history[^1];
        _history.RemoveAt(_history.Count - 1);

        _suppressNavigation = true;
        try
        {
            NavView.SelectedItem = FindNavItem(tag);
        }
        finally
        {
            _suppressNavigation = false;
        }

        NavigateTo(tag);
        UpdateBackButton();
    }

    private void NavigateTo(string tag)
    {
        var pageType = tag switch
        {
            "behavior" => typeof(BehaviorPage),
            "about" => typeof(AboutPage),
            _ => typeof(AppearancePage),
        };

        _currentPageTag = tag;
        ContentFrame.Navigate(pageType, ViewModel);
    }

    private NavigationViewItem? FindNavItem(string tag) => tag switch
    {
        "behavior" => BehaviorNavItem,
        "about" => AboutNavItem,
        _ => AppearanceNavItem,
    };

    private void UpdateBackButton() => BackButton.IsEnabled = _history.Count > 0;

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
