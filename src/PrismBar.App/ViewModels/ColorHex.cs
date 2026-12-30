using System.Globalization;
using Windows.UI;

namespace PrismBar.App.ViewModels;

internal static class ColorHex
{
    public static string? Normalize(string? value)
    {
        if (string.IsNullOrWhiteSpace(value))
        {
            return null;
        }

        var trimmed = value.Trim();
        if (trimmed.Length != 7 || trimmed[0] != '#')
        {
            return null;
        }

        for (var index = 1; index < trimmed.Length; index++)
        {
            if (!Uri.IsHexDigit(trimmed[index]))
            {
                return null;
            }
        }

        return "#" + trimmed[1..].ToUpperInvariant();
    }

    public static bool TryParse(string? value, out Color color)
    {
        var normalized = Normalize(value);
        if (normalized is null)
        {
            color = default;
            return false;
        }

        var red = byte.Parse(normalized.AsSpan(1, 2), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
        var green = byte.Parse(normalized.AsSpan(3, 2), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
        var blue = byte.Parse(normalized.AsSpan(5, 2), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
        color = FromArgb(255, red, green, blue);
        return true;
    }

    public static string ToHex(Color color) => $"#{color.R:X2}{color.G:X2}{color.B:X2}";

    public static Color FromArgb(byte alpha, byte red, byte green, byte blue) =>
        new() { A = alpha, R = red, G = green, B = blue };
}
