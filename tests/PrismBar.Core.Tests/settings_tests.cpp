#include <catch2/catch_test_macros.hpp>

#include <Windows.h>

#include <filesystem>
#include <limits>
#include <string>

#include "prism/core/settings.h"

#include "test_support.h"

namespace {

using namespace prism::core;

struct TempDirGuard {
    std::filesystem::path path;

    ~TempDirGuard() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

std::filesystem::path make_temp_dir(const std::wstring& suffix) {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() /
        (L"prismbar-core-tests-" + std::to_wstring(GetCurrentProcessId()) + L"-" + suffix);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    return directory;
}

constexpr const char* kDefaultSettingsJson = R"json({
  "schemaVersion": 2,
  "activeMode": "default",
  "taskbar": {
    "monitorScope": "all",
    "tintColor": "#202020",
    "tintOpacity": 0.65,
    "blurRadius": 24
  },
  "behavior": {
    "applyOnStartup": true,
    "restoreOnExit": true,
    "followExplorerRestarts": true
  }
})json";

} // namespace

TEST_CASE("parse_hex_rgb accepts #RRGGBB values", "[settings]") {
    std::uint32_t rgb = 0;
    REQUIRE(parse_hex_rgb(L"#202020", rgb));
    REQUIRE(rgb == 0x202020u);

    REQUIRE(parse_hex_rgb(L"#aB12fF", rgb));
    REQUIRE(rgb == 0xAB12FFu);

    REQUIRE_FALSE(parse_hex_rgb(L"202020", rgb));
    REQUIRE_FALSE(parse_hex_rgb(L"#20202", rgb));
    REQUIRE_FALSE(parse_hex_rgb(L"#GGGGGG", rgb));
    REQUIRE_FALSE(parse_hex_rgb(L"#20202020", rgb));
}

TEST_CASE("default contract JSON parses into typed settings", "[settings]") {
    auto parsed = parse_settings_json(kDefaultSettingsJson);
    REQUIRE(parsed.ok());

    const PrismSettings& settings = parsed.value();
    REQUIRE(settings.schemaVersion == 2);
    REQUIRE(settings.activeMode == L"default");
    REQUIRE(settings.taskbar.monitorScope == L"all");
    REQUIRE(settings.taskbar.tintColor == L"#202020");
    REQUIRE(settings.taskbar.tintOpacity == 0.65);
    REQUIRE(settings.taskbar.blurRadius == 24.0);
    REQUIRE(settings.behavior.applyOnStartup);
    REQUIRE(settings.behavior.restoreOnExit);
    REQUIRE(settings.behavior.followExplorerRestarts);
    REQUIRE(settings.liquidGlass.specularIntensity == 1.0);
    REQUIRE(settings.liquidGlass.trayCapsule);
}

TEST_CASE("liquidGlass is optional in v2 documents and defaults safely", "[settings]") {
    SECTION("omitted object uses defaults") {
        auto parsed = parse_settings_json(kDefaultSettingsJson);
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().liquidGlass.specularIntensity == 1.0);
        REQUIRE(parsed.value().liquidGlass.trayCapsule);
    }

    SECTION("omitted subfields use defaults") {
        std::string json = kDefaultSettingsJson;
        json.insert(json.find("\"behavior\""), "\"liquidGlass\": {},");
        auto parsed = parse_settings_json(json);
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().liquidGlass.specularIntensity == 1.0);
        REQUIRE(parsed.value().liquidGlass.trayCapsule);
    }

    SECTION("partial object overrides only present fields") {
        std::string json = kDefaultSettingsJson;
        json.insert(json.find("\"behavior\""), "\"liquidGlass\": {\"specularIntensity\": 0.4},");
        auto parsed = parse_settings_json(json);
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().liquidGlass.specularIntensity == 0.4);
        REQUIRE(parsed.value().liquidGlass.trayCapsule);
    }

    SECTION("explicit values are parsed") {
        std::string json = kDefaultSettingsJson;
        json.insert(json.find("\"behavior\""),
                    "\"liquidGlass\": {\"specularIntensity\": 0.35, \"trayCapsule\": false},");
        auto parsed = parse_settings_json(json);
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().liquidGlass.specularIntensity == 0.35);
        REQUIRE_FALSE(parsed.value().liquidGlass.trayCapsule);
    }

    SECTION("out-of-range intensity is rejected") {
        for (const char* value : {"-0.1", "1.01"}) {
            std::string json = kDefaultSettingsJson;
            json.insert(json.find("\"behavior\""),
                        std::string("\"liquidGlass\": {\"specularIntensity\": ") + value + "},");
            auto parsed = parse_settings_json(json);
            REQUIRE_FALSE(parsed.ok());
            REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
        }
    }

    SECTION("wrong types and unknown keys are rejected") {
        std::string wrongType = kDefaultSettingsJson;
        wrongType.insert(wrongType.find("\"behavior\""),
                         "\"liquidGlass\": {\"specularIntensity\": true},");
        REQUIRE_FALSE(parse_settings_json(wrongType).ok());

        std::string notObject = kDefaultSettingsJson;
        notObject.insert(notObject.find("\"behavior\""), "\"liquidGlass\": [],");
        REQUIRE_FALSE(parse_settings_json(notObject).ok());

        std::string unknownKey = kDefaultSettingsJson;
        unknownKey.insert(unknownKey.find("\"behavior\""),
                          "\"liquidGlass\": {\"legacyIni\": true},");
        REQUIRE_FALSE(parse_settings_json(unknownKey).ok());
    }
}

