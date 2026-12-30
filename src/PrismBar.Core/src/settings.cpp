#include "prism/core/settings.h"

#include <Windows.h>
#include <wil/resource.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "text_encoding.h"

namespace prism::core {
namespace {

using OrderedJson = nlohmann::ordered_json;

bool is_allowed_key(std::string_view key, std::initializer_list<std::string_view> allowed) {
    return std::any_of(allowed.begin(), allowed.end(), [key](std::string_view candidate) {
        return candidate == key;
    });
}

Status reject_unknown_keys(const OrderedJson& object,
                           std::initializer_list<std::string_view> allowed,
                           std::wstring_view context) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (!is_allowed_key(it.key(), allowed)) {
            return Status::Error(ErrorCode::InvalidSettings,
                                 L"Unknown property '" + detail::widen(it.key()) + L"' in " + std::wstring(context) + L".");
        }
    }
    return Status::Ok();
}

Status require_object(const OrderedJson& parent,
                      std::string_view key,
                      const OrderedJson*& out,
                      std::wstring_view context) {
    const auto it = parent.find(key);
    if (it == parent.end()) {
        return Status::Error(ErrorCode::InvalidSettings,
                             L"Missing required property '" + detail::widen(key) + L"' in " + std::wstring(context) + L".");
    }
    if (!it->is_object()) {
        return Status::Error(ErrorCode::InvalidSettings,
                             L"Property '" + detail::widen(key) + L"' must be an object in " + std::wstring(context) + L".");
    }
    out = &(*it);
    return Status::Ok();
}

std::string hex_byte(unsigned value) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string result;
    result.push_back(kDigits[(value >> 4) & 0x0F]);
    result.push_back(kDigits[value & 0x0F]);
    return result;
}

} // namespace

bool parse_hex_rgb(std::wstring_view value, std::uint32_t& rgb) noexcept {
    if (value.size() != 7 || value[0] != L'#') {
        return false;
    }

    std::uint32_t parsed = 0;
    for (std::size_t index = 1; index < value.size(); ++index) {
        const wchar_t ch = value[index];
        std::uint32_t digit = 0;
        if (ch >= L'0' && ch <= L'9') {
            digit = static_cast<std::uint32_t>(ch - L'0');
        } else if (ch >= L'a' && ch <= L'f') {
            digit = static_cast<std::uint32_t>(ch - L'a' + 10);
        } else if (ch >= L'A' && ch <= L'F') {
            digit = static_cast<std::uint32_t>(ch - L'A' + 10);
        } else {
            return false;
        }
        parsed = (parsed << 4) | digit;
    }

    rgb = parsed & 0x00FFFFFFu;
    return true;
}

