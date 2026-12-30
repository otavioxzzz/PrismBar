#include "prism/core/taskbar_mode.h"

#include <stdexcept>
#include <utility>

namespace prism::core {

void TaskbarModeRegistry::Register(std::unique_ptr<ITaskbarMode> mode) {
    if (!mode) {
        throw std::invalid_argument("Taskbar mode must not be null");
    }

    const std::wstring id(mode->Id());
    if (id.empty()) {
        throw std::invalid_argument("Taskbar mode id must not be empty");
    }
    if (Find(id) != nullptr) {
        throw std::invalid_argument("Duplicate taskbar mode id");
    }

    modes_.push_back(std::move(mode));
}

ITaskbarMode* TaskbarModeRegistry::Find(std::wstring_view id) const noexcept {
    for (const auto& mode : modes_) {
        if (mode->Id() == id) {
            return mode.get();
        }
    }
    return nullptr;
}

std::vector<std::wstring> TaskbarModeRegistry::Ids() const {
    std::vector<std::wstring> ids;
    ids.reserve(modes_.size());
    for (const auto& mode : modes_) {
        ids.emplace_back(mode->Id());
    }
    return ids;
}

} // namespace prism::core
