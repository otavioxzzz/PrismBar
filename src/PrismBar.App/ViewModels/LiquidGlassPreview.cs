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
    public const double LightTintOpacityScale = 0.10;
    public const double LightTintLuminosityOpacityScale = 0.36;
    public const double DarkTintOpacityScale = 0.38;
    public const double DarkTintLuminosityOpacityScale = 0.26;
    public const double SpecularStrokeThickness = 1.75;
    public const double ElevationZ = 16.0;

    private static readonly double[] SpecularOffsets = [0.00, 0.25, 0.50, 0.75, 1.00];

    private static readonly (double Offset, byte Red, byte Green, byte Blue)[] SpecularStops =
    [
        (0.00, 255, 253, 246),
        (0.25, 244, 250, 252),
        (0.50, 232, 244, 255),
        (0.75, 224, 240, 255),
        (1.00, 212, 234, 255),
    ];

    private static readonly double[] LightSpecularAlphas = [1.00, 0.46, 0.00, 0.34, 0.82];
    private static readonly double[] DarkSpecularAlphas = [0.94, 0.36, 0.00, 0.26, 0.62];

    private static readonly double[] TopGlossOffsets = [0.00, 0.30, 0.58, 1.00];
    private static readonly double[] LightTopGlossAlphas = [0.60, 0.22, 0.00, 0.00];
    private static readonly double[] DarkTopGlossAlphas = [0.48, 0.16, 0.00, 0.00];

    public static double SpecularAlpha(string modeId, double position)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var light = string.Equals(modeId, PrismModeIds.LiquidGlassLight, StringComparison.Ordinal);
        return SampleStops(SpecularOffsets, light ? LightSpecularAlphas : DarkSpecularAlphas, t);
    }

    public static double TopGlossAlpha(string modeId, double position)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var light = string.Equals(modeId, PrismModeIds.LiquidGlassLight, StringComparison.Ordinal);
        return SampleStops(TopGlossOffsets, light ? LightTopGlossAlphas : DarkTopGlossAlphas, t);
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

    public static Brush CreateTopGlossBrush(string modeId, double sliderOpacity)
    {
        var light = string.Equals(modeId, PrismModeIds.LiquidGlassLight, StringComparison.Ordinal);
        var scale = double.IsFinite(sliderOpacity) ? Math.Clamp(sliderOpacity, 0.0, 1.0) : 0.0;
        var red = (byte)(light ? 255 : 235);
        var green = (byte)(light ? 253 : 245);
        var blue = (byte)(light ? 248 : 255);

        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        foreach (var offset in TopGlossOffsets)
        {
            var alpha = (byte)Math.Round(
                Math.Clamp(TopGlossAlpha(modeId, offset) * scale, 0.0, 1.0) * 255.0,
                MidpointRounding.AwayFromZero);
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

    private static double SampleStops(double[] offsets, double[] values, double position)
    {
        if (position <= offsets[0])
        {
            return values[0];
        }

        for (var index = 0; index + 1 < offsets.Length; index++)
        {
            if (position <= offsets[index + 1])
            {
                var span = offsets[index + 1] - offsets[index];
                var local = span > 0.0 ? (position - offsets[index]) / span : 0.0;
                return values[index] + ((values[index + 1] - values[index]) * local);
            }
        }

        return values[^1];
    }
}
