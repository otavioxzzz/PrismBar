using System.Diagnostics.CodeAnalysis;
using Microsoft.UI.Xaml;
using PrismBar.App.Services;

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
        try
        {
            InitializeComponent();
            // The tray icon keeps the process alive; closing the settings window
            // must not stop the dispatcher loop so it can be recreated on demand.
            DispatcherShutdownMode = DispatcherShutdownMode.OnExplicitShutdown;
        }
        catch (Exception ex)
        {
            StartupDiagnostics.Write("App.Constructor", ex);
            throw;
        }

        UnhandledException += OnUnhandledException;
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        try
        {
            _host = new AppHost();
            _host.Start();
        }
        catch (Exception ex)
        {
            StartupDiagnostics.Write("App.OnLaunched", ex);
            try
            {
                _host?.Shutdown();
            }
            catch
            {
            }
            _host = null;
            throw;
        }
    }

    private void OnUnhandledException(object sender, Microsoft.UI.Xaml.UnhandledExceptionEventArgs e)
    {
        StartupDiagnostics.Write("App.UnhandledException", e.Exception, e.Message);

        // Restore the taskbar before the process is allowed to terminate.
        _host?.Shutdown();
    }
}
