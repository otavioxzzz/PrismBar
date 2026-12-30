#pragma once

#include <Windows.h>

#include <cmath>
#include <cstdint>

namespace prism::core::xaml_tap {

/// Wire protocol between PrismBar.Core (host) and PrismBar.XamlTap.dll (inside
/// explorer.exe). Bump when message semantics or style packing change.
/// Version 2 adds the Liquid Glass modes and capsule animation commands.
inline constexpr WORD kProtocolVersion = 2;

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
/// 0.18 and a subtle 1px illuminated top stroke. Liquid Glass uses a low tint
/// opacity and high luminosity so wallpaper refraction stays vivid: crystalline
/// light for liquid-glass-light (tintOpacity 0.18, luminosity 0.90) and
/// translucent obsidian for liquid-glass-dark (tintOpacity 0.32, luminosity
/// 0.72), both rendered as a floating capsule with a diagonal specular stroke.
struct OpticalRecipe {
    double tintOpacity{0.0};
    double tintLuminosityOpacity{0.0};
    bool usesStroke{false};
};

inline constexpr double kBlurTintOpacityScale = 0.65;
inline constexpr double kBlurTintLuminosityOpacityScale = 0.55;
inline constexpr double kAcrylicTintOpacityScale = 0.45;
inline constexpr double kAcrylicTintLuminosityOpacityScale = 0.18;
inline constexpr std::uint32_t kLiquidGlassLightTintRgb = 0xF2F7FFu;
inline constexpr std::uint32_t kLiquidGlassDarkTintRgb = 0x0A0C12u;
inline constexpr double kLiquidGlassLightTintOpacityScale = 0.18;
inline constexpr double kLiquidGlassLightTintLuminosityOpacityScale = 0.90;
inline constexpr double kLiquidGlassDarkTintOpacityScale = 0.32;
inline constexpr double kLiquidGlassDarkTintLuminosityOpacityScale = 0.72;
inline constexpr double kLiquidGlassSpecularStrokeThickness = 1.5;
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
/// (Claro) reaches tintOpacity 0.18 and luminosity 0.90; Liquid Glass (Escuro)
/// reaches tintOpacity 0.32 and luminosity 0.72, both with the specular stroke.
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

/// Canonical glass tint for the Liquid Glass variants: crystalline light for
/// liquid-glass-light and translucent obsidian for liquid-glass-dark.
inline constexpr std::uint32_t LiquidGlassTintRgb(FillMode mode) noexcept {
    if (mode == FillMode::LiquidGlassLight) {
        return kLiquidGlassLightTintRgb;
    }
    if (mode == FillMode::LiquidGlassDark) {
        return kLiquidGlassDarkTintRgb;
    }
    return 0u;
}

/// Diagonal specular rim intensity (alpha 0..255) for the capsule Stroke. The
/// gradient peaks at the top-left (position 0) and bottom-right corner
/// (position 1) and stays soft in the middle, mirroring the iOS 26 glass bevel.
inline constexpr std::uint8_t LiquidGlassSpecularAlpha(FillMode mode, double position) noexcept {
    if (!IsLiquidGlassMode(mode)) {
        return 0;
    }
    double t = position;
    if (!(t > 0.0)) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }
    const bool light = mode == FillMode::LiquidGlassLight;
    const double topLeft = light ? 0.92 : 0.60;
    const double bottomRight = light ? 0.74 : 0.44;
    const double middle = light ? 0.18 : 0.10;
    const double edge = (2.0 * t) - 1.0;
    const double magnitude = edge < 0.0 ? -edge : edge;
    const double curve = magnitude * magnitude;
    const double endpoint = t < 0.5 ? topLeft : bottomRight;
    const double alpha = middle + ((endpoint - middle) * curve);
    return static_cast<std::uint8_t>((ClampUnit(alpha) * 255.0) + 0.5);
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
inline LPARAM PackStyle(std::uint32_t rgb, double opacity) noexcept {
    double clamped = std::isfinite(opacity) ? opacity : 0.0;
    if (clamped < 0.0) {
        clamped = 0.0;
    } else if (clamped > 1.0) {
        clamped = 1.0;
    }
    const auto quantized = static_cast<std::uint32_t>(std::lround(clamped * 65535.0));
    return static_cast<LPARAM>((static_cast<std::uint64_t>(rgb & 0x00FFFFFFu)) |
                               (static_cast<std::uint64_t>(quantized & 0xFFFFu) << 24));
}

inline constexpr void UnpackStyle(LPARAM value, std::uint32_t& rgb, double& opacity) noexcept {
    const auto packed = static_cast<std::uint64_t>(value);
    rgb = static_cast<std::uint32_t>(packed & 0x00FFFFFFu);
    const auto quantized = static_cast<std::uint16_t>((packed >> 24) & 0xFFFFu);
    opacity = static_cast<double>(quantized) / 65535.0;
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
