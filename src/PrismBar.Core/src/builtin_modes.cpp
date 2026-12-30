#include "prism/core/taskbar_mode.h"

#include <memory>
#include <string>
#include <utility>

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

class TransparentMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"transparent"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Transparente"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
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

class AcrylicMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"acrylic"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Acrílico"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
        const Status status = context.surface.ApplyAccent(
            AccentStyle::AcrylicBlurBehind, tint_rgb(context.settings), context.settings.taskbar.tintOpacity);
        if (!status.ok()) {
            return status;
        }

        apply_xaml_if_available(context, XamlBackdrop::Acrylic);
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

class MicaMode final : public ITaskbarMode {
public:
    [[nodiscard]] std::wstring_view Id() const noexcept override { return L"mica"; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Mica"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return true; }

    [[nodiscard]] Status Validate(const PrismSettings& settings) const override { return validate_common(settings); }

    Status Apply(ModeContext& context) override {
        const Status status = context.surface.ApplySystemBackdrop(SystemBackdrop::MainWindow);
        if (!status.ok()) {
            return status;
        }

        apply_xaml_if_available(context, XamlBackdrop::Mica);
        return Status::Ok();
    }

    void Restore(ModeContext&) noexcept override {}
};

} // namespace

void register_builtin_modes(TaskbarModeRegistry& registry) {
    registry.Register(std::make_unique<DefaultMode>());
    registry.Register(std::make_unique<TransparentMode>());
    registry.Register(std::make_unique<AcrylicMode>());
    registry.Register(std::make_unique<MicaMode>());
}

} // namespace prism::core
