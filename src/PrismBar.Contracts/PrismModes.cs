namespace PrismBar.Contracts;

/// <summary>
/// Canonical mode identifiers shared with the native ITaskbarMode registry and
/// <c>Schemas/modes.json</c>. Keep this list in sync with register_builtin_modes().
/// </summary>
public static class PrismModeIds
{
    public const string Default = "default";
    public const string Transparent = "transparent";
    public const string Acrylic = "acrylic";
    public const string Mica = "mica";

    public static IReadOnlyList<string> All { get; } = [Default, Transparent, Acrylic, Mica];
}
