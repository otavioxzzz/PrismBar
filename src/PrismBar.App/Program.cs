using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using PrismBar.App.Services;

namespace PrismBar.App;

/// <summary>
/// Custom entry point (DISABLE_XAML_GENERATED_MAIN) so the tray app enforces a
/// single instance before WinUI initializes.
/// </summary>
public static class Program
{
    [STAThread]
    public static void Main(string[] args)
    {
        StartupDiagnostics.RegisterGlobalExceptionHandlers();

        try
        {
            using var singleInstance = new Mutex(initiallyOwned: true, @"Local\PrismBar.App.SingleInstance", out var createdNew);
            if (!createdNew)
            {
                return;
            }

            WinRT.ComWrappersSupport.InitializeComWrappers();
            Application.Start(_params =>
            {
                try
                {
                    var context = new DispatcherQueueSynchronizationContext(DispatcherQueue.GetForCurrentThread());
                    SynchronizationContext.SetSynchronizationContext(context);
                    _ = new App();
                }
                catch (Exception ex)
                {
                    StartupDiagnostics.Write("Program.ApplicationStartCallback", ex);
                    throw;
                }
            });
        }
        catch (Exception ex)
        {
            StartupDiagnostics.Write("Program.Main", ex);
            throw;
        }
    }
}
