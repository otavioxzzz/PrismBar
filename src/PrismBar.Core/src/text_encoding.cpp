#include "text_encoding.h"

#include <Windows.h>

#include <limits>

namespace prism::core::detail {

std::wstring widen(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }

    const int inputLength = static_cast<int>(utf8.size());
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), inputLength, nullptr, 0);
    if (length <= 0) {
        length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), inputLength, nullptr, 0);
        if (length <= 0) {
            return {};
        }
    }

    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), inputLength, result.data(), length);
    return result;
}

std::string narrow(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }

    const int inputLength = static_cast<int>(wide.size());
    int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), inputLength, nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        return {};
    }

    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), inputLength, result.data(), length, nullptr, nullptr);
    return result;
}

} // namespace prism::core::detail
