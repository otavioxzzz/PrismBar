#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "test_support.h"
#include "xaml_tap_protocol.h"

namespace {

using namespace prism::core;

bool contains_log(const std::vector<std::wstring>& logs, std::wstring_view needle) {
    return std::any_of(logs.begin(), logs.end(), [needle](const std::wstring& line) {
        return line.find(needle) != std::wstring::npos;
    });
}

} // namespace

TEST_CASE("Engine applies default mode without changing the taskbar", "[engine]") {
    tests::EngineFixture fixture;

    const Status status = fixture.engine.Apply(tests::make_settings(L"default"));
    REQUIRE(status.ok());

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"default");
    REQUIRE(state.applied);
    REQUIRE_FALSE(state.xamlAvailable);

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore"});
    REQUIRE_FALSE(fixture.surface.HasChanges());
    REQUIRE(fixture.observer.states.size() == 1);
    REQUIRE(fixture.observer.errors.empty());
}

TEST_CASE("Clear mode applies DWM accent and reports unavailable XAML bridge", "[engine]") {
    tests::EngineFixture fixture;

    const Status status = fixture.engine.Apply(tests::make_settings(L"clear", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"clear");
    REQUIRE(state.applied);
    REQUIRE_FALSE(state.xamlAvailable);

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.accent"});
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::TransparentGradient);
    REQUIRE(fixture.surface.lastAccentRgb == 0x112233u);
    REQUIRE(fixture.surface.lastAccentOpacity == 0.5);
    REQUIRE_FALSE(fixture.surface.lastHostBackdrop);
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore"});
    REQUIRE(fixture.xaml.applied.empty());
    REQUIRE(fixture.surface.HasChanges());
    REQUIRE(contains_log(fixture.logs, L"XAML Diagnostics bridge unavailable"));
}

TEST_CASE("Clear mode forwards the Clear backdrop to an available XAML bridge", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"clear", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.xaml.applied.size() == 1);
    REQUIRE(fixture.xaml.applied.front().backdrop == XamlBackdrop::Clear);
    REQUIRE(fixture.xaml.applied.front().tintRgb == 0x112233u);
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::TransparentGradient);
}

TEST_CASE("Blur mode applies a host-backdrop accent and XAML Blur brush", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"blur", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.accent"});
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::TransparentGradient);
    REQUIRE(fixture.surface.lastAccentRgb == 0u);
    REQUIRE(fixture.surface.lastAccentOpacity == 0.0);
    REQUIRE(fixture.surface.lastHostBackdrop);

    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.xaml.applied.size() == 1);
    REQUIRE(fixture.xaml.applied.front().backdrop == XamlBackdrop::Blur);
    REQUIRE(fixture.xaml.applied.front().tintRgb == 0x112233u);
    REQUIRE(fixture.xaml.applied.front().tintOpacity == 0.5);
}

TEST_CASE("Blur mode falls back to the DWM blur accent when XAML is unavailable", "[engine]") {
    tests::EngineFixture fixture;

    const Status status = fixture.engine.Apply(tests::make_settings(L"blur", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::BlurBehind);
    REQUIRE(fixture.surface.lastAccentRgb == 0x112233u);
    REQUIRE(fixture.surface.lastAccentOpacity == 0.5);
    REQUIRE(fixture.xaml.applied.empty());
}

TEST_CASE("Acrylic mode forwards tint and blur to an available XAML bridge", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"acrylic", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.accent"});
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::TransparentGradient);
    REQUIRE(fixture.surface.lastAccentRgb == 0u);
    REQUIRE(fixture.surface.lastHostBackdrop);
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.xaml.applied.size() == 1);

    const XamlTaskbarStyle& style = fixture.xaml.applied.front();
    REQUIRE(style.backdrop == XamlBackdrop::Acrylic);
    REQUIRE(style.tintRgb == 0x112233u);
    REQUIRE(style.tintOpacity == 0.5);
    REQUIRE(style.blurRadius == 12.0);

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"acrylic");
    REQUIRE(state.applied);
    REQUIRE(state.xamlAvailable);
}

