using System.Diagnostics.CodeAnalysis;
using Microsoft.UI.Xaml;

namespace PrismBar.App;

// WinUI owns the Application lifetime; AppHost.Shutdown() is invoked from ProcessExit and UnhandledException.
[SuppressMessage(
    "Design",
    "CA1001:Types that own disposable fields should be disposable",
    Justification = "Application cannot implement IDisposable; AppHost is disposed through Shutdown on ProcessExit/UnhandledException.")]
public partial class App : Application
{
    private AppHost? _host;

    public App()
    {
        InitializeComponent();
        UnhandledException += OnUnhandledException;
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        _host = new AppHost();
        _host.Start();
    }

    private void OnUnhandledException(object sender, Microsoft.UI.Xaml.UnhandledExceptionEventArgs e)
    {
        // Restore the taskbar before the process is allowed to terminate.
        _host?.Shutdown();
    }
}
