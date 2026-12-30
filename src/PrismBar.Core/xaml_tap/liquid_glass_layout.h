#pragma once

#include <algorithm>
#include <cmath>

namespace prism::core::xaml_tap {

inline constexpr double kLiquidGlassAnimationDurationMs = 150.0;
inline constexpr double kLiquidGlassCapsuleVerticalMargin = 4.0;
inline constexpr double kLiquidGlassCapsuleHorizontalPadding = 10.0;
inline constexpr double kLiquidGlassCapsuleSideInset = 6.0;
inline constexpr double kLiquidGlassMinimumWidth = 72.0;

/// Geometry of the floating Liquid Glass capsule applied to the taskbar
/// BackgroundFill/BackgroundStroke shapes (all values in XAML device-independent
/// pixels, relative to the shape's parent).
struct CapsuleLayout {
    double left{0.0};
    double top{0.0};
    double width{0.0};
    double height{0.0};
    double radius{0.0};
};

inline bool IsUsableDimension(double value) noexcept {
    return std::isfinite(value) && value > 0.0;
}

/// Computes the floating capsule around the measured TaskListButton span.
///
/// The capsule floats vertically with a small margin, uses fully rounded ends
/// (RadiusX = RadiusY = Height / 2) and is clamped inside the parent bounds.
/// Invalid or empty measurements return a zero-width layout so callers can keep
/// the original taskbar geometry as a safe fallback.
inline CapsuleLayout ComputeCapsuleLayout(double parentWidth,
                                          double parentHeight,
                                          double contentLeft,
                                          double contentRight,
                                          double horizontalPadding = kLiquidGlassCapsuleHorizontalPadding,
                                          double verticalMargin = kLiquidGlassCapsuleVerticalMargin,
                                          double sideInset = kLiquidGlassCapsuleSideInset,
                                          double minimumWidth = kLiquidGlassMinimumWidth) noexcept {
    CapsuleLayout layout{};
    if (!IsUsableDimension(parentWidth) || !IsUsableDimension(parentHeight) ||
        !std::isfinite(contentLeft) || !std::isfinite(contentRight) || contentRight <= contentLeft) {
        return layout;
    }

    double margin = verticalMargin;
    if (!std::isfinite(margin) || margin < 0.0) {
        margin = 0.0;
    }
    if ((margin * 2.0) >= parentHeight) {
        margin = 0.0;
    }
    layout.top = margin;
    layout.height = parentHeight - (margin * 2.0);
    if (layout.height <= 0.0) {
        return CapsuleLayout{};
    }
    layout.radius = layout.height / 2.0;

    const double padding =
        (std::isfinite(horizontalPadding) && horizontalPadding >= 0.0) ? horizontalPadding : 0.0;
    const double inset = (std::isfinite(sideInset) && sideInset >= 0.0) ? sideInset : 0.0;
    const double minWidth = (std::isfinite(minimumWidth) && minimumWidth > 0.0) ? minimumWidth : 0.0;

    const double maxAvailable = std::max(parentWidth - (inset * 2.0), 0.0);
    if (maxAvailable <= 0.0) {
        return CapsuleLayout{};
    }

    const double contentWidth = contentRight - contentLeft;
    double width = contentWidth + (padding * 2.0);
    width = std::max(width, std::min(minWidth, maxAvailable));
    width = std::min(width, maxAvailable);
    if (width <= 0.0) {
        return CapsuleLayout{};
    }

    const double centeredLeft = contentLeft - padding;
    const double maximumLeft = std::max(parentWidth - inset - width, inset);
    layout.left = std::clamp(centeredLeft, inset, maximumLeft);
    layout.width = width;
    return layout;
}

/// 150 ms ease-out curve used when the capsule expands or contracts as apps
/// open and close.
inline constexpr double EaseOutCubic(double progress) noexcept {
    double t = progress;
    if (!(t > 0.0)) {
        return 0.0;
    }
    if (t >= 1.0) {
        return 1.0;
    }
    const double inverse = 1.0 - t;
    return 1.0 - (inverse * inverse * inverse);
}

inline CapsuleLayout InterpolateCapsuleLayout(const CapsuleLayout& from,
                                              const CapsuleLayout& to,
                                              double progress) noexcept {
    const double t = EaseOutCubic(progress);
    CapsuleLayout result{};
    result.left = from.left + ((to.left - from.left) * t);
    result.top = from.top + ((to.top - from.top) * t);
    result.width = from.width + ((to.width - from.width) * t);
    result.height = from.height + ((to.height - from.height) * t);
    result.radius = result.height / 2.0;
    return result;
}

} // namespace prism::core::xaml_tap
