#include "liquid_glass_renderer.h"

#include "taskbar_tree.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Input.h>

namespace prism::core::xaml_tap {
namespace {

namespace wuc = winrt::Windows::UI::Composition;
namespace wux = winrt::Windows::UI::Xaml;
namespace wuxc = winrt::Windows::UI::Xaml::Controls;
namespace wuxh = winrt::Windows::UI::Xaml::Hosting;
namespace wuxi = winrt::Windows::UI::Xaml::Input;
namespace wuxm = winrt::Windows::UI::Xaml::Media;
namespace wuxs = winrt::Windows::UI::Xaml::Shapes;
namespace wf = winrt::Windows::Foundation;
namespace wfn = winrt::Windows::Foundation::Numerics;

constexpr double kLayoutEpsilon = 0.25;
constexpr double kPointerHalfWidth = 0.24;
constexpr double kHoverFadeTauMs = 65.0;
constexpr int kButtonSubtreeMaxDepth = 32;
constexpr std::size_t kButtonSubtreeMaxVisited = 512;

bool is_unset(wf::IInspectable const& value) {
    return !value || value == wux::DependencyProperty::UnsetValue();
}

template <typename T>
void restore_local(T const& object, wux::DependencyProperty const& property, wf::IInspectable const& value) {
    if (is_unset(value)) {
        object.ClearValue(property);
    } else {
        object.SetValue(property, value);
    }
}

winrt::Windows::UI::Color color_from_argb(std::uint32_t argb) noexcept {
    return winrt::Windows::UI::Color{static_cast<std::uint8_t>((argb >> 24) & 0xFFu),
                                     static_cast<std::uint8_t>((argb >> 16) & 0xFFu),
                                     static_cast<std::uint8_t>((argb >> 8) & 0xFFu),
                                     static_cast<std::uint8_t>(argb & 0xFFu)};
}

wuxm::SolidColorBrush make_solid_brush(std::uint32_t argb) {
    wuxm::SolidColorBrush brush;
    brush.Color(color_from_argb(argb));
    return brush;
}

wuxm::LinearGradientBrush make_gradient_brush(const double* offsets,
                                              const std::uint32_t* argbStops,
                                              std::size_t count,
                                              bool vertical) {
    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{0.0, 0.0});
    brush.EndPoint(vertical ? wf::Point{0.0, 1.0} : wf::Point{1.0, 1.0});
    for (std::size_t index = 0; index < count; ++index) {
        wuxm::GradientStop stop;
        stop.Offset(offsets[index]);
        stop.Color(color_from_argb(argbStops[index]));
        brush.GradientStops().Append(stop);
    }
    return brush;
}

/// Outer capsule organic rim: vertical LinearGradientBrush with a bright top
/// (light #A8FFFFFF / dark #78FFFFFF), barely-there sides (#06FFFFFF) and a
/// stronger base (light #65FFFFFF / dark #45FFFFFF), with every alpha scaled
/// by the user's specular intensity.
wuxm::LinearGradientBrush make_specular_brush(FillMode mode, double intensity) {
    std::uint32_t stops[kLiquidGlassSpecularStopCount]{};
    for (std::size_t index = 0; index < kLiquidGlassSpecularStopCount; ++index) {
        stops[index] =
            LiquidGlassSpecularArgb(mode, kLiquidGlassSpecularStopOffsets[index], intensity);
    }
    return make_gradient_brush(kLiquidGlassSpecularStopOffsets,
                               stops,
                               kLiquidGlassSpecularStopCount,
                               true);
}

/// Inner bevel Stroke: inverted diagonal gradient with refraction shadow at
/// the top-left, clean middle and counter-light at the bottom-right.
wuxm::LinearGradientBrush make_inner_bevel_stroke_brush() {
    return make_gradient_brush(kLiquidGlassBevelStopOffsets,
                               kLiquidGlassInnerBevelStrokeStops,
                               kLiquidGlassBevelStopCount,
                               false);
}

/// Inner bevel Fill: vertical subtle shine at the top, transparent middle and
/// inner shadow at the bottom.
wuxm::LinearGradientBrush make_inner_bevel_fill_brush() {
    return make_gradient_brush(kLiquidGlassBevelStopOffsets,
                               kLiquidGlassInnerBevelFillStops,
                               kLiquidGlassBevelStopCount,
                               true);
}

/// Internal convex-lens gradient: #42FFFFFF at 0.0 smoothing to #00FFFFFF at
/// 1.0, scaled by the specular intensity.
wuxm::LinearGradientBrush make_convex_lens_brush(double intensity) {
    std::uint32_t stops[kLiquidGlassConvexLensStopCount]{};
    for (std::size_t index = 0; index < kLiquidGlassConvexLensStopCount; ++index) {
        stops[index] = ScaleArgbIntensity(kLiquidGlassConvexLensStops[index], intensity);
    }
    return make_gradient_brush(kLiquidGlassConvexLensStopOffsets,
                               stops,
                               kLiquidGlassConvexLensStopCount,
                               true);
}

/// Active-icon pill border: bright vertical specular gradient
/// (#B8FFFFFF top, #38FFFFFF middle, #75FFFFFF base).
wuxm::LinearGradientBrush make_pill_stroke_brush() {
    return make_gradient_brush(kLiquidGlassPillStrokeStopOffsets,
                               kLiquidGlassPillStrokeStops,
                               kLiquidGlassPillStrokeStopCount,
                               true);
}

/// Active-icon pill inner top glow: subtle white haze at the top fading to
/// transparent by the vertical midpoint.
wuxm::LinearGradientBrush make_pill_highlight_brush() {
    return make_gradient_brush(kLiquidGlassPillHighlightStopOffsets,
                               kLiquidGlassPillHighlightStops,
                               kLiquidGlassPillHighlightStopCount,
                               true);
}

/// Horizontal pointer specular reflection with transparent ends and a luminous
/// white midpoint whose position and strength are updated while the pointer
/// moves over the glass.
wuxm::LinearGradientBrush make_pointer_brush() {
    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{static_cast<float>(0.5 - kPointerHalfWidth), 0.5f});
    brush.EndPoint(wf::Point{static_cast<float>(0.5 + kPointerHalfWidth), 0.5f});
    for (double offset : {0.0, 0.5, 1.0}) {
        wuxm::GradientStop stop;
        stop.Offset(offset);
        stop.Color(color_from_argb(0x00FFFFFFu));
        brush.GradientStops().Append(stop);
    }
    return brush;
}

/// Pointer-driven inner depth glow: a wider, softer horizontal band whose
/// midpoint tracks the pointer and whose alpha is attenuated vertically.
wuxm::LinearGradientBrush make_depth_brush() {
    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{static_cast<float>(0.5 - kLiquidGlassDepthGlowHalfWidth), 0.5f});
    brush.EndPoint(wf::Point{static_cast<float>(0.5 + kLiquidGlassDepthGlowHalfWidth), 0.5f});
    for (double offset : {0.0, 0.5, 1.0}) {
        wuxm::GradientStop stop;
        stop.Offset(offset);
        stop.Color(color_from_argb(0x00FFFFFFu));
        brush.GradientStops().Append(stop);
    }
    return brush;
}

/// High-definition micro edge glint: a thin horizontal gradient with
/// transparent ends and a luminous peak scaled by specular intensity.
wuxm::LinearGradientBrush make_glint_brush(bool upperLeft, double intensity) {
    std::uint32_t stops[kLiquidGlassGlintStopCount]{};
    for (std::size_t index = 0; index < kLiquidGlassGlintStopCount; ++index) {
        stops[index] = LiquidGlassGlintArgb(upperLeft, index, intensity);
    }
    return make_gradient_brush(kLiquidGlassGlintStopOffsets,
                               stops,
                               kLiquidGlassGlintStopCount,
                               false);
}

/// Peripheral refraction brush skeleton; stop offsets and colors are updated
/// by update_refraction_brush() so the gradient always spans exactly the
/// first 8 px from the capsule/tray rim regardless of the current width.
wuxm::LinearGradientBrush make_refraction_brush() {
    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{0.0, 0.5});
    brush.EndPoint(wf::Point{1.0, 0.5});
    for (double offset : {0.0, 0.5, 1.0}) {
        wuxm::GradientStop stop;
        stop.Offset(offset);
        stop.Color(color_from_argb(0x00FFFFFFu));
        brush.GradientStops().Append(stop);
    }
    return brush;
}

double refraction_stop_fraction(double capsuleWidth) noexcept {
    if (!IsUsableDimension(capsuleWidth)) {
        return 1.0;
    }
    const double fraction = kLiquidGlassRefractionWidth / capsuleWidth;
    if (!std::isfinite(fraction) || fraction <= 0.0) {
        return 1.0;
    }
    return std::min(fraction, 1.0);
}

void update_refraction_brush(wuxm::LinearGradientBrush const& brush,
                             FillMode mode,
                             bool rightEdge,
                             double intensity,
                             double capsuleWidth) noexcept {
    try {
        if (!brush) {
            return;
        }
        const auto stops = brush.GradientStops();
        if (stops.Size() < kLiquidGlassRefractionStopCount) {
            return;
        }
        const double band = refraction_stop_fraction(capsuleWidth);
        const double midOffset = kLiquidGlassRefractionStopPositions[1] * band;
        if (!rightEdge) {
            stops.GetAt(0).Offset(0.0);
            stops.GetAt(1).Offset(midOffset);
            stops.GetAt(2).Offset(band);
            for (std::size_t index = 0; index < kLiquidGlassRefractionStopCount; ++index) {
                stops.GetAt(static_cast<std::uint32_t>(index))
                    .Color(color_from_argb(
                        LiquidGlassRefractionArgb(mode, false, index, intensity)));
            }
        } else {
            // Gradient runs left-to-right: inner transparent stop first, peak
            // at the right rim.
            stops.GetAt(0).Offset(1.0 - band);
            stops.GetAt(1).Offset(1.0 - midOffset);
            stops.GetAt(2).Offset(1.0);
            stops.GetAt(0).Color(
                color_from_argb(LiquidGlassRefractionArgb(mode, true, 2, intensity)));
            stops.GetAt(1).Color(
                color_from_argb(LiquidGlassRefractionArgb(mode, true, 1, intensity)));
            stops.GetAt(2).Color(
                color_from_argb(LiquidGlassRefractionArgb(mode, true, 0, intensity)));
        }
    } catch (...) {
    }
}

void apply_elevation(wuxs::Shape const& shape) noexcept {
    try {
        wuxm::ThemeShadow shadow;
        shape.Shadow(shadow);
        shape.Translation(wfn::float3{0.0f, 0.0f, static_cast<float>(kLiquidGlassElevationZ)});
    } catch (...) {
        // Elevation is decorative; keep the glass material if ThemeShadow is unavailable.
    }
}

bool layouts_close(const CapsuleLayout& left, const CapsuleLayout& right) noexcept {
    return std::abs(left.left - right.left) <= kLayoutEpsilon &&
           std::abs(left.top - right.top) <= kLayoutEpsilon &&
           std::abs(left.width - right.width) <= kLayoutEpsilon &&
           std::abs(left.height - right.height) <= kLayoutEpsilon;
}

bool capsules_usable(const CapsuleLayout& layout) noexcept {
    return IsUsableDimension(layout.width) && IsUsableDimension(layout.height) &&
           std::isfinite(layout.left) && std::isfinite(layout.top);
}

bool pills_close(const PillLayout& left, const PillLayout& right) noexcept {
    const bool leftValid = IsUsablePill(left);
    const bool rightValid = IsUsablePill(right);
    if (leftValid != rightValid) {
        return false;
    }
    if (!leftValid) {
        return true;
    }
    return std::abs(left.left - right.left) <= kLayoutEpsilon &&
           std::abs(left.top - right.top) <= kLayoutEpsilon &&
           std::abs(left.width - right.width) <= kLayoutEpsilon &&
           std::abs(left.height - right.height) <= kLayoutEpsilon;
}

wuxs::Rectangle make_overlay_rectangle() {
    wuxs::Rectangle rectangle;
    rectangle.IsHitTestVisible(false);
    rectangle.HorizontalAlignment(wux::HorizontalAlignment::Left);
    rectangle.VerticalAlignment(wux::VerticalAlignment::Top);
    rectangle.Visibility(wux::Visibility::Collapsed);
    return rectangle;
}

void apply_rounded_geometry(wuxs::Rectangle const& rectangle,
                            double left,
                            double top,
                            double width,
                            double height,
                            double radius,
                            bool inCanvas) noexcept {
    try {
        if (!rectangle || !IsUsableDimension(width) || !IsUsableDimension(height) ||
            !std::isfinite(left) || !std::isfinite(top)) {
            rectangle.Visibility(wux::Visibility::Collapsed);
            return;
        }
        rectangle.HorizontalAlignment(wux::HorizontalAlignment::Left);
        rectangle.VerticalAlignment(wux::VerticalAlignment::Top);
        if (inCanvas) {
            wuxc::Canvas::SetLeft(rectangle, left);
            wuxc::Canvas::SetTop(rectangle, top);
            rectangle.Margin(wux::Thickness{0.0f, 0.0f, 0.0f, 0.0f});
        } else {
            rectangle.Margin(wux::Thickness{static_cast<float>(left),
                                            static_cast<float>(top),
                                            0.0f,
                                            0.0f});
        }
        rectangle.Width(width);
        rectangle.Height(height);
        const double clampedRadius = (std::isfinite(radius) && radius > 0.0) ? radius : 0.0;
        rectangle.RadiusX(clampedRadius);
        rectangle.RadiusY(clampedRadius);
    } catch (...) {
    }
}

