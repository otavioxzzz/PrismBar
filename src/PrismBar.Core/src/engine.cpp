#include "prism/core/engine.h"

#include <exception>
#include <string>
#include <utility>

#include "text_encoding.h"

namespace prism::core {

Engine::Engine(TaskbarModeRegistry& registry,
               ITaskbarSurface& surface,
               IXamlDiagnosticsBridge& xaml,
               IEngineObserver* observer,
               LogSink log)
    : registry_(registry), surface_(surface), xaml_(xaml), observer_(observer), log_(std::move(log)) {}

Engine::~Engine() {
    Shutdown();
}

ModeContext Engine::MakeContext(const PrismSettings& settings) {
    return ModeContext{
        settings,
        surface_,
        xaml_,
        [this](std::wstring_view message) {
            try {
                if (log_) {
                    log_(message);
                }
            } catch (...) {
                // Diagnostics must never affect taskbar state transitions.
            }
        },
    };
}

Status Engine::Apply(const PrismSettings& settings) {
    std::scoped_lock lock(mutex_);
    if (shuttingDown_) {
        return Status::Error(ErrorCode::ShuttingDown, L"Engine is shut down and cannot apply settings.");
    }
    return ApplyLocked(settings);
}

Status Engine::ApplyLocked(const PrismSettings& settings) {
    const Status validation = validate_settings(settings);
    if (!validation.ok()) {
        NotifyError(validation);
        return validation;
    }

    ITaskbarMode* mode = registry_.Find(settings.activeMode);
    if (mode == nullptr) {
        const Status error =
            Status::Error(ErrorCode::ModeNotFound, L"Unknown taskbar mode: " + settings.activeMode);
        NotifyError(error);
        return error;
    }

    const Status modeValidation = mode->Validate(settings);
    if (!modeValidation.ok()) {
        NotifyError(modeValidation);
        return modeValidation;
    }

    // Capture the previous state before touching Explorer. DeactivateLocked()
    // always restores the previous mode and clears all snapshots first.
    const bool hadApplied = applied_;
    ITaskbarMode* previousMode = activeMode_;
    const PrismSettings previousSettings = activeSettings_;

    DeactivateLocked();

    ModeContext context = MakeContext(settings);
    Status applyStatus;
    try {
        applyStatus = mode->Apply(context);
    } catch (const std::exception& error) {
        applyStatus = Status::Error(ErrorCode::InternalError,
                                    L"Taskbar mode threw during Apply: " + detail::widen(error.what()));
    } catch (...) {
        applyStatus = Status::Error(ErrorCode::InternalError,
                                    L"Taskbar mode threw an unknown exception during Apply.");
    }

    if (!applyStatus.ok()) {
        // Roll back any partial change made by the failed mode.
        try {
            ModeContext rollbackContext = MakeContext(settings);
            mode->Restore(rollbackContext);
        } catch (...) {
        }
        xaml_.Restore();
        surface_.RestoreAll();
        activeMode_ = nullptr;
        activeSettings_ = PrismSettings{};
        applied_ = false;

        // Best effort: put the previously working mode back so a failed switch
        // does not degrade the user's current taskbar.
        if (hadApplied && previousMode != nullptr) {
            ModeContext retryContext = MakeContext(previousSettings);
            Status retryStatus;
            try {
                retryStatus = previousMode->Apply(retryContext);
            } catch (const std::exception& error) {
                retryStatus = Status::Error(ErrorCode::InternalError,
                                            L"Previous mode threw during rollback: " + detail::widen(error.what()));
            } catch (...) {
                retryStatus = Status::Error(ErrorCode::InternalError,
                                            L"Previous mode threw an unknown exception during rollback.");
            }

            if (retryStatus.ok()) {
                activeMode_ = previousMode;
                activeSettings_ = previousSettings;
                applied_ = true;
            } else {
                try {
                    ModeContext restoreContext = MakeContext(previousSettings);
                    previousMode->Restore(restoreContext);
                } catch (...) {
                }
                xaml_.Restore();
                surface_.RestoreAll();
            }
        }

        NotifyError(applyStatus);
        NotifyStateChangedLocked();
        return applyStatus;
    }

    activeMode_ = mode;
    activeSettings_ = settings;
    applied_ = true;
    NotifyStateChangedLocked();
    return Status::Ok();
}

void Engine::Restore() noexcept {
    std::scoped_lock lock(mutex_);
    if (shuttingDown_) {
        return;
    }
    DeactivateLocked();
    NotifyStateChangedLocked();
}

void Engine::Shutdown() noexcept {
    std::scoped_lock lock(mutex_);
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;
    DeactivateLocked();
}

EngineState Engine::State() const {
    std::scoped_lock lock(mutex_);
    EngineState state;
    state.activeMode = activeMode_ != nullptr ? std::wstring(activeMode_->Id()) : std::wstring(L"default");
    state.applied = applied_;
    state.xamlAvailable = xaml_.IsAvailable();
    return state;
}

void Engine::DeactivateLocked() noexcept {
    if (activeMode_ != nullptr) {
        try {
            ModeContext context = MakeContext(activeSettings_);
            activeMode_->Restore(context);
        } catch (...) {
        }
    }

    try {
        xaml_.Restore();
    } catch (...) {
    }

    try {
        surface_.RestoreAll();
    } catch (...) {
    }

    activeMode_ = nullptr;
    activeSettings_ = PrismSettings{};
    applied_ = false;
}

void Engine::NotifyStateChangedLocked() noexcept {
    if (observer_ == nullptr || shuttingDown_) {
        return;
    }

    try {
        EngineState state;
        state.activeMode = activeMode_ != nullptr ? std::wstring(activeMode_->Id()) : std::wstring(L"default");
        state.applied = applied_;
        state.xamlAvailable = xaml_.IsAvailable();
        observer_->OnStateChanged(state);
    } catch (...) {
    }
}

void Engine::NotifyError(const Status& status) noexcept {
    if (observer_ == nullptr) {
        return;
    }
    try {
        observer_->OnError(status);
    } catch (...) {
    }
}

} // namespace prism::core
