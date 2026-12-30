#include "prism/core/status.h"

namespace prism::core {

const wchar_t* error_code_name(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Ok:
        return L"Ok";
    case ErrorCode::InvalidArgument:
        return L"InvalidArgument";
    case ErrorCode::InvalidSettings:
        return L"InvalidSettings";
    case ErrorCode::IoError:
        return L"IoError";
    case ErrorCode::IpcProtocolError:
        return L"IpcProtocolError";
    case ErrorCode::UnknownCommand:
        return L"UnknownCommand";
    case ErrorCode::ModeNotFound:
        return L"ModeNotFound";
    case ErrorCode::NotSupported:
        return L"NotSupported";
    case ErrorCode::ExplorerUnavailable:
        return L"ExplorerUnavailable";
    case ErrorCode::XamlDiagnosticsUnavailable:
        return L"XamlDiagnosticsUnavailable";
    case ErrorCode::Win32Error:
        return L"Win32Error";
    case ErrorCode::HResultError:
        return L"HResultError";
    case ErrorCode::InternalError:
        return L"InternalError";
    case ErrorCode::ShuttingDown:
        return L"ShuttingDown";
    }
    return L"InternalError";
}

std::string_view error_code_name_utf8(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Ok:
        return "Ok";
    case ErrorCode::InvalidArgument:
        return "InvalidArgument";
    case ErrorCode::InvalidSettings:
        return "InvalidSettings";
    case ErrorCode::IoError:
        return "IoError";
    case ErrorCode::IpcProtocolError:
        return "IpcProtocolError";
    case ErrorCode::UnknownCommand:
        return "UnknownCommand";
    case ErrorCode::ModeNotFound:
        return "ModeNotFound";
    case ErrorCode::NotSupported:
        return "NotSupported";
    case ErrorCode::ExplorerUnavailable:
        return "ExplorerUnavailable";
    case ErrorCode::XamlDiagnosticsUnavailable:
        return "XamlDiagnosticsUnavailable";
    case ErrorCode::Win32Error:
        return "Win32Error";
    case ErrorCode::HResultError:
        return "HResultError";
    case ErrorCode::InternalError:
        return "InternalError";
    case ErrorCode::ShuttingDown:
        return "ShuttingDown";
    }
    return "InternalError";
}

} // namespace prism::core