TEST_CASE("Acrylic mode falls back to the DWM acrylic accent when XAML is unavailable", "[engine]") {
    tests::EngineFixture fixture;

    const Status status = fixture.engine.Apply(tests::make_settings(L"acrylic", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::AcrylicBlurBehind);
    REQUIRE(fixture.surface.lastAccentRgb == 0x112233u);
    REQUIRE(fixture.surface.lastAccentOpacity == 0.5);
    REQUIRE(fixture.xaml.applied.empty());
}

TEST_CASE("Switching modes always restores the previous mode before applying the next", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"clear")).ok());
    fixture.surface.events.clear();
    fixture.xaml.events.clear();

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"acrylic")).ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.accent"});
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.engine.State().activeMode == L"acrylic");
}

TEST_CASE("Failed apply rolls back and re-applies the previously active mode", "[engine]") {
    tests::EngineFixture fixture;

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"clear")).ok());
    fixture.surface.events.clear();
    fixture.xaml.events.clear();

    fixture.surface.accentFailure = [](AccentStyle style, std::uint32_t, double) {
        return style == AccentStyle::AcrylicBlurBehind;
    };

    const Status status = fixture.engine.Apply(tests::make_settings(L"acrylic"));
    REQUIRE_FALSE(status.ok());
    REQUIRE(status.code == ErrorCode::Win32Error);

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"clear");
    REQUIRE(state.applied);
    REQUIRE(fixture.surface.HasChanges());

    REQUIRE(fixture.observer.errors.size() == 1);
    REQUIRE(fixture.observer.errors.front().code == ErrorCode::Win32Error);

    // Deactivate -> failed acrylic apply -> rollback restore -> re-apply previous mode.
    REQUIRE(fixture.surface.events ==
            std::vector<std::string>{"surface.restore", "surface.accent", "surface.restore", "surface.accent"});
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.restore"});
}

TEST_CASE("Failed first apply leaves the engine inactive and clean", "[engine]") {
    tests::EngineFixture fixture;
    fixture.surface.accentFailure = [](AccentStyle, std::uint32_t, double) { return true; };

    const Status status = fixture.engine.Apply(tests::make_settings(L"clear"));
    REQUIRE_FALSE(status.ok());
    REQUIRE(status.code == ErrorCode::Win32Error);

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"default");
    REQUIRE_FALSE(state.applied);
    REQUIRE_FALSE(fixture.surface.HasChanges());
    REQUIRE(fixture.surface.events ==
            std::vector<std::string>{"surface.restore", "surface.accent", "surface.restore"});
    REQUIRE(fixture.observer.errors.size() == 1);
}

TEST_CASE("Unknown modes and invalid settings are rejected before touching the taskbar", "[engine]") {
    tests::EngineFixture fixture;

    SECTION("unknown mode") {
        const Status status = fixture.engine.Apply(tests::make_settings(L"does-not-exist"));
        REQUIRE_FALSE(status.ok());
        REQUIRE(status.code == ErrorCode::ModeNotFound);
        REQUIRE(fixture.surface.events.empty());
        REQUIRE(fixture.observer.errors.size() == 1);
        REQUIRE_FALSE(fixture.engine.State().applied);
    }

    SECTION("legacy mode id is no longer registered") {
        const Status status = fixture.engine.Apply(tests::make_settings(L"transparent"));
        REQUIRE_FALSE(status.ok());
        REQUIRE(status.code == ErrorCode::ModeNotFound);
        REQUIRE(fixture.surface.events.empty());
    }

    SECTION("invalid settings") {
        PrismSettings settings = tests::make_settings(L"clear");
        settings.behavior.restoreOnExit = false;

        const Status status = fixture.engine.Apply(settings);
        REQUIRE_FALSE(status.ok());
        REQUIRE(status.code == ErrorCode::InvalidSettings);
        REQUIRE(fixture.surface.events.empty());
        REQUIRE(fixture.observer.errors.size() == 1);
    }
}

