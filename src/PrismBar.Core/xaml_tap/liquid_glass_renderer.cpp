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

wuxm::SolidColorBrush make_transparent_brush() {
    wuxm::SolidColorBrush brush;
    brush.Color(winrt::Windows::UI::Color{0, 0, 0, 0});
    return brush;
}

wuxm::LinearGradientBrush make_specular_brush(FillMode mode) {
    struct StopColor {
        double offset;
        std::uint8_t red;
        std::uint8_t green;
        std::uint8_t blue;
    };
    // Warm highlight at the top-left corner transitioning through a cool
    // intermediate reflection and a transparent center to a cool luminous
    // counter-reflection at the bottom-right corner (iOS 26 lens thickness).
    constexpr StopColor kStops[] = {
        {0.00, 255, 253, 246},
        {0.25, 244, 250, 252},
        {0.50, 232, 244, 255},
        {0.75, 224, 240, 255},
        {1.00, 212, 234, 255},
    };

    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{0.0, 0.0});
    brush.EndPoint(wf::Point{1.0, 1.0});
    for (const StopColor& stopColor : kStops) {
        wuxm::GradientStop stop;
        stop.Offset(stopColor.offset);
        stop.Color(winrt::Windows::UI::Color{LiquidGlassSpecularAlpha(mode, stopColor.offset),
                                             stopColor.red,
                                             stopColor.green,
                                             stopColor.blue});
        brush.GradientStops().Append(stop);
    }
    return brush;
}

