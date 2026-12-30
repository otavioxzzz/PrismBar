#pragma once

#include <Windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace prism::core::xaml_tap {

/// Wire protocol between PrismBar.Core (host) and PrismBar.XamlTap.dll (inside
/// explorer.exe). Bump when message semantics or style packing change.
/// Version 3 extends the Liquid Glass style packing with specular intensity,
/// the tray capsule toggle, organic optics, pointer reflection, spring motion
/// and native artifact cleanup.
inline constexpr WORD kProtocolVersion = 3;

inline constexpr wchar_t kControlWindowClass[] = L"PrismBar.XamlTap.Control.v1";
inline constexpr wchar_t kInjectMessageName[] = L"PrismBar.XamlTap.Inject.v1";

inline constexpr UINT kMsgSetStyle = WM_APP + 0x51;
inline constexpr UINT kMsgQuery = WM_APP + 0x52;
inline constexpr UINT kMsgHello = WM_APP + 0x53;
inline constexpr UINT kMsgHostExited = WM_APP + 0x54;
inline constexpr UINT kMsgReapply = WM_APP + 0x55;
inline constexpr UINT kMsgRestore = WM_APP + 0x56;

/// Fill modes understood by the helper. Keep in sync with XamlBackdrop and the
/// PrismModeIds catalog (default, clear, blur, acrylic, liquid-glass-light,
/// liquid-glass-dark).
enum class FillMode : std::uint32_t {
    Default = 0,
    Clear = 1,
    Blur = 2,
    Acrylic = 3,
    LiquidGlassLight = 4,
    LiquidGlassDark = 5,
};

inline constexpr bool IsLiquidGlassMode(FillMode mode) noexcept {
    return mode == FillMode::LiquidGlassLight || mode == FillMode::LiquidGlassDark;
}

/// Optical recipes applied by the helper. Every mode scales linearly from zero:
/// a 0% slider yields only the backdrop blur with no tint or luminosity layer.
/// Blur ("progressive colored matte") reaches a velvety tintOpacity 0.65 and
/// tintLuminosityOpacity 0.55 with no stroke; Acrylic ("crystalline glass")
/// keeps wallpaper colors vivid with tintOpacity 0.45, tintLuminosityOpacity
/// 0.18 and a subtle 1px illuminated top stroke. Liquid Glass keeps the body
/// ultra-transparent so wallpaper colors pass through vivid and saturated:
/// liquid-glass-light uses a pure white tint (#FFFFFF) with tintOpacity 0.06
/// (about 0.04 at 65%) and tintLuminosityOpacity 0.15; liquid-glass-dark uses
/// #0B0E14 with tintOpacity 0.14 and tintLuminosityOpacity 0.18. Both render as
/// a floating capsule with a 1.0 px vertical organic rim on BackgroundFill
/// (scaled by specular intensity), a convex lens overlay, a 0.6 px inner bevel
/// on BackgroundStroke, a composition DropShadow (ThemeShadow fallback),
/// pointer-tracked specular reflection, a spring-driven active glass pill
/// (~220 ms with a 2 px motion expansion), a secondary tray/clock capsule and
/// cleanup of native RunningIndicator/hover artifacts.
struct OpticalRecipe {
    double tintOpacity{0.0};
    double tintLuminosityOpacity{0.0};
    bool usesStroke{false};
};

