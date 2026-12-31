#pragma once

#include <Windows.h>

#include <cstddef>
#include <vector>

#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

#include "liquid_glass_layout.h"
#include "xaml_tap_protocol.h"

namespace prism::core::xaml_tap {

inline constexpr UINT_PTR kLiquidGlassAnimationTimerId = 0x4C47u;
inline constexpr UINT kLiquidGlassAnimationTimerMs = 16u;

/// Renders the optical Liquid Glass material exclusively for the
/// liquid-glass-light and liquid-glass-dark modes.
///
/// Responsibilities:
///  - Ultra-transparent body: AcrylicBrush(BackgroundSource::Backdrop) with a
///    minimal tint scaled from zero by the opacity slider (Light: #FFFFFF,
///    Dark: #0B0E14) so the wallpaper stays vivid.
///  - Organic 1.25 px outer rim on BackgroundFill: vertical LinearGradientBrush
///    (light #A8FFFFFF top / #65FFFFFF base, dark #78FFFFFF top / #45FFFFFF
///    base, #06FFFFFF sides) scaled by the user's specular intensity, with an
///    internal convex-lens gradient overlay (#42FFFFFF top smoothing to
///    #00FFFFFF) and a subtle composition DropShadow on a sibling SpriteVisual
///    when supported (with a guarded ThemeShadow fallback).
///  - Subtle 0.6 px inner bevel on BackgroundStroke nested 1.8 px inside the
///    outer capsule with the inverted refraction stroke and vertical fill.
///  - Pointer specular reflection: the TaskbarFrame pointer position drives a
///    smoothly interpolated horizontal luminous highlight inside the capsule.
///  - Inner crystal pill on the focused taskbar app (#42FFFFFF Light /
///    #2EFFFFFF Dark, 1.15 px specular gradient border #B8FFFFFF/#38FFFFFF/
///    #75FFFFFF plus a subtle top inner glow) driven by a stateful damped
///    spring (~240-280 ms) on a 16 ms timer: left/width have separate current
///    and target values plus velocities, so switching apps redirects from the
///    intermediate position without restarting, with a slight velocity-based
///    liquid stretch. The timer stops once both axes are within 0.5 px.
///  - Secondary floating tray capsule wrapping the system tray/clock markers
///    with the same material, rim and convex lens when enabled.
///  - Native artifact cleanup: the native square hover/selection backgrounds
///    of TaskListButton and ExperienceToggleButton elements are neutralized,
///    including internal Border/Rectangle/Grid plates found by a deep visual
///    subtree scan (original Opacity and BorderThickness are snapshotted, then
///    Opacity = 0 and BorderThickness = 0 are applied so VisualState changes
///    cannot repaint the square; FocusVisualPrimary/SecondaryThickness are
///    zeroed on the button and all values are restored later). Icons and
///    RunningIndicator ticks remain visible. A soft translucent hover highlight
///    is injected on PointerEntered/PointerExited.
///
/// Every WinRT/XAML access is wrapped in try/catch and fails closed. Every
/// modified or injected property is captured and restored exactly by
/// restore_all() or forget_shape().
class LiquidGlassRenderer {
public:
    LiquidGlassRenderer() = default;
    ~LiquidGlassRenderer();

    LiquidGlassRenderer(const LiquidGlassRenderer&) = delete;
    LiquidGlassRenderer& operator=(const LiquidGlassRenderer&) = delete;

    /// Registers the shape (first call captures its original local values) and
    /// applies the glass material, organic outer rim or inner bevel.
    void apply_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape,
                     bool stroke,
                     FillMode mode,
                     double sliderOpacity,
                     double specularIntensity,
                     bool trayCapsule) noexcept;

    /// Measures visible taskbar buttons inside the main TaskbarFrame, locates
    /// the focused TaskListButton (CommonStates Active* visual state), locates
    /// the tray/clock markers, cleans native artifacts and updates or animates
    /// the floating capsule, tray capsule, pointer reflection and glass pill.
    /// Returns false when no buttons could be measured (the caller keeps the
    /// previous/original geometry). targetPill is zero/invalid when no active
    /// button was found (fail-closed: the bevels stay intact).
    bool refresh_layout(HWND controlWindow,
                        bool animate,
                        CapsuleLayout& targetLayout,
                        PillLayout& targetPill,
                        bool& hasActivePill,
                        std::size_t& visibleButtons,
                        double& minLeft,
                        double& maxRight) noexcept;

