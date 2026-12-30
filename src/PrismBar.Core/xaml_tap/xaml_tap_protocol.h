#pragma once

#include <Windows.h>

#include <cmath>
#include <cstdint>

namespace prism::core::xaml_tap {

/// Wire protocol between PrismBar.Core (host) and PrismBar.XamlTap.dll (inside
/// explorer.exe). Bump when message semantics or style packing change.
inline constexpr WORD kProtocolVersion = 1;

inline constexpr wchar_t kControlWindowClass[] = L"PrismBar.XamlTap.Control.v1";
inline constexpr wchar_t kInjectMessageName[] = L"PrismBar.XamlTap.Inject.v1";

inline constexpr UINT kMsgSetStyle = WM_APP + 0x51;
inline constexpr UINT kMsgQuery = WM_APP + 0x52;
inline constexpr UINT kMsgHello = WM_APP + 0x53;
inline constexpr UINT kMsgHostExited = WM_APP + 0x54;
inline constexpr UINT kMsgReapply = WM_APP + 0x55;
inline constexpr UINT kMsgRestore = WM_APP + 0x56;

/// Fill modes understood by the helper. Keep in sync with XamlBackdrop and the
/// PrismModeIds catalog (default, clear, blur, acrylic).
enum class FillMode : std::uint32_t {
    Default = 0,
    Clear = 1,
    Blur = 2,
    Acrylic = 3,
};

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