inline constexpr double kBlurTintOpacityScale = 0.65;
inline constexpr double kBlurTintLuminosityOpacityScale = 0.55;
inline constexpr double kAcrylicTintOpacityScale = 0.45;
inline constexpr double kAcrylicTintLuminosityOpacityScale = 0.18;
inline constexpr std::uint32_t kLiquidGlassLightTintRgb = 0xFFFFFFu;
inline constexpr std::uint32_t kLiquidGlassDarkTintRgb = 0x0B0E14u;
inline constexpr double kLiquidGlassLightTintOpacityScale = 0.06;
inline constexpr double kLiquidGlassLightTintLuminosityOpacityScale = 0.15;
inline constexpr double kLiquidGlassDarkTintOpacityScale = 0.14;
inline constexpr double kLiquidGlassDarkTintLuminosityOpacityScale = 0.18;
inline constexpr double kLiquidGlassSpecularStrokeThickness = 1.0;
inline constexpr double kLiquidGlassInnerBevelStrokeThickness = 0.6;
inline constexpr double kLiquidGlassPillStrokeThickness = 0.75;
inline constexpr double kLiquidGlassElevationZ = 16.0;
inline constexpr std::uint32_t kLiquidGlassPillStrokeArgb = 0x2CFFFFFFu;
inline constexpr std::uint32_t kLiquidGlassPillFillArgbLight = 0x2AFFFFFFu;
inline constexpr std::uint32_t kLiquidGlassPillFillArgbDark = 0x1CFFFFFFu;
inline constexpr std::uint32_t kLiquidGlassHoverFillArgbLight = 0x1FFFFFFFu;
inline constexpr std::uint32_t kLiquidGlassHoverFillArgbDark = 0x14FFFFFFu;
inline constexpr float kLiquidGlassShadowBlurRadius = 24.0f;
inline constexpr float kLiquidGlassShadowOffsetY = 4.0f;
inline constexpr float kLiquidGlassShadowOpacity = 0.30f;
inline constexpr std::uint8_t kLiquidGlassPointerHighlightPeakAlpha = 0x66u;
inline constexpr std::uint8_t kAcrylicStrokeAlpha = 0x24u;
inline constexpr std::uint32_t kAcrylicStrokeOnLightTintArgb =
    static_cast<std::uint32_t>(kAcrylicStrokeAlpha) << 24; // Black over light tints.
inline constexpr std::uint32_t kAcrylicStrokeOnDarkTintArgb =
    (static_cast<std::uint32_t>(kAcrylicStrokeAlpha) << 24) | 0x00FFFFFFu; // White over dark tints.

inline constexpr double ClampUnit(double value) noexcept {
    if (!(value > 0.0)) {
        return 0.0;
    }
    if (value > 1.0) {
        return 1.0;
    }
    return value;
}

/// Maps the 0..1 opacity slider to the mode's optical recipe. Every mode starts
/// at zero (pure blur) and scales linearly: Blur reaches tintOpacity 0.65 and
/// tintLuminosityOpacity 0.55 with no stroke; Acrylic reaches tintOpacity 0.45
/// and tintLuminosityOpacity 0.18 while keeping the top stroke; Liquid Glass
/// (Claro) reaches tintOpacity 0.06 and luminosity 0.15; Liquid Glass (Escuro)
/// reaches tintOpacity 0.14 and luminosity 0.18, both with the double bevel.
inline constexpr OpticalRecipe ComputeOpticalRecipe(FillMode mode, double sliderOpacity) noexcept {
    const double slider = ClampUnit(sliderOpacity);
    if (mode == FillMode::Blur) {
        return OpticalRecipe{slider * kBlurTintOpacityScale,
                             slider * kBlurTintLuminosityOpacityScale,
                             false};
    }
    if (mode == FillMode::Acrylic) {
        return OpticalRecipe{slider * kAcrylicTintOpacityScale,
                             slider * kAcrylicTintLuminosityOpacityScale,
                             true};
    }
    if (mode == FillMode::LiquidGlassLight) {
        return OpticalRecipe{slider * kLiquidGlassLightTintOpacityScale,
                             slider * kLiquidGlassLightTintLuminosityOpacityScale,
                             true};
    }
    if (mode == FillMode::LiquidGlassDark) {
        return OpticalRecipe{slider * kLiquidGlassDarkTintOpacityScale,
                             slider * kLiquidGlassDarkTintLuminosityOpacityScale,
                             true};
    }
    return OpticalRecipe{};
}

/// Canonical glass tint for the Liquid Glass variants: pure white for
/// liquid-glass-light and deep blue-black for liquid-glass-dark.
inline constexpr std::uint32_t LiquidGlassTintRgb(FillMode mode) noexcept {
    if (mode == FillMode::LiquidGlassLight) {
        return kLiquidGlassLightTintRgb;
    }
    if (mode == FillMode::LiquidGlassDark) {
        return kLiquidGlassDarkTintRgb;
    }
    return 0u;
}