    /// Advances capsule/pill/tray spring animation, pointer reflection smoothing
    /// and hover highlight fade. Returns true while any animation is running.
    bool tick_animation() noexcept;

    /// Restores a single shape and stops tracking it (element removed/rebound).
    void forget_shape(winrt::Windows::UI::Xaml::Shapes::Shape const& shape) noexcept;

    /// Removes all injected elements and restores every modified property
    /// exactly, clearing all renderer state.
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

    struct PropertyOverride {
        winrt::weak_ref<winrt::Windows::UI::Xaml::UIElement> element{};
        winrt::Windows::UI::Xaml::DependencyProperty property{nullptr};
        winrt::Windows::Foundation::IInspectable saved{nullptr};
        winrt::Windows::Foundation::IInspectable applied{nullptr};
    };

    struct HoverAttachment {
        winrt::weak_ref<winrt::Windows::UI::Xaml::UIElement> button{};
        winrt::event_token enteredToken{};
        winrt::event_token exitedToken{};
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
                                       double& activeRight,
                                       bool& trayFound,
                                       double& trayLeft,
                                       double& trayRight) noexcept;

    /// Injected element management (lens, pointer highlight, tray capsule, pill,
    /// pill glow and hover highlight) anchored after the tracked background shapes.
    bool ensure_overlays(winrt::Windows::UI::Xaml::Shapes::Shape const& reference) noexcept;
    void remove_overlays() noexcept;
    void update_overlay_styles() noexcept;
    void apply_main_overlays(const CapsuleLayout& layout) noexcept;
    void apply_tray_layout(const CapsuleLayout& layout) noexcept;
    void apply_pill_layout(const PillLayout& layout) noexcept;
    void apply_hover_layout(const PillLayout& layout) noexcept;
    void update_pointer_brush() noexcept;

    /// Composition DropShadow attached to a sibling SpriteVisual behind the
    /// capsule, with guarded fallback to ThemeShadow.
    bool ensure_composition_shadow(winrt::Windows::UI::Xaml::Shapes::Shape const& shape) noexcept;
    void update_composition_shadow(const CapsuleLayout& layout) noexcept;
    void remove_composition_shadow() noexcept;

    /// Pointer tracking on the TaskbarFrame (RAII event_revoker) and smooth
    /// focus point interpolation.
    bool ensure_pointer_hooks(winrt::Windows::UI::Xaml::FrameworkElement const& taskbarFrame) noexcept;
    void release_pointer_hooks() noexcept;
    void on_frame_pointer_moved(winrt::Windows::UI::Xaml::UIElement const& frame,
                                winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs const& args) noexcept;
    void on_frame_pointer_exited() noexcept;
    bool update_pointer_smoothing(double deltaMs) noexcept;

    /// Per-button hover event tokens and artifact overrides for TaskListButton
    /// and ExperienceToggleButton.
    void attach_button_hover(winrt::Windows::UI::Xaml::UIElement const& button) noexcept;
    void release_button_hover() noexcept;
    void on_button_pointer_entered(winrt::Windows::UI::Xaml::UIElement const& button) noexcept;
    void on_button_pointer_exited(winrt::Windows::UI::Xaml::UIElement const& button) noexcept;
    bool update_hover_smoothing(double deltaMs) noexcept;

    void neutralize_hover_background(winrt::Windows::UI::Xaml::UIElement const& element) noexcept;
    void neutralize_button_focus_visuals(
        winrt::Windows::UI::Xaml::FrameworkElement const& button) noexcept;
    void neutralize_background_plate(
        winrt::Windows::UI::Xaml::UIElement const& element,
        bool hide_with_opacity) noexcept;
    void inspect_button_subtree(
        winrt::Windows::UI::Xaml::FrameworkElement const& button) noexcept;
    bool inspect_button_descendants(
        winrt::Windows::UI::Xaml::DependencyObject const& node,
        int depth,
        std::size_t& visited,
        double buttonWidth,
        double buttonHeight) noexcept;
    void reassert_artifacts() noexcept;
    void restore_artifacts() noexcept;
    void override_property(winrt::Windows::UI::Xaml::UIElement const& element,
                           winrt::Windows::UI::Xaml::DependencyProperty const& property,
                           winrt::Windows::Foundation::IInspectable const& value) noexcept;

