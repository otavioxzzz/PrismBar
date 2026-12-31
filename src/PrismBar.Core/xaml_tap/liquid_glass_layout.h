#pragma once

#include <algorithm>
#include <cmath>

namespace prism::core::xaml_tap {

inline constexpr double kLiquidGlassAnimationDurationMs = 220.0;
inline constexpr double kLiquidGlassCapsuleVerticalMargin = 2.0;
inline constexpr double kLiquidGlassCapsuleHorizontalPadding = 12.0;
inline constexpr double kLiquidGlassTrayHorizontalPadding = 8.0;
inline constexpr double kLiquidGlassInnerBevelInset = 1.8;
inline constexpr double kLiquidGlassPillInset = 3.0;
inline constexpr double kLiquidGlassPillHighlightInset = 1.15;
inline constexpr double kLiquidGlassPillMotionExpansion = 2.0;
inline constexpr double kLiquidGlassSpringDampingRatio = 0.72;
inline constexpr double kLiquidGlassSpringNaturalFrequency = 36.0;
inline constexpr double kLiquidGlassPointerSmoothingMs = 55.0;
inline constexpr double kLiquidGlassPi = 3.14159265358979323846;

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

/// Geometry of the inner glass pill that hugs the active taskbar button.
/// A zero width/height means "no pill" (safe fail-closed fallback).
struct PillLayout {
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
/// The capsule floats vertically with a small 2 px top/bottom margin (so
/// RunningIndicator ticks remain comfortably inside the glass), uses fully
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

/// Computes the inner bevel layer (BackgroundStroke) exactly inside the outer
/// capsule: Width - 2*inset, Height - 2*inset, Margin shifted by +inset and
/// RadiusX = RadiusY = (Height - 2*inset) / 2. With the default 1.8 px inset
/// the inner bevel is 3.6 px smaller on each axis and keeps the 1.8 px thick
/// outer stroke visually nested inside the cut-crystal edge.
inline CapsuleLayout ComputeInnerBevelLayout(const CapsuleLayout& outer,
                                             double inset = kLiquidGlassInnerBevelInset) noexcept {
    CapsuleLayout result{};
    if (!IsUsableDimension(outer.width) || !IsUsableDimension(outer.height) ||
        !std::isfinite(outer.left) || !std::isfinite(outer.top) || !std::isfinite(outer.bottom)) {
        return result;
    }
    double margin = inset;
    if (!std::isfinite(margin) || margin < 0.0) {
        margin = 0.0;
    }
    if ((margin * 2.0) >= outer.width || (margin * 2.0) >= outer.height) {
        return result;
    }
    result.left = outer.left + margin;
    result.top = outer.top + margin;
    result.bottom = outer.bottom + margin;
    result.width = outer.width - (margin * 2.0);
    result.height = outer.height - (margin * 2.0);
    result.radius = result.height / 2.0;
    return result;
}

/// Computes the inner glass pill around the measured active button bounds
/// (taskbar coordinates). The pill sits `inset` px inside the outer capsule on
/// every side, hugs the active button horizontally, clamps inside the capsule
/// and uses RadiusX = RadiusY = Height / 2. Invalid or empty measurements
/// return a zero layout so the renderer can hide the pill (fail-closed).
inline PillLayout ComputePillLayout(const CapsuleLayout& capsule,
                                    double activeLeft,
                                    double activeRight,
                                    double inset = kLiquidGlassPillInset) noexcept {
    PillLayout pill{};
    if (!IsUsableDimension(capsule.width) || !IsUsableDimension(capsule.height) ||
        !std::isfinite(capsule.left) || !std::isfinite(capsule.top) || !std::isfinite(capsule.bottom) ||
        !std::isfinite(activeLeft) || !std::isfinite(activeRight) || activeRight <= activeLeft) {
        return pill;
    }
    double margin = inset;
    if (!std::isfinite(margin) || margin < 0.0) {
        margin = 0.0;
    }
    if ((margin * 2.0) >= capsule.width || (margin * 2.0) >= capsule.height) {
        return pill;
    }
    const double availableWidth = capsule.width - (margin * 2.0);
    double width = activeRight - activeLeft;
    if (width > availableWidth) {
        width = availableWidth;
    }
    if (width <= 0.0) {
        return pill;
    }
    const double minimumLeft = capsule.left + margin;
    const double maximumLeft = capsule.left + capsule.width - margin - width;
    pill.left = std::clamp(activeLeft, minimumLeft, maximumLeft);
    pill.top = capsule.top + margin;
    pill.bottom = capsule.bottom + margin;
    pill.width = width;
    pill.height = capsule.height - (margin * 2.0);
    pill.radius = pill.height / 2.0;
    return pill;
}

inline bool IsUsablePill(const PillLayout& pill) noexcept {
    return IsUsableDimension(pill.width) && IsUsableDimension(pill.height) &&
           std::isfinite(pill.left) && std::isfinite(pill.top);
}

/// Computes the top inner-glow layer nested inside the active pill, inset by
/// the pill border thickness so the gradient fills the crystal interior without
/// covering its specular stroke.
inline PillLayout ComputePillHighlightLayout(const PillLayout& pill,
                                             double inset = kLiquidGlassPillHighlightInset) noexcept {
    PillLayout result{};
    if (!IsUsablePill(pill) || !std::isfinite(pill.bottom)) {
        return result;
    }
    double margin = inset;
    if (!std::isfinite(margin) || margin < 0.0) {
        margin = 0.0;
    }
    if ((margin * 2.0) >= pill.width || (margin * 2.0) >= pill.height) {
        return result;
    }
    result.left = pill.left + margin;
    result.top = pill.top + margin;
    result.bottom = pill.bottom + margin;
    result.width = pill.width - (margin * 2.0);
    result.height = pill.height - (margin * 2.0);
    result.radius = result.height / 2.0;
    return result;
}

/// Secondary floating capsule wrapping the system tray / clock. It shares the
/// outer capsule's 2 px vertical margin, so Height = ParentHeight - 4 and
/// Radius = Height / 2, with a slightly tighter 8 px horizontal padding.
inline CapsuleLayout ComputeTrayCapsuleLayout(double parentWidth,
                                              double parentHeight,
                                              double trayLeft,
                                              double trayRight) noexcept {
    return ComputeCapsuleLayout(parentWidth,
                                parentHeight,
                                trayLeft,
                                trayRight,
                                kLiquidGlassTrayHorizontalPadding,
                                kLiquidGlassCapsuleVerticalMargin);
}

/// Enlarges a pill by `totalExpansion` (split evenly on both axes), preserving
/// the fully rounded radius. A total of 2 adds 1 px on each side horizontally
/// and vertically.
inline PillLayout ExpandPillLayout(const PillLayout& pill, double totalExpansion) noexcept {
    PillLayout result = pill;
    if (!IsUsablePill(pill) || !std::isfinite(pill.bottom) ||
        !std::isfinite(totalExpansion) || totalExpansion <= 0.0) {
        return result;
    }
    const double extra = totalExpansion * 0.5;
    result.left = pill.left - extra;
    result.top = pill.top - extra;
    result.bottom = pill.bottom + extra;
    result.width = pill.width + totalExpansion;
    result.height = pill.height + totalExpansion;
    result.radius = result.height / 2.0;
    return result;
}

/// Underdamped spring with slight overshoot (~220 ms to settle, ~4% peak
/// overshoot) used for capsule geometry, tray capsule and active pill sliding.
/// The raw step response is returned for 0 < p < 1 and exact endpoints
/// guarantee deterministic 0/1 boundaries.
inline double SpringCurve(double progress) noexcept {
    double t = progress;
    if (!(t > 0.0) || !std::isfinite(t)) {
        return 0.0;
    }
    if (t >= 1.0) {
        return 1.0;
    }
    const double zeta = kLiquidGlassSpringDampingRatio;
    const double omega = kLiquidGlassSpringNaturalFrequency;
    const double seconds = t * (kLiquidGlassAnimationDurationMs / 1000.0);
    const double root = std::sqrt(1.0 - (zeta * zeta));
    const double dampedOmega = omega * root;
    const double decay = std::exp(-(zeta * omega * seconds));
    const double oscillation = std::cos(dampedOmega * seconds) +
                               ((zeta / root) * std::sin(dampedOmega * seconds));
    const double value = 1.0 - (decay * oscillation);
    return value > 0.0 ? value : 0.0;
}

/// Envelope (total width/height expansion) for the +2 px active-pill
/// enlargement while it slides between two apps. Zero at both ends, peaking
/// at 2 px mid-transition.
inline double PillMotionExpansionEnvelope(double progress) noexcept {
    double t = progress;
    if (!(t > 0.0) || !std::isfinite(t)) {
        return 0.0;
    }
    if (t >= 1.0) {
        return 0.0;
    }
    return kLiquidGlassPillMotionExpansion * std::sin(kLiquidGlassPi * t);
}

inline CapsuleLayout InterpolateCapsuleLayout(const CapsuleLayout& from,
                                              const CapsuleLayout& to,
                                              double progress) noexcept {
    const double t = SpringCurve(progress);
    CapsuleLayout result{};
    result.left = from.left + ((to.left - from.left) * t);
    result.top = from.top + ((to.top - from.top) * t);
    result.width = from.width + ((to.width - from.width) * t);
    result.height = from.height + ((to.height - from.height) * t);
    result.radius = result.height / 2.0;
    result.bottom = from.bottom + ((to.bottom - from.bottom) * t);
    return result;
}

inline PillLayout InterpolatePillLayout(const PillLayout& from,
                                        const PillLayout& to,
                                        double progress,
                                        bool expandDuringMotion = false) noexcept {
    const double t = SpringCurve(progress);
    PillLayout result{};
    result.left = from.left + ((to.left - from.left) * t);
    result.top = from.top + ((to.top - from.top) * t);
    result.width = from.width + ((to.width - from.width) * t);
    result.height = from.height + ((to.height - from.height) * t);
    result.radius = result.height / 2.0;
    result.bottom = from.bottom + ((to.bottom - from.bottom) * t);
    if (expandDuringMotion) {
        result = ExpandPillLayout(result, PillMotionExpansionEnvelope(progress));
    }
    return result;
}

} // namespace prism::core::xaml_tap
