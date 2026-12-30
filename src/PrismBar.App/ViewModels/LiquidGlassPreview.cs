using Microsoft.UI.Xaml.Media;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.ViewModels;

/// <summary>
/// Managed preview mirror of the Liquid Glass recipes in
/// <c>src/PrismBar.Core/xaml_tap/xaml_tap_protocol.h</c> and
/// <c>liquid_glass_layout.h</c>. Used by the mode tiles and by the live
/// preview capsule in AppearancePage (ultra-transparent body, thick double
/// 3D bevel and inner glass pill on the active icon).
/// </summary>
internal static class LiquidGlassPreview
{
    public const double LightTintOpacityScale = 0.06;
    public const double LightTintLuminosityOpacityScale = 0.15;
    public const double DarkTintOpacityScale = 0.14;
    public const double DarkTintLuminosityOpacityScale = 0.18;
    public const double SpecularStrokeThickness = 1.8;
    public const double InnerBevelInset = 1.8;
    public const double InnerBevelStrokeThickness = 1.0;
    public const double PillStrokeThickness = 1.2;
    public const double ElevationZ = 16.0;

    public const byte PillFillAlphaLight = 0x24;
    public const byte PillFillAlphaDark = 0x18;
    public const byte PillStrokeAlpha = 0xCC;

    private const byte SpecularPeakAlpha = 0xF5;
    private const byte SpecularLightMidAlpha = 0x40;
    private const byte SpecularDarkMidAlpha = 0x28;

    private static readonly double[] SpecularOffsets = [0.00, 0.50, 1.00];
    private static readonly double[] BevelOffsets = [0.00, 0.50, 1.00];

    private static readonly Color InnerBevelShadowColor = ColorHex.FromArgb(0x38, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelTransparentColor = ColorHex.FromArgb(0x00, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelCounterLightColor = ColorHex.FromArgb(0x85, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelTopShineColor = ColorHex.FromArgb(0x2A, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelMidColor = ColorHex.FromArgb(0x00, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelBottomShadowColor = ColorHex.FromArgb(0x18, 0x00, 0x00, 0x00);
    private static readonly Color PillStrokeColor = ColorHex.FromArgb(PillStrokeAlpha, 0xFF, 0xFF, 0xFF);

    public static double SpecularAlpha(string modeId, double position)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var light = string.Equals(modeId, PrismModeIds.LiquidGlassLight, StringComparison.Ordinal);
        var peak = SpecularPeakAlpha / 255.0;
        var middle = (light ? SpecularLightMidAlpha : SpecularDarkMidAlpha) / 255.0;
        double[] alphas = [peak, middle, peak];
        return SampleStops(SpecularOffsets, alphas, t);
    }

    /// <summary>
    /// Outer capsule specular rim: diagonal gradient with pure bright white
    /// #F5FFFFFF peaks at the top-left and bottom-right corners and a softened
    /// middle (#40FFFFFF Light / #28FFFFFF Dark).
    /// </summary>
    public static Brush CreateSpecularBrush(string modeId)
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(1.0, 1.0),
        };

        foreach (var offset in SpecularOffsets)
        {
            var alpha = (byte)Math.Round(SpecularAlpha(modeId, offset) * 255.0, MidpointRounding.AwayFromZero);
            brush.GradientStops.Add(new GradientStop
            {
                Offset = offset,
                Color = ColorHex.FromArgb(alpha, 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    /// <summary>
    /// Inner bevel Stroke: inverted diagonal gradient with #38000000
    /// refraction shadow at the top-left, clean middle and #85FFFFFF
    /// counter-light at the bottom-right.
    /// </summary>
    public static Brush CreateInnerBevelStrokeBrush()
    {
        Color[] colors = [InnerBevelShadowColor, InnerBevelTransparentColor, InnerBevelCounterLightColor];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(1.0, 1.0),
        };

        for (var index = 0; index < BevelOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = BevelOffsets[index],
                Color = colors[index],
            });
        }

        return brush;
    }

    /// <summary>
    /// Inner bevel Fill: vertical gradient with #2AFFFFFF thin shine at the
    /// top, #00FFFFFF transparent middle and #18000000 inner shadow at the base.
    /// </summary>
    public static Brush CreateInnerBevelFillBrush()
    {
        Color[] colors = [InnerBevelTopShineColor, InnerBevelMidColor, InnerBevelBottomShadowColor];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        for (var index = 0; index < BevelOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = BevelOffsets[index],
                Color = colors[index],
            });
        }

        return brush;
    }

    public static Color CreatePillFillColor(string modeId)
    {
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var alpha = dark ? PillFillAlphaDark : PillFillAlphaLight;
        return ColorHex.FromArgb(alpha, 0xFF, 0xFF, 0xFF);
    }

    public static Brush CreatePillFillBrush(string modeId) =>
        new SolidColorBrush(CreatePillFillColor(modeId));

    public static Brush CreatePillStrokeBrush() => new SolidColorBrush(PillStrokeColor);

    public static AcrylicBrush CreateFillBrush(string modeId, double sliderOpacity)
    {
        var slider = double.IsFinite(sliderOpacity) ? Math.Clamp(sliderOpacity, 0.0, 1.0) : 0.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var tint = dark
            ? ColorHex.FromArgb(255, 0x0B, 0x0E, 0x14)
            : ColorHex.FromArgb(255, 0xFF, 0xFF, 0xFF);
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
