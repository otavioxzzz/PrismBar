#include <catch2/catch_test_macros.hpp>

#include <Windows.h>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "prism/core/core_runtime.h"
#include "prism/core/ipc.h"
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
        (L"prismbar-ipc-tests-" + std::to_wstring(GetCurrentProcessId()) + L"-" + suffix);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    return directory;
}

std::string make_request(std::string_view name,
                         std::string_view payloadJson = "{}",
                         std::string_view requestId = "req-1") {
    nlohmann::ordered_json request;
    request["protocol"] = "prismbar.ipc/1";
    request["kind"] = "command";
    request["name"] = std::string(name);
    request["requestId"] = std::string(requestId);
    request["payload"] = nlohmann::ordered_json::parse(payloadJson.begin(), payloadJson.end());
    return request.dump();
}

nlohmann::json parse_response(std::string_view responseJson) {
    return nlohmann::json::parse(responseJson.begin(), responseJson.end());
}

void __stdcall capture_event(const char* eventJsonUtf8, void* userData) {
    auto* events = static_cast<std::vector<std::string>*>(userData);
    if (events != nullptr && eventJsonUtf8 != nullptr) {
        events->emplace_back(eventJsonUtf8);
    }
}

} // namespace

TEST_CASE("InMemoryIpcBus dispatches typed commands and wraps responses", "[ipc]") {
    ipc::InMemoryIpcBus bus;
    bus.RegisterCommand("ping", [](std::string_view) { return ipc::Reply::Success(R"({"pong":true})"); });

    SECTION("valid command") {
        const nlohmann::json response = parse_response(bus.Dispatch(make_request("ping", "{}", "abc")));
        REQUIRE(response.at("protocol") == "prismbar.ipc/1");
        REQUIRE(response.at("kind") == "response");
        REQUIRE(response.at("name") == "ping");
        REQUIRE(response.at("requestId") == "abc");
        REQUIRE(response.at("ok") == true);
        REQUIRE(response.at("payload").at("pong") == true);
        REQUIRE_FALSE(response.contains("error"));
    }

    SECTION("unknown command") {
        const nlohmann::json response = parse_response(bus.Dispatch(make_request("missing")));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "UnknownCommand");
    }

    SECTION("malformed JSON") {
        const nlohmann::json response = parse_response(bus.Dispatch("{ not json"));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "IpcProtocolError");
    }

    SECTION("wrong protocol") {
        nlohmann::json request = nlohmann::json::parse(make_request("ping"));
        request["protocol"] = "prismbar.ipc/999";
        const nlohmann::json response = parse_response(bus.Dispatch(request.dump()));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "IpcProtocolError");
    }

    SECTION("non-object payload") {
        const nlohmann::json response = parse_response(
            bus.Dispatch(R"({"protocol":"prismbar.ipc/1","kind":"command","name":"ping","requestId":"r","payload":[]})"));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "IpcProtocolError");
    }

    SECTION("handler exception is contained") {
        bus.RegisterCommand("boom", [](std::string_view) -> ipc::Reply {
            throw std::runtime_error("handler exploded");
        });
        const nlohmann::json response = parse_response(bus.Dispatch(make_request("boom")));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "InternalError");
    }

    SECTION("invalid registrations throw") {
        REQUIRE_THROWS_AS(bus.RegisterCommand("", [](std::string_view) { return ipc::Reply::Success("{}"); }),
                          std::invalid_argument);
        REQUIRE_THROWS_AS(bus.RegisterCommand("ping", [](std::string_view) { return ipc::Reply::Success("{}"); }),
                          std::invalid_argument);
        REQUIRE_THROWS_AS(bus.RegisterCommand("empty-handler", nullptr), std::invalid_argument);
    }
}

TEST_CASE("InMemoryIpcBus publishes typed events to its sink", "[ipc]") {
    ipc::InMemoryIpcBus bus;
    std::vector<std::string> received;
    bus.SetEventSink([&received](std::string_view eventJson) { received.emplace_back(eventJson); });

    bus.Publish("stateChanged", R"({"activeMode":"default","applied":false})");

    REQUIRE(received.size() == 1);
    const nlohmann::json event = parse_response(received.front());
    REQUIRE(event.at("protocol") == "prismbar.ipc/1");
    REQUIRE(event.at("kind") == "event");
    REQUIRE(event.at("name") == "stateChanged");
    REQUIRE(event.at("payload").at("activeMode") == "default");
    REQUIRE(event.at("payload").at("applied") == false);

    bus.SetEventSink(nullptr);
    REQUIRE_NOTHROW(bus.Publish("stateChanged", R"({"applied":true})"));
}

