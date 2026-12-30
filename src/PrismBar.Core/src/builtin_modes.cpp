#include "prism/core/taskbar_mode.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "xaml_tap_protocol.h"

namespace prism::core {
namespace {

std::uint32_t tint_rgb(const PrismSettings& settings) noexcept {
    std::uint32_t rgb = 0x202020u;
    (void)parse_hex_rgb(settings.taskbar.tintColor, rgb);
    return rgb;
}

Status validate_common(const PrismSettings& settings) noexcept {
    std::uint32_t rgb = 0;
    if (!parse_hex_rgb(settings.taskbar.tintColor, rgb)) {
        return Status::Error(ErrorCode::InvalidSettings, L"taskbar.tintColor must match #RRGGBB.");
    }
    return Status::Ok();
}

void log_message(const ModeContext& context, std::wstring_view message) {
    if (context.log) {
        context.log(message);
    }
}

void apply_xaml_if_available(ModeContext& context, XamlBackdrop backdrop) {
    if (backdrop == XamlBackdrop::Default) {
        return;
    }

    if (!context.xaml.IsAvailable()) {
        log_message(context,
                    L"XAML Diagnostics bridge unavailable; applied only the DWM/User32 compatibility path.");
        return;
    }

    XamlTaskbarStyle style;
    style.backdrop = backdrop;
    style.tintRgb = tint_rgb(context.settings);
    style.tintOpacity = context.settings.taskbar.tintOpacity;
    style.blurRadius = context.settings.taskbar.blurRadius;

    const Status status = context.xaml.Apply(style);
    if (!status.ok()) {
        // The DWM compatibility path may still be active (for example on classic
        // taskbars), so XAML failure is reported as a diagnostic rather than a
        // hard failure that would roll back a working fallback.
        log_message(context, L"XAML Diagnostics apply failed; keeping DWM path: " + status.message);
    }
}

class DefaultMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"default"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Padrão do Windows"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return false; }

    [[nodiscard]] Status Validate(const PrismSettings&) const override { return Status::Ok(); }

    Status Apply(ModeContext&) override {
        // The engine already restored the previous mode before calling Apply().
        // Nothing to do: Windows' default taskbar appearance is the target state.
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

class ClearMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"clear"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Clear"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
        // On Windows 11 the XAML taskbar fill is replaced by a transparent
        // SolidColorBrush; the DWM accent supplies the optional tint and remains
        // the compatibility path on classic taskbars.
        const Status status = context.surface.ApplyAccent(
            AccentStyle::TransparentGradient, tint_rgb(context.settings), context.settings.taskbar.tintOpacity);
        if (!status.ok()) {
            return status;
        }

        apply_xaml_if_available(context, XamlBackdrop::Clear);
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

class BlurMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"blur"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Blur"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
        const bool xamlAvailable = context.xaml.IsAvailable();
        const Status status = xamlAvailable
            ? context.surface.ApplyAccent(AccentStyle::TransparentGradient, 0u, 0.0, true)
            : context.surface.ApplyAccent(
                  AccentStyle::BlurBehind, tint_rgb(context.settings), context.settings.taskbar.tintOpacity);
        if (!status.ok()) {
            return status;
        }

        apply_xaml_if_available(context, XamlBackdrop::Blur);
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

class AcrylicMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"acrylic"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Acrylic"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
        const bool xamlAvailable = context.xaml.IsAvailable();
        const Status status = xamlAvailable
            ? context.surface.ApplyAccent(AccentStyle::TransparentGradient, 0u, 0.0, true)
            : context.surface.ApplyAccent(
                  AccentStyle::AcrylicBlurBehind, tint_rgb(context.settings), context.settings.taskbar.tintOpacity);
        if (!status.ok()) {
            return status;
        }

        apply_xaml_if_available(context, XamlBackdrop::Acrylic);
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

class LiquidGlassMode final : public ITaskbarMode {
public:
    constexpr LiquidGlassMode(std::wstring_view id,
                              std::wstring_view displayName,
                              XamlBackdrop backdrop,
                              xaml_tap::FillMode fillMode) noexcept
        : id_(id), displayName_(displayName), backdrop_(backdrop), fillMode_(fillMode) {}

    [[nodiscard]] std::wstring_view Id() const noexcept override { return id_; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return displayName_; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override {
        return validate_common(settings);
    }

    Status Apply(ModeContext& context) override {
        const xaml_tap::OpticalRecipe recipe =
            xaml_tap::ComputeOpticalRecipe(fillMode_, context.settings.taskbar.tintOpacity);
        const std::uint32_t variantRgb = xaml_tap::LiquidGlassTintRgb(fillMode_);

        // DWM fallback used when XAML Diagnostics is unavailable or fails after
        // the transparent base was requested: an acrylic backdrop tinted with
        // the variant's crystalline/obsidian color, scaled from zero.
        const auto apply_dwm_fallback = [&context, variantRgb, recipe]() -> Status {
            return context.surface.ApplyAccent(
                AccentStyle::AcrylicBlurBehind, variantRgb, recipe.tintOpacity);
        };

        if (!context.xaml.IsAvailable()) {
            log_message(context,
                        L"XAML Diagnostics bridge unavailable; Liquid Glass applied the DWM acrylic fallback.");
            return apply_dwm_fallback();
        }

        // Windows 11 22H2+: transparent host-backdrop gradient on the base window
        // so the floating XAML capsule does not reveal a rectangular base fill.
        const Status base = context.surface.ApplyFloatingBase();
        if (!base.ok()) {
            return base;
        }

        XamlTaskbarStyle style;
        style.backdrop = backdrop_;
        style.tintRgb = variantRgb;
        style.tintOpacity = context.settings.taskbar.tintOpacity;
        style.blurRadius = context.settings.taskbar.blurRadius;
        style.specularIntensity = context.settings.liquidGlass.specularIntensity;
        style.trayCapsule = context.settings.liquidGlass.trayCapsule;

        const Status status = context.xaml.Apply(style);
        if (status.ok()) {
            return Status::Ok();
        }

        log_message(context,
                    L"XAML Diagnostics apply failed; restoring the base and applying the DWM acrylic fallback: " +
                        status.message);
        context.surface.RestoreAll();
        return apply_dwm_fallback();
    }

    void Restore(ModeContext&) noexcept override {}

private:
    std::wstring_view id_;
    std::wstring_view displayName_;
    XamlBackdrop backdrop_;
    xaml_tap::FillMode fillMode_;
};

} // namespace

void register_builtin_modes(TaskbarModeRegistry& registry) {
    registry.Register(std::make_unique<DefaultMode>());
    registry.Register(std::make_unique<ClearMode>());
    registry.Register(std::make_unique<BlurMode>());
    registry.Register(std::make_unique<AcrylicMode>());
    registry.Register(std::make_unique<LiquidGlassMode>(L"liquid-glass-light",
                                                        L"Liquid Glass (Claro)",
                                                        XamlBackdrop::LiquidGlassLight,
                                                        xaml_tap::FillMode::LiquidGlassLight));
    registry.Register(std::make_unique<LiquidGlassMode>(L"liquid-glass-dark",
                                                        L"Liquid Glass (Escuro)",
                                                        XamlBackdrop::LiquidGlassDark,
                                                        xaml_tap::FillMode::LiquidGlassDark));
}

} // namespace prism::core
