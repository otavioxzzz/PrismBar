#pragma once

#include <Windows.h>

#include <cstddef>
#include <vector>

#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

#include "liquid_glass_layout.h"
#include "xaml_tap_protocol.h"

namespace prism::core::xaml_tap {

inline constexpr UINT_PTR kLiquidGlassAnimationTimerId = 0x4C47u;
inline constexpr UINT kLiquidGlassAnimationTimerMs = 15u;

/// Renders the iOS 26 inspired Liquid Glass material exclusively for the
/// liquid-glass-light and liquid-glass-dark modes.
///
/// Responsibilities:
///  - Material: AcrylicBrush(BackgroundSource::Backdrop) with low tint opacity
///    and moderate luminosity so wallpaper colors refract through thick glass,
///    scaled from zero by the opacity slider.
///  - Refractive rim: 1.75 px diagonal LinearGradientBrush with 5 stops applied
///    to the shape Stroke: intense top-left peak, soft intermediate reflection,
///    transparent center and luminous bottom-right counter-reflection.
///  - Inner gloss and elevation: curved top inner gloss rendered on
///    BackgroundStroke aligned exactly to the capsule, plus ThemeShadow with
///    Translation(0, 0, 16) on BackgroundFill for a suspended-crystal look.
///  - Floating capsule: RadiusX = RadiusY = Height / 2, small vertical margin
///    and width measured from the visible taskbar buttons inside the main
///    TaskbarFrame (TaskListButton plus Start/Search/TaskView, left of the
///    SystemTrayIcon/ClockButton area), animated over 150 ms with an ease-out
///    curve when apps open or close.
///
/// Every WinRT/XAML access is wrapped in try/catch. Before the first change to
/// a shape, its original local Fill/Stroke/StrokeThickness/Shadow/Translation/
/// Width/Height/Margin/alignments/RadiusX/RadiusY values are captured and
/// restored exactly by restore_all() or forget_shape().
class LiquidGlassRenderer {
public:
    LiquidGlassRenderer() = default;
    ~LiquidGlassRenderer();

    LiquidGlassRenderer(const LiquidGlassRenderer&) = delete;
    LiquidGlassRenderer& operator=(const LiquidGlassRenderer&) = delete;

    /// Registers the shape (first call captures its original local values) and
    /// applies the glass material and the diagonal specular Stroke.
    void apply_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape,
                     bool stroke,
                     FillMode mode,
                     double sliderOpacity) noexcept;

    /// Measures visible taskbar buttons inside the main TaskbarFrame and
    /// updates or animates the floating capsule geometry. Returns false when
    /// no buttons could be measured (the caller keeps the previous/original
    /// geometry). minLeft/maxRight report the measured span relative to the
    /// TaskbarFrame for diagnostics.
    bool refresh_layout(HWND controlWindow,
                        bool animate,
                        CapsuleLayout& targetLayout,
                        std::size_t& visibleButtons,
                        double& minLeft,
                        double& maxRight) noexcept;

    /// Advances the capsule animation. Returns true while it is still running.
    bool tick_animation() noexcept;

    /// Restores a single shape and stops tracking it (element removed/rebound).
    void forget_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape) noexcept;

    /// Restores every tracked shape exactly and clears all renderer state.
    void restore_all() noexcept;

    [[nodiscard]] bool empty() const noexcept { return shapes_.empty(); }

private:
    struct GlassShape {
        winrt::weak_ref<winrt::Windows::UI::Xaml::Shapes::Shape> shape{};
        bool stroke{false};
        bool saved{false};
        bool rectangle{false};
        winrt::Windows::Foundation::IInspectable savedFill{nullptr};
        winrt::Windows::Foundation::IInspectable savedStroke{nullptr};
        winrt::Windows::Foundation::IInspectable savedStrokeThickness{nullptr};
        winrt::Windows::Foundation::IInspectable savedShadow{nullptr};
        winrt::Windows::Foundation::Numerics::float3 savedTranslation{0.0f, 0.0f, 0.0f};
        winrt::Windows::Foundation::IInspectable savedWidth{nullptr};
        winrt::Windows::Foundation::IInspectable savedHeight{nullptr};
        winrt::Windows::Foundation::IInspectable savedMargin{nullptr};
        winrt::Windows::Foundation::IInspectable savedHorizontalAlignment{nullptr};
        winrt::Windows::Foundation::IInspectable savedVerticalAlignment{nullptr};
        winrt::Windows::Foundation::IInspectable savedRadiusX{nullptr};
        winrt::Windows::Foundation::IInspectable savedRadiusY{nullptr};
    };

    /// Builds the AcrylicBrush glass material for a Liquid Glass variant.
    [[nodiscard]] static winrt::Windows::UI::Xaml::Media::AcrylicBrush MakeMaterialBrush(
        FillMode mode,
        double sliderOpacity);

    [[nodiscard]] GlassShape& ensure_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape, bool stroke);
    void capture_shape(GlassShape& entry);
    void restore_shape(GlassShape& entry) noexcept;
    void apply_entry_layout(GlassShape& entry, const CapsuleLayout& layout) noexcept;
    void apply_layout_to_all(const CapsuleLayout& layout) noexcept;
    [[nodiscard]] bool measure_buttons(winrt::Windows::UI::Xaml::FrameworkElement const& taskbarFrame,
                                       double& contentLeft,
                                       double& contentRight,
                                       std::size_t& count) const noexcept;
    bool start_timer(HWND window) noexcept;
    void stop_timer() noexcept;

    std::vector<GlassShape> shapes_;
    CapsuleLayout currentLayout_{};
    CapsuleLayout targetLayout_{};
    CapsuleLayout animationStartLayout_{};
    unsigned long long animationStartTick_{0};
    bool hasLayout_{false};
    bool animating_{false};
    HWND timerWindow_{nullptr};
};

} // namespace prism::core::xaml_tap