inline constexpr double SampleGradientStops(const double* offsets,
                                            const double* values,
                                            std::size_t count,
                                            double position) noexcept {
    if (offsets == nullptr || values == nullptr || count == 0) {
        return 0.0;
    }
    if (position <= offsets[0]) {
        return values[0];
    }
    for (std::size_t index = 0; index + 1 < count; ++index) {
        if (position <= offsets[index + 1]) {
            const double span = offsets[index + 1] - offsets[index];
            const double local = span > 0.0 ? (position - offsets[index]) / span : 0.0;
            return values[index] + ((values[index + 1] - values[index]) * local);
        }
    }
    return values[count - 1];
}

/// Outer capsule organic rim: vertical LinearGradientBrush (StartPoint 0,0 ->
/// EndPoint 0,1) with a bright top (#60FFFFFF), barely-there sides
/// (#06FFFFFF) and a gentle base reflection (#30FFFFFF). Every alpha scales
/// linearly with the user's specular intensity.
inline constexpr std::size_t kLiquidGlassSpecularStopCount = 3;
inline constexpr double kLiquidGlassSpecularStopOffsets[kLiquidGlassSpecularStopCount] = {0.0, 0.5, 1.0};
inline constexpr std::uint32_t kLiquidGlassSpecularStops[kLiquidGlassSpecularStopCount] = {
    0x60FFFFFFu,
    0x06FFFFFFu,
    0x30FFFFFFu,
};
inline constexpr std::uint8_t kLiquidGlassSpecularTopAlpha = 0x60u;
inline constexpr std::uint8_t kLiquidGlassSpecularSideAlpha = 0x06u;
inline constexpr std::uint8_t kLiquidGlassSpecularBaseAlpha = 0x30u;

inline constexpr std::uint8_t ScaleArgbAlpha(std::uint32_t argb, double intensity) noexcept {
    const double alpha = static_cast<double>((argb >> 24) & 0xFFu);
    const double scaled = alpha * ClampUnit(intensity);
    if (!(scaled > 0.0)) {
        return 0;
    }
    const double rounded = scaled + 0.5;
    return static_cast<std::uint8_t>(rounded >= 255.0 ? 255.0 : rounded);
}

inline constexpr std::uint32_t ScaleArgbIntensity(std::uint32_t argb, double intensity) noexcept {
    return (static_cast<std::uint32_t>(ScaleArgbAlpha(argb, intensity)) << 24) | (argb & 0x00FFFFFFu);
}

/// Organic rim alpha (0..1) at a normalized vertical position, scaled by the
/// specular intensity slider.
inline constexpr double LiquidGlassSpecularStopAlpha(double position, double intensity = 1.0) noexcept {
    double t = position;
    if (!(t > 0.0)) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }
    const double values[] = {
        static_cast<double>(kLiquidGlassSpecularTopAlpha) / 255.0,
        static_cast<double>(kLiquidGlassSpecularSideAlpha) / 255.0,
        static_cast<double>(kLiquidGlassSpecularBaseAlpha) / 255.0,
    };
    return SampleGradientStops(kLiquidGlassSpecularStopOffsets, values, kLiquidGlassSpecularStopCount, t) *
           ClampUnit(intensity);
}

inline constexpr std::uint8_t LiquidGlassSpecularAlpha(FillMode mode,
                                                       double position,
                                                       double intensity = 1.0) noexcept {
    if (!IsLiquidGlassMode(mode)) {
        return 0;
    }
    return static_cast<std::uint8_t>((LiquidGlassSpecularStopAlpha(position, intensity) * 255.0) + 0.5);
}

inline constexpr std::uint32_t LiquidGlassSpecularArgb(FillMode mode,
                                                       double position,
                                                       double intensity = 1.0) noexcept {
    if (!IsLiquidGlassMode(mode)) {
        return 0u;
    }
    const std::uint8_t alpha = LiquidGlassSpecularAlpha(mode, position, intensity);
    return (static_cast<std::uint32_t>(alpha) << 24) | 0x00FFFFFFu;
}

