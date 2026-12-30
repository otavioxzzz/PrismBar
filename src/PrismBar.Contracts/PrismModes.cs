namespace PrismBar.Contracts;

/// <summary>
/// Canonical mode identifiers shared with the native ITaskbarMode registry and
/// <c>Schemas/modes.json</c>. Keep this list in sync with register_builtin_modes().
/// </summary>
public static class PrismModeIds
{
    public const string Default = "default";
    public const string Clear = "clear";
    public const string Blur = "blur";
    public const string Acrylic = "acrylic";
    public const string LiquidGlassLight = "liquid-glass-light";
    public const string LiquidGlassDark = "liquid-glass-dark";

    public static IReadOnlyList<string> All { get; } =
        [Default, Clear, Blur, Acrylic, LiquidGlassLight, LiquidGlassDark];

    public static bool IsLiquidGlass(string? modeId) =>
        string.Equals(modeId, LiquidGlassLight, StringComparison.Ordinal) ||
        string.Equals(modeId, LiquidGlassDark, StringComparison.Ordinal);
}
