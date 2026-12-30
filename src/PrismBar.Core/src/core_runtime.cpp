#include "prism/core/core_runtime.h"

#include <Windows.h>

#include <exception>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "text_encoding.h"

namespace prism::core {
namespace {

using Json = nlohmann::ordered_json;

std::string state_payload_json(const EngineState& state, std::wstring_view lastError) {
    Json payload;
    payload["activeMode"] = detail::narrow(state.activeMode);
    payload["applied"] = state.applied;
    payload["xamlAvailable"] = state.xamlAvailable;
    payload["lastError"] = detail::narrow(lastError);
    return payload.dump();
}

std::string error_payload_json(const Status& status) {
    Json payload;
    payload["code"] = std::string(error_code_name_utf8(status.code));
    payload["message"] = detail::narrow(status.message);
    payload["hresult"] = status.hresult;
    return payload.dump();
}

} // namespace

CoreRuntime::CoreRuntime(std::filesystem::path settingsPath)
    : settingsPath_(std::move(settingsPath)),
      surface_(create_taskbar_surface()),
      xaml_(create_xaml_diagnostics_bridge()),
      engine_(nullptr) {
    register_builtin_modes(registry_);

    engine_ = std::make_unique<Engine>(
        registry_,
        *surface_,
        *xaml_,
        this,
        [](std::wstring_view message) {
            std::wstring line = L"[PrismBar.Core] ";
            line.append(message);
            line.append(L"\n");
            OutputDebugStringW(line.c_str());
        });

    RegisterCommands();
    LoadInitialSettings();
}

CoreRuntime::~CoreRuntime() {
    (void)RestoreAndShutdown();
}

void CoreRuntime::RegisterCommands() {
    bus_.RegisterCommand(std::string(ipc::commands::kPing),
                         [this](std::string_view payload) { return HandlePing(payload); });
    bus_.RegisterCommand(std::string(ipc::commands::kGetState),
                         [this](std::string_view payload) { return HandleGetState(payload); });
    bus_.RegisterCommand(std::string(ipc::commands::kApplySettings),
                         [this](std::string_view payload) { return HandleApplySettings(payload); });
    bus_.RegisterCommand(std::string(ipc::commands::kRestore),
                         [this](std::string_view payload) { return HandleRestore(payload); });

    bus_.SetEventSink([this](std::string_view eventJson) {
        EventCallback callback = nullptr;
        void* userData = nullptr;
        {
            std::scoped_lock lock(callbackMutex_);
            callback = callback_;
            userData = callbackUserData_;
        }

        if (callback == nullptr) {
            return;
        }

        try {
            std::string message(eventJson);
            callback(message.c_str(), userData);
        } catch (...) {
            // Never allow a callback failure to unwind into the engine.
        }
    });
}

void CoreRuntime::LoadInitialSettings() noexcept {
    try {
        PrismSettings settings{};
        bool hasPersistedSettings = false;

        if (!settingsPath_.empty()) {
            std::error_code existsError;
            const bool fileExists = std::filesystem::exists(settingsPath_, existsError);
            if (existsError) {
                SetLastError(Status::Error(
                    ErrorCode::IoError,
                    L"Unable to inspect settings file: " + detail::widen(existsError.message())));
            } else if (fileExists) {
                Result<PrismSettings> loaded = load_settings_file(settingsPath_);
                if (loaded.ok()) {
                    settings = std::move(loaded.value());
                    hasPersistedSettings = true;
                } else {
                    SetLastError(loaded.status());
                }
            }
        }

        if (settings.behavior.applyOnStartup) {
            const Status applied = engine_->Apply(settings);
            if (!applied.ok()) {
                SetLastError(applied);
            }
        }

        std::scoped_lock lock(stateMutex_);
        persistedSettings_ = settings;
        hasPersistedSettings_ = hasPersistedSettings;
    } catch (const std::exception& error) {
        SetLastError(Status::Error(ErrorCode::InternalError,
                                   L"Initial settings load failed: " + detail::widen(error.what())));
    } catch (...) {
        SetLastError(Status::Error(ErrorCode::InternalError, L"Initial settings load failed unexpectedly."));
    }
}

void CoreRuntime::SetEventCallback(EventCallback callback, void* userData) noexcept {
    std::scoped_lock lock(callbackMutex_);
    callback_ = callback;
    callbackUserData_ = userData;
}

std::string CoreRuntime::Send(std::string_view requestJson) noexcept {
    return bus_.Dispatch(requestJson);
}

std::int32_t CoreRuntime::RestoreAndShutdown() noexcept {
    try {
        {
            std::scoped_lock lock(stateMutex_);
            if (shutdown_) {
                return 0;
            }
            shutdown_ = true;
        }

        if (engine_) {
            engine_->Shutdown();
        }

        {
            std::scoped_lock lock(stateMutex_);
            lastError_.clear();
        }
        return 0;
    } catch (...) {
        return -1;
    }
}

void CoreRuntime::OnStateChanged(const EngineState& state) noexcept {
    EmitEvent(ipc::events::kStateChanged, StatePayloadJson(state));
}

void CoreRuntime::OnError(const Status& status) noexcept {
    SetLastError(status);
    EmitEvent(ipc::events::kError, error_payload_json(status));
}

std::string CoreRuntime::StatePayloadJson(const EngineState& state) const noexcept {
    std::wstring lastError;
    {
        std::scoped_lock lock(stateMutex_);
        lastError = lastError_;
    }
    return state_payload_json(state, lastError);
}

void CoreRuntime::EmitEvent(std::string_view name, const std::string& payloadJson) noexcept {
    bus_.Publish(name, payloadJson);
}

void CoreRuntime::SetLastError(const Status& status) noexcept {
    std::scoped_lock lock(stateMutex_);
    lastError_ = status.ok() ? std::wstring{} : status.message;
}

ipc::Reply CoreRuntime::HandlePing(std::string_view) noexcept {
    try {
        Json payload;
        payload["pong"] = true;
        payload["abiVersion"] = kAbiVersion;
        return ipc::Reply::Success(payload.dump());
    } catch (...) {
        return ipc::Reply::Failure(Status::Error(ErrorCode::InternalError, L"Ping serialization failed."));
    }
}

ipc::Reply CoreRuntime::HandleGetState(std::string_view) noexcept {
    try {
        const EngineState state = engine_->State();
        return ipc::Reply::Success(StatePayloadJson(state));
    } catch (...) {
        return ipc::Reply::Failure(Status::Error(ErrorCode::InternalError, L"State query failed."));
    }
}

ipc::Reply CoreRuntime::HandleApplySettings(std::string_view payloadJson) noexcept {
    try {
        {
            std::scoped_lock lock(stateMutex_);
            if (shutdown_) {
                return ipc::Reply::Failure(Status::Error(ErrorCode::ShuttingDown, L"Core is shut down."));
            }
            // Clear stale errors before Apply so the stateChanged event emitted by
            // the engine does not carry an error from a previous operation.
            lastError_.clear();
        }

        Result<PrismSettings> parsed = parse_settings_json(std::string(payloadJson));
        if (!parsed.ok()) {
            const Status status = parsed.status();
            SetLastError(status);
            return ipc::Reply::Failure(status);
        }

        PrismSettings settings = std::move(parsed.value());
        const Status applied = engine_->Apply(settings);
        if (!applied.ok()) {
            SetLastError(applied);
            return ipc::Reply::Failure(applied);
        }

        if (!settingsPath_.empty()) {
            const Status saved = save_settings_file_atomic(settingsPath_, settings);
            if (!saved.ok()) {
                SetLastError(saved);

                PrismSettings previous{};
                bool hasPrevious = false;
                {
                    std::scoped_lock lock(stateMutex_);
                    previous = persistedSettings_;
                    hasPrevious = hasPersistedSettings_;
                }

                if (hasPrevious) {
                    (void)engine_->Apply(previous);
                } else {
                    engine_->Restore();
                }
                return ipc::Reply::Failure(saved);
            }
        }

        {
            std::scoped_lock lock(stateMutex_);
            persistedSettings_ = settings;
            hasPersistedSettings_ = true;
            lastError_.clear();
        }

        const EngineState state = engine_->State();
        return ipc::Reply::Success(StatePayloadJson(state));
    } catch (const std::exception& error) {
        const Status status = Status::Error(
            ErrorCode::InternalError, L"applySettings failed: " + detail::widen(error.what()));
        SetLastError(status);
        return ipc::Reply::Failure(status);
    } catch (...) {
        const Status status = Status::Error(ErrorCode::InternalError, L"applySettings failed unexpectedly.");
        SetLastError(status);
        return ipc::Reply::Failure(status);
    }
}

ipc::Reply CoreRuntime::HandleRestore(std::string_view) noexcept {
    try {
        {
            std::scoped_lock lock(stateMutex_);
            if (shutdown_) {
                return ipc::Reply::Failure(Status::Error(ErrorCode::ShuttingDown, L"Core is shut down."));
            }
            lastError_.clear();
        }

        engine_->Restore();
        const EngineState state = engine_->State();
        return ipc::Reply::Success(StatePayloadJson(state));
    } catch (const std::exception& error) {
        const Status status =
            Status::Error(ErrorCode::InternalError, L"restore failed: " + detail::widen(error.what()));
        SetLastError(status);
        return ipc::Reply::Failure(status);
    } catch (...) {
        const Status status = Status::Error(ErrorCode::InternalError, L"restore failed unexpectedly.");
        SetLastError(status);
        return ipc::Reply::Failure(status);
    }
}

} // namespace prism::core