void apply_glint(wuxs::Rectangle const& rectangle,
                 const GlintAnchor& anchor,
                 double length,
                 double thickness,
                 bool inCanvas) noexcept {
    try {
        if (!rectangle || !anchor.valid || !IsUsableDimension(length) ||
            !IsUsableDimension(thickness)) {
            if (rectangle) {
                rectangle.Visibility(wux::Visibility::Collapsed);
            }
            return;
        }
        rectangle.HorizontalAlignment(wux::HorizontalAlignment::Left);
        rectangle.VerticalAlignment(wux::VerticalAlignment::Top);
        const double left = anchor.centerX - (length * 0.5);
        const double top = anchor.centerY - (thickness * 0.5);
        if (inCanvas) {
            wuxc::Canvas::SetLeft(rectangle, left);
            wuxc::Canvas::SetTop(rectangle, top);
            rectangle.Margin(wux::Thickness{0.0f, 0.0f, 0.0f, 0.0f});
        } else {
            rectangle.Margin(wux::Thickness{static_cast<float>(left),
                                            static_cast<float>(top),
                                            0.0f,
                                            0.0f});
        }
        rectangle.Width(length);
        rectangle.Height(thickness);
        rectangle.RadiusX(thickness * 0.5);
        rectangle.RadiusY(thickness * 0.5);
        rectangle.RenderTransformOrigin(wf::Point{0.5, 0.5});
        wuxm::RotateTransform rotate;
        rotate.Angle(anchor.angleDegrees);
        rectangle.RenderTransform(rotate);
        rectangle.Visibility(wux::Visibility::Visible);
    } catch (...) {
    }
}

/// Walks the bounded template subtree of a taskbar app button looking for
/// VisualStateManager groups. On Windows 11 the groups live on the template
/// root (and its indicator children), not always on the outer Button element.
void inspect_visual_states_recursive(wux::DependencyObject const& node,
                                     int depth,
                                     std::size_t& visited,
                                     bool& activeRunningIndicator,
                                     bool& activeCommonState) noexcept {
    try {
        constexpr int kMaxVisualStateDepth = 10;
        constexpr std::size_t kMaxVisualStateNodes = 96;
        if (!node || depth > kMaxVisualStateDepth || visited >= kMaxVisualStateNodes ||
            activeRunningIndicator) {
            return;
        }
        ++visited;
        const auto element = node.try_as<wux::FrameworkElement>();
        if (!element) {
            return;
        }
        const auto groups = wux::VisualStateManager::GetVisualStateGroups(element);
        for (const auto& group : groups) {
            if (!group) {
                continue;
            }
            const wux::VisualState state = group.CurrentState();
            if (!state) {
                continue;
            }
            const winrt::hstring groupName = group.Name();
            const winrt::hstring stateName = state.Name();
            const std::wstring_view groupView(groupName.c_str(), groupName.size());
            const std::wstring_view stateView(stateName.c_str(), stateName.size());
            if (!IsActiveTaskbarVisualState(groupView, stateView)) {
                continue;
            }
            if (EqualsIgnoreCase(groupView, L"RunningIndicatorStates")) {
                activeRunningIndicator = true;
            } else if (EqualsIgnoreCase(groupView, L"CommonStates")) {
                activeCommonState = true;
            }
        }
        if (activeRunningIndicator) {
            return;
        }
        const std::uint32_t childCount = wuxm::VisualTreeHelper::GetChildrenCount(node);
        for (std::uint32_t index = 0; index < childCount; ++index) {
            inspect_visual_states_recursive(wuxm::VisualTreeHelper::GetChild(node, index),
                                            depth + 1,
                                            visited,
                                            activeRunningIndicator,
                                            activeCommonState);
            if (activeRunningIndicator) {
                return;
            }
        }
    } catch (...) {
        // Visual states are optional; ignore inaccessible subtrees.
    }
}

/// Inspects the VisualStateManager groups inside a taskbar app button and
/// records explicit foreground-window signals. RunningIndicatorStates
/// (ActiveRunningIndicator) takes precedence over CommonStates (Active*).
void inspect_button_activity(wux::FrameworkElement const& element,
                             bool& activeRunningIndicator,
                             bool& activeCommonState) noexcept {
    std::size_t visited = 0;
    inspect_visual_states_recursive(element,
                                    0,
                                    visited,
                                    activeRunningIndicator,
                                    activeCommonState);
}

double smooth_toward(double current, double target, double deltaMs, double tauMs) noexcept {
    if (!std::isfinite(deltaMs) || deltaMs <= 0.0 || tauMs <= 0.0) {
        return target;
    }
    const double alpha = 1.0 - std::exp(-deltaMs / tauMs);
    const double next = current + ((target - current) * alpha);
    return std::isfinite(next) ? next : target;
}

double monotonic_milliseconds() noexcept {
    LARGE_INTEGER frequency{};
    LARGE_INTEGER counter{};
    if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0 &&
        QueryPerformanceCounter(&counter)) {
        return (static_cast<double>(counter.QuadPart) * 1000.0) /
               static_cast<double>(frequency.QuadPart);
    }
    return static_cast<double>(GetTickCount64());
}

bool has_visible_leaf_content_recursive(wux::DependencyObject const& node,
                                        int depth,
                                        std::size_t& visited) noexcept {
    try {
        constexpr int kMaxContentDepth = 16;
        constexpr std::size_t kMaxContentNodes = 128;
        if (!node || depth > kMaxContentDepth || visited >= kMaxContentNodes) {
            return false;
        }
        ++visited;
        const auto element = node.try_as<wux::FrameworkElement>();
        if (element && element.Visibility() != wux::Visibility::Visible) {
            return false;
        }
        const std::uint32_t childCount = wuxm::VisualTreeHelper::GetChildrenCount(node);
        if (childCount == 0) {
            if (!element) {
                return false;
            }
            return element.ActualWidth() > 0.0 && element.ActualHeight() > 0.0;
        }
        for (std::uint32_t index = 0; index < childCount; ++index) {
            const wux::DependencyObject child = wuxm::VisualTreeHelper::GetChild(node, index);
            if (has_visible_leaf_content_recursive(child, depth + 1, visited)) {
                return true;
            }
        }
    } catch (...) {
    }
    return false;
}

/// True when the element renders at least one visible leaf with a positive
/// size. Empty tray placeholders (for example the 12 px Show Desktop sliver on
/// Windows 11 24H2 whose text glyphs are 0 px wide) fail this check and are
/// excluded from the measured tray envelope.
bool has_visible_leaf_content(wux::FrameworkElement const& element) noexcept {
    std::size_t visited = 0;
    try {
        return has_visible_leaf_content_recursive(element, 0, visited);
    } catch (...) {
        return false;
    }
}

} // namespace

LiquidGlassRenderer::~LiquidGlassRenderer() {
    restore_all();
}

wuxm::AcrylicBrush LiquidGlassRenderer::MakeMaterialBrush(FillMode mode, double sliderOpacity) {
    const OpticalRecipe recipe = ComputeOpticalRecipe(mode, sliderOpacity);
    const std::uint32_t rgb = LiquidGlassTintRgb(mode);
    const std::uint8_t red = static_cast<std::uint8_t>((rgb >> 16) & 0xFFu);
    const std::uint8_t green = static_cast<std::uint8_t>((rgb >> 8) & 0xFFu);
    const std::uint8_t blue = static_cast<std::uint8_t>(rgb & 0xFFu);

    wuxm::AcrylicBrush brush;
    brush.BackgroundSource(wuxm::AcrylicBackgroundSource::Backdrop);
    brush.TintColor(winrt::Windows::UI::Color{255, red, green, blue});
    brush.TintOpacity(recipe.tintOpacity);
    brush.TintLuminosityOpacity(
        winrt::box_value(recipe.tintLuminosityOpacity).as<wf::IReference<double>>());
    brush.FallbackColor(
        winrt::Windows::UI::Color{ComputeFallbackAlpha(mode, recipe.tintOpacity), red, green, blue});
    return brush;
}

void LiquidGlassRenderer::apply_shape(wuxs::Shape const& shape,
                                      bool stroke,
                                      FillMode mode,
                                      double sliderOpacity,
                                      double specularIntensity,
                                      bool trayCapsule) noexcept {
    try {
        if (!shape) {
            return;
        }
        mode_ = mode;
        sliderOpacity_ = std::clamp(std::isfinite(sliderOpacity) ? sliderOpacity : 0.0, 0.0, 1.0);
        specularIntensity_ =
            std::clamp(std::isfinite(specularIntensity) ? specularIntensity : 1.0, 0.0, 1.0);
        trayCapsuleEnabled_ = trayCapsule;

        GlassShape& entry = ensure_shape(shape, stroke);
        if (!entry.saved) {
            capture_shape(entry);
        }
        entry.stroke = stroke;
        if (entry.stroke) {
            // Inner bevel: nested inside the outer capsule, subtle inverted
            // refraction stroke and vertical fill.
            shape.Fill(make_inner_bevel_fill_brush());
            shape.Stroke(make_inner_bevel_stroke_brush());
            shape.StrokeThickness(kLiquidGlassInnerBevelStrokeThickness);
            shape.IsHitTestVisible(false);
        } else {
            // Outer capsule: ultra-transparent acrylic body plus the organic
            // vertical rim and soft composition elevation.
            shape.Fill(MakeMaterialBrush(mode, sliderOpacity_));
            shape.Stroke(make_specular_brush(mode, specularIntensity_));
            shape.StrokeThickness(kLiquidGlassSpecularStrokeThickness);
            if (!ensure_composition_shadow(shape)) {
                apply_elevation(shape);
            }
            (void)ensure_vibrance_layer(shape);
        }
        update_overlay_styles();
        if (hasLayout_) {
            apply_entry_layout(entry, currentLayout_);
            // Toggling the tray capsule off must hide it immediately instead
            // of waiting for the next layout refresh.
            apply_main_overlays(currentLayout_);
            apply_tray_layout(currentTray_);
        }
    } catch (...) {
        // Never let WinRT/XAML exceptions cross into Explorer.
    }
}

