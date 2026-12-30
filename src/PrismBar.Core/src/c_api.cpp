#include "prism/core/prism_core_api.h"

#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <string_view>

#include "prism/core/core_runtime.h"

struct PrismCoreHandle {
    std::unique_ptr<prism::core::CoreRuntime> runtime;
};

namespace {

char* duplicate_string(std::string_view value) noexcept {
    if (value.size() == std::numeric_limits<std::size_t>::max()) {
        return nullptr;
    }

    auto* buffer = new (std::nothrow) char[value.size() + 1];
    if (buffer == nullptr) {
        return nullptr;
    }

    if (!value.empty()) {
        std::memcpy(buffer, value.data(), value.size());
    }
    buffer[value.size()] = '\0';
    return buffer;
}

} // namespace

extern "C" {

uint32_t PRISM_CORE_CALL prism_core_abi_version(void) {
    return PRISM_CORE_ABI_VERSION;
}

PrismCoreHandle* PRISM_CORE_CALL prism_core_create(const wchar_t* settingsPath) {
    try {
        if (settingsPath == nullptr) {
            return nullptr;
        }

        auto handle = std::make_unique<PrismCoreHandle>();
        handle->runtime = std::make_unique<prism::core::CoreRuntime>(std::filesystem::path(settingsPath));
        return handle.release();
    } catch (...) {
        return nullptr;
    }
}

void PRISM_CORE_CALL prism_core_destroy(PrismCoreHandle* core) {
    if (core == nullptr) {
        return;
    }

    try {
        if (core->runtime) {
            (void)core->runtime->RestoreAndShutdown();
            core->runtime.reset();
        }
    } catch (...) {
        // Destruction must never throw across the C ABI. Engine/CoreRuntime
        // destructors are noexcept and perform their own best-effort restore.
    }

    delete core;
}

int32_t PRISM_CORE_CALL prism_core_set_event_callback(
    PrismCoreHandle* core, PrismCoreEventCallback callback, void* userData) {
    try {
        if (core == nullptr || !core->runtime) {
            return -1;
        }
        core->runtime->SetEventCallback(callback, userData);
        return 0;
    } catch (...) {
        return -1;
    }
}

int32_t PRISM_CORE_CALL prism_core_ipc_send(
    PrismCoreHandle* core, const char* requestJsonUtf8, char** responseJsonUtf8) {
    if (responseJsonUtf8 == nullptr) {
        return -1;
    }
    *responseJsonUtf8 = nullptr;

    if (core == nullptr || !core->runtime || requestJsonUtf8 == nullptr) {
        return -1;
    }

    try {
        const std::string response = core->runtime->Send(requestJsonUtf8);
        char* buffer = duplicate_string(response);
        if (buffer == nullptr) {
            return -1;
        }
        *responseJsonUtf8 = buffer;
        return 0;
    } catch (...) {
        return -1;
    }
}

void PRISM_CORE_CALL prism_core_free_string(char* value) {
    delete[] value;
}

int32_t PRISM_CORE_CALL prism_core_restore_and_shutdown(PrismCoreHandle* core) {
    try {
        if (core == nullptr || !core->runtime) {
            return -1;
        }
        return core->runtime->RestoreAndShutdown();
    } catch (...) {
        return -1;
    }
}

} // extern "C"
