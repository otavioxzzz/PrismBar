using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;
using PrismBar.Contracts;
using Windows.Foundation;
using Windows.UI;

namespace PrismBar.App.ViewModels;

/// <summary>
/// Managed preview mirror of the Liquid Glass recipes in
/// <c>src/PrismBar.Core/xaml_tap/xaml_tap_protocol.h</c> and
/// <c>liquid_glass_layout.h</c>. Used by the mode tiles and by the live
/// preview capsule in AppearancePage (ultra-transparent body, 1.25 px organic
/// rim, internal convex lens, subtle 0.6 px bevel, specular pointer reflection,
/// spring-driven crystal pill and secondary tray capsule).
/// </summary>
internal static class LiquidGlassPreview
{
    public const double LightTintOpacityScale = 0.06;
    public const double LightTintLuminosityOpacityScale = 0.15;
    public const double DarkTintOpacityScale = 0.14;
    public const double DarkTintLuminosityOpacityScale = 0.18;
    public const double SpecularStrokeThickness = 1.25;
    public const double InnerBevelInset = 1.8;
    public const double InnerBevelStrokeThickness = 0.6;
    public const double PillStrokeThickness = 1.15;
    public const double PillHighlightInset = 1.15;
    public const double ElevationZ = 16.0;

    public const byte PillFillAlphaLight = 0x42;
    public const byte PillFillAlphaDark = 0x2E;
    public const byte PillStrokeTopAlpha = 0xB8;
    public const byte PillStrokeMidAlpha = 0x38;
    public const byte PillStrokeBaseAlpha = 0x75;
    public const byte PillHighlightTopAlpha = 0x30;
    public const byte SpecularLightTopAlpha = 0xA8;
    public const byte SpecularLightBaseAlpha = 0x65;
    public const byte SpecularDarkTopAlpha = 0x78;
    public const byte SpecularDarkBaseAlpha = 0x45;
    public const byte SpecularSideAlpha = 0x06;
    public const byte ConvexLensTopAlpha = 0x42;
    public const byte PointerHighlightPeakAlpha = 0x66;
    public const double RefractionWidth = 8.0;
    public const double CapsuleGlintLength = 18.0;
    public const double TrayGlintLength = 14.0;
    public const double PillGlintLength = 9.0;
    public const double GlintThickness = 1.8;
    public const double PillGlintThickness = 1.25;
    public const double GlintAngleDegrees = -45.0;
    public const double DepthGlowHalfWidth = 0.34;
    public const byte DepthGlowPeakAlpha = 0x28;
    public const double PointerSmoothingMs = 55.0;
    public const double ButtonElevationZ = 8.0;
    public const double RunningIndicatorOpacity = 0.82;
    public const byte GlintUpperLeftPeakAlpha = 0xE6;
    public const byte GlintLowerRightPeakAlpha = 0xA8;
    public const byte RefractionLeftLightPeakAlpha = 0x3A;
    public const byte RefractionRightLightPeakAlpha = 0x2A;

    private static readonly double[] SpecularOffsets = [0.00, 0.50, 1.00];
    private static readonly double[] ConvexLensOffsets = [0.00, 1.00];
    private static readonly double[] BevelOffsets = [0.00, 0.50, 1.00];
    private static readonly double[] RefractionStopPositions = [0.0, 0.4, 1.0];
    private static readonly double[] GlintStopOffsets = [0.0, 0.5, 1.0];
    private static readonly double[] VibranceStopOffsets = [0.0, 0.5, 1.0];

    private static readonly uint[] RefractionLeftLightStops = [0x3AFFFFFFu, 0x16FFFFFFu, 0x00FFFFFFu];
    private static readonly uint[] RefractionLeftDarkStops = [0x30FFFFFFu, 0x14FFFFFFu, 0x00FFFFFFu];
    private static readonly uint[] RefractionRightLightStops = [0x2AFFFFFFu, 0x0EFFFFFFu, 0x00FFFFFFu];
    private static readonly uint[] RefractionRightDarkStops = [0x24FFFFFFu, 0x0CFFFFFFu, 0x00FFFFFFu];
    private static readonly uint[] VibranceLightStops = [0x24FF8AD8u, 0x145FC8FFu, 0x1C7C6CFFu];
    private static readonly uint[] VibranceDarkStops = [0x2CFF6BCBu, 0x1C50C8FFu, 0x247C5CFFu];

