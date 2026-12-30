using System.Text.Json;

namespace PrismBar.Contracts.Tests;

public sealed class SettingsContractTests
{
    [Fact]
    public void DefaultSettingsMatchTheCheckedInDefaultDocument()
    {
        var path = Path.Combine(AppContext.BaseDirectory, "defaults", "settings.default.json");
        var fromFile = JsonSerializer.Deserialize<PrismSettings>(File.ReadAllText(path), PrismJson.Options);

        Assert.NotNull(fromFile);
        Assert.Equal(PrismSettings.CreateDefault(), fromFile);
    }

    [Fact]
    public void SettingsRoundTripThroughJson()
    {
        var settings = new PrismSettings
        {
            ActiveMode = PrismModeIds.Acrylic,
            Taskbar = new TaskbarSettings
            {
                MonitorScope = MonitorScopes.Primary,
                TintColor = "#A1B2C3",
                TintOpacity = 0.42,
                BlurRadius = 18.5,
            },
            Behavior = new BehaviorSettings
            {
                ApplyOnStartup = false,
                RestoreOnExit = true,
                FollowExplorerRestarts = false,
            },
        };

        var json = JsonSerializer.Serialize(settings, PrismJson.Options);
        var restored = JsonSerializer.Deserialize<PrismSettings>(json, PrismJson.Options);

        Assert.Contains("\"activeMode\":\"acrylic\"", json, StringComparison.Ordinal);
        Assert.Contains("\"tintOpacity\":0.42", json, StringComparison.Ordinal);
        Assert.Equal(settings, restored);
    }

    [Fact]
    public void ValidatorAcceptsDefaultSettings()
    {
        Assert.Empty(PrismSettingsValidator.Validate(PrismSettings.CreateDefault()));
    }

    [Theory]
    [InlineData("liquid-glass-light")]
    [InlineData("liquid-glass-dark")]
    public void ValidatorAcceptsLiquidGlassModes(string mode)
    {
        var settings = PrismSettings.CreateDefault() with { ActiveMode = mode };

        Assert.Contains(mode, PrismModeIds.All, StringComparer.Ordinal);
        Assert.True(PrismModeIds.IsLiquidGlass(mode));
        Assert.Empty(PrismSettingsValidator.Validate(settings));
    }

    [Fact]
    public void MigratorMapsLegacyModeIdsAndPreservesOtherFields()
    {
        var legacy = PrismSettings.CreateDefault() with
        {
            SchemaVersion = 1,
            ActiveMode = "transparent",
            Taskbar = new TaskbarSettings
            {
                MonitorScope = MonitorScopes.Primary,
                TintColor = "#A1B2C3",
                TintOpacity = 0.42,
                BlurRadius = 18.5,
            },
        };

        var clear = PrismSettingsMigrator.Migrate(legacy);
        Assert.Equal(PrismSettings.CurrentSchemaVersion, clear.SchemaVersion);
        Assert.Equal(PrismModeIds.Clear, clear.ActiveMode);
        Assert.Equal("#A1B2C3", clear.Taskbar.TintColor);
        Assert.Equal(0.42, clear.Taskbar.TintOpacity);
        Assert.Equal(18.5, clear.Taskbar.BlurRadius);
        Assert.Empty(PrismSettingsValidator.Validate(clear));

        var blur = PrismSettingsMigrator.Migrate(legacy with { ActiveMode = "mica" });
        Assert.Equal(PrismModeIds.Blur, blur.ActiveMode);
        Assert.Empty(PrismSettingsValidator.Validate(blur));
    }

    [Theory]
    [InlineData("schema")]
    [InlineData("mode")]
    [InlineData("color")]
    [InlineData("opacity-high")]
    [InlineData("opacity-nan")]
    [InlineData("blur-low")]
    [InlineData("blur-high")]
    [InlineData("scope")]
    [InlineData("restore")]
    public void ValidatorRejectsContractViolations(string mutation)
    {
        var settings = PrismSettings.CreateDefault();
        settings = mutation switch
        {
            "schema" => settings with { SchemaVersion = 3 },
            "mode" => settings with { ActiveMode = "bogus" },
            "color" => settings with { Taskbar = settings.Taskbar with { TintColor = "202020" } },
            "opacity-high" => settings with { Taskbar = settings.Taskbar with { TintOpacity = 1.1 } },
            "opacity-nan" => settings with { Taskbar = settings.Taskbar with { TintOpacity = double.NaN } },
            "blur-low" => settings with { Taskbar = settings.Taskbar with { BlurRadius = -1 } },
            "blur-high" => settings with { Taskbar = settings.Taskbar with { BlurRadius = 64.1 } },
            "scope" => settings with { Taskbar = settings.Taskbar with { MonitorScope = "secondary" } },
            "restore" => settings with { Behavior = settings.Behavior with { RestoreOnExit = false } },
            _ => throw new ArgumentOutOfRangeException(nameof(mutation)),
        };

        var errors = PrismSettingsValidator.Validate(settings);

        Assert.NotEmpty(errors);
    }

    [Fact]
    public void ThrowIfInvalidReportsAllErrors()
    {
        var settings = PrismSettings.CreateDefault() with
        {
            ActiveMode = "bogus",
            Taskbar = new TaskbarSettings { TintColor = "bad", TintOpacity = 2.0 },
            Behavior = new BehaviorSettings { RestoreOnExit = false },
        };

        var exception = Assert.Throws<SettingsValidationException>(() => PrismSettingsValidator.ThrowIfInvalid(settings));

        Assert.True(exception.Errors.Count >= 4);
        Assert.Contains(exception.Errors, error => error.Contains("restoreOnExit", StringComparison.Ordinal));
    }

    [Fact]
    public void ValidatorRejectsNullSettings()
    {
        Assert.NotEmpty(PrismSettingsValidator.Validate(null));
    }
}