Status validate_settings(const PrismSettings& settings) noexcept {
    try {
        if (settings.schemaVersion != kSettingsSchemaVersion) {
            return Status::Error(ErrorCode::InvalidSettings,
                                 L"schemaVersion must be " + std::to_wstring(kSettingsSchemaVersion) + L".");
        }

        if (settings.activeMode.empty() || settings.activeMode.size() > 64) {
            return Status::Error(ErrorCode::InvalidSettings, L"activeMode must be a non-empty mode identifier.");
        }
        for (const wchar_t ch : settings.activeMode) {
            const bool valid = (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'-';
            if (!valid) {
                return Status::Error(ErrorCode::InvalidSettings,
                                     L"activeMode may only contain lowercase letters, digits, and hyphens.");
            }
        }

        if (settings.taskbar.monitorScope != L"all" && settings.taskbar.monitorScope != L"primary") {
            return Status::Error(ErrorCode::InvalidSettings, L"taskbar.monitorScope must be 'all' or 'primary'.");
        }

        std::uint32_t rgb = 0;
        if (!parse_hex_rgb(settings.taskbar.tintColor, rgb)) {
            return Status::Error(ErrorCode::InvalidSettings, L"taskbar.tintColor must match #RRGGBB.");
        }

        if (!std::isfinite(settings.taskbar.tintOpacity) || settings.taskbar.tintOpacity < 0.0 ||
            settings.taskbar.tintOpacity > 1.0) {
            return Status::Error(ErrorCode::InvalidSettings, L"taskbar.tintOpacity must be between 0.0 and 1.0.");
        }

        if (!std::isfinite(settings.taskbar.blurRadius) || settings.taskbar.blurRadius < 0.0 ||
            settings.taskbar.blurRadius > 64.0) {
            return Status::Error(ErrorCode::InvalidSettings, L"taskbar.blurRadius must be between 0 and 64.");
        }

        if (!std::isfinite(settings.liquidGlass.specularIntensity) ||
            settings.liquidGlass.specularIntensity < 0.0 ||
            settings.liquidGlass.specularIntensity > 1.0) {
            return Status::Error(ErrorCode::InvalidSettings,
                                 L"liquidGlass.specularIntensity must be between 0.0 and 1.0.");
        }

        if (!settings.behavior.restoreOnExit) {
            return Status::Error(ErrorCode::InvalidSettings, L"behavior.restoreOnExit must always be true.");
        }

        return Status::Ok();
    } catch (...) {
        return Status::Error(ErrorCode::InvalidSettings, L"Settings validation failed unexpectedly.");
    }
}

Result<PrismSettings> parse_settings_json(const std::string& utf8Json) {
    if (utf8Json.size() > kMaxSettingsBytes) {
        return Result<PrismSettings>(Status::Error(ErrorCode::InvalidSettings, L"Settings document exceeds 64 KiB."));
    }

    try {
        OrderedJson json = OrderedJson::parse(utf8Json);
        if (!json.is_object()) {
            return Result<PrismSettings>(Status::Error(ErrorCode::InvalidSettings, L"Settings document must be a JSON object."));
        }

        if (Status status = reject_unknown_keys(
                json, {"schemaVersion", "activeMode", "taskbar", "liquidGlass", "behavior"}, L"settings");
            !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }

        const OrderedJson* taskbar = nullptr;
        if (Status status = require_object(json, "taskbar", taskbar, L"settings"); !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }
        if (Status status = reject_unknown_keys(*taskbar,
                                                {"monitorScope", "tintColor", "tintOpacity", "blurRadius"},
                                                L"settings.taskbar");
            !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }

        // liquidGlass is optional for backwards compatibility with older
        // schemaVersion 2 documents; absent fields use the safe defaults.
        const OrderedJson* liquidGlass = nullptr;
        if (const auto liquidGlassIt = json.find("liquidGlass"); liquidGlassIt != json.end()) {
            if (!liquidGlassIt->is_object()) {
                return Result<PrismSettings>(Status::Error(
                    ErrorCode::InvalidSettings, L"Property 'liquidGlass' must be an object in settings."));
            }
            liquidGlass = &(*liquidGlassIt);
            if (Status status = reject_unknown_keys(*liquidGlass,
                                                    {"specularIntensity", "trayCapsule"},
                                                    L"settings.liquidGlass");
                !status.ok()) {
                return Result<PrismSettings>(std::move(status));
            }
        }

        const OrderedJson* behavior = nullptr;
        if (Status status = require_object(json, "behavior", behavior, L"settings"); !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }
        if (Status status = reject_unknown_keys(*behavior,
                                                {"applyOnStartup", "restoreOnExit", "followExplorerRestarts"},
                                                L"settings.behavior");
            !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }

        PrismSettings settings;
        settings.schemaVersion = json.at("schemaVersion").get<int>();
        settings.activeMode = detail::widen(json.at("activeMode").get<std::string>());
        settings.taskbar.monitorScope = detail::widen(taskbar->at("monitorScope").get<std::string>());
        settings.taskbar.tintColor = detail::widen(taskbar->at("tintColor").get<std::string>());
        settings.taskbar.tintOpacity = taskbar->at("tintOpacity").get<double>();
        settings.taskbar.blurRadius = taskbar->at("blurRadius").get<double>();
        if (liquidGlass != nullptr) {
            if (const auto intensityIt = liquidGlass->find("specularIntensity"); intensityIt != liquidGlass->end()) {
                settings.liquidGlass.specularIntensity = intensityIt->get<double>();
            }
            if (const auto trayIt = liquidGlass->find("trayCapsule"); trayIt != liquidGlass->end()) {
                settings.liquidGlass.trayCapsule = trayIt->get<bool>();
            }
        }
        settings.behavior.applyOnStartup = behavior->at("applyOnStartup").get<bool>();
        settings.behavior.restoreOnExit = behavior->at("restoreOnExit").get<bool>();
        settings.behavior.followExplorerRestarts = behavior->at("followExplorerRestarts").get<bool>();

        // Explicit migration from schemaVersion 1: mode IDs transparent/mica were
        // renamed to clear/blur. All other user settings are preserved.
        if (settings.schemaVersion == 1) {
            if (settings.activeMode == L"transparent") {
                settings.activeMode = L"clear";
            } else if (settings.activeMode == L"mica") {
                settings.activeMode = L"blur";
            }
            settings.schemaVersion = kSettingsSchemaVersion;
        }

        if (Status status = validate_settings(settings); !status.ok()) {
            return Result<PrismSettings>(std::move(status));
        }
        return Result<PrismSettings>(std::move(settings));
    } catch (const nlohmann::json::exception& error) {
        return Result<PrismSettings>(Status::Error(
            ErrorCode::InvalidSettings, L"Settings JSON is invalid: " + detail::widen(error.what())));
    } catch (const std::exception& error) {
        return Result<PrismSettings>(
            Status::Error(ErrorCode::InvalidSettings, L"Settings JSON is invalid: " + detail::widen(error.what())));
    } catch (...) {
        return Result<PrismSettings>(Status::Error(ErrorCode::InvalidSettings, L"Settings JSON is invalid."));
    }
}

Result<PrismSettings> load_settings_file(const std::filesystem::path& path) {
    try {
        if (path.empty()) {
            return Result<PrismSettings>(Status::Error(ErrorCode::InvalidArgument, L"Settings path is empty."));
        }

        wil::unique_hfile file(CreateFileW(path.c_str(),
                                           GENERIC_READ,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                           nullptr,
                                           OPEN_EXISTING,
                                           FILE_ATTRIBUTE_NORMAL,
                                           nullptr));
        if (!file) {
            const DWORD error = GetLastError();
            return Result<PrismSettings>(Status::Error(
                ErrorCode::IoError,
                L"Unable to open settings file: " + path.wstring(),
                static_cast<HResult>(HRESULT_FROM_WIN32(error))));
        }

        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file.get(), &size)) {
            const DWORD error = GetLastError();
            return Result<PrismSettings>(Status::Error(
                ErrorCode::IoError,
                L"Unable to read settings file size.",
                static_cast<HResult>(HRESULT_FROM_WIN32(error))));
        }
        if (size.QuadPart < 0 || static_cast<std::uint64_t>(size.QuadPart) > kMaxSettingsBytes) {
            return Result<PrismSettings>(Status::Error(ErrorCode::InvalidSettings, L"Settings file exceeds 64 KiB."));
        }

        std::string content(static_cast<std::size_t>(size.QuadPart), '\0');
        if (!content.empty()) {
            DWORD bytesRead = 0;
            if (!ReadFile(file.get(), content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr)) {
                const DWORD error = GetLastError();
                return Result<PrismSettings>(Status::Error(
                    ErrorCode::IoError,
                    L"Unable to read settings file.",
                    static_cast<HResult>(HRESULT_FROM_WIN32(error))));
            }
            content.resize(bytesRead);
        }

        return parse_settings_json(content);
    } catch (const std::exception& error) {
        return Result<PrismSettings>(
            Status::Error(ErrorCode::IoError, L"Unexpected settings read failure: " + detail::widen(error.what())));
    } catch (...) {
        return Result<PrismSettings>(Status::Error(ErrorCode::IoError, L"Unexpected settings read failure."));
    }
}

