#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "prism/core/result.h"
#include "prism/core/status.h"

namespace prism::core {

inline constexpr int kSettingsSchemaVersion = 2;
inline constexpr std::size_t kMaxSettingsBytes = 64 * 1024;

struct TaskbarSettings {
    std::wstring monitorScope{L"all"};
    std::wstring tintColor{L"#202020"};
    double tintOpacity{0.65};
    double blurRadius{24.0};
};

struct LiquidGlassSettings {
    double specularIntensity{1.0};
    bool trayCapsule{true};
};

struct BehaviorSettings {
    bool applyOnStartup{true};
    bool restoreOnExit{true};
    bool followExplorerRestarts{true};
};

struct PrismSettings {
    int schemaVersion{kSettingsSchemaVersion};
    std::wstring activeMode{L"default"};
    TaskbarSettings taskbar{};
    LiquidGlassSettings liquidGlass{};
    BehaviorSettings behavior{};
};

/// Validates the typed settings contract (mirrors Schemas/settings.schema.json).
[[nodiscard]] Status validate_settings(const PrismSettings& settings) noexcept;

/// Parses and validates a UTF-8 settings.json document.
[[nodiscard]] Result<PrismSettings> parse_settings_json(const std::string& utf8Json);

/// Reads a settings.json file from disk and validates it.
[[nodiscard]] Result<PrismSettings> load_settings_file(const std::filesystem::path& path);

/// Writes settings.json atomically (temp file + FlushFileBuffers + MoveFileExW).
[[nodiscard]] Status save_settings_file_atomic(const std::filesystem::path& path, const PrismSettings& settings);

/// Serializes settings as compact UTF-8 JSON.
[[nodiscard]] std::string settings_to_json_utf8(const PrismSettings& settings);

/// Parses #RRGGBB into 0x00RRGGBB. Returns false when the value is malformed.
[[nodiscard]] bool parse_hex_rgb(std::wstring_view value, std::uint32_t& rgb) noexcept;

} // namespace prism::core
