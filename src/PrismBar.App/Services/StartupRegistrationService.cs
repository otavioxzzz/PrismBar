using Microsoft.Win32;

namespace PrismBar.App.Services;

/// <summary>
/// Manages the current user's "Start with Windows" registration. PrismBar is
/// distributed as an unpackaged WinUI 3 app (WindowsPackageType=None), so the
/// authoritative integration point is HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
/// Registry failures are surfaced to the caller so the UI can report them and
/// keep the toggle state consistent.
/// </summary>
public sealed class StartupRegistrationService
{
    public const string RegistryValueName = "PrismBar";

    private const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";

    private readonly string? _executablePath;

    public StartupRegistrationService(string? executablePath = null)
    {
        _executablePath = executablePath;
    }

    public string ExecutablePath => ResolveExecutablePath();

    /// <summary>
    /// Returns true when the Run entry exists and points at the current
    /// PrismBar executable. A stale entry for another location is treated as
    /// disabled so enabling repairs the value.
    /// </summary>
    public bool IsEnabled()
    {
        using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath, writable: false);
        if (key?.GetValue(RegistryValueName) is not string command)
        {
            return false;
        }

        var registeredPath = ParseCommandExecutable(command);
        if (string.IsNullOrWhiteSpace(registeredPath))
        {
            return false;
        }

        try
        {
            return string.Equals(
                Path.GetFullPath(registeredPath),
                Path.GetFullPath(ExecutablePath),
                StringComparison.OrdinalIgnoreCase);
        }
        catch (Exception)
        {
            return false;
        }
    }

    public void SetEnabled(bool enabled)
    {
        if (enabled)
        {
            var executablePath = ExecutablePath;
            if (string.IsNullOrWhiteSpace(executablePath) || !File.Exists(executablePath))
            {
                throw new FileNotFoundException(
                    "Não foi possível localizar o PrismBar.exe para registrar a inicialização automática.",
                    executablePath);
            }

            using var key = Registry.CurrentUser.CreateSubKey(RunKeyPath, writable: true)
                ?? throw new InvalidOperationException(
                    "Não foi possível abrir a chave de inicialização do Windows.");
            key.SetValue(RegistryValueName, QuoteCommand(executablePath), RegistryValueKind.String);
            return;
        }

        using var existing = Registry.CurrentUser.OpenSubKey(RunKeyPath, writable: true);
        existing?.DeleteValue(RegistryValueName, throwOnMissingValue: false);
    }

    private string ResolveExecutablePath()
    {
        if (!string.IsNullOrWhiteSpace(_executablePath))
        {
            return _executablePath.Trim();
        }

        if (!string.IsNullOrWhiteSpace(Environment.ProcessPath))
        {
            return Environment.ProcessPath;
        }

        return Path.Combine(AppContext.BaseDirectory, "PrismBar.exe");
    }

    private static string QuoteCommand(string executablePath)
    {
        var path = executablePath.Trim();
        if (path.Contains('"'))
        {
            throw new InvalidOperationException("O caminho do PrismBar contém aspas e não pode ser registrado.");
        }

        return $"\"{path}\"";
    }

    private static string? ParseCommandExecutable(string command)
    {
        var trimmed = command.Trim();
        if (trimmed.Length == 0)
        {
            return null;
        }

        if (trimmed[0] == '"')
        {
            var closingQuote = trimmed.IndexOf('"', 1);
            return closingQuote > 1 ? trimmed[1..closingQuote] : null;
        }

        return trimmed;
    }
}
