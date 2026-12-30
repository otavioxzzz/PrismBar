#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace prism::core {

/// Stable error taxonomy used by the engine and serialized over IPC.
enum class ErrorCode : std::uint32_t {
    Ok = 0,
    InvalidArgument,
    InvalidSettings,
    IoError,
    IpcProtocolError,
    UnknownCommand,
    ModeNotFound,
    NotSupported,
    ExplorerUnavailable,
    XamlDiagnosticsUnavailable,
    Win32Error,
    HResultError,
    InternalError,
    ShuttingDown,
};

/// HRESULT-compatible 32-bit status code (avoids leaking <Windows.h> into headers).
using HResult = std::int32_t;

/// Lightweight status returned by all fallible engine operations.
struct Status {
    ErrorCode code{ErrorCode::Ok};
    HResult hresult{0};
    std::wstring message;

    [[nodiscard]] bool ok() const noexcept { return code == ErrorCode::Ok; }

    [[nodiscard]] static Status Ok() noexcept { return Status{}; }

    [[nodiscard]] static Status Error(ErrorCode errorCode, std::wstring errorMessage, HResult errorHResult = 0) {
        Status status;
        status.code = errorCode;
        status.hresult = errorHResult;
        status.message = std::move(errorMessage);
        return status;
    }
};

[[nodiscard]] const wchar_t* error_code_name(ErrorCode code) noexcept;
[[nodiscard]] std::string_view error_code_name_utf8(ErrorCode code) noexcept;

} // namespace prism::core
