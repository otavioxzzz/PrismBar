#pragma once

#include <string>
#include <string_view>

namespace prism::core::detail {

/// Converts UTF-8 to UTF-16. Invalid sequences are replaced rather than throwing.
[[nodiscard]] std::wstring widen(std::string_view utf8);

/// Converts UTF-16 to UTF-8. Invalid sequences are replaced rather than throwing.
[[nodiscard]] std::string narrow(std::wstring_view wide);

} // namespace prism::core::detail