    /// RAII owner for the animation timer: KillTimer is guaranteed on reset,
    /// Restore and renderer destruction.
    struct AnimationTimer {
        HWND window{nullptr};

        AnimationTimer() = default;
        AnimationTimer(const AnimationTimer&) = delete;
        AnimationTimer& operator=(const AnimationTimer&) = delete;
        ~AnimationTimer() { reset(); }

        void reset() noexcept {
            if (window != nullptr) {
                (void)KillTimer(window, kLiquidGlassAnimationTimerId);
                window = nullptr;
            }
        }
    };

    bool start_timer(HWND window) noexcept;
    void stop_timer() noexcept;
    void ensure_tick_timer() noexcept;

    std::vector<GlassShape> shapes_;
    std::vector<PropertyOverride> propertyOverrides_;
    std::vector<HoverAttachment> hoverAttachments_;

    winrt::Windows::UI::Xaml::Shapes::Rectangle lens_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle pointer_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle pill_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle pillHighlight_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle hoverHighlight_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle trayOuter_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle trayBevel_{nullptr};
    winrt::Windows::UI::Xaml::Shapes::Rectangle trayLens_{nullptr};

    winrt::Windows::UI::Xaml::Media::LinearGradientBrush pointerBrush_{nullptr};

    winrt::weak_ref<winrt::Windows::UI::Xaml::Controls::Panel> overlayParent_{};
    bool overlaysInCanvas_{false};
    bool overlaysReady_{false};

    winrt::weak_ref<winrt::Windows::UI::Xaml::FrameworkElement> taskbarFrame_{};
    winrt::Windows::UI::Xaml::UIElement::PointerMoved_revoker framePointerMoved_{};
    winrt::Windows::UI::Xaml::UIElement::PointerExited_revoker framePointerExited_{};
    bool frameHooksAttached_{false};

    winrt::weak_ref<winrt::Windows::UI::Xaml::UIElement> hoveredButton_{};
    PillLayout hoverLayout_{};

    winrt::Windows::UI::Composition::SpriteVisual shadowVisual_{nullptr};
    winrt::Windows::UI::Composition::DropShadow dropShadow_{nullptr};
    winrt::Windows::UI::Composition::ContainerVisual shadowParent_{nullptr};
    winrt::weak_ref<winrt::Windows::UI::Xaml::Shapes::Shape> shadowAnchor_{};
    bool compositionShadowActive_{false};

    FillMode mode_{FillMode::Default};
    double sliderOpacity_{0.0};
    double specularIntensity_{1.0};
    bool trayCapsuleEnabled_{true};

    CapsuleLayout currentLayout_{};
    CapsuleLayout targetLayout_{};
    CapsuleLayout animationStartLayout_{};
    CapsuleLayout currentTray_{};
    CapsuleLayout targetTray_{};
    CapsuleLayout animationStartTray_{};
    PillLayout currentPill_{};
    PillLayout targetPill_{};
    PillSpringState pillSpring_{};
    bool pillSpringUsable_{false};
    bool pillSpringActive_{false};
    unsigned long long animationStartTick_{0};
    bool hasLayout_{false};
    bool trayWasUsable_{false};
    bool animating_{false};

    // Pointer specular reflection state (normalized focus 0..1 inside capsule).
    double pointerFocus_{0.5};
    double pointerTargetFocus_{0.5};
    double pointerOpacity_{0.0};
    double pointerTargetOpacity_{0.0};
    bool pointerActive_{false};

    // Hover highlight fade state.
    double hoverOpacity_{0.0};
    double hoverTargetOpacity_{0.0};
    bool hoverVisible_{false};

    unsigned long long lastTick_{0};
    HWND controlWindow_{nullptr};
    AnimationTimer timer_{};
};

} // namespace prism::core::xaml_tap
