#pragma once

#include <Windows.h>

#include <cstddef>
#include <vector>

#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

#include "liquid_glass_layout.h"
#include "xaml_tap_protocol.h"

namespace prism::core::xaml_tap {

inline constexpr UINT_PTR kLiquidGlassAnimationTimerId = 0x4C47u;
inline constexpr UINT kLiquidGlassAnimationTimerMs = 15u;

/// Renders the optical Liquid Glass material exclusively for the
/// liquid-glass-light and liquid-glass-dark modes.
///
/// Responsibilities:
///  - Ultra-transparent body: AcrylicBrush(BackgroundSource::Backdrop) with a
///    minimal tint scaled from zero by the opacity slider (Light: #FFFFFF with
///    TintOpacity 0.00-0.06 and TintLuminosityOpacity 0.00-0.15; Dark:
///    #0B0E14 with 0.00-0.14 and 0.00-0.18) so the wallpaper stays vivid.
///  - Thick double 3D lens bevel:
///      * BackgroundFill (outer capsule): 1.8 px diagonal LinearGradientBrush
///        Stroke with bright #F5FFFFFF peaks at the top-left and bottom-right
///        corners and #40FFFFFF (Light) / #28FFFFFF (Dark) in the middle, plus
///        ThemeShadow elevation with Translation(0, 0, 16).
///      * BackgroundStroke (inner bevel, IsHitTestVisible = false): nested
///        exactly inside the outer capsule (Width/Height - 3.6, margin +1.8,
///        radius = (Height - 3.6) / 2) with a 1.0 px inverted diagonal Stroke
///        (#38000000 top-left refraction shadow to #85FFFFFF bottom-right
///        counter-light) and a subtle vertical Fill (#2AFFFFFF top shine,
///        #00FFFFFF middle, #18000000 inner bottom shadow).
///  - Inner glass pill on the focused taskbar app: a lightweight Rectangle is
///    inserted in the same Panel as the capsule (tracked and removed on
///    restore), sized around the active TaskListButton with RadiusX = RadiusY
///    = Height / 2, #CCFFFFFF 1.2 px border and #24FFFFFF (Light) / #18FFFFFF
///    (Dark) translucent fill, sliding smoothly when the active window changes.
///    Any risk (no Panel parent, no active button detected, WinRT failure)
///    fails closed and keeps the double bevel untouched.
///  - Floating capsule: RadiusX = RadiusY = Height / 2, small vertical margin
///    and width measured from the visible taskbar buttons inside the main
///    TaskbarFrame, animated over 150 ms with an ease-out curve.
///
/// Every WinRT/XAML access is wrapped in try/catch. Before the first change to
/// a tile, its original local Fill/Stroke/StrokeThickness/Shadow/Translation/
/// IsHitTestVisible/Width/Height/Margin/alignments/RadiusX/RadiusY values are
/// captured and restored exactly by restore_all() or forget_shape().
class LiquidGlassRenderer {
public:
    LiquidGlassRenderer() = default;
    ~LiquidGlassRenderer();

    LiquidGlassRenderer(const LiquidGlassRenderer&) = delete;
    LiquidGlassRenderer& operator=(const LiquidGlassRenderer&) = delete;

    /// Registers the shape (first call captures its original local values) and
    /// applies the glass material, outer specular stroke or inner bevel.
    void apply_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape,
                     bool stroke,
                     FillMode mode,
                     double sliderOpacity) noexcept;

    /// Measures visible taskbar buttons inside the main TaskbarFrame, locates
    /// the focused TaskListButton (CommonStates Active* visual state) and
    /// updates or animates the floating capsule and inner glass pill geometry.
    /// Returns false when no buttons could be measured (the caller keeps the
    /// previous/original geometry). targetPill is zero/invalid when no active
    /// button was found (fail-closed: the double bevel stays intact).
    bool refresh_layout(HWND controlWindow,
                        bool animate,
                        CapsuleLayout& targetLayout,
                        PillLayout& targetPill,
                        bool& hasActivePill,
                        std::size_t& visibleButtons,
                        double& minLeft,
                        double& maxRight) noexcept;

    /// Advances the capsule/pill animation. Returns true while it is running.
    bool tick_animation() noexcept;

    /// Restores a single shape and stops tracking it (element removed/rebound).
    void forget_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape) noexcept;

    /// Removes the injected pill and restores every tracked shape exactly,
    /// clearing all renderer state.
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
        winrt::Windows::Foundation::IInspectable savedIsHitTestVisible{nullptr};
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
    void apply_entry_layout(GlassShape& entry, const CapsuleLayout& outerLayout) noexcept;
    void apply_layout_to_all(const CapsuleLayout& layout) noexcept;
    [[nodiscard]] bool measure_buttons(winrt::Windows::UI::Xaml::FrameworkElement const& taskbarFrame,
                                       double& contentLeft,
                                       double& contentRight,
                                       std::size_t& count,
                                       bool& activeFound,
                                       double& activeLeft,
                                       double& activeRight) const noexcept;

    /// Ensures the inner pill Rectangle is attached to the same Panel as the
    /// capsule reference shape. Returns false (fail-closed) on any failure.
    bool ensure_pill(winrt::Windows::UI::Xaml::Shapes::Shape const& reference) noexcept;
    void update_pill_style() noexcept;
    void apply_pill_layout(const PillLayout& layout) noexcept;
    void remove_pill() noexcept;
    bool start_timer(HWND window) noexcept;
    void stop_timer() noexcept;

    std::vector<GlassShape> shapes_;
    winrt::Windows::UI::Xaml::Shapes::Rectangle pill_{nullptr};
    winrt::weak_ref<winrt::Windows::UI::Xaml::Controls::Panel> pillParent_{};
    bool pillInCanvas_{false};
    FillMode mode_{FillMode::Default};

    CapsuleLayout currentLayout_{};
    CapsuleLayout targetLayout_{};
    CapsuleLayout animationStartLayout_{};
    PillLayout currentPill_{};
    PillLayout targetPill_{};
    PillLayout animationStartPill_{};
    unsigned long long animationStartTick_{0};
    bool hasLayout_{false};
    bool animating_{false};
    HWND timerWindow_{nullptr};
};

} // namespace prism::core::xaml_tap
