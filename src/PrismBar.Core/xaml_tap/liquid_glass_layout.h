#pragma once

#include <algorithm>
#include <cmath>

namespace prism::core::xaml_tap {

inline constexpr double kLiquidGlassAnimationDurationMs = 220.0;
inline constexpr double kLiquidGlassCapsuleVerticalMargin = 2.0;
inline constexpr double kLiquidGlassCapsuleHorizontalPadding = 12.0;
inline constexpr double kLiquidGlassTrayHorizontalPadding = 10.0;
inline constexpr double kLiquidGlassInnerBevelInset = 1.8;
inline constexpr double kLiquidGlassPillInset = 3.0;
inline constexpr double kLiquidGlassPillHighlightInset = 1.15;
inline constexpr double kLiquidGlassPillMotionExpansion = 6.0;
inline constexpr double kLiquidGlassSpringDampingRatio = 0.72;
inline constexpr double kLiquidGlassSpringNaturalFrequency = 36.0;
inline constexpr double kLiquidGlassPillTickMs = 16.0;
inline constexpr double kLiquidGlassPillMaxStepMs = 50.0;
inline constexpr double kLiquidGlassPillSpringDampingRatio = 1.0;
inline constexpr double kLiquidGlassPillSpringNaturalFrequency = 23.0;
inline constexpr double kLiquidGlassPillSpringSettleEpsilon = 0.5;
inline constexpr double kLiquidGlassPillMissingGraceMs = 250.0;
inline constexpr double kLiquidGlassPillStretchPerVelocity = 0.002;
inline constexpr double kLiquidGlassPointerSmoothingMs = 55.0;
inline constexpr double kLiquidGlassRefractionWidth = 8.0;
inline constexpr double kLiquidGlassGlintLength = 18.0;
inline constexpr double kLiquidGlassTrayGlintLength = 14.0;
inline constexpr double kLiquidGlassPillGlintLength = 9.0;
inline constexpr double kLiquidGlassGlintThickness = 1.8;
inline constexpr double kLiquidGlassPillGlintThickness = 1.25;
inline constexpr double kLiquidGlassGlintAngleDegrees = -45.0;
inline constexpr double kLiquidGlassButtonElevationZ = 8.0;
inline constexpr double kLiquidGlassRunningIndicatorOpacity = 0.82;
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

/// Anchor of a micro specular glint on the upper-left or lower-right arc of a
/// rounded rectangle (capsule, tray capsule or active pill). The glint is a
/// thin tangent highlight rotated -45 degrees around its own center.
struct GlintAnchor {
    double centerX{0.0};
    double centerY{0.0};
    double angleDegrees{kLiquidGlassGlintAngleDegrees};
    bool valid{false};
};

inline GlintAnchor ComputeGlintAnchor(double left,
                                      double top,
                                      double width,
                                      double height,
                                      double radius,
                                      bool lowerRight) noexcept {
    GlintAnchor anchor{};
    if (!IsUsableDimension(width) || !IsUsableDimension(height) ||
        !std::isfinite(left) || !std::isfinite(top) ||
        !std::isfinite(radius) || radius <= 0.0) {
        return anchor;
    }
    const double r = std::min(radius, std::min(width, height) * 0.5);
    const double diagonal = r * 0.70710678118654752440;
    if (lowerRight) {
        anchor.centerX = left + width - r + diagonal;
        anchor.centerY = top + r + diagonal;
    } else {
        anchor.centerX = left + r - diagonal;
        anchor.centerY = top + r - diagonal;
    }
    anchor.angleDegrees = kLiquidGlassGlintAngleDegrees;
    anchor.valid = true;
    return anchor;
}

inline GlintAnchor ComputeCapsuleGlintAnchor(const CapsuleLayout& layout, bool lowerRight) noexcept {
    return ComputeGlintAnchor(layout.left,
                              layout.top,
                              layout.width,
                              layout.height,
                              layout.radius,
                              lowerRight);
}

inline GlintAnchor ComputePillGlintAnchor(const PillLayout& layout, bool lowerRight) noexcept {
    return ComputeGlintAnchor(layout.left,
                              layout.top,
                              layout.width,
                              layout.height,
                              layout.radius,
                              lowerRight);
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
/// Radius = Height / 2, with a slightly tighter 10 px horizontal padding.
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

/// Envelope (total width/height expansion) for the active-pill enlargement
/// while it slides between two apps. Zero at both ends, peaking at
/// kLiquidGlassPillMotionExpansion mid-transition.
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

/// Stateful spring simulation for the active pill. Position and width keep
/// their own velocity so redirecting to a third app mid-flight is continuous
/// (no snap and no restart from zero). Current state is intentionally separate
/// from the target so callers only update pillTargetLeft/pillTargetWidth on
/// foreground changes.
struct PillSpringState {
    double pillCurrentLeft{0.0};
    double pillCurrentWidth{0.0};
    double pillVelocityLeft{0.0};
    double pillVelocityWidth{0.0};
    double pillTargetLeft{0.0};
    double pillTargetWidth{0.0};
};

/// Creates an idle spring anchored at the provided geometry.
inline PillSpringState MakePillSpringState(double left, double width) noexcept {
    PillSpringState state{};
    if (std::isfinite(left) && std::isfinite(width) && width > 0.0) {
        state.pillCurrentLeft = left;
        state.pillTargetLeft = left;
        state.pillCurrentWidth = width;
        state.pillTargetWidth = width;
    }
    return state;
}

/// Updates only the target; current position and velocity are preserved.
inline void SetPillSpringTarget(PillSpringState& state,
                                double targetLeft,
                                double targetWidth) noexcept {
    if (!std::isfinite(targetLeft) || !std::isfinite(targetWidth) || targetWidth <= 0.0) {
        return;
    }
    state.pillTargetLeft = targetLeft;
    state.pillTargetWidth = targetWidth;
}

/// Snaps current values to the target and clears both velocities.
inline void SnapPillSpring(PillSpringState& state) noexcept {
    if (std::isfinite(state.pillTargetLeft) && std::isfinite(state.pillTargetWidth)) {
        state.pillCurrentLeft = state.pillTargetLeft;
        state.pillCurrentWidth = state.pillTargetWidth;
    }
    state.pillVelocityLeft = 0.0;
    state.pillVelocityWidth = 0.0;
}

/// Settled when both axes are within epsilon of their target. The 0.5 px
/// threshold lets the renderer stop its animation timer completely at rest.
inline bool IsPillSpringSettled(
    const PillSpringState& state,
    double epsilon = kLiquidGlassPillSpringSettleEpsilon) noexcept {
    if (!std::isfinite(epsilon) || epsilon <= 0.0 ||
        !std::isfinite(state.pillCurrentLeft) || !std::isfinite(state.pillCurrentWidth) ||
        !std::isfinite(state.pillTargetLeft) || !std::isfinite(state.pillTargetWidth) ||
        !std::isfinite(state.pillVelocityLeft) || !std::isfinite(state.pillVelocityWidth)) {
        return false;
    }
    return std::abs(state.pillTargetLeft - state.pillCurrentLeft) < epsilon &&
           std::abs(state.pillTargetWidth - state.pillCurrentWidth) < epsilon;
}

/// Critical (or general) damped spring integration for one axis using the
/// closed-form solution, so variable tick deltas remain stable and exact.
inline void StepPillSpringAxis(double& current,
                               double& velocity,
                               double target,
                               double deltaSeconds,
                               double naturalFrequency = kLiquidGlassPillSpringNaturalFrequency,
                               double dampingRatio = kLiquidGlassPillSpringDampingRatio) noexcept {
    if (!std::isfinite(current) || !std::isfinite(velocity) ||
        !std::isfinite(target) || !std::isfinite(deltaSeconds) ||
        deltaSeconds <= 0.0) {
        return;
    }
    const double omega = (std::isfinite(naturalFrequency) && naturalFrequency > 0.0)
        ? naturalFrequency
        : 36.0;
    const double zeta = (std::isfinite(dampingRatio) && dampingRatio > 0.0)
        ? dampingRatio
        : 1.0;
    const double x0 = current - target;
    const double v0 = velocity;
    double nextX = x0;
    double nextV = v0;

    if (std::abs(zeta - 1.0) <= 1e-6) {
        const double decay = std::exp(-omega * deltaSeconds);
        const double b = v0 + (omega * x0);
        nextX = (x0 + (b * deltaSeconds)) * decay;
        nextV = (v0 - (omega * b * deltaSeconds)) * decay;
    } else if (zeta < 1.0) {
        const double alpha = zeta * omega;
        const double dampedOmega = omega * std::sqrt(1.0 - (zeta * zeta));
        const double decay = std::exp(-alpha * deltaSeconds);
        const double cosine = std::cos(dampedOmega * deltaSeconds);
        const double sine = std::sin(dampedOmega * deltaSeconds);
        const double b = (v0 + (alpha * x0)) / dampedOmega;
        nextX = decay * ((x0 * cosine) + (b * sine));
        nextV = decay * ((v0 * cosine) - (((alpha * v0) + ((omega * omega) * x0)) / dampedOmega * sine));
    } else {
        const double root = std::sqrt((zeta * zeta) - 1.0);
        const double r1 = -zeta * omega + (omega * root);
        const double r2 = -zeta * omega - (omega * root);
        const double denominator = r1 - r2;
        const double e1 = std::exp(r1 * deltaSeconds);
        const double e2 = std::exp(r2 * deltaSeconds);
        const double c1 = (v0 - (r2 * x0)) / denominator;
        const double c2 = ((r1 * x0) - v0) / denominator;
        nextX = (c1 * e1) + (c2 * e2);
        nextV = (c1 * r1 * e1) + (c2 * r2 * e2);
    }

    if (!std::isfinite(nextX) || !std::isfinite(nextV)) {
        current = target;
        velocity = 0.0;
        return;
    }
    current = target + nextX;
    velocity = nextV;
}

/// Advances both pill axes by deltaMs and returns true while the spring should
/// keep its timer running. Each step is capped at kLiquidGlassPillMaxStepMs so
/// a delayed message pump or stale tick timestamp can never teleport the pill
/// in a single frame. Once both axes settle within 0.5 px the state is snapped
/// to the target, velocities are cleared and false is returned.
inline bool AdvancePillSpring(PillSpringState& state, double deltaMs) noexcept {
    if (!std::isfinite(state.pillCurrentLeft) || !std::isfinite(state.pillCurrentWidth) ||
        !std::isfinite(state.pillTargetLeft) || !std::isfinite(state.pillTargetWidth) ||
        !std::isfinite(state.pillVelocityLeft) || !std::isfinite(state.pillVelocityWidth)) {
        return false;
    }
    if (std::isfinite(deltaMs) && deltaMs > 0.0) {
        const double deltaSeconds = std::min(deltaMs, kLiquidGlassPillMaxStepMs) / 1000.0;
        StepPillSpringAxis(state.pillCurrentLeft, state.pillVelocityLeft, state.pillTargetLeft, deltaSeconds);
        StepPillSpringAxis(state.pillCurrentWidth, state.pillVelocityWidth, state.pillTargetWidth, deltaSeconds);
    }
    if (IsPillSpringSettled(state)) {
        SnapPillSpring(state);
        return false;
    }
    return true;
}

/// Total horizontal stretch expansion (0..6 px) proportional to speed so the
/// pill feels like a liquid drop gliding between taskbar icons.
inline double PillVelocityStretch(double velocityLeft,
                                  double velocityWidth = 0.0) noexcept {
    if (!std::isfinite(velocityLeft) || !std::isfinite(velocityWidth)) {
        return 0.0;
    }
    const double speed = std::hypot(velocityLeft, velocityWidth);
    if (!(speed > 0.0)) {
        return 0.0;
    }
    const double stretch = speed * kLiquidGlassPillStretchPerVelocity;
    return std::clamp(stretch, 0.0, kLiquidGlassPillMotionExpansion);
}

/// Applies a velocity-proportional horizontal stretch (with a subtle vertical
/// component) while keeping the capsule ends fully rounded.
inline PillLayout StretchPillByVelocity(const PillLayout& pill,
                                        double velocityLeft,
                                        double velocityWidth = 0.0) noexcept {
    PillLayout result = pill;
    if (!IsUsablePill(pill) || !std::isfinite(pill.bottom)) {
        return result;
    }
    const double stretch = PillVelocityStretch(velocityLeft, velocityWidth);
    if (!(stretch > 0.0)) {
        return result;
    }
    const double vertical = stretch * 0.25;
    result.left = pill.left - (stretch * 0.5);
    result.width = pill.width + stretch;
    result.top = pill.top - (vertical * 0.5);
    result.bottom = pill.bottom + (vertical * 0.5);
    result.height = pill.height + vertical;
    result.radius = result.height / 2.0;
    return result;
}

/// Combines base vertical geometry with the spring's animated left/width and
/// applies velocity stretch. Returns an unusable layout if inputs are invalid.
inline PillLayout ComposePillSpringLayout(const PillLayout& geometry,
                                          const PillSpringState& state) noexcept {
    PillLayout pill{};
    if (!IsUsablePill(geometry) || !std::isfinite(state.pillCurrentLeft) ||
        !std::isfinite(state.pillCurrentWidth) || state.pillCurrentWidth <= 0.0) {
        return pill;
    }
    pill = geometry;
    pill.left = state.pillCurrentLeft;
    pill.width = state.pillCurrentWidth;
    pill.radius = pill.height / 2.0;
    return StretchPillByVelocity(pill, state.pillVelocityLeft, state.pillVelocityWidth);
}

} // namespace prism::core::xaml_tap