TEST_CASE("schemaVersion 1 documents migrate old mode identifiers explicitly", "[settings]") {
    SECTION("transparent becomes clear") {
        auto parsed = parse_settings_json(R"json({
          "schemaVersion": 1,
          "activeMode": "transparent",
          "taskbar": {"monitorScope":"primary","tintColor":"#A1B2C3","tintOpacity":0.42,"blurRadius":18.5},
          "behavior": {"applyOnStartup":false,"restoreOnExit":true,"followExplorerRestarts":true}
        })json");
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().schemaVersion == 2);
        REQUIRE(parsed.value().activeMode == L"clear");
        REQUIRE(parsed.value().taskbar.monitorScope == L"primary");
        REQUIRE(parsed.value().taskbar.tintColor == L"#A1B2C3");
        REQUIRE(parsed.value().taskbar.tintOpacity == 0.42);
        REQUIRE_FALSE(parsed.value().behavior.applyOnStartup);
    }

    SECTION("mica becomes blur") {
        auto parsed = parse_settings_json(R"json({
          "schemaVersion": 1,
          "activeMode": "mica",
          "taskbar": {"monitorScope":"all","tintColor":"#202020","tintOpacity":0.65,"blurRadius":24},
          "behavior": {"applyOnStartup":true,"restoreOnExit":true,"followExplorerRestarts":true}
        })json");
        REQUIRE(parsed.ok());
        REQUIRE(parsed.value().schemaVersion == 2);
        REQUIRE(parsed.value().activeMode == L"blur");
    }
}

TEST_CASE("validate_settings enforces the settings contract", "[settings]") {
    PrismSettings settings;

    SECTION("valid defaults") {
        REQUIRE(validate_settings(settings).ok());
    }

    SECTION("restoreOnExit must always be true") {
        settings.behavior.restoreOnExit = false;
        const Status status = validate_settings(settings);
        REQUIRE_FALSE(status.ok());
        REQUIRE(status.code == ErrorCode::InvalidSettings);
    }

    SECTION("schema version must match") {
        settings.schemaVersion = 3;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
    }

    SECTION("mode identifiers are restricted") {
        settings.activeMode = L"Invalid Mode";
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings.activeMode = L"";
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
    }

    SECTION("tint opacity and blur bounds") {
        settings.taskbar.tintOpacity = 1.01;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.taskbar.blurRadius = -0.1;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.taskbar.blurRadius = 64.1;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
    }

    SECTION("monitor scope") {
        settings.taskbar.monitorScope = L"secondary";
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
    }

    SECTION("liquidGlass specular intensity bounds") {
        settings.liquidGlass.specularIntensity = -0.01;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.liquidGlass.specularIntensity = 1.01;
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.liquidGlass.specularIntensity = std::numeric_limits<double>::quiet_NaN();
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.liquidGlass.specularIntensity = std::numeric_limits<double>::infinity();
        REQUIRE(validate_settings(settings).code == ErrorCode::InvalidSettings);
        settings = PrismSettings{};
        settings.liquidGlass.specularIntensity = 0.0;
        REQUIRE(validate_settings(settings).ok());
        settings.liquidGlass.specularIntensity = 1.0;
        REQUIRE(validate_settings(settings).ok());
        settings.liquidGlass.trayCapsule = false;
        REQUIRE(validate_settings(settings).ok());
    }
}

