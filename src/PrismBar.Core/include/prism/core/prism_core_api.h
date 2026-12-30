#ifndef PRISM_CORE_API_H
#define PRISM_CORE_API_H

#include <stdint.h>

#if defined(_WIN32)
#if defined(PRISM_CORE_EXPORTS)
#define PRISM_CORE_API __declspec(dllexport)
#else
#define PRISM_CORE_API __declspec(dllimport)
#endif
#define PRISM_CORE_CALL __stdcall
#else
#define PRISM_CORE_API
#define PRISM_CORE_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PRISM_CORE_ABI_VERSION 1u

typedef struct PrismCoreHandle PrismCoreHandle;

/// Event callback invoked synchronously on the thread that triggered the event.
/// The callback must copy the UTF-8 JSON if it needs to retain it and must not
/// re-enter prism_core_ipc_send synchronously.
typedef void(PRISM_CORE_CALL* PrismCoreEventCallback)(const char* eventJsonUtf8, void* userData);

PRISM_CORE_API uint32_t PRISM_CORE_CALL prism_core_abi_version(void);

/// Creates a core instance. settingsPath is UTF-16 and may point to a not-yet-existing file.
/// Returns NULL on allocation/initialization failure. Never throws across the ABI.
PRISM_CORE_API PrismCoreHandle* PRISM_CORE_CALL prism_core_create(const wchar_t* settingsPath);

/// Restores the taskbar (best effort), releases resources, and frees the handle.
PRISM_CORE_API void PRISM_CORE_CALL prism_core_destroy(PrismCoreHandle* core);

/// Registers or clears (callback == NULL) the event callback. Returns 0 on success.
PRISM_CORE_API int32_t PRISM_CORE_CALL prism_core_set_event_callback(
    PrismCoreHandle* core, PrismCoreEventCallback callback, void* userData);

/// Sends one UTF-8 IPC request envelope. On success (return 0), *responseJsonUtf8
/// receives a heap-allocated UTF-8 response envelope that must be released with
/// prism_core_free_string(). Returns non-zero only on transport/allocation failure.
PRISM_CORE_API int32_t PRISM_CORE_CALL prism_core_ipc_send(
    PrismCoreHandle* core, const char* requestJsonUtf8, char** responseJsonUtf8);

PRISM_CORE_API void PRISM_CORE_CALL prism_core_free_string(char* value);

/// Restores the taskbar and shuts the engine down. Idempotent. Returns 0 on success.
PRISM_CORE_API int32_t PRISM_CORE_CALL prism_core_restore_and_shutdown(PrismCoreHandle* core);

#ifdef __cplusplus
}
#endif

#endif // PRISM_CORE_API_H