Status save_settings_file_atomic(const std::filesystem::path& path, const PrismSettings& settings) {
    try {
        if (path.empty()) {
            return Status::Error(ErrorCode::InvalidArgument, L"Settings path is empty.");
        }
        if (Status validation = validate_settings(settings); !validation.ok()) {
            return validation;
        }

        const auto parent = path.parent_path();
        if (!parent.empty()) {
            std::error_code error;
            std::filesystem::create_directories(parent, error);
            if (error) {
                return Status::Error(ErrorCode::IoError,
                                     L"Unable to create settings directory: " + detail::widen(error.message()));
            }
        }

        const std::string json = settings_to_json_utf8(settings) + "\n";
        const std::wstring temporaryPath = path.wstring() + L".tmp";

        bool moved = false;
        auto cleanup = wil::scope_exit([&]() noexcept {
            if (!moved) {
                DeleteFileW(temporaryPath.c_str());
            }
        });

        wil::unique_hfile file(CreateFileW(temporaryPath.c_str(),
                                           GENERIC_WRITE,
                                           0,
                                           nullptr,
                                           CREATE_ALWAYS,
                                           FILE_ATTRIBUTE_NORMAL,
                                           nullptr));
        if (!file) {
            const DWORD error = GetLastError();
            return Status::Error(ErrorCode::IoError,
                                 L"Unable to create temporary settings file.",
                                 static_cast<HResult>(HRESULT_FROM_WIN32(error)));
        }

        DWORD bytesWritten = 0;
        if (!WriteFile(file.get(), json.data(), static_cast<DWORD>(json.size()), &bytesWritten, nullptr) ||
            bytesWritten != json.size()) {
            const DWORD error = GetLastError();
            return Status::Error(ErrorCode::IoError,
                                 L"Unable to write temporary settings file.",
                                 static_cast<HResult>(HRESULT_FROM_WIN32(error)));
        }

        if (!FlushFileBuffers(file.get())) {
            const DWORD error = GetLastError();
            return Status::Error(ErrorCode::IoError,
                                 L"Unable to flush temporary settings file.",
                                 static_cast<HResult>(HRESULT_FROM_WIN32(error)));
        }

        file.reset();

        if (!MoveFileExW(temporaryPath.c_str(),
                         path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            const DWORD error = GetLastError();
            return Status::Error(ErrorCode::IoError,
                                 L"Unable to atomically replace settings.json.",
                                 static_cast<HResult>(HRESULT_FROM_WIN32(error)));
        }

        moved = true;
        return Status::Ok();
    } catch (const std::exception& error) {
        return Status::Error(ErrorCode::IoError,
                             L"Unexpected settings write failure: " + detail::widen(error.what()));
    } catch (...) {
        return Status::Error(ErrorCode::IoError, L"Unexpected settings write failure.");
    }
}

std::string settings_to_json_utf8(const PrismSettings& settings) {
    OrderedJson json;
    json["schemaVersion"] = settings.schemaVersion;
    json["activeMode"] = detail::narrow(settings.activeMode);
    json["taskbar"] = {
        {"monitorScope", detail::narrow(settings.taskbar.monitorScope)},
        {"tintColor", detail::narrow(settings.taskbar.tintColor)},
        {"tintOpacity", settings.taskbar.tintOpacity},
        {"blurRadius", settings.taskbar.blurRadius},
    };
    json["liquidGlass"] = {
        {"specularIntensity", settings.liquidGlass.specularIntensity},
        {"trayCapsule", settings.liquidGlass.trayCapsule},
    };
    json["behavior"] = {
        {"applyOnStartup", settings.behavior.applyOnStartup},
        {"restoreOnExit", settings.behavior.restoreOnExit},
        {"followExplorerRestarts", settings.behavior.followExplorerRestarts},
    };
    return json.dump();
}

} // namespace prism::core
