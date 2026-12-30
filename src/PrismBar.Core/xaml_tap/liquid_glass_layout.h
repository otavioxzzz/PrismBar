#pragma once

#include <algorithm>
#include <cmath>

namespace prism::core::xaml_tap {

inline constexpr double kLiquidGlassAnimationDurationMs = 150.0;
inline constexpr double kLiquidGlassCapsuleVerticalMargin = 4.0;
inline constexpr double kLiquidGlassCapsuleHorizontalPadding = 12.0;

/// Geometry of the floating Liquid Glass capsule applied to the taskbar
/// BackgroundFill/BackgroundStroke shapes (all values in XAML device-independent
/// pixels, relative to the shape's parent).
struct CapsuleLayout {
    double left{0.0};
    double top{0.0};
    double width{0.0};
    double height{0.0};
    double radius{0.0};
    double bottom{0.0};
};

inline bool IsUsableDimension(double value) noexcept {
    return std::isfinite(value) && value > 0.0;
}

/// Computes the floating capsule around the measured taskbar icon span.
///
/// The capsule floats vertically with a small top/bottom margin, uses fully
/// rounded ends (RadiusX = RadiusY = Height / 2), hugs the measured icons with
/// 12 px horizontal padding on each side (Width = span + 24, Margin.Left =
/// minLeft - 12) and is clamped inside the parent bounds. Invalid or empty
/// measurements return a zero-width layout so callers can keep the previous
/// geometry as a safe fallback.
inline CapsuleLayout ComputeCapsuleLayout(double parentWidth,
                                          double parentHeight,
                                          double contentLeft,
                                          double contentRight,
                                          double horizontalPadding = kLiquidGlassCapsuleHorizontalPadding,
                                          double verticalMargin = kLiquidGlassCapsuleVerticalMargin) noexcept {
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
    layout.bottom = margin;
    layout.height = parentHeight - (margin * 2.0);
    if (layout.height <= 0.0) {
        return CapsuleLayout{};
    }
    layout.radius = layout.height / 2.0;

    const double padding =
        (std::isfinite(horizontalPadding) && horizontalPadding >= 0.0) ? horizontalPadding : 0.0;

    const double contentWidth = contentRight - contentLeft;
    double width = contentWidth + (padding * 2.0);
    width = std::min(width, parentWidth);
    if (width <= 0.0) {
        return CapsuleLayout{};
    }

    const double centeredLeft = contentLeft - padding;
    const double maximumLeft = std::max(parentWidth - width, 0.0);
    layout.left = std::clamp(centeredLeft, 0.0, maximumLeft);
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
    result.bottom = from.bottom + ((to.bottom - from.bottom) * t);
    return result;
}

} // namespace prism::core::xaml_tap
