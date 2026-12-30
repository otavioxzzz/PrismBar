#pragma once

#include <winrt/base.h>

#include <wil/cppwinrt.h>

#include <exception>
#include <string>
#include <utility>

#include "prism/core/status.h"
#include "text_encoding.h"

namespace prism::core {

/// Mandatory boundary for every WinRT/XAML call in PrismBar.Core.
///
/// WinRT exceptions (winrt::hresult_error) and any other C++ exception are
/// translated into a Status. No exception may escape into the C ABI or, when the
/// XAML TAP helper is introduced, into explorer.exe.
template <typename Callable>
[[nodiscard]] Status guard_xaml_call(Callable&& callable) noexcept {
    try {
        return std::forward<Callable>(callable)();
    } catch (const winrt::hresult_error& error) {
        return Status::Error(ErrorCode::HResultError,
                             std::wstring(error.message().c_str()),
                             static_cast<HResult>(error.code().value));
    } catch (const std::exception& error) {
        return Status::Error(ErrorCode::InternalError,
                             L"Unexpected XAML bridge failure: " + detail::widen(error.what()));
    } catch (...) {
        return Status::Error(ErrorCode::InternalError, L"Unknown XAML bridge failure.");
    }
}

} // namespace prism::core