TEST_CASE("CoreRuntime serves IPC commands and persists settings atomically", "[ipc][runtime]") {
    const std::filesystem::path directory = make_temp_dir(L"runtime");
    [[maybe_unused]] const TempDirGuard cleanup{directory};
    const std::filesystem::path settingsFile = directory / L"settings.json";

    CoreRuntime runtime(settingsFile);
    std::vector<std::string> events;
    runtime.SetEventCallback(&capture_event, &events);

    SECTION("ping") {
        const nlohmann::json response = parse_response(runtime.Send(make_request("ping")));
        REQUIRE(response.at("ok") == true);
        REQUIRE(response.at("payload").at("pong") == true);
        REQUIRE(response.at("payload").at("abiVersion") == kAbiVersion);
    }

    SECTION("initial state") {
        const nlohmann::json response = parse_response(runtime.Send(make_request("getState")));
        REQUIRE(response.at("ok") == true);
        REQUIRE(response.at("payload").at("activeMode") == "default");
        REQUIRE(response.at("payload").at("applied") == true);
        REQUIRE(response.at("payload").at("xamlAvailable") == false);
        REQUIRE(response.at("payload").at("lastError") == "");
    }

    SECTION("applySettings persists and emits stateChanged") {
        PrismSettings settings = tests::make_settings(L"default", L"#AABBCC", 0.3, 8.0);
        settings.behavior.applyOnStartup = false;

        const nlohmann::json response = parse_response(
            runtime.Send(make_request("applySettings", settings_to_json_utf8(settings), "apply-1")));
        REQUIRE(response.at("ok") == true);
        REQUIRE(response.at("requestId") == "apply-1");
        REQUIRE(response.at("payload").at("activeMode") == "default");
        REQUIRE(response.at("payload").at("applied") == true);

        REQUIRE(std::filesystem::exists(settingsFile));
        auto loaded = load_settings_file(settingsFile);
        REQUIRE(loaded.ok());
        REQUIRE(loaded.value().taskbar.tintColor == L"#AABBCC");
        REQUIRE(loaded.value().taskbar.tintOpacity == 0.3);
        REQUIRE(loaded.value().taskbar.blurRadius == 8.0);
        REQUIRE_FALSE(loaded.value().behavior.applyOnStartup);

        REQUIRE_FALSE(events.empty());
        const nlohmann::json event = parse_response(events.back());
        REQUIRE(event.at("kind") == "event");
        REQUIRE(event.at("name") == "stateChanged");
        REQUIRE(event.at("payload").at("applied") == true);
    }

    SECTION("invalid applySettings does not overwrite the persisted file") {
        PrismSettings first = tests::make_settings(L"default", L"#AABBCC", 0.3, 8.0);
        REQUIRE(parse_response(runtime.Send(make_request("applySettings", settings_to_json_utf8(first)))).at("ok") ==
                true);

        PrismSettings invalid = first;
        invalid.behavior.restoreOnExit = false;
        const nlohmann::json response =
            parse_response(runtime.Send(make_request("applySettings", settings_to_json_utf8(invalid))));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "InvalidSettings");

        auto loaded = load_settings_file(settingsFile);
        REQUIRE(loaded.ok());
        REQUIRE(loaded.value().taskbar.tintColor == L"#AABBCC");
        REQUIRE(loaded.value().behavior.restoreOnExit);
    }

    SECTION("unknown mode is rejected without overwriting the persisted file") {
        PrismSettings first = tests::make_settings(L"default", L"#AABBCC", 0.3, 8.0);
        REQUIRE(parse_response(runtime.Send(make_request("applySettings", settings_to_json_utf8(first)))).at("ok") ==
                true);

        const nlohmann::json response = parse_response(
            runtime.Send(make_request("applySettings", settings_to_json_utf8(tests::make_settings(L"bogus")))));
        REQUIRE(response.at("ok") == false);
        REQUIRE(response.at("error").at("code") == "ModeNotFound");

        auto loaded = load_settings_file(settingsFile);
        REQUIRE(loaded.ok());
        REQUIRE(loaded.value().activeMode == L"default");
        REQUIRE(loaded.value().taskbar.tintColor == L"#AABBCC");
    }

    SECTION("restore returns to default and shutdown rejects mutations") {
        PrismSettings settings = tests::make_settings(L"default");
        REQUIRE(parse_response(runtime.Send(make_request("applySettings", settings_to_json_utf8(settings)))).at("ok") ==
                true);

        const nlohmann::json restored = parse_response(runtime.Send(make_request("restore")));
        REQUIRE(restored.at("ok") == true);
        REQUIRE(restored.at("payload").at("activeMode") == "default");
        REQUIRE(restored.at("payload").at("applied") == false);

        REQUIRE(runtime.RestoreAndShutdown() == 0);
        REQUIRE(runtime.RestoreAndShutdown() == 0);

        const nlohmann::json rejected = parse_response(
            runtime.Send(make_request("applySettings", settings_to_json_utf8(settings))));
        REQUIRE(rejected.at("ok") == false);
        REQUIRE(rejected.at("error").at("code") == "ShuttingDown");
    }
}