/// Internal convex lens gradient applied above the AcrylicBrush body:
/// #36FFFFFF at the top (0.0), fading to transparent by 0.35, with a soft
/// #1AFFFFFF base reflection at 1.0.
inline constexpr std::size_t kLiquidGlassConvexLensStopCount = 3;
inline constexpr double kLiquidGlassConvexLensStopOffsets[kLiquidGlassConvexLensStopCount] = {0.00, 0.35, 1.00};
inline constexpr std::uint32_t kLiquidGlassConvexLensStops[kLiquidGlassConvexLensStopCount] = {
    0x36FFFFFFu,
    0x00FFFFFFu,
    0x1AFFFFFFu,
};

/// Shared stop offsets for the inner double-bevel layer and inner glass pill.
inline constexpr std::size_t kLiquidGlassBevelStopCount = 3;
inline constexpr double kLiquidGlassBevelStopOffsets[kLiquidGlassBevelStopCount] = {0.0, 0.5, 1.0};

/// Inner bevel Stroke (diagonal StartPoint 0,0 -> EndPoint 1,1):
/// #38000000 refraction shadow at top-left, clean middle and #85FFFFFF
/// counter-light at bottom-right.
inline constexpr std::uint32_t kLiquidGlassInnerBevelStrokeStops[kLiquidGlassBevelStopCount] = {
    0x38000000u,
    0x00000000u,
    0x85FFFFFFu,
};

/// Inner bevel Fill (vertical StartPoint 0,0 -> EndPoint 0,1):
/// #2AFFFFFF thin shine at the top, #00FFFFFF transparent middle and
/// #18000000 inner shadow at the bottom.
inline constexpr std::uint32_t kLiquidGlassInnerBevelFillStops[kLiquidGlassBevelStopCount] = {
    0x2AFFFFFFu,
    0x00FFFFFFu,
    0x18000000u,
};

/// Translucent elevated fill for the active-icon inner glass pill:
/// #2AFFFFFF in liquid-glass-light and #1CFFFFFF in liquid-glass-dark.
inline constexpr std::uint32_t LiquidGlassPillFillArgb(FillMode mode) noexcept {
    if (mode == FillMode::LiquidGlassLight) {
        return kLiquidGlassPillFillArgbLight;
    }
    if (mode == FillMode::LiquidGlassDark) {
        return kLiquidGlassPillFillArgbDark;
    }
    return 0u;
}

inline constexpr std::uint32_t LiquidGlassHoverFillArgb(FillMode mode) noexcept {
    if (mode == FillMode::LiquidGlassLight) {
        return kLiquidGlassHoverFillArgbLight;
    }
    if (mode == FillMode::LiquidGlassDark) {
        return kLiquidGlassHoverFillArgbDark;
    }
    return 0u;
}

inline constexpr std::uint8_t ComputeFallbackAlpha(FillMode mode, double tintOpacity) noexcept {
    if (mode != FillMode::Blur && mode != FillMode::Acrylic && !IsLiquidGlassMode(mode)) {
        return 0;
    }
    return static_cast<std::uint8_t>((ClampUnit(tintOpacity) * 255.0) + 0.5);
}

inline constexpr double PerceivedLuminance(std::uint32_t rgb) noexcept {
    const double red = static_cast<double>((rgb >> 16) & 0xFFu) / 255.0;
    const double green = static_cast<double>((rgb >> 8) & 0xFFu) / 255.0;
    const double blue = static_cast<double>(rgb & 0xFFu) / 255.0;
    return (0.2126 * red) + (0.7152 * green) + (0.0722 * blue);
}

inline constexpr bool IsLightTint(std::uint32_t rgb) noexcept {
    return PerceivedLuminance(rgb) >= 0.5;
}

/// Picks a translucent black stroke for light tints and a translucent white
/// stroke for dark tints, mirroring the Fluent top hairline.
inline constexpr std::uint32_t ComputeAcrylicStrokeArgb(std::uint32_t rgb) noexcept {
    return IsLightTint(rgb) ? kAcrylicStrokeOnLightTintArgb : kAcrylicStrokeOnDarkTintArgb;
}

