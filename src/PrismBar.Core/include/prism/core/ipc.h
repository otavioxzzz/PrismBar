#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "prism/core/status.h"

namespace prism::core::ipc {

inline constexpr std::string_view kProtocol = "prismbar.ipc/1";

namespace commands {
inline constexpr std::string_view kPing = "ping";
inline constexpr std::string_view kGetState = "getState";
inline constexpr std::string_view kApplySettings = "applySettings";
inline constexpr std::string_view kRestore = "restore";
} // namespace commands

namespace events {
inline constexpr std::string_view kStateChanged = "stateChanged";
inline constexpr std::string_view kError = "error";
} // namespace events

/// Result of a command handler before envelope wrapping.
struct Reply {
    bool ok{false};
    std::string payloadJson{"{}"};
    Status error{};

    [[nodiscard]] static Reply Success(std::string payload);
    [[nodiscard]] static Reply Failure(Status failure);
};

/// Synchronous, in-memory, typed IPC bus. It has no sockets, pipes, files, or timers:
/// PrismBar.App calls the Core DLL and requests are dispatched in the caller's thread.
class InMemoryIpcBus {
public:
    using Handler = std::function<Reply(std::string_view payloadJson)>;
    using EventSink = std::function<void(std::string_view eventJson)>;

    /// Throws std::invalid_argument for an empty name or duplicate registration.
    void RegisterCommand(std::string name, Handler handler);

    void SetEventSink(EventSink sink);

    /// Parses a command envelope, dispatches it, and always returns a response envelope.
    [[nodiscard]] std::string Dispatch(std::string_view requestJson) noexcept;

    /// Serializes and publishes an event envelope. Must never throw.
    void Publish(std::string_view eventName, std::string_view payloadJson) noexcept;

private:
    std::mutex mutex_;
    std::unordered_map<std::string, Handler> handlers_;
    EventSink eventSink_;
};

} // namespace prism::core::ipc