TEST_CASE("parse_settings_json rejects malformed and unknown fields", "[settings]") {
    SECTION("malformed JSON") {
        auto parsed = parse_settings_json("{ not json");
        REQUIRE_FALSE(parsed.ok());
        REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
    }

    SECTION("unknown top-level property") {
        std::string json = kDefaultSettingsJson;
        json.insert(json.find("\"activeMode\""), "\"legacyIniPath\": \"prismbar.ini\", ");
        auto parsed = parse_settings_json(json);
        REQUIRE_FALSE(parsed.ok());
        REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
    }

    SECTION("missing required section") {
        auto parsed = parse_settings_json(R"json({"schemaVersion":2,"activeMode":"default"})json");
        REQUIRE_FALSE(parsed.ok());
        REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
    }

    SECTION("wrong value types") {
        auto parsed = parse_settings_json(R"json({
          "schemaVersion": 2,
          "activeMode": 7,
          "taskbar": {"monitorScope":"all","tintColor":"#202020","tintOpacity":0.5,"blurRadius":1},
          "behavior": {"applyOnStartup":true,"restoreOnExit":true,"followExplorerRestarts":true}
        })json");
        REQUIRE_FALSE(parsed.ok());
        REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
    }

    SECTION("restoreOnExit false is rejected during parsing") {
        auto parsed = parse_settings_json(R"json({
          "schemaVersion": 2,
          "activeMode": "default",
          "taskbar": {"monitorScope":"all","tintColor":"#202020","tintOpacity":0.5,"blurRadius":1},
          "behavior": {"applyOnStartup":true,"restoreOnExit":false,"followExplorerRestarts":true}
        })json");
        REQUIRE_FALSE(parsed.ok());
        REQUIRE(parsed.status().code == ErrorCode::InvalidSettings);
    }
}

TEST_CASE("settings round-trip atomically through settings.json", "[settings]") {
    const std::filesystem::path directory = make_temp_dir(L"roundtrip");
    const std::filesystem::path file = directory / L"nested" / L"settings.json";
    [[maybe_unused]] const TempDirGuard cleanup{directory};

    PrismSettings settings = tests::make_settings(L"acrylic", L"#A1B2C3", 0.42, 18.5);
    settings.taskbar.monitorScope = L"primary";
    settings.liquidGlass.specularIntensity = 0.35;
    settings.liquidGlass.trayCapsule = false;
    settings.behavior.applyOnStartup = false;
    settings.behavior.followExplorerRestarts = false;

    const std::string serialized = settings_to_json_utf8(settings);
    REQUIRE(serialized.find("\"liquidGlass\":{\"specularIntensity\":0.35,\"trayCapsule\":false}") !=
            std::string::npos);

    const Status saved = save_settings_file_atomic(file, settings);
    REQUIRE(saved.ok());
    REQUIRE(std::filesystem::exists(file));
    REQUIRE_FALSE(std::filesystem::exists(file.wstring() + L".tmp"));

    auto loaded = load_settings_file(file);
    REQUIRE(loaded.ok());
    const PrismSettings& restored = loaded.value();
    REQUIRE(restored.schemaVersion == 2);
    REQUIRE(restored.activeMode == L"acrylic");
    REQUIRE(restored.taskbar.monitorScope == L"primary");
    REQUIRE(restored.taskbar.tintColor == L"#A1B2C3");
    REQUIRE(restored.taskbar.tintOpacity == 0.42);
    REQUIRE(restored.taskbar.blurRadius == 18.5);
    REQUIRE(restored.liquidGlass.specularIntensity == 0.35);
    REQUIRE_FALSE(restored.liquidGlass.trayCapsule);
    REQUIRE_FALSE(restored.behavior.applyOnStartup);
    REQUIRE(restored.behavior.restoreOnExit);
    REQUIRE_FALSE(restored.behavior.followExplorerRestarts);
}

TEST_CASE("save_settings_file_atomic refuses invalid settings", "[settings]") {
    const std::filesystem::path directory = make_temp_dir(L"invalid-save");
    const std::filesystem::path file = directory / L"settings.json";
    [[maybe_unused]] const TempDirGuard cleanup{directory};

    PrismSettings settings;
    settings.behavior.restoreOnExit = false;
    const Status saved = save_settings_file_atomic(file, settings);
    REQUIRE_FALSE(saved.ok());
    REQUIRE(saved.code == ErrorCode::InvalidSettings);
    REQUIRE_FALSE(std::filesystem::exists(file));
}

TEST_CASE("load_settings_file reports a missing file as IoError", "[settings]") {
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() /
        (L"prismbar-missing-" + std::to_wstring(GetCurrentProcessId()) + L".json");
    std::error_code error;
    std::filesystem::remove(file, error);

    auto loaded = load_settings_file(file);
    REQUIRE_FALSE(loaded.ok());
    REQUIRE(loaded.status().code == ErrorCode::IoError);
}
