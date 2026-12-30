using System.Globalization;
using System.Text.Json;
using PrismBar.Contracts;

namespace PrismBar.App.Services;

public sealed record SettingsLoadResult(PrismSettings Settings, string? Warning);

/// <summary>
/// Reads and bootstraps %LOCALAPPDATA%\PrismBar\settings.json. Runtime persistence
/// after a successful apply belongs to PrismBar.Core (single writer).
/// </summary>
public sealed class SettingsService
{
    public SettingsService(string? rootDirectory = null)
    {
        SettingsDirectory = rootDirectory ?? Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "PrismBar");
        SettingsPath = Path.Combine(SettingsDirectory, "settings.json");
    }

    public string SettingsDirectory { get; }

    public string SettingsPath { get; }

    public SettingsLoadResult LoadOrCreate()
    {
        Directory.CreateDirectory(SettingsDirectory);
        if (!File.Exists(SettingsPath))
        {
            var defaults = PrismSettings.CreateDefault();
            Save(defaults);
            return new SettingsLoadResult(defaults, null);
        }

        try
        {
            var json = File.ReadAllText(SettingsPath);
            var settings = JsonSerializer.Deserialize<PrismSettings>(json, PrismJson.Options)
                ?? throw new JsonException("Settings document is empty.");
            settings = PrismSettingsMigrator.Migrate(settings);
            PrismSettingsValidator.ThrowIfInvalid(settings);
            return new SettingsLoadResult(settings, null);
        }
        catch (Exception ex) when (ex is JsonException or SettingsValidationException or IOException or UnauthorizedAccessException)
        {
            var timestamp = DateTime.UtcNow.ToString("yyyyMMdd'T'HHmmssfff'Z'", CultureInfo.InvariantCulture);
            var backupName = $"settings.invalid-{timestamp}.json";
            var backupPath = Path.Combine(SettingsDirectory, backupName);
            try
            {
                File.Move(SettingsPath, backupPath, overwrite: true);
            }
            catch (IOException)
            {
                // The defaults below are still safe to use even if the backup could not be written.
            }
            catch (UnauthorizedAccessException)
            {
            }

            var defaults = PrismSettings.CreateDefault();
            Save(defaults);
            return new SettingsLoadResult(
                defaults,
                $"O arquivo settings.json era inválido e foi preservado como {backupName}. Os padrões foram restaurados.");
        }
    }

    public void Save(PrismSettings settings)
    {
        PrismSettingsValidator.ThrowIfInvalid(settings);
        Directory.CreateDirectory(SettingsDirectory);
        var json = JsonSerializer.Serialize(settings, PrismJson.Options) + Environment.NewLine;
        var temporaryPath = SettingsPath + ".app.tmp";
        File.WriteAllText(temporaryPath, json);
        File.Move(temporaryPath, SettingsPath, overwrite: true);
    }
}
