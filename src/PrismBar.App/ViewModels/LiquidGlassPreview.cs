using Microsoft.UI.Xaml.Media;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.ViewModels;

/// <summary>
/// Managed preview mirror of the Liquid Glass recipes in
/// <c>src/PrismBar.Core/xaml_tap/xaml_tap_protocol.h</c> and
/// <c>liquid_glass_layout.h</c>. Used by the mode tiles and by the live
/// preview capsule in AppearancePage (ultra-transparent body, organic 1 px rim,
/// internal convex lens, subtle 0.6 px bevel, specular pointer reflection,
/// spring-driven pill and secondary tray capsule).
/// </summary>
internal static class LiquidGlassPreview
{
    public const double LightTintOpacityScale = 0.06;
    public const double LightTintLuminosityOpacityScale = 0.15;
    public const double DarkTintOpacityScale = 0.14;
    public const double DarkTintLuminosityOpacityScale = 0.18;
    public const double SpecularStrokeThickness = 1.0;
    public const double InnerBevelInset = 1.8;
    public const double InnerBevelStrokeThickness = 0.6;
    public const double PillStrokeThickness = 0.75;
    public const double ElevationZ = 16.0;

    public const byte PillFillAlphaLight = 0x2A;
    public const byte PillFillAlphaDark = 0x1C;
    public const byte PillStrokeAlpha = 0x2C;
    public const byte SpecularTopAlpha = 0x60;
    public const byte SpecularSideAlpha = 0x06;
    public const byte SpecularBaseAlpha = 0x30;
    public const byte PointerHighlightPeakAlpha = 0x66;

    private static readonly double[] SpecularOffsets = [0.00, 0.50, 1.00];
    private static readonly double[] ConvexLensOffsets = [0.00, 0.35, 1.00];
    private static readonly double[] BevelOffsets = [0.00, 0.50, 1.00];

    private static readonly Color InnerBevelShadowColor = ColorHex.FromArgb(0x38, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelTransparentColor = ColorHex.FromArgb(0x00, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelCounterLightColor = ColorHex.FromArgb(0x85, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelTopShineColor = ColorHex.FromArgb(0x2A, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelMidColor = ColorHex.FromArgb(0x00, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelBottomShadowColor = ColorHex.FromArgb(0x18, 0x00, 0x00, 0x00);
    private static readonly Color PillStrokeColor = ColorHex.FromArgb(PillStrokeAlpha, 0xFF, 0xFF, 0xFF);

    /// <summary>
    /// Organic outer rim alpha at a normalized vertical position, scaled by the
    /// specular intensity (0..1): #60FFFFFF top, #06FFFFFF sides, #30FFFFFF base.
    /// </summary>
    public static double SpecularAlpha(string modeId, double position, double intensity = 1.0)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        double[] alphas =
        [
            SpecularTopAlpha / 255.0,
            SpecularSideAlpha / 255.0,
            SpecularBaseAlpha / 255.0,
        ];
        return SampleStops(SpecularOffsets, alphas, t) * scale;
    }

    /// <summary>
    /// Outer capsule organic rim: vertical gradient with #60FFFFFF at the top,
    /// #06FFFFFF on the sides and #30FFFFFF at the base, scaled by intensity.
    /// </summary>
    public static Brush CreateSpecularBrush(string modeId, double intensity = 1.0)
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        foreach (var offset in SpecularOffsets)
        {
            var alpha = ToByte(SpecularAlpha(modeId, offset, intensity));
            brush.GradientStops.Add(new GradientStop
            {
                Offset = offset,
                Color = ColorHex.FromArgb(alpha, 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    /// <summary>
    /// Internal convex lens gradient: #36FFFFFF at the top, transparent by 0.35
    /// and #1AFFFFFF at the base, scaled by the specular intensity.
    /// </summary>
    public static Brush CreateConvexLensBrush(double intensity = 1.0)
    {
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        byte[] alphas =
        [
            ScaleAlpha(0x36, scale),
            ScaleAlpha(0x00, scale),
            ScaleAlpha(0x1A, scale),
        ];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        for (var index = 0; index < ConvexLensOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = ConvexLensOffsets[index],
                Color = ColorHex.FromArgb(alphas[index], 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    /// <summary>
    /// Horizontal pointer specular reflection: transparent ends with a luminous
    /// white midpoint at <paramref name="focus"/> (normalized 0..1).
    /// </summary>
    public static Brush CreatePointerHighlightBrush(double focus, double intensity = 1.0, double opacity = 1.0)
    {
        var center = double.IsFinite(focus) ? Math.Clamp(focus, 0.0, 1.0) : 0.5;
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        var fade = double.IsFinite(opacity) ? Math.Clamp(opacity, 0.0, 1.0) : 0.0;
        var peak = ToByte((PointerHighlightPeakAlpha / 255.0) * scale * fade);
        const double halfWidth = 0.24;
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(center - halfWidth, 0.5),
            EndPoint = new Point(center + halfWidth, 0.5),
        };
        brush.GradientStops.Add(new GradientStop
        {
            Offset = 0.0,
            Color = ColorHex.FromArgb(0, 0xFF, 0xFF, 0xFF),
        });
        brush.GradientStops.Add(new GradientStop
        {
            Offset = 0.5,
            Color = ColorHex.FromArgb(peak, 0xFF, 0xFF, 0xFF),
        });
        brush.GradientStops.Add(new GradientStop
        {
            Offset = 1.0,
            Color = ColorHex.FromArgb(0, 0xFF, 0xFF, 0xFF),
        });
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

    public static Brush CreateHoverFillBrush(string modeId)
    {
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        return new SolidColorBrush(ColorHex.FromArgb(dark ? (byte)0x14 : (byte)0x1F, 0xFF, 0xFF, 0xFF));
    }

    public static AcrylicBrush CreateFillBrush(string modeId, double sliderOpacity)
    {
        var slider = double.IsFinite(sliderOpacity) ? Math.Clamp(sliderOpacity, 0.0, 1.0) : 0.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var tint = dark
            ? ColorHex.FromArgb(255, 0x0B, 0x0E, 0x14)
            : ColorHex.FromArgb(255, 0xFF, 0xFF, 0xFF);
        var tintOpacity = slider * (dark ? DarkTintOpacityScale : LightTintOpacityScale);
        var luminosityOpacity = slider * (dark ? DarkTintLuminosityOpacityScale : LightTintLuminosityOpacityScale);
        var fallbackAlpha = ToByte(tintOpacity);

        return new AcrylicBrush
        {
            TintColor = ColorHex.FromArgb(255, tint.R, tint.G, tint.B),
            TintOpacity = tintOpacity,
            TintLuminosityOpacity = luminosityOpacity,
            FallbackColor = ColorHex.FromArgb(fallbackAlpha, tint.R, tint.G, tint.B),
        };
    }

    private static byte ToByte(double unit)
    {
        var rounded = Math.Round(Math.Clamp(unit, 0.0, 1.0) * 255.0, MidpointRounding.AwayFromZero);
        return (byte)Math.Clamp(rounded, 0.0, 255.0);
    }

    private static byte ScaleAlpha(byte alpha, double scale) => ToByte((alpha / 255.0) * scale);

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
