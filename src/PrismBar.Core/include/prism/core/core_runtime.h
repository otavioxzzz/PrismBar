#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

#include "prism/core/engine.h"
#include "prism/core/ipc.h"
#include "prism/core/settings.h"
#include "prism/core/status.h"
#include "prism/core/taskbar_surface.h"
#include "prism/core/xaml_diagnostics.h"

namespace prism::core {

inline constexpr std::uint32_t kAbiVersion = 1;

/// Owns the engine graph, registers IPC commands, loads/persists settings.json,
/// and bridges engine notifications to the native event callback.
class CoreRuntime final : public IEngineObserver {
public:
    using EventCallback = void(__stdcall*)(const char* eventJsonUtf8, void* userData);

    explicit CoreRuntime(std::filesystem::path settingsPath);
    ~CoreRuntime() override;

    CoreRuntime(const CoreRuntime&) = delete;
    CoreRuntime& operator=(const CoreRuntime&) = delete;

    void SetEventCallback(EventCallback callback, void* userData) noexcept;

    /// Dispatches one request envelope and returns one response envelope. Never throws.
    [[nodiscard]] std::string Send(std::string_view requestJson) noexcept;

    /// Restores the taskbar and rejects subsequent mutating commands. Idempotent.
    [[nodiscard]] std::int32_t RestoreAndShutdown() noexcept;

    void OnStateChanged(const EngineState& state) noexcept override;
    void OnError(const Status& status) noexcept override;

private:
    void RegisterCommands();
    void LoadInitialSettings() noexcept;

    [[nodiscard]] ipc::Reply HandlePing(std::string_view payloadJson) noexcept;
    [[nodiscard]] ipc::Reply HandleGetState(std::string_view payloadJson) noexcept;
    [[nodiscard]] ipc::Reply HandleApplySettings(std::string_view payloadJson) noexcept;
    [[nodiscard]] ipc::Reply HandleRestore(std::string_view payloadJson) noexcept;

    [[nodiscard]] std::string StatePayloadJson(const EngineState& state) const noexcept;
    void EmitEvent(std::string_view name, const std::string& payloadJson) noexcept;
    void SetLastError(const Status& status) noexcept;

    std::filesystem::path settingsPath_;

    // Declaration order is load-bearing: engine_ is destroyed first, while the
    // registry, surface, and XAML bridge it references are still alive.
    TaskbarModeRegistry registry_;
    std::unique_ptr<ITaskbarSurface> surface_;
    std::unique_ptr<IXamlDiagnosticsBridge> xaml_;
    std::unique_ptr<Engine> engine_;
    ipc::InMemoryIpcBus bus_;

    mutable std::mutex stateMutex_;
    std::wstring lastError_;
    PrismSettings persistedSettings_{};
    bool hasPersistedSettings_{false};
    bool shutdown_{false};

    mutable std::mutex callbackMutex_;
    EventCallback callback_{nullptr};
    void* callbackUserData_{nullptr};
};

} // namespace prism::core
