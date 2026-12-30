using System.Text.Json.Serialization;

namespace PrismBar.Contracts;

/// <summary>
/// Typed PrismBar configuration. This is the only persisted configuration contract;
/// legacy .ini files and ad-hoc registry values are not supported.
/// </summary>
public sealed record PrismSettings
{
    public const int CurrentSchemaVersion = 2;

    [JsonPropertyName("schemaVersion")]
    public int SchemaVersion { get; init; } = CurrentSchemaVersion;

    [JsonPropertyName("activeMode")]
    public string ActiveMode { get; init; } = PrismModeIds.Default;

    [JsonPropertyName("taskbar")]
    public TaskbarSettings Taskbar { get; init; } = new();

    [JsonPropertyName("liquidGlass")]
    public LiquidGlassSettings LiquidGlass { get; init; } = new();

    [JsonPropertyName("behavior")]
    public BehaviorSettings Behavior { get; init; } = new();

    public static PrismSettings CreateDefault() => new();
}

/// <summary>Liquid Glass optics and tray capsule controls.</summary>
public sealed record LiquidGlassSettings
{
    [JsonPropertyName("specularIntensity")]
    public double SpecularIntensity { get; init; } = 1.0;

    [JsonPropertyName("trayCapsule")]
    public bool TrayCapsule { get; init; } = true;
}

/// <summary>Visual parameters applied to taskbars.</summary>
public sealed record TaskbarSettings
{
    [JsonPropertyName("monitorScope")]
    public string MonitorScope { get; init; } = MonitorScopes.All;

    [JsonPropertyName("tintColor")]
    public string TintColor { get; init; } = "#202020";

    [JsonPropertyName("tintOpacity")]
    public double TintOpacity { get; init; } = 0.65;

    [JsonPropertyName("blurRadius")]
    public double BlurRadius { get; init; } = 24;

    public const string MonitorScopeAll = MonitorScopes.All;
    public const string MonitorScopePrimary = MonitorScopes.Primary;
}

/// <summary>Lifecycle and Explorer-restart behavior.</summary>
public sealed record BehaviorSettings
{
    [JsonPropertyName("applyOnStartup")]
    public bool ApplyOnStartup { get; init; } = true;

    /// <summary>
    /// Restoration is a safety invariant. Validation rejects <c>false</c>.
    /// </summary>
    [JsonPropertyName("restoreOnExit")]
    public bool RestoreOnExit { get; init; } = true;

    [JsonPropertyName("followExplorerRestarts")]
    public bool FollowExplorerRestarts { get; init; } = true;
}

/// <summary>Allowed values for <see cref="TaskbarSettings.MonitorScope"/>.</summary>
public static class MonitorScopes
{
    public const string All = "all";
    public const string Primary = "primary";

    public static IReadOnlyList<string> AllValues { get; } = [All, Primary];
}
