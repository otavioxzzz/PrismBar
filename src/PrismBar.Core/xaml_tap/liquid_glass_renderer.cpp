#include "liquid_glass_renderer.h"

#include "taskbar_tree.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.h>

namespace prism::core::xaml_tap {
namespace {

namespace wux = winrt::Windows::UI::Xaml;
namespace wuxc = winrt::Windows::UI::Xaml::Controls;
namespace wuxm = winrt::Windows::UI::Xaml::Media;
namespace wuxs = winrt::Windows::UI::Xaml::Shapes;
namespace wf = winrt::Windows::Foundation;
namespace wfn = winrt::Windows::Foundation::Numerics;

constexpr double kLayoutEpsilon = 0.25;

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

/// Outer capsule specular rim: diagonal high-contrast LinearGradientBrush
/// with pure bright white (#F5FFFFFF) peaks at the top-left and bottom-right
/// corners and a softened middle (#40FFFFFF Light / #28FFFFFF Dark).
wuxm::LinearGradientBrush make_specular_brush(FillMode mode) {
    constexpr double kOffsets[kLiquidGlassSpecularStopCount] = {0.0, 0.5, 1.0};
    std::uint32_t stops[kLiquidGlassSpecularStopCount]{};
    for (std::size_t index = 0; index < kLiquidGlassSpecularStopCount; ++index) {
        const std::uint8_t alpha = LiquidGlassSpecularAlpha(mode, kOffsets[index]);
        stops[index] = (static_cast<std::uint32_t>(alpha) << 24) | (kLiquidGlassSpecularRgb & 0x00FFFFFFu);
    }
    return make_gradient_brush(kOffsets, stops, kLiquidGlassSpecularStopCount, false);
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

/// Inspects the VisualStateManager groups of one element inside a taskbar app
/// button and records explicit foreground-window signals. RunningIndicatorStates
/// (ActiveRunningIndicator) takes precedence over CommonStates (Active*).
void inspect_button_activity(wux::FrameworkElement const& element,
                             bool& activeRunningIndicator,
                             bool& activeCommonState) noexcept {
    try {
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
    } catch (...) {
        // Visual states are optional; fall back to "no active button".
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
                                      double sliderOpacity) noexcept {
    try {
        if (!shape) {
            return;
        }
        mode_ = mode;
        GlassShape& entry = ensure_shape(shape, stroke);
        if (!entry.saved) {
            capture_shape(entry);
        }
        entry.stroke = stroke;
        if (entry.stroke) {
            // Inner bevel: nested exactly inside the outer capsule, with an
            // inverted 1.0 px refraction stroke and a subtle vertical fill.
            shape.Fill(make_inner_bevel_fill_brush());
            shape.Stroke(make_inner_bevel_stroke_brush());
            shape.StrokeThickness(kLiquidGlassInnerBevelStrokeThickness);
            shape.IsHitTestVisible(false);
        } else {
            // Outer capsule: ultra-transparent acrylic body plus the thick
            // 1.8 px diagonal specular stroke and ThemeShadow elevation.
            shape.Fill(MakeMaterialBrush(mode, sliderOpacity));
            shape.Stroke(make_specular_brush(mode));
            shape.StrokeThickness(kLiquidGlassSpecularStrokeThickness);
            apply_elevation(shape);
        }
        update_pill_style();
        if (hasLayout_) {
            apply_entry_layout(entry, currentLayout_);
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
                                         double& maxRight) noexcept {
    visibleButtons = 0;
    minLeft = 0.0;
    maxRight = 0.0;
    targetPill = PillLayout{};
    hasActivePill = false;
    try {
        if (shapes_.empty()) {
            return false;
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

        // Inner glass pill: only when the focused app button could be
        // identified and the pill element could be safely attached. Any
        // failure here fails closed (no pill) while keeping the capsule bevel.
        PillLayout pill{};
        if (activeFound) {
            pill = ComputePillLayout(layout, activeLeft, activeRight);
            if (!IsUsablePill(pill) || !ensure_pill(reference)) {
                pill = PillLayout{};
            }
        }

        targetLayout = layout;
        targetPill = pill;
        hasActivePill = IsUsablePill(pill);
        visibleButtons = buttons;
        minLeft = contentLeft;
        maxRight = contentRight;

        const bool previousPillVisible = IsUsablePill(targetPill_);
        const bool pillValid = IsUsablePill(pill);

        if (!hasLayout_) {
            currentLayout_ = layout;
            targetLayout_ = layout;
            currentPill_ = pill;
            targetPill_ = pill;
            animationStartPill_ = pill;
            hasLayout_ = true;
            animating_ = false;
            apply_layout_to_all(layout);
            apply_pill_layout(pill);
            return true;
        }

        const bool capsuleSameAsTarget = layouts_close(layout, targetLayout_);
        const bool pillChanged =
            (pillValid != previousPillVisible) ||
            (pillValid && previousPillVisible && !pills_close(pill, targetPill_));
        const bool capsuleChanged = !capsuleSameAsTarget;

        targetLayout_ = layout;
        targetPill_ = pill;

        if (!animate) {
            stop_timer();
            animating_ = false;
            currentLayout_ = layout;
            currentPill_ = pill;
            animationStartPill_ = pill;
            apply_layout_to_all(layout);
            apply_pill_layout(pill);
            return true;
        }

        if (!capsuleChanged && !pillChanged) {
            return true;
        }

        bool pillNeedsAnimation = false;
        if (!pillValid) {
            // No active app: hide the pill immediately (fail-closed) and let
            // the capsule finish any pending geometry animation.
            currentPill_ = PillLayout{};
            animationStartPill_ = PillLayout{};
            apply_pill_layout(PillLayout{});
        } else if (!previousPillVisible) {
            // Pill appearing: place it directly around the active icon; only
            // subsequent active-window changes animate.
            currentPill_ = pill;
            animationStartPill_ = pill;
            apply_pill_layout(pill);
        } else {
            pillNeedsAnimation = !pills_close(currentPill_, pill);
            animationStartPill_ = currentPill_;
        }

        if (!animating_ && !capsuleChanged && !pillNeedsAnimation) {
            apply_layout_to_all(currentLayout_);
            return true;
        }

        animationStartLayout_ = currentLayout_;
        if (pillValid && previousPillVisible) {
            animationStartPill_ = currentPill_;
        }
        animationStartTick_ = GetTickCount64();
        animating_ = true;
        if (!start_timer(controlWindow)) {
            animating_ = false;
            currentLayout_ = layout;
            currentPill_ = pill;
            animationStartPill_ = pill;
            apply_layout_to_all(layout);
            apply_pill_layout(pill);
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool LiquidGlassRenderer::tick_animation() noexcept {
    try {
        if (!animating_) {
            stop_timer();
            return false;
        }
        const unsigned long long now = GetTickCount64();
        const double elapsed = now >= animationStartTick_
            ? static_cast<double>(now - animationStartTick_)
            : 0.0;
        const double raw = elapsed / kLiquidGlassAnimationDurationMs;
        const double progress = raw >= 1.0 ? 1.0 : (raw <= 0.0 ? 0.0 : raw);
        currentLayout_ = InterpolateCapsuleLayout(animationStartLayout_, targetLayout_, progress);
        apply_layout_to_all(currentLayout_);
        if (IsUsablePill(targetPill_)) {
            currentPill_ = IsUsablePill(animationStartPill_)
                ? InterpolatePillLayout(animationStartPill_, targetPill_, progress)
                : targetPill_;
            apply_pill_layout(currentPill_);
        } else {
            currentPill_ = PillLayout{};
            apply_pill_layout(PillLayout{});
        }
        if (progress >= 1.0) {
            currentLayout_ = targetLayout_;
            currentPill_ = targetPill_;
            apply_layout_to_all(currentLayout_);
            apply_pill_layout(currentPill_);
            animating_ = false;
            stop_timer();
            return false;
        }
        return true;
    } catch (...) {
        animating_ = false;
        stop_timer();
        return false;
    }
}

void LiquidGlassRenderer::forget_shape(wuxs::Shape const& shape) noexcept {
    try {
        for (auto it = shapes_.begin(); it != shapes_.end(); ++it) {
            const wuxs::Shape existing = it->shape.get();
            if (existing && existing == shape) {
                const bool wasReference = !it->stroke;
                restore_shape(*it);
                shapes_.erase(it);
                if (wasReference) {
                    remove_pill();
                }
                break;
            }
        }
        if (shapes_.empty()) {
            stop_timer();
            remove_pill();
            hasLayout_ = false;
            animating_ = false;
            currentLayout_ = CapsuleLayout{};
            targetLayout_ = CapsuleLayout{};
            animationStartLayout_ = CapsuleLayout{};
            currentPill_ = PillLayout{};
            targetPill_ = PillLayout{};
            animationStartPill_ = PillLayout{};
        }
    } catch (...) {
    }
}

void LiquidGlassRenderer::restore_all() noexcept {
    stop_timer();
    animating_ = false;
    for (GlassShape& entry : shapes_) {
        restore_shape(entry);
    }
    shapes_.clear();
    remove_pill();
    hasLayout_ = false;
    currentLayout_ = CapsuleLayout{};
    targetLayout_ = CapsuleLayout{};
    animationStartLayout_ = CapsuleLayout{};
    currentPill_ = PillLayout{};
    targetPill_ = PillLayout{};
    animationStartPill_ = PillLayout{};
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
}

bool LiquidGlassRenderer::ensure_pill(wuxs::Shape const& reference) noexcept {
    try {
        if (!reference) {
            return false;
        }
        const wux::DependencyObject parentObject = wuxm::VisualTreeHelper::GetParent(reference);
        const auto panel = parentObject ? parentObject.try_as<wuxc::Panel>() : nullptr;
        if (!panel) {
            remove_pill();
            return false;
        }
        if (pill_) {
            const wuxc::Panel existingParent = pillParent_.get();
            if (existingParent && existingParent == panel) {
                return true;
            }
        }
        remove_pill();

        wuxs::Rectangle pill;
        pill.IsHitTestVisible(false);
        pill.HorizontalAlignment(wux::HorizontalAlignment::Left);
        pill.VerticalAlignment(wux::VerticalAlignment::Top);
        pill.StrokeThickness(kLiquidGlassPillStrokeThickness);

        // Attach to the same Panel as the capsule, right after the last tracked
        // background shape so the pill sits above the glass body and its inner
        // bevel. Explicit insertion index only; never Append into Explorer's
        // panels, and fail closed when no tracked anchor is found.
        const auto children = panel.Children();
        uint32_t insertIndex = 0;
        bool foundAnchor = false;
        const std::uint32_t childCount = children.Size();
        for (std::uint32_t index = 0; index < childCount; ++index) {
            const wux::UIElement child = children.GetAt(index);
            for (const GlassShape& entry : shapes_) {
                const wuxs::Shape tracked = entry.shape.get();
                if (tracked && child == tracked) {
                    insertIndex = index + 1;
                    foundAnchor = true;
                    break;
                }
            }
        }
        if (!foundAnchor || insertIndex > children.Size()) {
            // Fail closed: without a known background shape to anchor the
            // z-order, do not inject elements into Explorer's panel. The
            // double-bevel capsule remains intact.
            remove_pill();
            return false;
        }
        const wux::UIElement pillElement = pill;
        children.InsertAt(insertIndex, pillElement);

        pill_ = pill;
        pillParent_ = winrt::make_weak(panel);
        pillInCanvas_ = panel.try_as<wuxc::Canvas>() != nullptr;
        update_pill_style();
        apply_pill_layout(PillLayout{});
        return true;
    } catch (...) {
        remove_pill();
        return false;
    }
}

void LiquidGlassRenderer::update_pill_style() noexcept {
    try {
        if (!pill_) {
            return;
        }
        pill_.Fill(make_solid_brush(LiquidGlassPillFillArgb(mode_)));
        pill_.Stroke(make_solid_brush(kLiquidGlassPillStrokeArgb));
        pill_.StrokeThickness(kLiquidGlassPillStrokeThickness);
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
            return;
        }
        pill_.Visibility(wux::Visibility::Visible);
        if (pillInCanvas_) {
            wuxc::Canvas::SetLeft(pill_, layout.left);
            wuxc::Canvas::SetTop(pill_, layout.top);
            pill_.Margin(wux::Thickness{0.0f, 0.0f, 0.0f, 0.0f});
        } else {
            pill_.HorizontalAlignment(wux::HorizontalAlignment::Left);
            pill_.VerticalAlignment(wux::VerticalAlignment::Top);
            pill_.Margin(wux::Thickness{static_cast<float>(layout.left),
                                        static_cast<float>(layout.top),
                                        0.0f,
                                        static_cast<float>(layout.bottom)});
        }
        pill_.Width(layout.width);
        pill_.Height(layout.height);
        pill_.RadiusX(layout.radius);
        pill_.RadiusY(layout.radius);
    } catch (...) {
    }
}

void LiquidGlassRenderer::remove_pill() noexcept {
    try {
        if (pill_) {
            if (const wuxc::Panel parent = pillParent_.get()) {
                const auto children = parent.Children();
                const wux::UIElement element = pill_;
                uint32_t index = 0;
                if (children.IndexOf(element, index)) {
                    children.RemoveAt(index);
                }
            }
        }
    } catch (...) {
    }
    pill_ = nullptr;
    pillParent_ = {};
    pillInCanvas_ = false;
}

bool LiquidGlassRenderer::measure_buttons(wux::FrameworkElement const& taskbarFrame,
                                          double& contentLeft,
                                          double& contentRight,
                                          std::size_t& count,
                                          bool& activeFound,
                                          double& activeLeft,
                                          double& activeRight) const noexcept {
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
        double trayLeft = 0.0;
        bool trayFound = false;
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
                    if (trayMarker) {
                        wf::Rect trayBounds{};
                        if (measure_bounds(element, trayBounds)) {
                            const double left = static_cast<double>(trayBounds.X);
                            if (!trayFound || left < trayLeft) {
                                trayLeft = left;
                                trayFound = true;
                            }
                        }
                    }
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
                                candidates.push_back(ButtonCandidate{
                                    left, right, IsTaskListButtonClass(name), false, false});
                                buttonIndex = static_cast<int>(candidates.size() - 1);
                                ButtonCandidate& candidate =
                                    candidates[static_cast<std::size_t>(buttonIndex)];
                                if (candidate.taskList) {
                                    inspect_button_activity(element,
                                                            candidate.activeRunningIndicator,
                                                            candidate.activeCommonState);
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
        constexpr double kTrayBoundaryTolerance = 0.5;
        for (const ButtonCandidate& candidate : candidates) {
            if (trayFound && candidate.right > (trayLeft + kTrayBoundaryTolerance)) {
                continue;
            }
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

bool LiquidGlassRenderer::start_timer(HWND window) noexcept {
    if (window == nullptr) {
        return false;
    }
    if (timerWindow_ != nullptr && timerWindow_ != window) {
        stop_timer();
    }
    const UINT_PTR result = SetTimer(window, kLiquidGlassAnimationTimerId, kLiquidGlassAnimationTimerMs, nullptr);
    if (result == 0) {
        return false;
    }
    timerWindow_ = window;
    return true;
}

void LiquidGlassRenderer::stop_timer() noexcept {
    if (timerWindow_ != nullptr) {
        KillTimer(timerWindow_, kLiquidGlassAnimationTimerId);
        timerWindow_ = nullptr;
    }
}

} // namespace prism::core::xaml_tap