    private static readonly Color InnerBevelShadowColor = ColorHex.FromArgb(0x38, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelTransparentColor = ColorHex.FromArgb(0x00, 0x00, 0x00, 0x00);
    private static readonly Color InnerBevelCounterLightColor = ColorHex.FromArgb(0x85, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelTopShineColor = ColorHex.FromArgb(0x2A, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelMidColor = ColorHex.FromArgb(0x00, 0xFF, 0xFF, 0xFF);
    private static readonly Color InnerBevelBottomShadowColor = ColorHex.FromArgb(0x18, 0x00, 0x00, 0x00);

    /// <summary>
    /// Organic outer rim alpha at a normalized vertical position, scaled by the
    /// specular intensity (0..1). Light: #A8FFFFFF top / #06FFFFFF sides /
    /// #65FFFFFF base; Dark: #78FFFFFF top / #06FFFFFF sides / #45FFFFFF base.
    /// </summary>
    public static double SpecularAlpha(string modeId, double position, double intensity = 1.0)
    {
        if (!PrismModeIds.IsLiquidGlass(modeId))
        {
            return 0.0;
        }

        var t = double.IsFinite(position) ? Math.Clamp(position, 0.0, 1.0) : 0.0;
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        double[] alphas =
        [
            (dark ? SpecularDarkTopAlpha : SpecularLightTopAlpha) / 255.0,
            SpecularSideAlpha / 255.0,
            (dark ? SpecularDarkBaseAlpha : SpecularLightBaseAlpha) / 255.0,
        ];
        return SampleStops(SpecularOffsets, alphas, t) * scale;
    }

    /// <summary>
    /// Outer capsule organic rim: vertical gradient with the mode-specific top
    /// and base stops, #06FFFFFF sides, scaled by intensity.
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
    /// Internal convex lens gradient: #42FFFFFF at the top smoothing to
    /// #00FFFFFF at the base, scaled by the specular intensity.
    /// </summary>
    public static Brush CreateConvexLensBrush(double intensity = 1.0)
    {
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        byte[] alphas =
        [
            ScaleAlpha(ConvexLensTopAlpha, scale),
            ScaleAlpha(0x00, scale),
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

    /// <summary>
    /// Active pill border: vertical specular gradient with #B8FFFFFF at the top,
    /// #38FFFFFF in the middle and #75FFFFFF at the base.
    /// </summary>
    public static Brush CreatePillStrokeBrush()
    {
        byte[] alphas = [PillStrokeTopAlpha, PillStrokeMidAlpha, PillStrokeBaseAlpha];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        for (var index = 0; index < SpecularOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = SpecularOffsets[index],
                Color = ColorHex.FromArgb(alphas[index], 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    /// <summary>
    /// Subtle inner top glow for the active pill: #30FFFFFF at the top fading
    /// to #00FFFFFF by the vertical midpoint.
    /// </summary>
    public static Brush CreatePillHighlightBrush()
    {
        byte[] alphas = [PillHighlightTopAlpha, 0x00, 0x00];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(0.0, 1.0),
        };

        for (var index = 0; index < SpecularOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = SpecularOffsets[index],
                Color = ColorHex.FromArgb(alphas[index], 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    public static Brush CreateHoverFillBrush(string modeId)
    {
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        return new SolidColorBrush(ColorHex.FromArgb(dark ? (byte)0x14 : (byte)0x1F, 0xFF, 0xFF, 0xFF));
    }

    /// <summary>
    /// Vibrance/saturation composition layer placed behind the capsule:
    /// diagonal magenta/cyan/violet gradient with subtle variant alpha.
    /// </summary>
    public static Brush CreateVibranceBrush(string modeId, double intensity = 1.0)
    {
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var stops = dark ? VibranceDarkStops : VibranceLightStops;
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.0),
            EndPoint = new Point(1.0, 1.0),
        };

        for (var index = 0; index < VibranceStopOffsets.Length; index++)
        {
            var argb = stops[index];
            var alpha = ScaleAlpha((byte)(argb >> 24), scale);
            brush.GradientStops.Add(new GradientStop
            {
                Offset = VibranceStopOffsets[index],
                Color = ColorHex.FromArgb(alpha, (byte)(argb >> 16), (byte)(argb >> 8), (byte)argb),
            });
        }

        return brush;
    }

    /// <summary>
    /// Peripheral refraction band: horizontal gradient covering the first
    /// 8 px from the left or right rim, peaking at the rim and fading inside.
    /// </summary>
    public static Brush CreateRefractionBrush(
        string modeId,
        bool rightEdge,
        double intensity,
        double elementWidth)
    {
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        var dark = string.Equals(modeId, PrismModeIds.LiquidGlassDark, StringComparison.Ordinal);
        var stops = rightEdge
            ? (dark ? RefractionRightDarkStops : RefractionRightLightStops)
            : (dark ? RefractionLeftDarkStops : RefractionLeftLightStops);
        var band = double.IsFinite(elementWidth) && elementWidth > 0.0
            ? Math.Min(RefractionWidth / elementWidth, 1.0)
            : 1.0;
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.5),
            EndPoint = new Point(1.0, 0.5),
        };

        if (!rightEdge)
        {
            for (var index = 0; index < stops.Length; index++)
            {
                brush.GradientStops.Add(new GradientStop
                {
                    Offset = RefractionStopPositions[index] * band,
                    Color = ScaleColor(stops[index], scale),
                });
            }
        }
        else
        {
            for (var index = stops.Length - 1; index >= 0; index--)
            {
                brush.GradientStops.Add(new GradientStop
                {
                    Offset = 1.0 - (RefractionStopPositions[index] * band),
                    Color = ScaleColor(stops[index], scale),
                });
            }
        }

        return brush;
    }

    /// <summary>
    /// Micro specular edge glint: transparent ends with a bright midpoint on
    /// the upper-left arc or a softer counter-glint on the lower-right arc.
    /// </summary>
    public static Brush CreateGlintBrush(bool upperLeft, double intensity = 1.0)
    {
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        byte[] alphas =
        [
            0x00,
            ScaleAlpha(upperLeft ? GlintUpperLeftPeakAlpha : GlintLowerRightPeakAlpha, scale),
            0x00,
        ];
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(0.0, 0.5),
            EndPoint = new Point(1.0, 0.5),
        };

        for (var index = 0; index < GlintStopOffsets.Length; index++)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Offset = GlintStopOffsets[index],
                Color = ColorHex.FromArgb(alphas[index], 0xFF, 0xFF, 0xFF),
            });
        }

        return brush;
    }

    /// <summary>
    /// Pointer-driven inner depth glow: wide soft horizontal band tracking the
    /// pointer, attenuated vertically toward the capsule edges.
    /// </summary>
    public static Brush CreateDepthGlowBrush(
        double focus,
        double intensity,
        double opacity,
        double normalizedY)
    {
        var center = double.IsFinite(focus) ? Math.Clamp(focus, 0.0, 1.0) : 0.5;
        var scale = double.IsFinite(intensity) ? Math.Clamp(intensity, 0.0, 1.0) : 1.0;
        var fade = double.IsFinite(opacity) ? Math.Clamp(opacity, 0.0, 1.0) : 0.0;
        var peak = ToByte((DepthGlowPeakAlpha / 255.0) * scale * fade * DepthVerticalAttenuation(normalizedY));
        var brush = new LinearGradientBrush
        {
            StartPoint = new Point(center - DepthGlowHalfWidth, 0.5),
            EndPoint = new Point(center + DepthGlowHalfWidth, 0.5),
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
    /// Smooth vertical attenuation matching DepthGlowVerticalAttenuation:
    /// 1.0 at the vertical center, 0.55 at the top and bottom edges.
    /// </summary>
    public static double DepthVerticalAttenuation(double normalizedY)
    {
        var y = double.IsFinite(normalizedY) ? Math.Clamp(normalizedY, 0.0, 1.0) : 0.0;
        return 1.0 - (0.45 * Math.Abs((y * 2.0) - 1.0));
    }

    /// <summary>
    /// Anchor margin for a rotated micro glint on the upper-left or
    /// lower-right arc of a rounded rectangle.
    /// </summary>
    public static Thickness ComputeGlintMargin(
        double width,
        double height,
        double radius,
        double length,
        double thickness,
        bool lowerRight)
    {
        if (!double.IsFinite(width) || width <= 0.0 ||
            !double.IsFinite(height) || height <= 0.0 ||
            !double.IsFinite(radius) || radius <= 0.0)
        {
            return new Thickness(0.0);
        }

        var r = Math.Min(radius, Math.Min(width, height) * 0.5);
        var diagonal = r * 0.70710678118654752440;
        var centerX = lowerRight ? width - r + diagonal : r - diagonal;
        var centerY = lowerRight ? r + diagonal : r - diagonal;
        return new Thickness(centerX - (length * 0.5), centerY - (thickness * 0.5), 0.0, 0.0);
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

    private static Color ScaleColor(uint argb, double scale) =>
        ColorHex.FromArgb(
            ScaleAlpha((byte)(argb >> 24), scale),
            (byte)(argb >> 16),
            (byte)(argb >> 8),
            (byte)argb);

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