/// lParam layout for kMsgSetStyle on x64:
///   bits  0..23: tint RGB (0x00RRGGBB)
///   bits 24..39: quantized tint opacity (0..65535)
///   bits 40..47: quantized Liquid Glass specular intensity (0..255)
///   bit      48: tray capsule enabled
inline LPARAM PackStyle(std::uint32_t rgb,
                       double opacity,
                       double specularIntensity = 1.0,
                       bool trayCapsule = true) noexcept {
    auto clampUnit = [](double value) noexcept -> double {
        if (!std::isfinite(value) || value < 0.0) {
            return 0.0;
        }
        return value > 1.0 ? 1.0 : value;
    };
    const double clampedOpacity = clampUnit(opacity);
    const auto quantizedOpacity = static_cast<std::uint32_t>(std::lround(clampedOpacity * 65535.0));
    const auto quantizedSpecular = static_cast<std::uint32_t>(std::lround(clampUnit(specularIntensity) * 255.0));
    std::uint64_t packed = static_cast<std::uint64_t>(rgb & 0x00FFFFFFu);
    packed |= static_cast<std::uint64_t>(quantizedOpacity & 0xFFFFu) << 24;
    packed |= static_cast<std::uint64_t>(quantizedSpecular & 0xFFu) << 40;
    packed |= static_cast<std::uint64_t>(trayCapsule ? 1u : 0u) << 48;
    return static_cast<LPARAM>(packed);
}

inline constexpr void UnpackStyle(LPARAM value,
                                  std::uint32_t& rgb,
                                  double& opacity,
                                  double& specularIntensity,
                                  bool& trayCapsule) noexcept {
    const auto packed = static_cast<std::uint64_t>(value);
    rgb = static_cast<std::uint32_t>(packed & 0x00FFFFFFu);
    const auto quantizedOpacity = static_cast<std::uint16_t>((packed >> 24) & 0xFFFFu);
    opacity = static_cast<double>(quantizedOpacity) / 65535.0;
    const auto quantizedSpecular = static_cast<std::uint8_t>((packed >> 40) & 0xFFu);
    specularIntensity = static_cast<double>(quantizedSpecular) / 255.0;
    trayCapsule = ((packed >> 48) & 1u) != 0u;
}

/// Reply to kMsgQuery / kMsgSetStyle / kMsgRestore:
///   bits  0..15: protocol version
///   bits 16..29: number of tracked BackgroundFill/BackgroundStroke elements
///   bit      30: TAP initialized (tapStarted)
///   bit      31: unsupported platform/build (host must not retry)
inline constexpr WORD kReplyTrackedMask = 0x3FFFu;
inline constexpr WORD kReplyTapStarted = 0x4000u;
inline constexpr WORD kReplyUnsupported = 0x8000u;

inline constexpr DWORD_PTR MakeReply(std::size_t trackedCount,
                                     bool tapStarted,
                                     bool unsupported) noexcept {
    DWORD_PTR high = static_cast<DWORD_PTR>(trackedCount) & kReplyTrackedMask;
    if (tapStarted) {
        high |= kReplyTapStarted;
    }
    if (unsupported) {
        high |= kReplyUnsupported;
    }
    const DWORD_PTR version = static_cast<DWORD_PTR>(kProtocolVersion) & 0xFFFFu;
    return version | (high << 16);
}

inline constexpr WORD ReplyVersion(DWORD_PTR reply) noexcept {
    return static_cast<WORD>(reply & 0xFFFFu);
}

inline constexpr WORD ReplyTrackedCount(DWORD_PTR reply) noexcept {
    return static_cast<WORD>(((reply >> 16) & 0xFFFFu) & kReplyTrackedMask);
}

inline constexpr bool ReplyTapStarted(DWORD_PTR reply) noexcept {
    return (((reply >> 16) & 0xFFFFu) & kReplyTapStarted) != 0;
}

inline constexpr bool ReplyUnsupported(DWORD_PTR reply) noexcept {
    return (((reply >> 16) & 0xFFFFu) & kReplyUnsupported) != 0;
}

} // namespace prism::core::xaml_tap
