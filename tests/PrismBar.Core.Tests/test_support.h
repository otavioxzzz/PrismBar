#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "prism/core/engine.h"
#include "prism/core/settings.h"
#include "prism/core/taskbar_mode.h"
#include "prism/core/taskbar_surface.h"
#include "prism/core/xaml_diagnostics.h"

namespace prism::core::tests {

class FakeTaskbarSurface final : public ITaskbarSurface {
public:
    std::function<bool(AccentStyle, std::uint32_t, double)> accentFailure;
    bool failBackdrop{false};
    bool floatingBaseFailure{false};
    int floatingBaseCalls{0};
    bool changes{false};
    AccentStyle lastAccentStyle{AccentStyle::Disabled};
    std::uint32_t lastAccentRgb{0};
    double lastAccentOpacity{0.0};
    bool lastHostBackdrop{false};
    std::vector<std::string> events;

    Status ApplyAccent(AccentStyle style,
                       std::uint32_t rgb,
                       double opacity,
                       bool hostBackdrop = false) override {
        events.emplace_back("surface.accent");
        lastAccentStyle = style;
        lastAccentRgb = rgb;
        lastAccentOpacity = opacity;
        lastHostBackdrop = hostBackdrop;
        if (accentFailure && accentFailure(style, rgb, opacity)) {
            return Status::Error(ErrorCode::Win32Error, L"fake accent failure");
        }
        changes = true;
        return Status::Ok();
    }

    Status ApplyFloatingBase() override {
        events.emplace_back("surface.floatingBase");
        ++floatingBaseCalls;
        if (floatingBaseFailure) {
            return Status::Error(ErrorCode::NotSupported, L"fake floating base failure");
        }
        changes = true;
        return Status::Ok();
    }

    Status ApplySystemBackdrop(SystemBackdrop) override {
        events.emplace_back("surface.backdrop");
        if (failBackdrop) {
            return Status::Error(ErrorCode::NotSupported, L"fake backdrop failure");
        }
        changes = true;
        return Status::Ok();
    }

    void RestoreAll() noexcept override {
        events.emplace_back("surface.restore");
        changes = false;
    }

    [[nodiscard]] bool HasChanges() const noexcept override { return changes; }
};

class FakeXamlBridge final : public IXamlDiagnosticsBridge {
public:
    bool available{false};
    bool failApply{false};
    std::vector<XamlTaskbarStyle> applied;
    std::vector<std::string> events;

    [[nodiscard]] bool IsAvailable() const noexcept override { return available; }

    Status Apply(const XamlTaskbarStyle& style) override {
        events.emplace_back("xaml.apply");
        applied.push_back(style);
        if (failApply) {
            return Status::Error(ErrorCode::XamlDiagnosticsUnavailable, L"fake xaml failure");
        }
        return Status::Ok();
    }

    void Restore() noexcept override { events.emplace_back("xaml.restore"); }
};

class FakeObserver final : public IEngineObserver {
public:
    std::vector<EngineState> states;
    std::vector<Status> errors;

    void OnStateChanged(const EngineState& state) noexcept override { states.push_back(state); }
    void OnError(const Status& status) noexcept override { errors.push_back(status); }
};

inline PrismSettings make_settings(std::wstring mode,
                                   std::wstring color = L"#112233",
                                   double opacity = 0.5,
                                   double blur = 12.0) {
    PrismSettings settings;
    settings.activeMode = std::move(mode);
    settings.taskbar.tintColor = std::move(color);
    settings.taskbar.tintOpacity = opacity;
    settings.taskbar.blurRadius = blur;
    return settings;
}

struct EngineFixture {
    TaskbarModeRegistry registry;
    FakeTaskbarSurface surface;
    FakeXamlBridge xaml;
    FakeObserver observer;
    std::vector<std::wstring> logs;
    Engine engine;

    EngineFixture()
        : engine(registry,
                 surface,
                 xaml,
                 &observer,
                 [this](std::wstring_view message) { logs.emplace_back(message); }) {
        register_builtin_modes(registry);
    }
};

} // namespace prism::core::tests
