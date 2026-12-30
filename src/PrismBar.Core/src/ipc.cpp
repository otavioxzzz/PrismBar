#include "prism/core/ipc.h"

#include <exception>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "text_encoding.h"

namespace prism::core::ipc {
namespace {

using Json = nlohmann::ordered_json;

std::string make_error_response(std::string_view name, std::string_view requestId, const Status& error) noexcept {
    try {
        Json response;
        response["protocol"] = std::string(kProtocol);
        response["kind"] = "response";
        response["name"] = std::string(name);
        response["requestId"] = std::string(requestId);
        response["ok"] = false;
        response["error"] = {
            {"code", std::string(error_code_name_utf8(error.code))},
            {"message", detail::narrow(error.message)},
            {"hresult", error.hresult},
        };
        return response.dump();
    } catch (...) {
        return R"({"protocol":"prismbar.ipc/1","kind":"response","name":"","requestId":"","ok":false,"error":{"code":"InternalError","message":"IPC serialization failure.","hresult":0}})";
    }
}

std::string make_ok_response(std::string_view name, std::string_view requestId, std::string_view payloadJson) {
    Json payload = Json::parse(payloadJson.begin(), payloadJson.end());
    if (!payload.is_object()) {
        payload = Json::object();
    }

    Json response;
    response["protocol"] = std::string(kProtocol);
    response["kind"] = "response";
    response["name"] = std::string(name);
    response["requestId"] = std::string(requestId);
    response["ok"] = true;
    response["payload"] = std::move(payload);
    return response.dump();
}

} // namespace

Reply Reply::Success(std::string payload) {
    Reply reply;
    reply.ok = true;
    reply.payloadJson = std::move(payload);
    return reply;
}

Reply Reply::Failure(Status failure) {
    Reply reply;
    reply.ok = false;
    reply.error = std::move(failure);
    return reply;
}

void InMemoryIpcBus::RegisterCommand(std::string name, Handler handler) {
    if (name.empty()) {
        throw std::invalid_argument("IPC command name must not be empty");
    }
    if (!handler) {
        throw std::invalid_argument("IPC command handler must not be empty");
    }

    std::scoped_lock lock(mutex_);
    if (handlers_.contains(name)) {
        throw std::invalid_argument("Duplicate IPC command registration");
    }
    handlers_.emplace(std::move(name), std::move(handler));
}

void InMemoryIpcBus::SetEventSink(EventSink sink) {
    std::scoped_lock lock(mutex_);
    eventSink_ = std::move(sink);
}

std::string InMemoryIpcBus::Dispatch(std::string_view requestJson) noexcept {
    std::string name;
    std::string requestId;

    try {
        Json request = Json::parse(requestJson.begin(), requestJson.end());
        if (!request.is_object()) {
            return make_error_response(
                name, requestId, Status::Error(ErrorCode::IpcProtocolError, L"IPC request must be a JSON object."));
        }

        if (request.contains("name") && request["name"].is_string()) {
            name = request["name"].get<std::string>();
        }
        if (request.contains("requestId") && request["requestId"].is_string()) {
            requestId = request["requestId"].get<std::string>();
        }

        if (!request.contains("protocol") || !request["protocol"].is_string() ||
            request["protocol"].get<std::string>() != std::string(kProtocol)) {
            return make_error_response(
                name,
                requestId,
                Status::Error(ErrorCode::IpcProtocolError, L"Unsupported or missing IPC protocol version."));
        }
        if (!request.contains("kind") || !request["kind"].is_string() ||
            request["kind"].get<std::string>() != "command") {
            return make_error_response(
                name, requestId, Status::Error(ErrorCode::IpcProtocolError, L"IPC request kind must be 'command'."));
        }
        if (name.empty()) {
            return make_error_response(
                name, requestId, Status::Error(ErrorCode::IpcProtocolError, L"IPC command name is required."));
        }
        if (requestId.empty()) {
            return make_error_response(
                name, requestId, Status::Error(ErrorCode::IpcProtocolError, L"IPC requestId is required."));
        }

        std::string payloadJson = "{}";
        if (request.contains("payload")) {
            if (!request["payload"].is_object()) {
                return make_error_response(
                    name, requestId, Status::Error(ErrorCode::IpcProtocolError, L"IPC payload must be a JSON object."));
            }
            payloadJson = request["payload"].dump();
        }

        Handler handler;
        {
            std::scoped_lock lock(mutex_);
            const auto it = handlers_.find(name);
            if (it == handlers_.end()) {
                return make_error_response(
                    name,
                    requestId,
                    Status::Error(ErrorCode::UnknownCommand, L"Unknown IPC command: " + detail::widen(name)));
            }
            handler = it->second;
        }

        Reply reply;
        try {
            reply = handler(payloadJson);
        } catch (const std::exception& error) {
            reply = Reply::Failure(Status::Error(ErrorCode::InternalError,
                                                 L"IPC handler failed: " + detail::widen(error.what())));
        } catch (...) {
            reply = Reply::Failure(Status::Error(ErrorCode::InternalError, L"IPC handler failed unexpectedly."));
        }

        if (!reply.ok) {
            return make_error_response(name, requestId, reply.error);
        }
        return make_ok_response(name, requestId, reply.payloadJson);
    } catch (const nlohmann::json::exception& error) {
        return make_error_response(
            name,
            requestId,
            Status::Error(ErrorCode::IpcProtocolError, L"Malformed IPC JSON: " + detail::widen(error.what())));
    } catch (const std::exception& error) {
        return make_error_response(
            name,
            requestId,
            Status::Error(ErrorCode::InternalError, L"Unexpected IPC failure: " + detail::widen(error.what())));
    } catch (...) {
        return make_error_response(
            name, requestId, Status::Error(ErrorCode::InternalError, L"Unexpected IPC failure."));
    }
}

void InMemoryIpcBus::Publish(std::string_view eventName, std::string_view payloadJson) noexcept {
    try {
        Json payload = Json::parse(payloadJson.begin(), payloadJson.end());
        if (!payload.is_object()) {
            payload = Json::object();
        }

        Json event;
        event["protocol"] = std::string(kProtocol);
        event["kind"] = "event";
        event["name"] = std::string(eventName);
        event["payload"] = std::move(payload);
        const std::string message = event.dump();

        EventSink sink;
        {
            std::scoped_lock lock(mutex_);
            sink = eventSink_;
        }
        if (sink) {
            sink(message);
        }
    } catch (...) {
        // Event delivery is best effort and must never unwind into the engine.
    }
}

} // namespace prism::core::ipc