TEST_CASE("XAML apply failure is reported as a non-fatal diagnostic", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;
    fixture.xaml.failApply = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"clear"));
    REQUIRE(status.ok());
    REQUIRE(fixture.engine.State().activeMode == L"clear");
    REQUIRE(fixture.engine.State().applied);
    REQUIRE(fixture.surface.HasChanges());
    REQUIRE(contains_log(fixture.logs, L"XAML Diagnostics apply failed"));
}

TEST_CASE("Restore returns to the default state and allows applying again", "[engine]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;
    REQUIRE(fixture.engine.Apply(tests::make_settings(L"acrylic")).ok());
    fixture.surface.events.clear();
    fixture.xaml.events.clear();

    fixture.engine.Restore();

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"default");
    REQUIRE_FALSE(state.applied);
    REQUIRE_FALSE(fixture.surface.HasChanges());
    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore"});
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore"});
    REQUIRE_FALSE(fixture.observer.states.empty());
    REQUIRE(fixture.observer.states.back().activeMode == L"default");
    REQUIRE_FALSE(fixture.observer.states.back().applied);

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"clear")).ok());
    REQUIRE(fixture.engine.State().activeMode == L"clear");
}

TEST_CASE("Engine restores the taskbar when destroyed", "[engine]") {
    TaskbarModeRegistry registry;
    register_builtin_modes(registry);
    tests::FakeTaskbarSurface surface;
    tests::FakeXamlBridge xaml;
    xaml.available = true;

    {
        Engine engine(registry, surface, xaml);
        REQUIRE(engine.Apply(tests::make_settings(L"acrylic")).ok());
        REQUIRE(surface.HasChanges());
    }

    REQUIRE_FALSE(surface.HasChanges());
    REQUIRE(surface.events.back() == "surface.restore");
    REQUIRE(xaml.events.back() == "xaml.restore");
}

TEST_CASE("Liquid Glass Light applies the floating DWM base and forwards the light XAML backdrop", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    PrismSettings settings = tests::make_settings(L"liquid-glass-light", L"#112233", 0.5, 12.0);
    settings.liquidGlass.specularIntensity = 0.4;
    settings.liquidGlass.trayCapsule = false;
    const Status status = fixture.engine.Apply(settings);
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.floatingBase"});
    REQUIRE(fixture.surface.floatingBaseCalls == 1);
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.xaml.applied.size() == 1);

    const XamlTaskbarStyle& style = fixture.xaml.applied.front();
    REQUIRE(style.backdrop == XamlBackdrop::LiquidGlassLight);
    REQUIRE(style.tintRgb == xaml_tap::kLiquidGlassLightTintRgb);
    REQUIRE(style.tintOpacity == 0.5);
    REQUIRE(style.blurRadius == 12.0);
    REQUIRE(style.specularIntensity == 0.4);
    REQUIRE_FALSE(style.trayCapsule);

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"liquid-glass-light");
    REQUIRE(state.applied);
    REQUIRE(fixture.surface.HasChanges());
}

TEST_CASE("Liquid Glass Dark applies the floating DWM base and forwards the dark XAML backdrop", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"liquid-glass-dark", L"#112233", 0.25, 8.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.floatingBase"});
    REQUIRE(fixture.xaml.applied.size() == 1);

    const XamlTaskbarStyle& style = fixture.xaml.applied.front();
    REQUIRE(style.backdrop == XamlBackdrop::LiquidGlassDark);
    REQUIRE(style.tintRgb == xaml_tap::kLiquidGlassDarkTintRgb);
    REQUIRE(style.tintOpacity == 0.25);
    REQUIRE(style.blurRadius == 8.0);
    REQUIRE(style.specularIntensity == 1.0);
    REQUIRE(style.trayCapsule);
    REQUIRE(fixture.engine.State().activeMode == L"liquid-glass-dark");
}

