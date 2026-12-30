using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;

namespace PrismBar.App.Services;

/// <summary>
/// Writes startup and unhandled-exception diagnostics to
/// %LOCALAPPDATA%\PrismBar\startup-crash.log. Logging must never throw or mask
/// the original failure.
/// </summary>
internal static class StartupDiagnostics
{
    private static readonly object Sync = new();

    public static string CrashLogPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "PrismBar",
        "startup-crash.log");

    public static void RegisterGlobalExceptionHandlers()
    {
        AppDomain.CurrentDomain.UnhandledException += (_, args) =>
        {
            Write(
                "AppDomain.UnhandledException",
                args.ExceptionObject as Exception,
                args.ExceptionObject?.ToString());
        };

        TaskScheduler.UnobservedTaskException += (_, args) =>
        {
            Write("TaskScheduler.UnobservedTaskException", args.Exception);
            args.SetObserved();
        };
    }

    public static void Write(string source, Exception? exception, string? details = null)
    {
        try
        {
            var builder = new StringBuilder();
            builder.AppendLine("=== PrismBar startup/unhandled failure ===");
            builder.Append("Timestamp (UTC): ")
                .AppendLine(DateTimeOffset.UtcNow.ToString("O", CultureInfo.InvariantCulture));
            builder.Append("Source: ").AppendLine(source);
            builder.Append("ProcessId: ").AppendLine(Environment.ProcessId.ToString(CultureInfo.InvariantCulture));
            builder.Append("ThreadId: ").AppendLine(Environment.CurrentManagedThreadId.ToString(CultureInfo.InvariantCulture));
            builder.Append("OS: ").AppendLine(RuntimeInformation.OSDescription);
            builder.Append("Framework: ").AppendLine(RuntimeInformation.FrameworkDescription);

            if (exception is not null)
            {
                builder.Append("Exception: ").AppendLine(exception.GetType().FullName);
                builder.Append("Message: ").AppendLine(exception.Message);
                builder.Append("HRESULT: 0x")
                    .AppendLine(exception.HResult.ToString("X8", CultureInfo.InvariantCulture));
                builder.AppendLine(exception.ToString());
            }

            if (!string.IsNullOrWhiteSpace(details))
            {
                builder.AppendLine("Details:");
                builder.AppendLine(details);
            }

            builder.AppendLine();

            lock (Sync)
            {
                var directory = Path.GetDirectoryName(CrashLogPath);
                if (!string.IsNullOrEmpty(directory))
                {
                    Directory.CreateDirectory(directory);
                }

                File.AppendAllText(
                    CrashLogPath,
                    builder.ToString(),
                    new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
            }
        }
        catch
        {
            // Crash logging is best effort; never mask the original failure.
        }
    }
}