wuxm::LinearGradientBrush make_top_gloss_brush(FillMode mode, double sliderOpacity) {
    constexpr double kOffsets[] = {0.0, 0.30, 0.58, 1.0};
    const bool light = mode == FillMode::LiquidGlassLight;
    const std::uint8_t red = light ? 255 : 235;
    const std::uint8_t green = light ? 253 : 245;
    const std::uint8_t blue = light ? 248 : 255;
    const double scale = ClampUnit(sliderOpacity);

    wuxm::LinearGradientBrush brush;
    brush.StartPoint(wf::Point{0.0, 0.0});
    brush.EndPoint(wf::Point{0.0, 1.0});
    for (const double offset : kOffsets) {
        wuxm::GradientStop stop;
        stop.Offset(offset);
        const double alpha = ClampUnit(LiquidGlassTopGlossAlpha(mode, offset) * scale);
        stop.Color(winrt::Windows::UI::Color{
            static_cast<std::uint8_t>((alpha * 255.0) + 0.5), red, green, blue});
        brush.GradientStops().Append(stop);
    }
    return brush;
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
        GlassShape& entry = ensure_shape(shape, stroke);
        if (!entry.saved) {
            capture_shape(entry);
        }
        entry.stroke = stroke;
        if (entry.stroke) {
            // BackgroundStroke carries the curved top inner gloss aligned exactly
            // to the capsule; the refractive rim is rendered on BackgroundFill's
            // Stroke instead, so this layer keeps no visible outline.
            shape.Fill(make_top_gloss_brush(mode, sliderOpacity));
            shape.Stroke(make_transparent_brush());
            shape.StrokeThickness(0.0);
        } else {
            shape.Fill(MakeMaterialBrush(mode, sliderOpacity));
            shape.Stroke(make_specular_brush(mode));
            shape.StrokeThickness(kLiquidGlassSpecularStrokeThickness);
            apply_elevation(shape);
        }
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
                                         std::size_t& visibleButtons,
                                         double& minLeft,
                                         double& maxRight) noexcept {
    visibleButtons = 0;
    minLeft = 0.0;
    maxRight = 0.0;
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
        if (!measure_buttons(taskbarFrame, contentLeft, contentRight, buttons)) {
            return false;
        }

        const CapsuleLayout layout =
            ComputeCapsuleLayout(parentWidth, parentHeight, contentLeft, contentRight);
        if (layout.width <= 0.0 || layout.height <= 0.0) {
            return false;
        }

        targetLayout = layout;
        visibleButtons = buttons;
        minLeft = contentLeft;
        maxRight = contentRight;

        if (!hasLayout_) {
            currentLayout_ = layout;
            targetLayout_ = layout;
            hasLayout_ = true;
            animating_ = false;
            apply_layout_to_all(layout);
            return true;
        }

        const bool sameAsTarget = layouts_close(layout, targetLayout_);
        const bool sameAsCurrent = layouts_close(layout, currentLayout_);
        targetLayout_ = layout;

        if (!animate) {
            stop_timer();
            animating_ = false;
            currentLayout_ = layout;
            apply_layout_to_all(layout);
            return true;
        }
        if (!animating_ && sameAsCurrent) {
            return true;
        }
        if (animating_ && sameAsTarget) {
            return true;
        }

        animationStartLayout_ = currentLayout_;
        animationStartTick_ = GetTickCount64();
        animating_ = true;
        if (!start_timer(controlWindow)) {
            animating_ = false;
            currentLayout_ = layout;
            apply_layout_to_all(layout);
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
        if (progress >= 1.0) {
            currentLayout_ = targetLayout_;
            apply_layout_to_all(currentLayout_);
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
                restore_shape(*it);
                shapes_.erase(it);
                break;
            }
        }
        if (shapes_.empty()) {
            stop_timer();
            hasLayout_ = false;
            animating_ = false;
            currentLayout_ = CapsuleLayout{};
            targetLayout_ = CapsuleLayout{};
            animationStartLayout_ = CapsuleLayout{};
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
    hasLayout_ = false;
    currentLayout_ = CapsuleLayout{};
    targetLayout_ = CapsuleLayout{};
    animationStartLayout_ = CapsuleLayout{};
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
    entry.savedTranslation = wfn::float3{0.0f, 0.0f, 0.0f};
    entry.savedWidth = nullptr;
    entry.savedHeight = nullptr;
    entry.savedMargin = nullptr;
    entry.savedHorizontalAlignment = nullptr;
    entry.savedVerticalAlignment = nullptr;
    entry.savedRadiusX = nullptr;
    entry.savedRadiusY = nullptr;
}

void LiquidGlassRenderer::apply_entry_layout(GlassShape& entry, const CapsuleLayout& layout) noexcept {
    try {
        const wuxs::Shape shape = entry.shape.get();
        if (!shape) {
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

bool LiquidGlassRenderer::measure_buttons(wux::FrameworkElement const& taskbarFrame,
                                          double& contentLeft,
                                          double& contentRight,
                                          std::size_t& count) const noexcept {
    try {
        if (!taskbarFrame) {
            return false;
        }

        struct PendingNode {
            wux::DependencyObject node{nullptr};
            int depth{0};
        };
        struct ButtonCandidate {
            double left{0.0};
            double right{0.0};
        };

        const double frameWidth = taskbarFrame.ActualWidth();
        if (!IsUsableDimension(frameWidth)) {
            return false;
        }

        std::vector<PendingNode> stack;
        stack.push_back(PendingNode{taskbarFrame, 0});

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
                bool matchedButton = false;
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
                    if (!trayMarker && IsTaskbarButtonClass(name)) {
                        wf::Rect bounds{};
                        if (measure_bounds(element, bounds)) {
                            const double left = static_cast<double>(bounds.X);
                            const double right = left + static_cast<double>(bounds.Width);
                            if (IsWithinTaskbarFrame(left, right, frameWidth)) {
                                candidates.push_back(ButtonCandidate{left, right});
                                matchedButton = true;
                            }
                        }
                    }
                }
                if (matchedButton || current.depth >= kMaxDepth) {
                    continue;
                }
                const std::uint32_t childCount = wuxm::VisualTreeHelper::GetChildrenCount(current.node);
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

        double minimum = 0.0;
        double maximum = 0.0;
        bool found = false;
        std::size_t matches = 0;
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
        }

        if (!found) {
            return false;
        }
        contentLeft = minimum;
        contentRight = maximum;
        count = matches;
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