TEST_CASE("Switching between Liquid Glass variants restores before applying", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"liquid-glass-light")).ok());
    fixture.surface.events.clear();
    fixture.xaml.events.clear();
    fixture.xaml.applied.clear();

    REQUIRE(fixture.engine.Apply(tests::make_settings(L"liquid-glass-dark")).ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.floatingBase"});
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.xaml.applied.size() == 1);
    REQUIRE(fixture.xaml.applied.front().backdrop == XamlBackdrop::LiquidGlassDark);
    REQUIRE(fixture.engine.State().activeMode == L"liquid-glass-dark");
}

TEST_CASE("Liquid Glass falls back to the DWM acrylic accent when XAML is unavailable", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;

    const Status status = fixture.engine.Apply(tests::make_settings(L"liquid-glass-dark", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events == std::vector<std::string>{"surface.restore", "surface.accent"});
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::AcrylicBlurBehind);
    REQUIRE(fixture.surface.lastAccentRgb == xaml_tap::kLiquidGlassDarkTintRgb);
    REQUIRE(std::abs(fixture.surface.lastAccentOpacity - (0.5 * xaml_tap::kLiquidGlassDarkTintOpacityScale)) <= 1e-9);
    REQUIRE(fixture.surface.floatingBaseCalls == 0);
    REQUIRE(fixture.xaml.applied.empty());
    REQUIRE(contains_log(fixture.logs, L"Liquid Glass applied the DWM acrylic fallback"));
}

TEST_CASE("Liquid Glass restores the floating base and falls back when XAML apply fails", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;
    fixture.xaml.failApply = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"liquid-glass-light", L"#112233", 0.5, 12.0));
    REQUIRE(status.ok());

    REQUIRE(fixture.surface.events ==
            std::vector<std::string>{"surface.restore", "surface.floatingBase", "surface.restore", "surface.accent"});
    REQUIRE(fixture.surface.lastAccentStyle == AccentStyle::AcrylicBlurBehind);
    REQUIRE(fixture.surface.lastAccentRgb == xaml_tap::kLiquidGlassLightTintRgb);
    REQUIRE(std::abs(fixture.surface.lastAccentOpacity - (0.5 * xaml_tap::kLiquidGlassLightTintOpacityScale)) <= 1e-9);
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.apply"});
    REQUIRE(fixture.engine.State().activeMode == L"liquid-glass-light");
    REQUIRE(contains_log(fixture.logs, L"applying the DWM acrylic fallback"));
}

TEST_CASE("Liquid Glass rolls back when the floating DWM base is unavailable", "[engine][liquid-glass]") {
    tests::EngineFixture fixture;
    fixture.xaml.available = true;
    fixture.surface.floatingBaseFailure = true;

    const Status status = fixture.engine.Apply(tests::make_settings(L"liquid-glass-dark"));
    REQUIRE_FALSE(status.ok());
    REQUIRE(status.code == ErrorCode::NotSupported);

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"default");
    REQUIRE_FALSE(state.applied);
    REQUIRE_FALSE(fixture.surface.HasChanges());
    REQUIRE(fixture.surface.events ==
            std::vector<std::string>{"surface.restore", "surface.floatingBase", "surface.restore"});
    REQUIRE(fixture.xaml.events == std::vector<std::string>{"xaml.restore", "xaml.restore"});
    REQUIRE(fixture.observer.errors.size() == 1);
}

TEST_CASE("Shutdown is idempotent and rejects later Apply calls", "[engine]") {
    tests::EngineFixture fixture;
    REQUIRE(fixture.engine.Apply(tests::make_settings(L"clear")).ok());

    fixture.engine.Shutdown();
    fixture.engine.Shutdown();

    const EngineState state = fixture.engine.State();
    REQUIRE(state.activeMode == L"default");
    REQUIRE_FALSE(state.applied);
    REQUIRE_FALSE(fixture.surface.HasChanges());

    const std::size_t surfaceEvents = fixture.surface.events.size();
    const Status status = fixture.engine.Apply(tests::make_settings(L"clear"));
    REQUIRE_FALSE(status.ok());
    REQUIRE(status.code == ErrorCode::ShuttingDown);
    REQUIRE(fixture.surface.events.size() == surfaceEvents);
}
