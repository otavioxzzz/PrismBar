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

    public static IReadOnlyList<string> All { get; } = [Default, Clear, Blur, Acrylic];
}
