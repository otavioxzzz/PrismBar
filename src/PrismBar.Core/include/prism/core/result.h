#pragma once

#include <stdexcept>
#include <utility>
#include <variant>

#include "prism/core/status.h"

namespace prism::core {

/// Minimal C++20 value-or-status type. The codebase targets C++20, so it does not
/// rely on std::expected (C++23). Error statuses are always non-ok.
template <typename T>
class Result {
public:
    Result(T value) : storage_(std::move(value)) {}

    explicit Result(Status status) : storage_(std::move(status)) {
        if (std::get<Status>(storage_).ok()) {
            throw std::invalid_argument("Result error status must not be Ok");
        }
    }

    [[nodiscard]] bool ok() const noexcept { return std::holds_alternative<T>(storage_); }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] T& value() & {
        if (!ok()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<T>(storage_);
    }

    [[nodiscard]] const T& value() const& {
        if (!ok()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<T>(storage_);
    }

    [[nodiscard]] T&& value() && {
        if (!ok()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<T>(std::move(storage_));
    }

    [[nodiscard]] const Status& status() const noexcept {
        static const Status okStatus{};
        return ok() ? okStatus : std::get<Status>(storage_);
    }

private:
    std::variant<T, Status> storage_;
};

} // namespace prism::core
