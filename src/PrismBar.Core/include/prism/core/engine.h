#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <string_view>

#include "prism/core/settings.h"
#include "prism/core/status.h"
#include "prism/core/taskbar_mode.h"

namespace prism::core {

struct EngineState {
    std::wstring activeMode{L"default"};
    bool applied{false};
    bool xamlAvailable{false};
};

/// Observer implemented by CoreRuntime to translate engine changes into IPC events.
class IEngineObserver {
public:
    virtual ~IEngineObserver() = default;
    virtual void OnStateChanged(const EngineState& state) noexcept = 0;
    virtual void OnError(const Status& status) noexcept = 0;
};

/// Transactional mode orchestrator.
///
/// Invariants:
///  - The previous mode is always restored before a new mode is applied.
///  - A failed Apply rolls back every change and attempts to re-apply the previous mode.
///  - Restore() and Shutdown() are noexcept and idempotent; the destructor calls Shutdown().
class Engine {
public:
    using LogSink = std::function<void(std::wstring_view)>;

    Engine(TaskbarModeRegistry& registry,
           ITaskbarSurface& surface,
           IXamlDiagnosticsBridge& xaml,
           IEngineObserver* observer = nullptr,
           LogSink log = {});

    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    [[nodiscard]] Status Apply(const PrismSettings& settings);

    /// Restores the taskbar and returns to the inactive/default state. The engine
    /// remains usable for a later Apply().
    void Restore() noexcept;

    /// Restores the taskbar and permanently rejects future Apply() calls.
    void Shutdown() noexcept;

    [[nodiscard]] EngineState State() const;

private:
    void DeactivateLocked() noexcept;
    void NotifyStateChangedLocked() noexcept;
    void NotifyError(const Status& status) noexcept;
    [[nodiscard]] ModeContext MakeContext(const PrismSettings& settings);
    [[nodiscard]] Status ApplyLocked(const PrismSettings& settings);

    TaskbarModeRegistry& registry_;
    ITaskbarSurface& surface_;
    IXamlDiagnosticsBridge& xaml_;
    IEngineObserver* observer_;
    LogSink log_;

    mutable std::mutex mutex_;
    ITaskbarMode* activeMode_{nullptr};
    PrismSettings activeSettings_{};
    bool applied_{false};
    bool shuttingDown_{false};
};

} // namespace prism::core
