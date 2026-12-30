#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "prism/core/taskbar_mode.h"

#include "test_support.h"

namespace {

using namespace prism::core;

class TestMode final : public ITaskbarMode {
public:
    explicit TestMode(std::wstring id) : id_(std::move(id)) {}

    [[nodiscard]] std::wstring_view Id() const noexcept override { return id_; }
    [[nodiscard]] std::wstring_view DisplayName() const noexcept override { return L"Test mode"; }
    [[nodiscard]] bool UsesXamlDiagnostics() const noexcept override { return false; }
    [[nodiscard]] Status Validate(const PrismSettings&) const override { return Status::Ok(); }
    Status Apply(ModeContext&) override { return Status::Ok(); }
    void Restore(ModeContext&) noexcept override {}

private:
    std::wstring id_;
};

} // namespace

TEST_CASE("register_builtin_modes registers the four contract modes", "[registry]") {
    TaskbarModeRegistry registry;
    register_builtin_modes(registry);

    const std::vector<std::wstring> ids = registry.Ids();
    REQUIRE(ids.size() == 4);
    REQUIRE(registry.Find(L"default") != nullptr);
    REQUIRE(registry.Find(L"clear") != nullptr);
    REQUIRE(registry.Find(L"blur") != nullptr);
    REQUIRE(registry.Find(L"acrylic") != nullptr);
    REQUIRE(registry.Find(L"transparent") == nullptr);
    REQUIRE(registry.Find(L"mica") == nullptr);
    REQUIRE(registry.Find(L"missing") == nullptr);

    REQUIRE(registry.Find(L"default")->UsesXamlDiagnostics() == false);
    REQUIRE(registry.Find(L"clear")->UsesXamlDiagnostics() == true);
    REQUIRE(registry.Find(L"blur")->UsesXamlDiagnostics() == true);
    REQUIRE(registry.Find(L"acrylic")->UsesXamlDiagnostics() == true);

    for (const auto& id : ids) {
        REQUIRE_FALSE(registry.Find(id)->DisplayName().empty());
    }
}

TEST_CASE("TaskbarModeRegistry supports custom plugin strategies", "[registry]") {
    TaskbarModeRegistry registry;
    registry.Register(std::make_unique<TestMode>(L"custom-mode"));

    ITaskbarMode* mode = registry.Find(L"custom-mode");
    REQUIRE(mode != nullptr);
    REQUIRE(mode->Id() == L"custom-mode");
    REQUIRE(registry.Ids().size() == 1);
}

TEST_CASE("TaskbarModeRegistry rejects invalid registrations", "[registry]") {
    TaskbarModeRegistry registry;

    REQUIRE_THROWS_AS(registry.Register(nullptr), std::invalid_argument);
    REQUIRE_THROWS_AS(registry.Register(std::make_unique<TestMode>(L"")), std::invalid_argument);

    registry.Register(std::make_unique<TestMode>(L"duplicate"));
    REQUIRE_THROWS_AS(registry.Register(std::make_unique<TestMode>(L"duplicate")), std::invalid_argument);
}

TEST_CASE("built-in modes accept valid settings and reject invalid tint", "[registry]") {
    TaskbarModeRegistry registry;
    register_builtin_modes(registry);

    const PrismSettings valid = tests::make_settings(L"clear");
    PrismSettings invalid = valid;
    invalid.taskbar.tintColor = L"not-a-color";

    for (const std::wstring id : {L"default", L"clear", L"blur", L"acrylic"}) {
        ITaskbarMode* mode = registry.Find(id);
        REQUIRE(mode != nullptr);
        REQUIRE(mode->Validate(valid).ok());
        if (id != L"default") {
            REQUIRE(mode->Validate(invalid).code == ErrorCode::InvalidSettings);
        }
    }
}