bool LiquidGlassRenderer::refresh_layout(HWND controlWindow,
                                         bool animate,
                                         CapsuleLayout& targetLayout,
                                         PillLayout& targetPill,
                                         bool& hasActivePill,
                                         std::size_t& visibleButtons,
                                         double& minLeft,
                                         double& maxRight,
                                         CapsuleLayout& targetTray,
                                         bool& trayMeasured,
                                         double& trayMinLeft,
                                         double& trayMaxRight) noexcept {
    visibleButtons = 0;
    minLeft = 0.0;
    maxRight = 0.0;
    targetPill = PillLayout{};
    targetTray = CapsuleLayout{};
    hasActivePill = false;
    trayMeasured = false;
    trayMinLeft = 0.0;
    trayMaxRight = 0.0;
    try {
        if (shapes_.empty()) {
            return false;
        }
        if (controlWindow != nullptr) {
            controlWindow_ = controlWindow;
        }

        wuxs::Shape reference{nullptr};
        for (const GlassShape& entry : shapes_) {
            const wuxs::Shape candidate = entry.shape.get();
            if (candidate && !entry.stroke) {
                reference = candidate;
                break;
            }
        }
        if (!reference) {
            for (const GlassShape& entry : shapes_) {
                const wuxs::Shape candidate = entry.shape.get();
                if (candidate) {
                    reference = candidate;
                    break;
                }
            }
        }
        if (!reference) {
            return false;
        }

        const wux::FrameworkElement taskbarFrame = FindMainTaskbarFrame(reference);
        if (!taskbarFrame) {
            return false;
        }
        reassert_artifacts();
        (void)ensure_pointer_hooks(taskbarFrame);
        const double parentWidth = taskbarFrame.ActualWidth();
        const double parentHeight = taskbarFrame.ActualHeight();

        double contentLeft = 0.0;
        double contentRight = 0.0;
        std::size_t buttons = 0;
        bool activeFound = false;
        double activeLeft = 0.0;
        double activeRight = 0.0;
        if (!measure_buttons(taskbarFrame,
                             contentLeft,
                             contentRight,
                             buttons,
                             activeFound,
                             activeLeft,
                             activeRight)) {
            return false;
        }

        const CapsuleLayout layout =
            ComputeCapsuleLayout(parentWidth, parentHeight, contentLeft, contentRight);
        if (layout.width <= 0.0 || layout.height <= 0.0) {
            return false;
        }

        // The tray/clock lives in a parallel branch under the taskbar root on
        // Windows 11 24H2, so it is measured relative to the panel that actually
        // hosts the injected overlays (the BackgroundFill/BackgroundStroke
        // parent) instead of the central TaskbarFrame.
        wux::FrameworkElement trayReference{nullptr};
        if (const wux::DependencyObject referenceParent = wuxm::VisualTreeHelper::GetParent(reference)) {
            trayReference = referenceParent.try_as<wux::FrameworkElement>();
        }
        if (!trayReference) {
            trayReference = taskbarFrame;
        }
        wux::DependencyObject taskbarRoot = FindMainTaskbarRoot(taskbarFrame);
        if (!taskbarRoot) {
            taskbarRoot = taskbarFrame;
        }
        double trayLeft = 0.0;
        double trayRight = 0.0;
        const bool trayFound =
            measure_tray_markers(taskbarRoot, trayReference, trayLeft, trayRight);
        const double trayReferenceWidth = trayReference.ActualWidth();
        const double trayReferenceHeight = trayReference.ActualHeight();
        const double trayParentWidth =
            IsUsableDimension(trayReferenceWidth) ? trayReferenceWidth : parentWidth;
        const double trayParentHeight =
            IsUsableDimension(trayReferenceHeight) ? trayReferenceHeight : parentHeight;

        const bool overlaysReady = ensure_overlays(reference);
        PillLayout pill{};
        if (activeFound && overlaysReady) {
            pill = ComputePillLayout(layout, activeLeft, activeRight);
            if (!IsUsablePill(pill)) {
                pill = PillLayout{};
            }
        }

        CapsuleLayout tray{};
        const bool trayAvailable = overlaysReady && trayCapsuleEnabled_ && trayFound &&
                                   std::isfinite(trayLeft) && std::isfinite(trayRight) &&
                                   trayRight > trayLeft;
        if (trayAvailable) {
            tray = ComputeTrayCapsuleLayout(trayParentWidth, trayParentHeight, trayLeft, trayRight);
        }

        targetLayout = layout;
        targetPill = pill;
        targetTray = tray;
        hasActivePill = IsUsablePill(pill);
        visibleButtons = buttons;
        minLeft = contentLeft;
        maxRight = contentRight;
        trayMeasured = trayFound;
        trayMinLeft = trayFound ? trayLeft : 0.0;
        trayMaxRight = trayFound ? trayRight : 0.0;

        const bool previousPillVisible = pillVisible_;
        const bool pillValid = IsUsablePill(pill);
        const bool trayValid = capsules_usable(tray);
        const bool previousTrayVisible = trayWasUsable_;

        if (!hasLayout_) {
            currentLayout_ = layout;
            targetLayout_ = layout;
            currentPill_ = pill;
            targetPill_ = pill;
            pillSpring_ = MakePillSpringState(pill.left, pill.width);
            pillInitialized_ = pillValid;
            pillVisible_ = pillValid;
            pillSpringActive_ = false;
            pillVisualDirty_ = false;
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
            pillAnimStartLeft_ = pill.left;
            pillAnimFrames_ = 0;
            currentTray_ = tray;
            targetTray_ = tray;
            animationStartTray_ = tray;
            trayWasUsable_ = trayValid;
            hasLayout_ = true;
            animating_ = false;
            apply_layout_to_all(layout);
            apply_tray_layout(tray);
            if (pillValid) {
                // Initial placement is the only visual write outside the tick
                // besides restore.
                apply_pill_layout(pill);
            }
            return true;
        }

        const bool capsuleTargetChanged = !layouts_close(layout, targetLayout_);
        const bool pillTargetChanged =
            (pillValid != previousPillVisible) ||
            (pillValid && previousPillVisible && !pills_close(pill, targetPill_));
        const bool trayTargetChanged =
            (trayValid != previousTrayVisible) ||
            (trayValid && previousTrayVisible && !layouts_close(tray, targetTray_));

        targetLayout_ = layout;
        targetPill_ = pill;
        targetTray_ = tray;

        if (!animate) {
            stop_timer();
            animating_ = false;
            pillSpringActive_ = false;
            pillVisualDirty_ = false;
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
            currentLayout_ = layout;
            currentPill_ = pill;
            pillSpring_ = MakePillSpringState(pill.left, pill.width);
            pillInitialized_ = pillValid;
            pillVisible_ = pillValid;
            pillAnimFrames_ = 0;
            currentTray_ = tray;
            animationStartTray_ = tray;
            trayWasUsable_ = trayValid;
            apply_layout_to_all(layout);
            apply_pill_layout(pill);
            apply_tray_layout(tray);
            return true;
        }

        bool trayAnimationRequested = false;
        if (!trayValid) {
            currentTray_ = CapsuleLayout{};
            animationStartTray_ = CapsuleLayout{};
            trayWasUsable_ = false;
            apply_tray_layout(CapsuleLayout{});
        } else if (!previousTrayVisible) {
            currentTray_ = tray;
            animationStartTray_ = tray;
            trayWasUsable_ = true;
            apply_tray_layout(tray);
        } else {
            trayWasUsable_ = true;
            if (trayTargetChanged) {
                trayAnimationRequested = true;
            }
        }

        // Measurement only updates the pill targets here. Margin/Width are
        // written exclusively by tick_animation(), with the single exception
        // of the very first placement below.
        if (pillValid) {
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
        }
        if (!pillValid) {
            if (pillInitialized_ && pillVisible_) {
                // Explorer briefly clears the active VisualState during
                // foreground/minimize transitions. Keep the pill where it is
                // for a short grace window so it can retarget smoothly instead
                // of blinking and snapping to the new icon.
                pillMissingPending_ = true;
                if (pillMissingSinceMs_ <= 0.0) {
                    pillMissingSinceMs_ = monotonic_milliseconds();
                }
            } else {
                pillMissingPending_ = false;
                pillMissingSinceMs_ = 0.0;
                pillSpringActive_ = false;
                pillSpring_ = PillSpringState{};
                currentPill_ = PillLayout{};
                pillVisible_ = false;
                pillAnimFrames_ = 0;
                if (pillInitialized_ && previousPillVisible) {
                    pillVisualDirty_ = true;
                }
            }
        } else if (!pillInitialized_) {
            // First placement: show under the active icon immediately (never
            // fly in from an unrelated position), then animate later changes.
            pillSpring_ = MakePillSpringState(pill.left, pill.width);
            currentPill_ = pill;
            pillInitialized_ = true;
            pillVisible_ = true;
            pillSpringActive_ = false;
            pillVisualDirty_ = false;
            pillAnimStartLeft_ = pill.left;
            pillAnimFrames_ = 0;
            apply_pill_layout(pill);
        } else if (!previousPillVisible) {
            // Reappearing after being hidden: snap to the active icon on the
            // next tick without flying from the stale position.
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
            pillSpring_ = MakePillSpringState(pill.left, pill.width);
            currentPill_ = pill;
            pillVisible_ = true;
            pillSpringActive_ = false;
            pillAnimFrames_ = 0;
            pillVisualDirty_ = true;
        } else if (pillTargetChanged) {
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
            // Only update the target. Current position and velocity stay
            // untouched so a third app clicked mid-flight redirects smoothly
            // from the intermediate position without restarting.
            SetPillSpringTarget(pillSpring_, pill.left, pill.width);
            pillVisible_ = true;
            if (IsPillSpringSettled(pillSpring_)) {
                SnapPillSpring(pillSpring_);
                pillSpringActive_ = false;
                currentPill_ = pill;
                pillVisualDirty_ = true;
            } else {
                if (!pillSpringActive_) {
                    pillAnimStartLeft_ = pillSpring_.pillCurrentLeft;
                    pillAnimFrames_ = 0;
                }
                pillSpringActive_ = true;
                pillVisualDirty_ = false;
            }
        }

        const bool capsuleNeedsAnimation = capsuleTargetChanged;
        if (capsuleNeedsAnimation || trayAnimationRequested) {
            // Restart the progress-based capsule/tray transition from their
            // current visual values; the pill keeps its independent spring.
            animationStartLayout_ = currentLayout_;
            animationStartTray_ = currentTray_;
            animationStartTick_ = GetTickCount64();
            animating_ = true;
        }

        if (!capsuleNeedsAnimation && !trayAnimationRequested &&
            !pillSpringActive_ && !pillVisualDirty_ && !pillTargetChanged &&
            !pillMissingPending_) {
            return true;
        }

        const bool needsTimer =
            animating_ || pillSpringActive_ || pillVisualDirty_ || pillMissingPending_;
        const HWND timerTarget = controlWindow != nullptr ? controlWindow : controlWindow_;
        if (needsTimer && !start_timer(timerTarget)) {
            // Fail safe: if the timer cannot start, snap to the final layout
            // instead of leaving the pill frozen mid-flight.
            animating_ = false;
            pillSpringActive_ = false;
            pillVisualDirty_ = false;
            pillMissingPending_ = false;
            pillMissingSinceMs_ = 0.0;
            currentLayout_ = layout;
            currentPill_ = pillValid ? pill : PillLayout{};
            pillSpring_ = MakePillSpringState(currentPill_.left, currentPill_.width);
            pillInitialized_ = pillValid;
            pillVisible_ = pillValid;
            pillAnimFrames_ = 0;
            currentTray_ = tray;
            animationStartTray_ = tray;
            trayWasUsable_ = trayValid;
            apply_layout_to_all(layout);
            apply_pill_layout(currentPill_);
            apply_tray_layout(tray);
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool LiquidGlassRenderer::tick_animation() noexcept {
    try {
        const double nowMs = monotonic_milliseconds();
        const double deltaMs = lastTickMs_ > 0.0 && nowMs >= lastTickMs_
            ? nowMs - lastTickMs_
            : kLiquidGlassPillTickMs;
        lastTickMs_ = nowMs;
        const unsigned long long now = GetTickCount64();

        bool running = false;
        if (animating_) {
            const double elapsed = now >= animationStartTick_
                ? static_cast<double>(now - animationStartTick_)
                : 0.0;
            const double raw = elapsed / kLiquidGlassAnimationDurationMs;
            const double progress = raw >= 1.0 ? 1.0 : (raw <= 0.0 ? 0.0 : raw);
            currentLayout_ = InterpolateCapsuleLayout(animationStartLayout_, targetLayout_, progress);
            apply_layout_to_all(currentLayout_);
            if (capsules_usable(targetTray_)) {
                currentTray_ = capsules_usable(animationStartTray_)
                    ? InterpolateCapsuleLayout(animationStartTray_, targetTray_, progress)
                    : targetTray_;
                apply_tray_layout(currentTray_);
            } else {
                currentTray_ = CapsuleLayout{};
                apply_tray_layout(CapsuleLayout{});
            }
            if (progress >= 1.0) {
                currentLayout_ = targetLayout_;
                currentTray_ = targetTray_;
                apply_layout_to_all(currentLayout_);
                apply_tray_layout(currentTray_);
                animating_ = false;
            } else {
                running = true;
            }
        }

        if (pillMissingPending_) {
            const double missingMs = nowMs - pillMissingSinceMs_;
            if (!std::isfinite(missingMs) || missingMs >= kLiquidGlassPillMissingGraceMs) {
                pillMissingPending_ = false;
                pillMissingSinceMs_ = 0.0;
                pillSpringActive_ = false;
                pillSpring_ = PillSpringState{};
                currentPill_ = PillLayout{};
                pillVisible_ = false;
                pillAnimFrames_ = 0;
                pillVisualDirty_ = true;
            } else {
                running = true;
            }
        }

        if (pillSpringActive_) {
            if (!pillInitialized_ || !IsUsablePill(targetPill_)) {
                pillSpringActive_ = false;
            } else {
                const bool stillMoving = AdvancePillSpring(pillSpring_, deltaMs);
                ++pillAnimFrames_;
                if (stillMoving) {
                    currentPill_ = ComposePillSpringLayout(targetPill_, pillSpring_);
                    apply_pill_layout(currentPill_);
                    pillVisible_ = true;
                    running = true;
                } else {
                    pillSpringActive_ = false;
                    currentPill_ = targetPill_;
                    pillVisible_ = true;
                    apply_pill_layout(currentPill_);
                    write_log(L"PillAnim %.1f -> %.1f (frames=%d)",
                              pillAnimStartLeft_,
                              targetPill_.left,
                              pillAnimFrames_);
                }
            }
        } else if (pillVisualDirty_) {
            pillVisualDirty_ = false;
            if (pillVisible_ && IsUsablePill(currentPill_)) {
                apply_pill_layout(currentPill_);
            } else {
                apply_pill_layout(PillLayout{});
            }
        }

        const bool pointerRunning = update_pointer_smoothing(deltaMs);
        const bool hoverRunning = update_hover_smoothing(deltaMs);
        if (!running && !pointerRunning && !hoverRunning) {
            stop_timer();
            return false;
        }
        return true;
    } catch (...) {
        animating_ = false;
        pillSpringActive_ = false;
        stop_timer();
        return false;
    }
}

void LiquidGlassRenderer::forget_shape(wuxs::Shape const& shape) noexcept {
    try {
        bool wasReference = false;
        bool removed = false;
        for (auto it = shapes_.begin(); it != shapes_.end(); ++it) {
            const wuxs::Shape existing = it->shape.get();
            if (existing && existing == shape) {
                wasReference = !it->stroke;
                restore_shape(*it);
                shapes_.erase(it);
                removed = true;
                break;
            }
        }
        if (!removed) {
            return;
        }
        if (wasReference) {
            stop_timer();
            remove_overlays();
            remove_composition_shadow();
            remove_vibrance_layer();
            restore_artifacts();
            release_button_hover();
            hasLayout_ = false;
            animating_ = false;
            reset_pill_tracking();
            currentLayout_ = CapsuleLayout{};
            targetLayout_ = CapsuleLayout{};
            animationStartLayout_ = CapsuleLayout{};
            currentTray_ = CapsuleLayout{};
            targetTray_ = CapsuleLayout{};
            animationStartTray_ = CapsuleLayout{};
            trayWasUsable_ = false;
        }
        if (shapes_.empty()) {
            stop_timer();
            release_pointer_hooks();
            remove_overlays();
            remove_composition_shadow();
            remove_vibrance_layer();
            restore_artifacts();
            release_button_hover();
            hasLayout_ = false;
            animating_ = false;
            reset_pill_tracking();
            currentLayout_ = CapsuleLayout{};
            targetLayout_ = CapsuleLayout{};
            animationStartLayout_ = CapsuleLayout{};
            currentTray_ = CapsuleLayout{};
            targetTray_ = CapsuleLayout{};
            animationStartTray_ = CapsuleLayout{};
            trayWasUsable_ = false;
            mode_ = FillMode::Default;
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::restore_all() noexcept {
    stop_timer();
    animating_ = false;
    reset_pill_tracking();
    release_pointer_hooks();
    release_button_hover();
    restore_artifacts();
    remove_composition_shadow();
    remove_vibrance_layer();
    for (GlassShape& entry : shapes_) {
        restore_shape(entry);
    }
    shapes_.clear();
    remove_overlays();
    hasLayout_ = false;
    trayWasUsable_ = false;
    currentLayout_ = CapsuleLayout{};
    targetLayout_ = CapsuleLayout{};
    animationStartLayout_ = CapsuleLayout{};
    currentTray_ = CapsuleLayout{};
    targetTray_ = CapsuleLayout{};
    animationStartTray_ = CapsuleLayout{};
    pointerFocus_ = 0.5;
    pointerTargetFocus_ = 0.5;
    pointerY_ = 0.5;
    pointerTargetY_ = 0.5;
    pointerOpacity_ = 0.0;
    pointerTargetOpacity_ = 0.0;
    pointerActive_ = false;
    hoverOpacity_ = 0.0;
    hoverTargetOpacity_ = 0.0;
    hoverVisible_ = false;
    hoverLayout_ = PillLayout{};
    specularIntensity_ = 1.0;
    trayCapsuleEnabled_ = true;
    mode_ = FillMode::Default;
}

LiquidGlassRenderer::GlassShape& LiquidGlassRenderer::ensure_shape(wuxs::Shape const& shape, bool stroke) {
    for (GlassShape& entry : shapes_) {
        const wuxs::Shape existing = entry.shape.get();
        if (existing && existing == shape) {
            return entry;
        }
    }
    GlassShape entry{};
    entry.shape = winrt::make_weak(shape);
    entry.stroke = stroke;
    shapes_.push_back(std::move(entry));
    return shapes_.back();
}

void LiquidGlassRenderer::capture_shape(GlassShape& entry) {
    const wuxs::Shape shape = entry.shape.get();
    if (!shape) {
        return;
    }
    entry.savedFill = shape.ReadLocalValue(wuxs::Shape::FillProperty());
    entry.savedStroke = shape.ReadLocalValue(wuxs::Shape::StrokeProperty());
    entry.savedStrokeThickness = shape.ReadLocalValue(wuxs::Shape::StrokeThicknessProperty());
    entry.savedShadow = shape.ReadLocalValue(wux::UIElement::ShadowProperty());
    entry.savedIsHitTestVisible = shape.ReadLocalValue(wux::UIElement::IsHitTestVisibleProperty());
    entry.savedTranslation = shape.Translation();
    entry.savedWidth = shape.ReadLocalValue(wux::FrameworkElement::WidthProperty());
    entry.savedHeight = shape.ReadLocalValue(wux::FrameworkElement::HeightProperty());
    entry.savedMargin = shape.ReadLocalValue(wux::FrameworkElement::MarginProperty());
    entry.savedHorizontalAlignment =
        shape.ReadLocalValue(wux::FrameworkElement::HorizontalAlignmentProperty());
    entry.savedVerticalAlignment =
        shape.ReadLocalValue(wux::FrameworkElement::VerticalAlignmentProperty());
    if (shape.try_as<wuxs::Rectangle>()) {
        entry.rectangle = true;
        entry.savedRadiusX = shape.ReadLocalValue(wuxs::Rectangle::RadiusXProperty());
        entry.savedRadiusY = shape.ReadLocalValue(wuxs::Rectangle::RadiusYProperty());
    } else {
        entry.rectangle = false;
    }
    entry.saved = true;
}

void LiquidGlassRenderer::restore_shape(GlassShape& entry) noexcept {
    try {
        const wuxs::Shape shape = entry.shape.get();
        if (entry.saved && shape) {
            restore_local(shape, wuxs::Shape::FillProperty(), entry.savedFill);
            restore_local(shape, wuxs::Shape::StrokeProperty(), entry.savedStroke);
            restore_local(shape, wuxs::Shape::StrokeThicknessProperty(), entry.savedStrokeThickness);
            restore_local(shape, wux::UIElement::ShadowProperty(), entry.savedShadow);
            restore_local(shape,
                          wux::UIElement::IsHitTestVisibleProperty(),
                          entry.savedIsHitTestVisible);
            shape.Translation(entry.savedTranslation);
            restore_local(shape, wux::FrameworkElement::WidthProperty(), entry.savedWidth);
            restore_local(shape, wux::FrameworkElement::HeightProperty(), entry.savedHeight);
            restore_local(shape, wux::FrameworkElement::MarginProperty(), entry.savedMargin);
            restore_local(shape,
                          wux::FrameworkElement::HorizontalAlignmentProperty(),
                          entry.savedHorizontalAlignment);
            restore_local(shape,
                          wux::FrameworkElement::VerticalAlignmentProperty(),
                          entry.savedVerticalAlignment);
            if (entry.rectangle) {
                restore_local(shape, wuxs::Rectangle::RadiusXProperty(), entry.savedRadiusX);
                restore_local(shape, wuxs::Rectangle::RadiusYProperty(), entry.savedRadiusY);
            }
        }
    } catch (...) {
        // Restore is a noexcept boundary.
    }
    entry.saved = false;
    entry.savedFill = nullptr;
    entry.savedStroke = nullptr;
    entry.savedStrokeThickness = nullptr;
    entry.savedShadow = nullptr;
    entry.savedIsHitTestVisible = nullptr;
    entry.savedTranslation = wfn::float3{0.0f, 0.0f, 0.0f};
    entry.savedWidth = nullptr;
    entry.savedHeight = nullptr;
    entry.savedMargin = nullptr;
    entry.savedHorizontalAlignment = nullptr;
    entry.savedVerticalAlignment = nullptr;
    entry.savedRadiusX = nullptr;
    entry.savedRadiusY = nullptr;
}

void LiquidGlassRenderer::apply_entry_layout(GlassShape& entry, const CapsuleLayout& outerLayout) noexcept {
    try {
        const wuxs::Shape shape = entry.shape.get();
        if (!shape) {
            return;
        }
        // BackgroundStroke is the inner bevel: Width - 3.6, Height - 3.6,
        // Margin +1.8 px and Radius = (Height - 3.6) / 2.
        const CapsuleLayout layout = entry.stroke ? ComputeInnerBevelLayout(outerLayout) : outerLayout;
        if (layout.width <= 0.0 || layout.height <= 0.0) {
            return;
        }
        shape.Width(layout.width);
        shape.Height(layout.height);
        shape.HorizontalAlignment(wux::HorizontalAlignment::Left);
        shape.VerticalAlignment(wux::VerticalAlignment::Top);
        shape.Margin(wux::Thickness{static_cast<float>(layout.left),
                                    static_cast<float>(layout.top),
                                    0.0f,
                                    static_cast<float>(layout.bottom)});
        if (entry.rectangle) {
            if (const auto rectangle = shape.try_as<wuxs::Rectangle>()) {
                rectangle.RadiusX(layout.radius);
                rectangle.RadiusY(layout.radius);
            }
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::apply_layout_to_all(const CapsuleLayout& layout) noexcept {
    for (GlassShape& entry : shapes_) {
        apply_entry_layout(entry, layout);
    }
    if (compositionShadowActive_) {
        update_composition_shadow(layout);
    }
    if (vibranceActive_) {
        update_vibrance_layer(layout);
    }
    apply_main_overlays(layout);
}

bool LiquidGlassRenderer::ensure_overlays(wuxs::Shape const& reference) noexcept {
    try {
        if (!reference) {
            return false;
        }
        const wux::DependencyObject parentObject = wuxm::VisualTreeHelper::GetParent(reference);
        const auto panel = parentObject ? parentObject.try_as<wuxc::Panel>() : nullptr;
        if (!panel) {
            remove_overlays();
            return false;
        }
        if (overlaysReady_) {
            const wuxc::Panel existingParent = overlayParent_.get();
            if (existingParent && existingParent == panel) {
                return true;
            }
        }
        remove_overlays();

        const auto children = panel.Children();
        const std::uint32_t childCount = children.Size();
        std::uint32_t insertIndex = 0;
        bool foundAnchor = false;
        for (std::uint32_t index = 0; index < childCount; ++index) {
            const wux::UIElement child = children.GetAt(index);
            for (const GlassShape& entry : shapes_) {
                const wuxs::Shape tracked = entry.shape.get();
                if (tracked && child == tracked) {
                    insertIndex = index + 1;
                    foundAnchor = true;
                }
            }
        }
        if (!foundAnchor || insertIndex > children.Size()) {
            // Fail closed: without a known background shape to anchor the
            // z-order, do not inject elements into Explorer's panel.
            return false;
        }

        overlayParent_ = winrt::make_weak(panel);
        overlaysInCanvas_ = panel.try_as<wuxc::Canvas>() != nullptr;

        lens_ = make_overlay_rectangle();
        pointer_ = make_overlay_rectangle();
        pointerBrush_ = make_pointer_brush();
        pointer_.Fill(pointerBrush_);
        depthGlow_ = make_overlay_rectangle();
        depthBrush_ = make_depth_brush();
        depthGlow_.Fill(depthBrush_);
        refractionLeft_ = make_overlay_rectangle();
        refractionLeftBrush_ = make_refraction_brush();
        refractionLeft_.Fill(refractionLeftBrush_);
        refractionRight_ = make_overlay_rectangle();
        refractionRightBrush_ = make_refraction_brush();
        refractionRight_.Fill(refractionRightBrush_);
        capsuleGlintUpperLeft_ = make_overlay_rectangle();
        capsuleGlintLowerRight_ = make_overlay_rectangle();
        trayOuter_ = make_overlay_rectangle();
        trayBevel_ = make_overlay_rectangle();
        trayLens_ = make_overlay_rectangle();
        trayRefractionLeft_ = make_overlay_rectangle();
        trayRefractionLeftBrush_ = make_refraction_brush();
        trayRefractionLeft_.Fill(trayRefractionLeftBrush_);
        trayRefractionRight_ = make_overlay_rectangle();
        trayRefractionRightBrush_ = make_refraction_brush();
        trayRefractionRight_.Fill(trayRefractionRightBrush_);
        trayGlintUpperLeft_ = make_overlay_rectangle();
        trayGlintLowerRight_ = make_overlay_rectangle();
        hoverHighlight_ = make_overlay_rectangle();
        pill_ = make_overlay_rectangle();
        pillHighlight_ = make_overlay_rectangle();
        pillGlintUpperLeft_ = make_overlay_rectangle();
        pillGlintLowerRight_ = make_overlay_rectangle();
        apply_elevation(trayOuter_);

        auto insert_overlay = [&](wuxs::Rectangle const& rectangle) -> bool {
            if (!rectangle || insertIndex > children.Size()) {
                return false;
            }
            const wux::UIElement element = rectangle;
            children.InsertAt(insertIndex, element);
            ++insertIndex;
            return true;
        };
        const wuxs::Rectangle ordered[] = {
            lens_,
            refractionLeft_,
            refractionRight_,
            depthGlow_,
            pointer_,
            capsuleGlintUpperLeft_,
            capsuleGlintLowerRight_,
            trayOuter_,
            trayBevel_,
            trayLens_,
            trayRefractionLeft_,
            trayRefractionRight_,
            trayGlintUpperLeft_,
            trayGlintLowerRight_,
            hoverHighlight_,
            pill_,
            pillHighlight_,
            pillGlintUpperLeft_,
            pillGlintLowerRight_,
        };
        for (const wuxs::Rectangle& rectangle : ordered) {
            if (!insert_overlay(rectangle)) {
                remove_overlays();
                return false;
            }
        }

        overlaysReady_ = true;
        update_overlay_styles();
        if (hasLayout_) {
            apply_main_overlays(currentLayout_);
            apply_tray_layout(currentTray_);
            if (pillInitialized_) {
                pillVisualDirty_ = true;
            }
        }
        apply_hover_layout(hoverLayout_);
        return true;
    } catch (...) {
        remove_overlays();
        return false;
    }
}

void LiquidGlassRenderer::remove_overlays() noexcept {
    try {
        const wuxc::Panel panel = overlayParent_.get();
        if (panel) {
            const auto children = panel.Children();
            for (const wuxs::Rectangle* rectangle :
                 {&lens_, &pointer_, &depthGlow_, &refractionLeft_, &refractionRight_,
                  &capsuleGlintUpperLeft_, &capsuleGlintLowerRight_, &trayOuter_, &trayBevel_,
                  &trayLens_, &trayRefractionLeft_, &trayRefractionRight_, &trayGlintUpperLeft_,
                  &trayGlintLowerRight_, &hoverHighlight_, &pill_, &pillHighlight_,
                  &pillGlintUpperLeft_, &pillGlintLowerRight_}) {
                if (*rectangle) {
                    const wux::UIElement element = *rectangle;
                    uint32_t index = 0;
                    if (children.IndexOf(element, index)) {
                        children.RemoveAt(index);
                    }
                }
            }
        }
    } catch (...) {
    }
    lens_ = nullptr;
    pointer_ = nullptr;
    depthGlow_ = nullptr;
    refractionLeft_ = nullptr;
    refractionRight_ = nullptr;
    capsuleGlintUpperLeft_ = nullptr;
    capsuleGlintLowerRight_ = nullptr;
    pill_ = nullptr;
    pillHighlight_ = nullptr;
    pillGlintUpperLeft_ = nullptr;
    pillGlintLowerRight_ = nullptr;
    hoverHighlight_ = nullptr;
    trayOuter_ = nullptr;
    trayBevel_ = nullptr;
    trayLens_ = nullptr;
    trayRefractionLeft_ = nullptr;
    trayRefractionRight_ = nullptr;
    trayGlintUpperLeft_ = nullptr;
    trayGlintLowerRight_ = nullptr;
    pointerBrush_ = nullptr;
    depthBrush_ = nullptr;
    refractionLeftBrush_ = nullptr;
    refractionRightBrush_ = nullptr;
    trayRefractionLeftBrush_ = nullptr;
    trayRefractionRightBrush_ = nullptr;
    overlayParent_ = {};
    overlaysInCanvas_ = false;
    overlaysReady_ = false;
    hoverOpacity_ = 0.0;
    hoverTargetOpacity_ = 0.0;
    hoverVisible_ = false;
    hoverLayout_ = PillLayout{};
    pointerOpacity_ = 0.0;
    pointerTargetOpacity_ = 0.0;
    pointerTargetY_ = 0.5;
    pointerY_ = 0.5;
    pointerActive_ = false;
}

void LiquidGlassRenderer::update_overlay_styles() noexcept {
    try {
        if (!overlaysReady_) {
            return;
        }
        if (lens_) {
            lens_.Fill(make_convex_lens_brush(specularIntensity_));
        }
        if (trayOuter_) {
            trayOuter_.Fill(MakeMaterialBrush(mode_, sliderOpacity_));
            trayOuter_.Stroke(make_specular_brush(mode_, specularIntensity_));
            trayOuter_.StrokeThickness(kLiquidGlassSpecularStrokeThickness);
        }
        if (trayBevel_) {
            trayBevel_.Fill(make_inner_bevel_fill_brush());
            trayBevel_.Stroke(make_inner_bevel_stroke_brush());
            trayBevel_.StrokeThickness(kLiquidGlassInnerBevelStrokeThickness);
        }
        if (trayLens_) {
            trayLens_.Fill(make_convex_lens_brush(specularIntensity_));
        }
        if (pill_) {
            pill_.Fill(make_solid_brush(LiquidGlassPillFillArgb(mode_)));
            pill_.Stroke(make_pill_stroke_brush());
            pill_.StrokeThickness(kLiquidGlassPillStrokeThickness);
        }
        if (pillHighlight_) {
            pillHighlight_.Fill(make_pill_highlight_brush());
        }
        if (hoverHighlight_) {
            hoverHighlight_.Fill(make_solid_brush(LiquidGlassHoverFillArgb(mode_)));
        }
        if (capsuleGlintUpperLeft_) {
            capsuleGlintUpperLeft_.Fill(make_glint_brush(true, specularIntensity_));
        }
        if (capsuleGlintLowerRight_) {
            capsuleGlintLowerRight_.Fill(make_glint_brush(false, specularIntensity_));
        }
        if (trayGlintUpperLeft_) {
            trayGlintUpperLeft_.Fill(make_glint_brush(true, specularIntensity_));
        }
        if (trayGlintLowerRight_) {
            trayGlintLowerRight_.Fill(make_glint_brush(false, specularIntensity_));
        }
        if (pillGlintUpperLeft_) {
            pillGlintUpperLeft_.Fill(make_glint_brush(true, specularIntensity_));
        }
        if (pillGlintLowerRight_) {
            pillGlintLowerRight_.Fill(make_glint_brush(false, specularIntensity_));
        }
        if (pointer_) {
            pointer_.Fill(pointerBrush_);
        }
        if (depthGlow_) {
            depthGlow_.Fill(depthBrush_);
        }
        update_vibrance_colors();
        update_pointer_brush();
    } catch (...) {
    }
}

void LiquidGlassRenderer::apply_main_overlays(const CapsuleLayout& layout) noexcept {
    try {
        if (!overlaysReady_) {
            return;
        }
        const CapsuleLayout inner = ComputeInnerBevelLayout(layout);
        if (lens_) {
            if (capsules_usable(inner)) {
                apply_rounded_geometry(lens_, inner.left, inner.top, inner.width, inner.height, inner.radius, overlaysInCanvas_);
                lens_.Visibility(wux::Visibility::Visible);
            } else {
                lens_.Visibility(wux::Visibility::Collapsed);
            }
        }
        const bool innerUsable = capsules_usable(inner);
        for (wuxs::Rectangle const* refraction : {&refractionLeft_, &refractionRight_}) {
            if (!*refraction) {
                continue;
            }
            if (innerUsable && specularIntensity_ > 0.0) {
                apply_rounded_geometry(*refraction,
                                       inner.left,
                                       inner.top,
                                       inner.width,
                                       inner.height,
                                       inner.radius,
                                       overlaysInCanvas_);
                (*refraction).Visibility(wux::Visibility::Visible);
            } else {
                (*refraction).Visibility(wux::Visibility::Collapsed);
            }
        }
        if (innerUsable) {
            update_refraction_brush(refractionLeftBrush_,
                                    mode_,
                                    false,
                                    specularIntensity_,
                                    inner.width);
            update_refraction_brush(refractionRightBrush_,
                                    mode_,
                                    true,
                                    specularIntensity_,
                                    inner.width);
        }
        if (depthGlow_) {
            if (innerUsable) {
                apply_rounded_geometry(depthGlow_, inner.left, inner.top, inner.width, inner.height, inner.radius, overlaysInCanvas_);
            } else {
                depthGlow_.Visibility(wux::Visibility::Collapsed);
            }
        }
        if (pointer_) {
            if (innerUsable) {
                apply_rounded_geometry(pointer_, inner.left, inner.top, inner.width, inner.height, inner.radius, overlaysInCanvas_);
                pointer_.Visibility(pointerOpacity_ > 0.004 ? wux::Visibility::Visible : wux::Visibility::Collapsed);
            } else {
                pointer_.Visibility(wux::Visibility::Collapsed);
            }
        }
        apply_glint(capsuleGlintUpperLeft_,
                    ComputeCapsuleGlintAnchor(layout, false),
                    kLiquidGlassGlintLength,
                    kLiquidGlassGlintThickness,
                    overlaysInCanvas_);
        apply_glint(capsuleGlintLowerRight_,
                    ComputeCapsuleGlintAnchor(layout, true),
                    kLiquidGlassGlintLength,
                    kLiquidGlassGlintThickness,
                    overlaysInCanvas_);
    } catch (...) {
    }
}

void LiquidGlassRenderer::apply_tray_layout(const CapsuleLayout& layout) noexcept {
    try {
        if (!overlaysReady_) {
            return;
        }
        if (!trayCapsuleEnabled_ || !capsules_usable(layout)) {
            for (wuxs::Rectangle const* rectangle :
                 {&trayOuter_, &trayBevel_, &trayLens_, &trayRefractionLeft_,
                  &trayRefractionRight_, &trayGlintUpperLeft_, &trayGlintLowerRight_}) {
                if (*rectangle) {
                    (*rectangle).Visibility(wux::Visibility::Collapsed);
                }
            }
            return;
        }
        if (trayOuter_) {
            apply_rounded_geometry(trayOuter_, layout.left, layout.top, layout.width, layout.height, layout.radius, overlaysInCanvas_);
            trayOuter_.Visibility(wux::Visibility::Visible);
        }
        const CapsuleLayout inner = ComputeInnerBevelLayout(layout);
        if (capsules_usable(inner)) {
            if (trayBevel_) {
                apply_rounded_geometry(trayBevel_, inner.left, inner.top, inner.width, inner.height, inner.radius, overlaysInCanvas_);
                trayBevel_.Visibility(wux::Visibility::Visible);
            }
            if (trayLens_) {
                apply_rounded_geometry(trayLens_, inner.left, inner.top, inner.width, inner.height, inner.radius, overlaysInCanvas_);
                trayLens_.Visibility(wux::Visibility::Visible);
            }
            update_refraction_brush(trayRefractionLeftBrush_,
                                    mode_,
                                    false,
                                    specularIntensity_,
                                    inner.width);
            update_refraction_brush(trayRefractionRightBrush_,
                                    mode_,
                                    true,
                                    specularIntensity_,
                                    inner.width);
            for (wuxs::Rectangle const* refraction :
                 {&trayRefractionLeft_, &trayRefractionRight_}) {
                if (!*refraction) {
                    continue;
                }
                if (specularIntensity_ > 0.0) {
                    apply_rounded_geometry(*refraction,
                                           inner.left,
                                           inner.top,
                                           inner.width,
                                           inner.height,
                                           inner.radius,
                                           overlaysInCanvas_);
                    (*refraction).Visibility(wux::Visibility::Visible);
                } else {
                    (*refraction).Visibility(wux::Visibility::Collapsed);
                }
            }
        } else {
            for (wuxs::Rectangle const* rectangle :
                 {&trayBevel_, &trayLens_, &trayRefractionLeft_, &trayRefractionRight_}) {
                if (*rectangle) {
                    (*rectangle).Visibility(wux::Visibility::Collapsed);
                }
            }
        }
        apply_glint(trayGlintUpperLeft_,
                    ComputeCapsuleGlintAnchor(layout, false),
                    kLiquidGlassTrayGlintLength,
                    kLiquidGlassGlintThickness,
                    overlaysInCanvas_);
        apply_glint(trayGlintLowerRight_,
                    ComputeCapsuleGlintAnchor(layout, true),
                    kLiquidGlassTrayGlintLength,
                    kLiquidGlassGlintThickness,
                    overlaysInCanvas_);
    } catch (...) {
    }
}

void LiquidGlassRenderer::apply_pill_layout(const PillLayout& layout) noexcept {
    try {
        if (!pill_) {
            return;
        }
        if (!IsUsablePill(layout)) {
            pill_.Visibility(wux::Visibility::Collapsed);
            for (wuxs::Rectangle const* rectangle :
                 {&pillHighlight_, &pillGlintUpperLeft_, &pillGlintLowerRight_}) {
                if (*rectangle) {
                    (*rectangle).Visibility(wux::Visibility::Collapsed);
                }
            }
            return;
        }
        apply_rounded_geometry(pill_, layout.left, layout.top, layout.width, layout.height, layout.radius, overlaysInCanvas_);
        pill_.Visibility(wux::Visibility::Visible);
        if (pillHighlight_) {
            const PillLayout glow = ComputePillHighlightLayout(layout);
            if (IsUsablePill(glow)) {
                apply_rounded_geometry(pillHighlight_,
                                       glow.left,
                                       glow.top,
                                       glow.width,
                                       glow.height,
                                       glow.radius,
                                       overlaysInCanvas_);
                pillHighlight_.Visibility(wux::Visibility::Visible);
            } else {
                pillHighlight_.Visibility(wux::Visibility::Collapsed);
            }
        }
        apply_glint(pillGlintUpperLeft_,
                    ComputePillGlintAnchor(layout, false),
                    kLiquidGlassPillGlintLength,
                    kLiquidGlassPillGlintThickness,
                    overlaysInCanvas_);
        apply_glint(pillGlintLowerRight_,
                    ComputePillGlintAnchor(layout, true),
                    kLiquidGlassPillGlintLength,
                    kLiquidGlassPillGlintThickness,
                    overlaysInCanvas_);
    } catch (...) {
    }
}

void LiquidGlassRenderer::apply_hover_layout(const PillLayout& layout) noexcept {
    try {
        if (!hoverHighlight_) {
            return;
        }
        if (!IsUsablePill(layout)) {
            hoverHighlight_.Visibility(wux::Visibility::Collapsed);
            return;
        }
        apply_rounded_geometry(hoverHighlight_, layout.left, layout.top, layout.width, layout.height, layout.radius, overlaysInCanvas_);
        hoverHighlight_.Opacity(hoverOpacity_);
        hoverHighlight_.Visibility(
            (hoverOpacity_ > 0.004 || hoverTargetOpacity_ > 0.0) ? wux::Visibility::Visible
                                                                 : wux::Visibility::Collapsed);
    } catch (...) {
    }
}

void LiquidGlassRenderer::update_pointer_brush() noexcept {
    try {
        if (!pointer_ || !pointerBrush_) {
            return;
        }
        const double focus = std::clamp(std::isfinite(pointerFocus_) ? pointerFocus_ : 0.5, 0.0, 1.0);
        pointerBrush_.StartPoint(wf::Point{static_cast<float>(focus - kPointerHalfWidth), 0.5f});
        pointerBrush_.EndPoint(wf::Point{static_cast<float>(focus + kPointerHalfWidth), 0.5f});
        const double peak =
            static_cast<double>(kLiquidGlassPointerHighlightPeakAlpha) / 255.0;
        const double alpha = peak * ClampUnit(specularIntensity_) * ClampUnit(pointerOpacity_);
        const auto alphaByte = static_cast<std::uint8_t>((alpha * 255.0) + 0.5);
        const std::uint32_t peakArgb = (static_cast<std::uint32_t>(alphaByte) << 24) | 0x00FFFFFFu;
        const auto stops = pointerBrush_.GradientStops();
        if (stops.Size() >= 3) {
            stops.GetAt(0).Color(color_from_argb(0x00FFFFFFu));
            stops.GetAt(1).Color(color_from_argb(peakArgb));
            stops.GetAt(2).Color(color_from_argb(0x00FFFFFFu));
        }
        pointer_.Visibility(pointerOpacity_ > 0.004 && specularIntensity_ > 0.0
                                ? wux::Visibility::Visible
                                : wux::Visibility::Collapsed);

        if (depthGlow_ && depthBrush_) {
            const double verticalY = std::clamp(std::isfinite(pointerY_) ? pointerY_ : 0.5, 0.0, 1.0);
            const double half = kLiquidGlassDepthGlowHalfWidth;
            depthBrush_.StartPoint(wf::Point{static_cast<float>(focus - half), 0.5f});
            depthBrush_.EndPoint(wf::Point{static_cast<float>(focus + half), 0.5f});
            const double depthPeak =
                (static_cast<double>(kLiquidGlassDepthGlowPeakAlpha) / 255.0) *
                ClampUnit(specularIntensity_) * ClampUnit(pointerOpacity_) *
                DepthGlowVerticalAttenuation(verticalY);
            const auto depthByte = static_cast<std::uint8_t>(
                std::clamp((depthPeak * 255.0) + 0.5, 0.0, 255.0));
            const std::uint32_t depthArgb = (static_cast<std::uint32_t>(depthByte) << 24) | 0x00FFFFFFu;
            const auto depthStops = depthBrush_.GradientStops();
            if (depthStops.Size() >= 3) {
                depthStops.GetAt(0).Color(color_from_argb(0x00FFFFFFu));
                depthStops.GetAt(1).Color(color_from_argb(depthArgb));
                depthStops.GetAt(2).Color(color_from_argb(0x00FFFFFFu));
            }
            const bool depthVisible = pointerOpacity_ > 0.004 && specularIntensity_ > 0.0 &&
                                      depthByte > 0u && capsules_usable(currentLayout_);
            depthGlow_.Visibility(depthVisible ? wux::Visibility::Visible : wux::Visibility::Collapsed);
        }
    } catch (...) {
    }
}

bool LiquidGlassRenderer::ensure_composition_shadow(wuxs::Shape const& shape) noexcept {
    try {
        if (!shape) {
            return false;
        }
        if (compositionShadowActive_) {
            const wuxs::Shape existing = shadowAnchor_.get();
            if (existing && existing == shape) {
                return true;
            }
        }
        remove_composition_shadow();
        const wuc::Visual visual = wuxh::ElementCompositionPreview::GetElementVisual(shape);
        if (!visual) {
            return false;
        }
        const wuc::Compositor compositor = visual.Compositor();
        if (!compositor) {
            return false;
        }
        const wuc::DropShadow drop = compositor.CreateDropShadow();
        if (!drop) {
            return false;
        }
        drop.BlurRadius(kLiquidGlassShadowBlurRadius);
        drop.Offset(wfn::float3{0.0f, kLiquidGlassShadowOffsetY, 0.0f});
        drop.Opacity(kLiquidGlassShadowOpacity);
        drop.Color(winrt::Windows::UI::Color{255, 0, 0, 0});

        const wuc::SpriteVisual sprite = compositor.CreateSpriteVisual();
        if (!sprite) {
            return false;
        }
        sprite.Shadow(drop);
        const wuc::ContainerVisual parent = visual.Parent();
        if (!parent) {
            return false;
        }
        parent.Children().InsertBelow(sprite, visual);

        // The composition shadow replaces any guarded ThemeShadow fallback
        // applied earlier; restore_shape() still restores the saved local values.
        try {
            shape.Shadow(nullptr);
            shape.Translation(wfn::float3{0.0f, 0.0f, 0.0f});
        } catch (...) {
        }
        shadowVisual_ = sprite;
        dropShadow_ = drop;
        shadowParent_ = parent;
        shadowAnchor_ = winrt::make_weak(shape);
        compositionShadowActive_ = true;
        if (hasLayout_) {
            update_composition_shadow(currentLayout_);
        }
        return true;
    } catch (...) {
        remove_composition_shadow();
        return false;
    }
}

void LiquidGlassRenderer::update_composition_shadow(const CapsuleLayout& layout) noexcept {
    try {
        if (!compositionShadowActive_ || !shadowVisual_) {
            return;
        }
        if (!capsules_usable(layout)) {
            shadowVisual_.Size(wfn::float2{0.0f, 0.0f});
            return;
        }
        shadowVisual_.Offset(wfn::float3{static_cast<float>(layout.left),
                                         static_cast<float>(layout.top),
                                         0.0f});
        shadowVisual_.Size(wfn::float2{static_cast<float>(layout.width),
                                       static_cast<float>(layout.height)});
    } catch (...) {
    }
}

void LiquidGlassRenderer::remove_composition_shadow() noexcept {
    try {
        if (shadowParent_ && shadowVisual_) {
            shadowParent_.Children().Remove(shadowVisual_);
        }
    } catch (...) {
    }
    shadowVisual_ = nullptr;
    dropShadow_ = nullptr;
    shadowParent_ = nullptr;
    shadowAnchor_ = {};
    compositionShadowActive_ = false;
}

bool LiquidGlassRenderer::ensure_vibrance_layer(wuxs::Shape const& shape) noexcept {
    try {
        if (!shape || !IsLiquidGlassMode(mode_)) {
            return false;
        }
        if (vibranceActive_) {
            const wuxs::Shape existing = vibranceAnchor_.get();
            if (existing && existing == shape) {
                update_vibrance_colors();
                return true;
            }
        }
        remove_vibrance_layer();
        const wuc::Visual visual = wuxh::ElementCompositionPreview::GetElementVisual(shape);
        if (!visual) {
            return false;
        }
        const wuc::Compositor compositor = visual.Compositor();
        if (!compositor) {
            return false;
        }
        wuc::CompositionLinearGradientBrush brush = compositor.CreateLinearGradientBrush();
        if (!brush) {
            return false;
        }
        brush.StartPoint(wfn::float2{0.0f, 0.0f});
        brush.EndPoint(wfn::float2{1.0f, 1.0f});
        const auto stops = brush.ColorStops();
        for (std::size_t index = 0; index < kLiquidGlassVibranceStopCount; ++index) {
            stops.Append(compositor.CreateColorGradientStop(
                static_cast<float>(kLiquidGlassVibranceStopOffsets[index]),
                color_from_argb(LiquidGlassVibranceArgb(mode_, index, 1.0))));
        }
        wuc::CompositionRoundedRectangleGeometry geometry =
            compositor.CreateRoundedRectangleGeometry();
        if (!geometry) {
            return false;
        }
        wuc::CompositionGeometricClip clip = compositor.CreateGeometricClip(geometry);
        if (!clip) {
            return false;
        }
        wuc::SpriteVisual sprite = compositor.CreateSpriteVisual();
        if (!sprite) {
            return false;
        }
        sprite.Brush(brush);
        sprite.Clip(clip);
        const wuc::ContainerVisual parent = visual.Parent();
        if (!parent) {
            return false;
        }
        parent.Children().InsertBelow(sprite, visual);
        vibranceVisual_ = sprite;
        vibranceBrush_ = brush;
        vibranceGeometry_ = geometry;
        vibranceClip_ = clip;
        vibranceParent_ = parent;
        vibranceAnchor_ = winrt::make_weak(shape);
        vibranceActive_ = true;
        if (hasLayout_) {
            update_vibrance_layer(currentLayout_);
        }
        return true;
    } catch (...) {
        remove_vibrance_layer();
        if (!vibranceFallbackLogged_) {
            vibranceFallbackLogged_ = true;
            write_log(L"Vibrance layer unavailable; using AcrylicBrush fallback.");
        }
        return false;
    }
}

void LiquidGlassRenderer::update_vibrance_layer(const CapsuleLayout& layout) noexcept {
    try {
        if (!vibranceActive_ || !vibranceVisual_) {
            return;
        }
        if (!capsules_usable(layout) || !IsLiquidGlassMode(mode_)) {
            vibranceVisual_.Size(wfn::float2{0.0f, 0.0f});
            vibranceVisual_.Opacity(0.0f);
            return;
        }
        const float width = static_cast<float>(layout.width);
        const float height = static_cast<float>(layout.height);
        const float radius = static_cast<float>(std::max(0.0, layout.radius));
        vibranceVisual_.Offset(wfn::float3{static_cast<float>(layout.left),
                                           static_cast<float>(layout.top),
                                           0.0f});
        vibranceVisual_.Size(wfn::float2{width, height});
        vibranceVisual_.Opacity(1.0f);
        if (vibranceGeometry_) {
            vibranceGeometry_.Size(wfn::float2{width, height});
            vibranceGeometry_.CornerRadius(wfn::float2{radius, radius});
            vibranceGeometry_.Offset(wfn::float2{0.0f, 0.0f});
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::update_vibrance_colors() noexcept {
    try {
        if (!vibranceActive_ || !vibranceBrush_) {
            return;
        }
        const auto stops = vibranceBrush_.ColorStops();
        if (stops.Size() < kLiquidGlassVibranceStopCount) {
            return;
        }
        for (std::size_t index = 0; index < kLiquidGlassVibranceStopCount; ++index) {
            stops.GetAt(static_cast<std::uint32_t>(index))
                .Color(color_from_argb(LiquidGlassVibranceArgb(mode_, index, 1.0)));
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::remove_vibrance_layer() noexcept {
    try {
        if (vibranceParent_ && vibranceVisual_) {
            vibranceParent_.Children().Remove(vibranceVisual_);
        }
    } catch (...) {
    }
    vibranceVisual_ = nullptr;
    vibranceBrush_ = nullptr;
    vibranceGeometry_ = nullptr;
    vibranceClip_ = nullptr;
    vibranceParent_ = nullptr;
    vibranceAnchor_ = {};
    vibranceActive_ = false;
}

bool LiquidGlassRenderer::ensure_pointer_hooks(wux::FrameworkElement const& taskbarFrame) noexcept {
    try {
        if (!taskbarFrame) {
            return false;
        }
        if (frameHooksAttached_) {
            const wux::FrameworkElement existing = taskbarFrame_.get();
            if (existing && existing == taskbarFrame) {
                return true;
            }
        }
        release_pointer_hooks();
        const winrt::weak_ref<wux::FrameworkElement> weakFrame = winrt::make_weak(taskbarFrame);
        framePointerMoved_ = taskbarFrame.PointerMoved(
            winrt::auto_revoke,
            [this, weakFrame](wf::IInspectable const&, wuxi::PointerRoutedEventArgs const& args) noexcept {
                try {
                    const wux::FrameworkElement frame = weakFrame.get();
                    if (frame) {
                        on_frame_pointer_moved(frame, args);
                    }
                } catch (...) {
                }
            });
        framePointerExited_ = taskbarFrame.PointerExited(
            winrt::auto_revoke,
            [this](wf::IInspectable const&, wuxi::PointerRoutedEventArgs const&) noexcept {
                try {
                    on_frame_pointer_exited();
                } catch (...) {
                }
            });
        taskbarFrame_ = weakFrame;
        frameHooksAttached_ = true;
        return true;
    } catch (...) {
        release_pointer_hooks();
        return false;
    }
}

void LiquidGlassRenderer::release_pointer_hooks() noexcept {
    try {
        framePointerMoved_.revoke();
        framePointerExited_.revoke();
    } catch (...) {
    }
    framePointerMoved_ = wux::UIElement::PointerMoved_revoker{};
    framePointerExited_ = wux::UIElement::PointerExited_revoker{};
    taskbarFrame_ = {};
    frameHooksAttached_ = false;
}

void LiquidGlassRenderer::on_frame_pointer_moved(wux::UIElement const& frame,
                                                 wuxi::PointerRoutedEventArgs const& args) noexcept {
    try {
        if (!IsLiquidGlassMode(mode_) || !hasLayout_ || !pointer_ || !frame) {
            return;
        }
        if (!capsules_usable(currentLayout_)) {
            return;
        }
        const auto point = args.GetCurrentPoint(frame);
        const wf::Point position = point.Position();
        if (!std::isfinite(position.X) || !std::isfinite(position.Y)) {
            return;
        }
        const double x = static_cast<double>(position.X);
        const double y = static_cast<double>(position.Y);
        const bool inside = x >= currentLayout_.left && x <= (currentLayout_.left + currentLayout_.width) &&
                            y >= currentLayout_.top && y <= currentLayout_.bottom;
        if (inside) {
            pointerTargetFocus_ =
                std::clamp((x - currentLayout_.left) / currentLayout_.width, 0.0, 1.0);
            pointerTargetY_ =
                std::clamp((y - currentLayout_.top) / currentLayout_.height, 0.0, 1.0);
            pointerTargetOpacity_ = specularIntensity_ > 0.0 ? 1.0 : 0.0;
            if (pointerOpacity_ < 0.01) {
                pointerFocus_ = pointerTargetFocus_;
                pointerY_ = pointerTargetY_;
            }
        } else {
            pointerTargetOpacity_ = 0.0;
        }
        pointerActive_ = pointerTargetOpacity_ > 0.0 || pointerOpacity_ > 0.0;
        update_pointer_brush();
        if (pointerActive_) {
            ensure_tick_timer();
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::on_frame_pointer_exited() noexcept {
    try {
        pointerTargetOpacity_ = 0.0;
        if (pointerOpacity_ > 0.0) {
            pointerActive_ = true;
            ensure_tick_timer();
        }
    } catch (...) {
    }
}

bool LiquidGlassRenderer::update_pointer_smoothing(double deltaMs) noexcept {
    try {
        if (specularIntensity_ <= 0.0) {
            pointerTargetOpacity_ = 0.0;
        }
        const bool running = pointerActive_ || pointerOpacity_ > 0.0 || pointerTargetOpacity_ > 0.0;
        if (!running) {
            pointerActive_ = false;
            if (pointerOpacity_ != 0.0) {
                pointerOpacity_ = 0.0;
                update_pointer_brush();
            }
            return false;
        }
        pointerFocus_ = smooth_toward(pointerFocus_, pointerTargetFocus_, deltaMs, kLiquidGlassPointerSmoothingMs);
        pointerY_ = smooth_toward(pointerY_, pointerTargetY_, deltaMs, kLiquidGlassPointerSmoothingMs);
        pointerOpacity_ = smooth_toward(pointerOpacity_, pointerTargetOpacity_, deltaMs, kLiquidGlassPointerSmoothingMs);
        if (std::abs(pointerFocus_ - pointerTargetFocus_) < 0.001) {
            pointerFocus_ = pointerTargetFocus_;
        }
        if (std::abs(pointerY_ - pointerTargetY_) < 0.001) {
            pointerY_ = pointerTargetY_;
        }
        if (std::abs(pointerOpacity_ - pointerTargetOpacity_) < 0.004) {
            pointerOpacity_ = pointerTargetOpacity_;
        }
        pointerActive_ = pointerOpacity_ > 0.004 || pointerTargetOpacity_ > 0.004;
        update_pointer_brush();
        return pointerActive_;
    } catch (...) {
        pointerActive_ = false;
        return false;
    }
}

void LiquidGlassRenderer::attach_button_hover(wux::UIElement const& button) noexcept {
    try {
        if (!button) {
            return;
        }
        for (const HoverAttachment& existing : hoverAttachments_) {
            const wux::UIElement existingButton = existing.button.get();
            if (existingButton && existingButton == button) {
                return;
            }
        }
        HoverAttachment attachment{};
        attachment.button = winrt::make_weak(button);
        attachment.enteredToken = button.PointerEntered(
            [this](wf::IInspectable const& sender, wuxi::PointerRoutedEventArgs const&) noexcept {
                try {
                    if (const auto element = sender.try_as<wux::UIElement>()) {
                        on_button_pointer_entered(element);
                    }
                } catch (...) {
                }
            });
        try {
            attachment.exitedToken = button.PointerExited(
                [this](wf::IInspectable const& sender, wuxi::PointerRoutedEventArgs const&) noexcept {
                    try {
                        if (const auto element = sender.try_as<wux::UIElement>()) {
                            on_button_pointer_exited(element);
                        }
                    } catch (...) {
                    }
                });
            hoverAttachments_.push_back(attachment);
        } catch (...) {
            try {
                button.PointerEntered(attachment.enteredToken);
            } catch (...) {
            }
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::release_button_hover() noexcept {
    for (const HoverAttachment& attachment : hoverAttachments_) {
        try {
            const wux::UIElement button = attachment.button.get();
            if (button) {
                button.PointerEntered(attachment.enteredToken);
                button.PointerExited(attachment.exitedToken);
            }
        } catch (...) {
        }
    }
    hoverAttachments_.clear();
    hoveredButton_ = {};
    hoverTargetOpacity_ = 0.0;
    hoverOpacity_ = 0.0;
    hoverVisible_ = false;
    hoverLayout_ = PillLayout{};
    if (hoverHighlight_) {
        try {
            hoverHighlight_.Visibility(wux::Visibility::Collapsed);
        } catch (...) {
        }
    }
}

void LiquidGlassRenderer::on_button_pointer_entered(wux::UIElement const& button) noexcept {
    try {
        if (!IsLiquidGlassMode(mode_) || !hasLayout_ || !button) {
            return;
        }
        const wux::FrameworkElement taskbarFrame = taskbarFrame_.get();
        const auto element = button.try_as<wux::FrameworkElement>();
        if (!taskbarFrame || !element) {
            return;
        }
        const double width = element.ActualWidth();
        const double height = element.ActualHeight();
        if (!(width > 0.0) || !(height > 0.0)) {
            return;
        }
        const wuxm::GeneralTransform transform = element.TransformToVisual(taskbarFrame);
        const wf::Rect bounds = transform.TransformBounds(
            wf::Rect{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
        if (!std::isfinite(bounds.X) || !std::isfinite(bounds.Width) || !(bounds.Width > 0.0f)) {
            return;
        }
        const double left = static_cast<double>(bounds.X);
        const double right = left + static_cast<double>(bounds.Width);
        const PillLayout hover = ComputePillLayout(currentLayout_, left, right, kLiquidGlassPillInset);
        if (!IsUsablePill(hover)) {
            return;
        }
        hoverLayout_ = hover;
        hoveredButton_ = winrt::make_weak(button);
        hoverTargetOpacity_ = 1.0;
        hoverVisible_ = true;
        apply_hover_layout(hoverLayout_);
        ensure_tick_timer();
    } catch (...) {
    }
}

void LiquidGlassRenderer::on_button_pointer_exited(wux::UIElement const& button) noexcept {
    try {
        const wux::UIElement current = hoveredButton_.get();
        if (current && button && current != button) {
            return;
        }
        hoveredButton_ = {};
        hoverTargetOpacity_ = 0.0;
        if (hoverOpacity_ > 0.0) {
            ensure_tick_timer();
        }
    } catch (...) {
    }
}

bool LiquidGlassRenderer::update_hover_smoothing(double deltaMs) noexcept {
    try {
        const bool running = hoverTargetOpacity_ > 0.0 || hoverOpacity_ > 0.0;
        if (!running) {
            if (hoverHighlight_ && hoverHighlight_.Visibility() != wux::Visibility::Collapsed) {
                hoverHighlight_.Visibility(wux::Visibility::Collapsed);
            }
            return false;
        }
        hoverOpacity_ = smooth_toward(hoverOpacity_, hoverTargetOpacity_, deltaMs, kHoverFadeTauMs);
        if (std::abs(hoverOpacity_ - hoverTargetOpacity_) < 0.004) {
            hoverOpacity_ = hoverTargetOpacity_;
        }
        if (hoverHighlight_ && IsUsablePill(hoverLayout_)) {
            if (hoverOpacity_ > 0.004) {
                hoverHighlight_.Opacity(hoverOpacity_);
                hoverHighlight_.Visibility(wux::Visibility::Visible);
            } else {
                hoverHighlight_.Visibility(wux::Visibility::Collapsed);
            }
        }
        return hoverTargetOpacity_ > 0.0 || hoverOpacity_ > 0.0;
    } catch (...) {
        return false;
    }
}

void LiquidGlassRenderer::neutralize_hover_background(wux::UIElement const& element) noexcept {
    try {
        if (!element) {
            return;
        }
        const winrt::hstring className = winrt::get_class_name(element);
        const std::wstring_view classNameView(className.c_str(), className.size());
        if (IsBackgroundPlateContentClass(classNameView)) {
            return;
        }
        const wf::IInspectable transparent = make_solid_brush(0x00000000);
        if (const auto shape = element.try_as<wuxs::Shape>()) {
            override_property(shape, wuxs::Shape::FillProperty(), transparent);
            override_property(shape, wuxs::Shape::StrokeProperty(), transparent);
        } else if (const auto border = element.try_as<wuxc::Border>()) {
            override_property(border, wuxc::Border::BackgroundProperty(), transparent);
            override_property(border, wuxc::Border::BorderBrushProperty(), transparent);
        } else if (const auto panel = element.try_as<wuxc::Panel>()) {
            override_property(panel, wuxc::Panel::BackgroundProperty(), transparent);
        } else if (const auto control = element.try_as<wuxc::Control>()) {
            override_property(control, wuxc::Control::BackgroundProperty(), transparent);
            override_property(control, wuxc::Control::BorderBrushProperty(), transparent);
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::neutralize_button_focus_visuals(
    wux::FrameworkElement const& button) noexcept {
    try {
        if (!button) {
            return;
        }
        const wf::IInspectable zeroThickness =
            winrt::box_value(wux::Thickness{0.0f, 0.0f, 0.0f, 0.0f});
        override_property(button,
                          wux::FrameworkElement::FocusVisualPrimaryThicknessProperty(),
                          zeroThickness);
        override_property(button,
                          wux::FrameworkElement::FocusVisualSecondaryThicknessProperty(),
                          zeroThickness);
    } catch (...) {
    }
}

void LiquidGlassRenderer::integrate_button(wux::UIElement const& button) noexcept {
    try {
        if (!button) {
            return;
        }
        for (const ButtonIntegration& existing : buttonIntegrations_) {
            const wux::UIElement existingButton = existing.button.get();
            if (existingButton && existingButton == button) {
                return;
            }
        }
        ButtonIntegration integration{};
        integration.button = winrt::make_weak(button);
        try {
            integration.savedTranslation = button.Translation();
        } catch (...) {
            integration.savedTranslation = wfn::float3{0.0f, 0.0f, 0.0f};
        }
        buttonIntegrations_.push_back(integration);
        try {
            button.Translation(wfn::float3{0.0f,
                                           0.0f,
                                           static_cast<float>(kLiquidGlassButtonElevationZ)});
        } catch (...) {
        }
        try {
            wuxm::ThemeShadow shadow;
            override_property(button,
                              wux::UIElement::ShadowProperty(),
                              shadow.as<wf::IInspectable>());
        } catch (...) {
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::restore_button_integration() noexcept {
    for (const ButtonIntegration& integration : buttonIntegrations_) {
        try {
            const wux::UIElement button = integration.button.get();
            if (button) {
                button.Translation(integration.savedTranslation);
            }
        } catch (...) {
        }
    }
    buttonIntegrations_.clear();
}

void LiquidGlassRenderer::soften_running_indicator(wux::UIElement const& element) noexcept {
    try {
        if (!element) {
            return;
        }
        override_property(element,
                          wux::UIElement::OpacityProperty(),
                          winrt::box_value(kLiquidGlassRunningIndicatorOpacity));
    } catch (...) {
    }
}

void LiquidGlassRenderer::neutralize_background_plate(wux::UIElement const& element,
                                                      bool hide_with_opacity) noexcept {
    try {
        if (!element) {
            return;
        }
        const winrt::hstring className = winrt::get_class_name(element);
        const std::wstring_view classNameView(className.c_str(), className.size());
        if (IsBackgroundPlateContentClass(classNameView)) {
            return;
        }
        // Keep the transparent brush overrides as a second guard for visual
        // states that repaint Background/Fill, then hide the plate completely
        // with Opacity = 0 (and BorderThickness = 0 for Border).
        neutralize_hover_background(element);
        if (hide_with_opacity) {
            if (const auto frameworkElement = element.try_as<wux::FrameworkElement>()) {
                override_property(frameworkElement,
                                  wux::UIElement::OpacityProperty(),
                                  winrt::box_value(0.0));
            }
        }
        if (const auto border = element.try_as<wuxc::Border>()) {
            override_property(border,
                              wuxc::Border::BorderThicknessProperty(),
                              winrt::box_value(wux::Thickness{0.0f, 0.0f, 0.0f, 0.0f}));
        }
    } catch (...) {
    }
}

bool LiquidGlassRenderer::inspect_button_descendants(wux::DependencyObject const& node,
                                                     int depth,
                                                     std::size_t& visited,
                                                     double buttonWidth,
                                                     double buttonHeight) noexcept {
    bool containsContent = false;
    try {
        if (!node || depth >= kButtonSubtreeMaxDepth ||
            visited >= kButtonSubtreeMaxVisited) {
            return false;
        }
        const std::uint32_t childCount = wuxm::VisualTreeHelper::GetChildrenCount(node);
        for (std::uint32_t index = 0; index < childCount; ++index) {
            if (visited >= kButtonSubtreeMaxVisited) {
                break;
            }
            ++visited;
            try {
                const wux::DependencyObject child = wuxm::VisualTreeHelper::GetChild(node, index);
                if (!child) {
                    continue;
                }
                const winrt::hstring className = winrt::get_class_name(child);
                const std::wstring_view classView(className.c_str(), className.size());
                const auto element = child.try_as<wux::FrameworkElement>();
                winrt::hstring elementName;
                std::wstring_view nameView;
                if (element) {
                    elementName = element.Name();
                    nameView = std::wstring_view(elementName.c_str(), elementName.size());
                }
                if (IsRunningIndicatorElementName(nameView)) {
                    containsContent = true;
                    // Running indicators stay visible but are softened into
                    // the glass with a reduced opacity override.
                    if (element) {
                        soften_running_indicator(element);
                    }
                    continue;
                }
                if (IsBackgroundPlateContentClass(classView)) {
                    containsContent = true;
                    // Icons, glyphs and text stay visible; never descend into
                    // their visual subtree.
                    continue;
                }
                const bool childHasContent = inspect_button_descendants(child,
                                                                        depth + 1,
                                                                        visited,
                                                                        buttonWidth,
                                                                        buttonHeight);
                if (childHasContent) {
                    containsContent = true;
                }
                if (!element) {
                    continue;
                }
                double width = 0.0;
                double height = 0.0;
                try {
                    width = element.ActualWidth();
                    height = element.ActualHeight();
                } catch (...) {
                    width = 0.0;
                    height = 0.0;
                }
                if (IsBackgroundPlateCandidate(classView,
                                               nameView,
                                               width,
                                               height,
                                               buttonWidth,
                                               buttonHeight)) {
                    // Containers that also wrap icons/content only lose their
                    // own plate brushes so the icon stays visible.
                    neutralize_background_plate(element, !childHasContent);
                }
            } catch (...) {
                // Skip nodes that cannot be inspected and keep scanning siblings.
            }
        }
    } catch (...) {
    }
    return containsContent;
}

void LiquidGlassRenderer::inspect_button_subtree(wux::FrameworkElement const& button) noexcept {
    try {
        if (!button) {
            return;
        }
        const double buttonWidth = button.ActualWidth();
        const double buttonHeight = button.ActualHeight();
        std::size_t visited = 0;
        (void)inspect_button_descendants(button,
                                         0,
                                         visited,
                                         buttonWidth,
                                         buttonHeight);
    } catch (...) {
    }
}

void LiquidGlassRenderer::override_property(wux::UIElement const& element,
                                            wux::DependencyProperty const& property,
                                            wf::IInspectable const& value) noexcept {
    try {
        if (!element || !property) {
            return;
        }
        for (PropertyOverride& entry : propertyOverrides_) {
            const wux::UIElement existing = entry.element.get();
            if (existing && existing == element && entry.property == property) {
                // Re-assert the override on every refresh: Explorer may rewrite
                // the native background/selection brush when visual states change.
                entry.applied = value;
                element.SetValue(property, value);
                return;
            }
        }
        PropertyOverride entry{};
        entry.element = winrt::make_weak(element);
        entry.property = property;
        entry.saved = element.ReadLocalValue(property);
        entry.applied = value;
        propertyOverrides_.push_back(std::move(entry));
        element.SetValue(property, value);
    } catch (...) {
    }
}

void LiquidGlassRenderer::reassert_artifacts() noexcept {
    for (PropertyOverride& entry : propertyOverrides_) {
        try {
            const wux::UIElement element = entry.element.get();
            if (element && entry.property && entry.applied) {
                element.SetValue(entry.property, entry.applied);
            }
        } catch (...) {
        }
    }
    for (const ButtonIntegration& integration : buttonIntegrations_) {
        try {
            const wux::UIElement button = integration.button.get();
            if (button) {
                button.Translation(wfn::float3{
                    0.0f, 0.0f, static_cast<float>(kLiquidGlassButtonElevationZ)});
            }
        } catch (...) {
        }
    }
}

void LiquidGlassRenderer::restore_artifacts() noexcept {
    for (PropertyOverride& entry : propertyOverrides_) {
        try {
            const wux::UIElement element = entry.element.get();
            if (element) {
                restore_local(element, entry.property, entry.saved);
            }
        } catch (...) {
        }
    }
    propertyOverrides_.clear();
    restore_button_integration();
}

bool LiquidGlassRenderer::measure_buttons(wux::FrameworkElement const& taskbarFrame,
                                          double& contentLeft,
                                          double& contentRight,
                                          std::size_t& count,
                                          bool& activeFound,
                                          double& activeLeft,
                                          double& activeRight) noexcept {
    try {
        if (!taskbarFrame) {
            return false;
        }

        struct PendingNode {
            wux::DependencyObject node{nullptr};
            int depth{0};
            int buttonIndex{-1};
        };
        struct ButtonCandidate {
            double left{0.0};
            double right{0.0};
            bool taskList{false};
            bool glassHost{false};
            bool activeRunningIndicator{false};
            bool activeCommonState{false};
        };

        const double frameWidth = taskbarFrame.ActualWidth();
        if (!IsUsableDimension(frameWidth)) {
            return false;
        }

        std::vector<PendingNode> stack;
        stack.push_back(PendingNode{taskbarFrame, 0, -1});

        std::vector<ButtonCandidate> candidates;
        std::size_t visited = 0;
        constexpr std::size_t kMaxVisitedNodes = 4096;
        constexpr int kMaxDepth = 64;

        auto measure_bounds = [&](wux::FrameworkElement const& element, wf::Rect& bounds) noexcept -> bool {
            try {
                const double width = element.ActualWidth();
                const double height = element.ActualHeight();
                if (!(width > 0.0) || !(height > 0.0)) {
                    return false;
                }
                const wuxm::GeneralTransform transform = element.TransformToVisual(taskbarFrame);
                bounds = transform.TransformBounds(wf::Rect{
                    0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
                return std::isfinite(bounds.X) && std::isfinite(bounds.Width) && bounds.Width > 0.0f;
            } catch (...) {
                return false;
            }
        };

        while (!stack.empty() && visited < kMaxVisitedNodes) {
            const PendingNode current = stack.back();
            stack.pop_back();
            ++visited;
            if (current.node == nullptr) {
                continue;
            }
            try {
                const auto element = current.node.try_as<wux::FrameworkElement>();
                int buttonIndex = current.buttonIndex;
                if (element) {
                    if (element.Visibility() != wux::Visibility::Visible) {
                        continue;
                    }
                    const winrt::hstring className = winrt::get_class_name(element);
                    const std::wstring_view name(className.c_str(), className.size());
                    const winrt::hstring elementName = element.Name();
                    const std::wstring_view nameValue(elementName.c_str(), elementName.size());
                    const bool trayMarker =
                        IsTaskbarTrayMarkerClass(name) || IsTaskbarTrayMarkerClass(nameValue);
                    if (buttonIndex >= 0) {
                        ButtonCandidate& candidate =
                            candidates[static_cast<std::size_t>(buttonIndex)];
                        if (candidate.taskList) {
                            inspect_button_activity(element,
                                                    candidate.activeRunningIndicator,
                                                    candidate.activeCommonState);
                        }
                    } else if (!trayMarker && IsTaskbarButtonClass(name)) {
                        wf::Rect bounds{};
                        if (measure_bounds(element, bounds)) {
                            const double left = static_cast<double>(bounds.X);
                            const double right = left + static_cast<double>(bounds.Width);
                            if (IsWithinTaskbarFrame(left, right, frameWidth)) {
                                const bool taskList = IsTaskListButtonClass(name);
                                const bool glassHost = IsLiquidGlassButtonHostClass(name);
                                candidates.push_back(ButtonCandidate{left,
                                                                     right,
                                                                     taskList,
                                                                     glassHost,
                                                                     false,
                                                                     false});
                                buttonIndex = static_cast<int>(candidates.size() - 1);
                                ButtonCandidate& candidate =
                                    candidates[static_cast<std::size_t>(buttonIndex)];
                                if (candidate.glassHost) {
                                    attach_button_hover(element);
                                    integrate_button(element);
                                    neutralize_hover_background(element);
                                    neutralize_button_focus_visuals(element);
                                    inspect_button_subtree(element);
                                    if (candidate.taskList) {
                                        inspect_button_activity(element,
                                                                candidate.activeRunningIndicator,
                                                                candidate.activeCommonState);
                                    }
                                }
                            }
                        }
                    }
                }
                if (current.depth >= kMaxDepth) {
                    continue;
                }
                const std::uint32_t childCount = wuxm::VisualTreeHelper::GetChildrenCount(current.node);
                for (std::uint32_t index = 0; index < childCount; ++index) {
                    const wux::DependencyObject child =
                        wuxm::VisualTreeHelper::GetChild(current.node, index);
                    if (child != nullptr) {
                        stack.push_back(PendingNode{child, current.depth + 1, buttonIndex});
                    }
                }
            } catch (...) {
                // Skip nodes that cannot be inspected and keep scanning siblings.
            }
        }

        double minimum = 0.0;
        double maximum = 0.0;
        bool found = false;
        std::size_t matches = 0;
        bool foundRunningActive = false;
        double runningActiveMinimum = 0.0;
        double runningActiveMaximum = 0.0;
        bool foundCommonActive = false;
        double commonActiveMinimum = 0.0;
        double commonActiveMaximum = 0.0;
        for (const ButtonCandidate& candidate : candidates) {
            if (!found) {
                minimum = candidate.left;
                maximum = candidate.right;
                found = true;
            } else {
                minimum = std::min(minimum, candidate.left);
                maximum = std::max(maximum, candidate.right);
            }
            ++matches;
            if (!candidate.taskList) {
                continue;
            }
            if (candidate.activeRunningIndicator &&
                (!foundRunningActive || candidate.left < runningActiveMinimum)) {
                runningActiveMinimum = candidate.left;
                runningActiveMaximum = candidate.right;
                foundRunningActive = true;
            }
            if (candidate.activeCommonState &&
                (!foundCommonActive || candidate.left < commonActiveMinimum)) {
                commonActiveMinimum = candidate.left;
                commonActiveMaximum = candidate.right;
                foundCommonActive = true;
            }
        }

        if (!found) {
            return false;
        }
        const bool foundActive = foundRunningActive || foundCommonActive;
        contentLeft = minimum;
        contentRight = maximum;
        count = matches;
        activeFound = foundActive;
        activeLeft = foundRunningActive
            ? runningActiveMinimum
            : (foundCommonActive ? commonActiveMinimum : 0.0);
        activeRight = foundRunningActive
            ? runningActiveMaximum
            : (foundCommonActive ? commonActiveMaximum : 0.0);
        return true;
    } catch (...) {
        return false;
    }
}

bool LiquidGlassRenderer::measure_tray_markers(
    wux::DependencyObject const& taskbarRoot,
    wux::FrameworkElement const& coordinateReference,
    double& trayLeft,
    double& trayRight) noexcept {
    trayLeft = 0.0;
    trayRight = 0.0;
    try {
        if (!taskbarRoot || !coordinateReference) {
            return false;
        }
        const double referenceWidth = coordinateReference.ActualWidth();
        if (!IsUsableDimension(referenceWidth)) {
            return false;
        }

        struct PendingNode {
            wux::DependencyObject node{nullptr};
            int depth{0};
        };

        auto measure_bounds = [&](wux::FrameworkElement const& element, wf::Rect& bounds) noexcept -> bool {
            try {
                const double width = element.ActualWidth();
                const double height = element.ActualHeight();
                if (!(width > 0.0) || !(height > 0.0)) {
                    return false;
                }
                const wuxm::GeneralTransform transform =
                    element.TransformToVisual(coordinateReference);
                bounds = transform.TransformBounds(wf::Rect{
                    0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)});
                return std::isfinite(bounds.X) && std::isfinite(bounds.Width) &&
                       bounds.Width > 0.0f;
            } catch (...) {
                return false;
            }
        };

        bool preciseFound = false;
        double preciseLeft = 0.0;
        double preciseRight = 0.0;
        bool fallbackFound = false;
        double fallbackLeft = 0.0;
        double fallbackRight = 0.0;
        auto accumulate = [](bool& found,
                             double& left,
                             double& right,
                             double candidateLeft,
                             double candidateRight) noexcept {
            if (!found) {
                left = candidateLeft;
                right = candidateRight;
                found = true;
            } else {
                left = std::min(left, candidateLeft);
                right = std::max(right, candidateRight);
            }
        };

        std::vector<PendingNode> stack;
        stack.push_back(PendingNode{taskbarRoot, 0});
        std::size_t visited = 0;
        constexpr std::size_t kMaxVisitedNodes = 4096;
        constexpr int kMaxDepth = 64;
        while (!stack.empty() && visited < kMaxVisitedNodes) {
            const PendingNode current = stack.back();
            stack.pop_back();
            ++visited;
            if (!current.node) {
                continue;
            }
            try {
                const winrt::hstring classHandle = winrt::get_class_name(current.node);
                const std::wstring_view classView(classHandle.c_str(), classHandle.size());
                if (IsExcludedTaskbarHostClass(classView)) {
                    continue;
                }
                const auto element = current.node.try_as<wux::FrameworkElement>();
                if (element) {
                    if (element.Visibility() != wux::Visibility::Visible) {
                        continue;
                    }
                    const winrt::hstring elementName = element.Name();
                    const std::wstring_view nameView(elementName.c_str(), elementName.size());
                    // Show Desktop is the thin sliver at the very right edge and
                    // is not part of the tray/clock capsule. Skip its whole
                    // subtree so generic icon views inside it cannot widen the
                    // measured envelope to the taskbar edge.
                    if (IsTaskbarShowDesktopElement(classView) ||
                        IsTaskbarShowDesktopElement(nameView)) {
                        continue;
                    }
                    const bool markerClass = IsTaskbarTrayMarkerClass(classView);
                    const bool markerName = IsTaskbarTrayMarkerClass(nameView);
                    if (markerClass || markerName) {
                        wf::Rect bounds{};
                        if (measure_bounds(element, bounds)) {
                            const double left = static_cast<double>(bounds.X);
                            const double right = left + static_cast<double>(bounds.Width);
                            if (IsWithinTaskbarFrame(left, right, referenceWidth)) {
                                accumulate(fallbackFound,
                                           fallbackLeft,
                                           fallbackRight,
                                           left,
                                           right);
                                const bool interactive = IsTaskbarTrayInteractiveClass(classView) ||
                                    EndsWithIgnoreCase(nameView, L"Button") ||
                                    ContainsIgnoreCase(nameView, L"Chevron") ||
                                    ContainsIgnoreCase(nameView, L"ClockButton") ||
                                    EqualsIgnoreCase(nameView, L"SystemTrayIcon");
                                const bool buttonLike =
                                    EndsWithIgnoreCase(classView, L"Button") ||
                                    EndsWithIgnoreCase(nameView, L"Button");
                                if (interactive && (buttonLike || has_visible_leaf_content(element))) {
                                    accumulate(preciseFound,
                                               preciseLeft,
                                               preciseRight,
                                               left,
                                               right);
                                }
                            }
                        }
                    }
                }
                if (current.depth >= kMaxDepth) {
                    continue;
                }
                const std::uint32_t childCount =
                    wuxm::VisualTreeHelper::GetChildrenCount(current.node);
                for (std::uint32_t index = 0; index < childCount; ++index) {
                    const wux::DependencyObject child =
                        wuxm::VisualTreeHelper::GetChild(current.node, index);
                    if (child != nullptr) {
                        stack.push_back(PendingNode{child, current.depth + 1});
                    }
                }
            } catch (...) {
                // Skip nodes that cannot be inspected and keep scanning siblings.
            }
        }

        if (preciseFound) {
            trayLeft = preciseLeft;
            trayRight = preciseRight;
            return true;
        }
        if (fallbackFound) {
            trayLeft = fallbackLeft;
            trayRight = fallbackRight;
            return true;
        }
        return false;
    } catch (...) {
        trayLeft = 0.0;
        trayRight = 0.0;
        return false;
    }
}

bool LiquidGlassRenderer::start_timer(HWND window) noexcept {
    if (window == nullptr) {
        return false;
    }
    if (timer_.window == window) {
        return true;
    }
    timer_.reset();
    const UINT_PTR result = SetTimer(window, kLiquidGlassAnimationTimerId, kLiquidGlassAnimationTimerMs, nullptr);
    if (result == 0) {
        return false;
    }
    timer_.window = window;
    lastTickMs_ = 0.0;
    return true;
}

void LiquidGlassRenderer::stop_timer() noexcept {
    if (timer_.window != nullptr) {
        timer_.reset();
    }
    lastTickMs_ = 0.0;
}

void LiquidGlassRenderer::ensure_tick_timer() noexcept {
    try {
        if (timer_.window == nullptr && controlWindow_ != nullptr) {
            (void)start_timer(controlWindow_);
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::write_log(const wchar_t* format, ...) noexcept {
    if (logSink_ == nullptr || format == nullptr) {
        return;
    }
    wchar_t message[512]{};
    va_list arguments;
    va_start(arguments, format);
    const int length = _vsnwprintf_s(message, _countof(message), _TRUNCATE, format, arguments);
    va_end(arguments);
    if (length <= 0) {
        return;
    }
    logSink_(logContext_, message);
}

void LiquidGlassRenderer::reset_pill_tracking() noexcept {
    pillSpring_ = PillSpringState{};
    pillInitialized_ = false;
    pillVisible_ = false;
    pillSpringActive_ = false;
    pillVisualDirty_ = false;
    pillMissingPending_ = false;
    pillMissingSinceMs_ = 0.0;
    pillAnimStartLeft_ = 0.0;
    pillAnimFrames_ = 0;
    currentPill_ = PillLayout{};
    targetPill_ = PillLayout{};
}

} // namespace prism::core::xaml_tap
