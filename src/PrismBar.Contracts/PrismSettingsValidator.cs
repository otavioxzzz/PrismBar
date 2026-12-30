using System.Text.RegularExpressions;

namespace PrismBar.Contracts;

/// <summary>Thrown when a <see cref="PrismSettings"/> instance violates the contract.</summary>
public sealed class SettingsValidationException : Exception
{
    public SettingsValidationException(IReadOnlyList<string> errors)
        : base("Invalid PrismBar settings: " + string.Join(" ", errors))
    {
        Errors = errors;
    }

    public IReadOnlyList<string> Errors { get; }
}

/// <summary>
/// Explicit, lossless migration of persisted settings from older schema versions.
/// Version 1 used the mode identifiers <c>transparent</c> and <c>mica</c>;
/// they map to <c>clear</c> and <c>blur</c> respectively. Every other field is
/// preserved.
/// </summary>
public static class PrismSettingsMigrator
{
    public static PrismSettings Migrate(PrismSettings settings)
    {
        ArgumentNullException.ThrowIfNull(settings);
        if (settings.SchemaVersion >= PrismSettings.CurrentSchemaVersion)
        {
            return settings;
        }

        if (settings.SchemaVersion == 1)
        {
            var migratedMode = settings.ActiveMode switch
            {
                "transparent" => PrismModeIds.Clear,
                "mica" => PrismModeIds.Blur,
                _ => settings.ActiveMode,
            };

            return settings with
            {
                SchemaVersion = PrismSettings.CurrentSchemaVersion,
                ActiveMode = migratedMode,
            };
        }

        return settings;
    }
}

/// <summary>
/// Managed mirror of <c>Schemas/settings.schema.json</c>. The native engine performs
/// its own validation; both sides must stay equivalent.
/// </summary>
public static partial class PrismSettingsValidator
{
    public const double MinOpacity = 0.0;
    public const double MaxOpacity = 1.0;
    public const double MinBlurRadius = 0.0;
    public const double MaxBlurRadius = 64.0;
    public const double MinSpecularIntensity = 0.0;
    public const double MaxSpecularIntensity = 1.0;

    public static IReadOnlyList<string> Validate(PrismSettings? settings)
    {
        var errors = new List<string>();
        if (settings is null)
        {
            errors.Add("Settings payload is null.");
            return errors;
        }

        if (settings.SchemaVersion != PrismSettings.CurrentSchemaVersion)
        {
            errors.Add($"schemaVersion must be {PrismSettings.CurrentSchemaVersion}.");
        }

        if (string.IsNullOrWhiteSpace(settings.ActiveMode) ||
            !PrismModeIds.All.Contains(settings.ActiveMode, StringComparer.Ordinal))
        {
            errors.Add("activeMode must be one of: " + string.Join(", ", PrismModeIds.All) + ".");
        }

        ValidateTaskbar(settings.Taskbar, errors);
        ValidateLiquidGlass(settings.LiquidGlass, errors);
        ValidateBehavior(settings.Behavior, errors);
        return errors;
    }

    public static void ThrowIfInvalid(PrismSettings? settings)
    {
        var errors = Validate(settings);
        if (errors.Count > 0)
        {
            throw new SettingsValidationException(errors);
        }
    }

    private static void ValidateTaskbar(TaskbarSettings? taskbar, List<string> errors)
    {
        if (taskbar is null)
        {
            errors.Add("taskbar is required.");
            return;
        }

        if (!MonitorScopes.AllValues.Contains(taskbar.MonitorScope, StringComparer.Ordinal))
        {
            errors.Add("taskbar.monitorScope must be 'all' or 'primary'.");
        }

        if (string.IsNullOrEmpty(taskbar.TintColor) || !HexColorRegex().IsMatch(taskbar.TintColor))
        {
            errors.Add("taskbar.tintColor must match #RRGGBB.");
        }

        if (!double.IsFinite(taskbar.TintOpacity) ||
            taskbar.TintOpacity < MinOpacity ||
            taskbar.TintOpacity > MaxOpacity)
        {
            errors.Add("taskbar.tintOpacity must be between 0.0 and 1.0.");
        }

        if (!double.IsFinite(taskbar.BlurRadius) ||
            taskbar.BlurRadius < MinBlurRadius ||
            taskbar.BlurRadius > MaxBlurRadius)
        {
            errors.Add("taskbar.blurRadius must be between 0 and 64.");
        }
    }

    private static void ValidateLiquidGlass(LiquidGlassSettings? liquidGlass, List<string> errors)
    {
        if (liquidGlass is null)
        {
            errors.Add("liquidGlass is required.");
            return;
        }

        if (!double.IsFinite(liquidGlass.SpecularIntensity) ||
            liquidGlass.SpecularIntensity < MinSpecularIntensity ||
            liquidGlass.SpecularIntensity > MaxSpecularIntensity)
        {
            errors.Add("liquidGlass.specularIntensity must be between 0.0 and 1.0.");
        }
    }

    private static void ValidateBehavior(BehaviorSettings? behavior, List<string> errors)
    {
        if (behavior is null)
        {
            errors.Add("behavior is required.");
            return;
        }

        if (!behavior.RestoreOnExit)
        {
            errors.Add("behavior.restoreOnExit must always be true.");
        }
    }

    [GeneratedRegex("^#[0-9A-Fa-f]{6}$", RegexOptions.CultureInvariant)]
    private static partial Regex HexColorRegex();
}
