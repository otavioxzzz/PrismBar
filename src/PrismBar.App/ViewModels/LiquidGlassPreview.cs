using Microsoft.UI.Xaml.Media;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.ViewModels;

/// <summary>
/// Managed preview mirror of the Liquid Glass recipes in
/// <c>src/PrismBar.Core/xaml_tap/xaml_tap_protocol.h</c>. Used by the mode tiles
/// and by the live preview capsule in AppearancePage.
/// </summary>
internal static class LiquidGlassPreview
{
    public const double LightTintOpacityScale = 0.18;
    public const double LightTintLuminosityOpacityScale = 0.90;
    public const double DarkTintOpacityScale = 0.32;
    public const double DarkTintLuminosityOpacityScale = 0.72;

    private static readonly (double Offset, byte Red, byte Green, byte Blue)[] SpecularStops =
    [
        (0.00, 255, 252, 244),
        (0.25, 245, 251, 248),
        (0.50, 236, 246, 251),
        (0.75, 226, 241, 253),
        (1.00, 215, 236, 255),
    ];

    public static double SpecularAlpha(string modeId, double position)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var light = string.Equals(modeId, PrismModeIds.LiquidGlassLight, StringComparison.Ordinal);
        var topLeft = light ? 0.92 : 0.60;
        var bottomRight = light ? 0.74 : 0.44;
        var middle = light ? 0.18 : 0.10;
        var magnitude = Math.Abs((2.0 * t) - 1.0);
        var endpoint = t < 0.5 ? topLeft : bottomRight;
        return middle + ((endpoint - middle) * magnitude * magnitude);
    }

    public static Brush CreateSpecularBrush(string modeId)
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(1.0, 1.0),
        };

        foreach (var (offset, red, green, blue) in SpecularStops)
        {
            var alpha = (byte)Math.Round(SpecularAlpha(modeId, offset) * 255.0, MidpointRounding.AwayFromZero);
            brush.GradientStops.Add(new GradientStop
            {
                Offset = offset,
                Color = ColorHex.FromArgb(alpha, red, green, blue),
            });
        }

        return brush;
    }

    public static AcrylicBrush CreateFillBrush(string modeId, double sliderOpacity)
    {
        var slider = double.IsFinite(sliderOpacity) ? Math.Clamp(sliderOpacity, 0.0, 1.0) : 0.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var tint = dark
            ? ColorHex.FromArgb(255, 0x0A, 0x0C, 0x12)
            : ColorHex.FromArgb(255, 0xF2, 0xF7, 0xFF);
        var tintOpacity = slider * (dark ? DarkTintOpacityScale : LightTintOpacityScale);
        var luminosityOpacity = slider * (dark ? DarkTintLuminosityOpacityScale : LightTintLuminosityOpacityScale);
        var fallbackAlpha = (byte)Math.Round(tintOpacity * 255.0, MidpointRounding.AwayFromZero);

        return new AcrylicBrush
        {
            TintColor = ColorHex.FromArgb(255, tint.R, tint.G, tint.B),
            TintOpacity = tintOpacity,
            TintLuminosityOpacity = luminosityOpacity,
            FallbackColor = ColorHex.FromArgb(fallbackAlpha, tint.R, tint.G, tint.B),
        };
    }
}
