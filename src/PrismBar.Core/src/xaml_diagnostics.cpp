#include "prism/core/xaml_diagnostics.h"

#include <Windows.h>
#include <wil/resource.h>

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "xaml_guard.h"
#include "xaml_tap_protocol.h"

namespace prism::core {
namespace {

constexpr wchar_t kHelperDllName[] = L"PrismBar.XamlTap.dll";
constexpr DWORD kInjectTimeoutMs = 5000;
constexpr DWORD kQueryTimeoutMs = 1000;
constexpr DWORD kApplyTimeoutMs = 1000;
constexpr DWORD kRestoreTimeoutMs = 500;
constexpr std::size_t kMaxTaskbarThreads = 16;

struct TaskbarThread {
    HWND window{};
    DWORD threadId{0};
    bool primary{false};
};

struct TaskbarProcess {
    DWORD processId{0};
    std::vector<TaskbarThread> threads;
};

struct Connection {
    DWORD processId{0};
    HWND control{};
    bool tapStarted{false};
    bool unsupported{false};
    WORD tracked{0};
};

template <typename Function>
Function resolve_proc(HMODULE module, const char* name) noexcept {
    return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

bool is_taskbar_class(HWND window, bool& primary) noexcept {
    primary = false;
    if (window == nullptr) {
        return false;
    }
    wchar_t className[64]{};
    const int length = GetClassNameW(window, className, static_cast<int>(std::size(className)));
    if (length <= 0) {
        return false;
    }
    if (std::wcscmp(className, L"Shell_TrayWnd") == 0) {
        primary = true;
        return true;
    }
    return std::wcscmp(className, L"Shell_SecondaryTrayWnd") == 0;
}

bool is_explorer_process(DWORD processId) noexcept {
    if (processId == 0) {
        return false;
    }
    wil::unique_handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
    if (!process) {
        return false;
    }
    wchar_t imagePath[MAX_PATH]{};
    DWORD length = static_cast<DWORD>(std::size(imagePath));
    if (!QueryFullProcessImageNameW(process.get(), 0, imagePath, &length) || length == 0) {
        return false;
    }
    const wchar_t* base = std::wcsrchr(imagePath, L'\\');
    base = base != nullptr ? base + 1 : imagePath;
    return _wcsicmp(base, L"explorer.exe") == 0;
}

std::vector<TaskbarProcess> enumerate_taskbar_processes() {
    struct EnumContext {
        std::vector<TaskbarProcess> processes;
        bool failed{false};
    } context;

    EnumWindows(
        +[](HWND window, LPARAM parameter) -> BOOL {
            auto* enumContext = reinterpret_cast<EnumContext*>(parameter);
            if (enumContext == nullptr) {
                return TRUE;
            }
            try {
                bool primary = false;
                if (!is_taskbar_class(window, primary)) {
                    return TRUE;
                }
                DWORD processId = 0;
                const DWORD threadId = GetWindowThreadProcessId(window, &processId);
                if (threadId == 0 || processId == 0 || !is_explorer_process(processId)) {
                    return TRUE;
                }

                TaskbarProcess* process = nullptr;
                for (TaskbarProcess& candidate : enumContext->processes) {
                    if (candidate.processId == processId) {
                        process = &candidate;
                        break;
                    }
                }
                if (process == nullptr) {
                    process = &enumContext->processes.emplace_back(TaskbarProcess{processId, {}});
                }

                for (TaskbarThread& thread : process->threads) {
                    if (thread.threadId == threadId) {
                        if (primary) {
                            thread.primary = true;
                            thread.window = window;
                        }
                        return TRUE;
                    }
                }
                if (process->threads.size() < kMaxTaskbarThreads) {
                    process->threads.push_back(TaskbarThread{window, threadId, primary});
                }
                return TRUE;
            } catch (...) {
                enumContext->failed = true;
                return FALSE;
            }
        },
        reinterpret_cast<LPARAM>(&context));

    if (!context.failed) {
        for (TaskbarProcess& process : context.processes) {
            std::stable_sort(process.threads.begin(),
                             process.threads.end(),
                             [](const TaskbarThread& left, const TaskbarThread& right) {
                                 return left.primary && !right.primary;
                             });
        }
    }
    return std::move(context.processes);
}

HWND find_control_for_process(DWORD processId) noexcept {
    if (processId == 0) {
        return nullptr;
    }
    HWND current = nullptr;
    for (;;) {
        current = FindWindowExW(HWND_MESSAGE, current, xaml_tap::kControlWindowClass, nullptr);
        if (current == nullptr) {
            return nullptr;
        }
        DWORD windowProcessId = 0;
        (void)GetWindowThreadProcessId(current, &windowProcessId);
        if (windowProcessId == processId) {
            return current;
        }
    }
}

bool send_control(HWND control,
                  UINT message,
                  WPARAM wParam,
                  LPARAM lParam,
                  DWORD timeoutMs,
                  DWORD_PTR& reply) noexcept {
    reply = 0;
    if (control == nullptr || !IsWindow(control)) {
        return false;
    }
    DWORD_PTR result = 0;
    const LRESULT delivered =
        SendMessageTimeoutW(control, message, wParam, lParam, SMTO_ABORTIFHUNG, timeoutMs, &result);
    if (delivered == 0) {
        return false;
    }
    reply = result;
    return true;
}

class XamlDiagnosticsBridge final : public IXamlDiagnosticsBridge {
public:
    XamlDiagnosticsBridge() = default;
    XamlDiagnosticsBridge(const XamlDiagnosticsBridge&) = delete;
    XamlDiagnosticsBridge& operator=(const XamlDiagnosticsBridge&) = delete;

    ~XamlDiagnosticsBridge() override { Restore(); }

    [[nodiscard]] bool IsAvailable() const noexcept override {
        try {
            std::scoped_lock lock(mutex_);
            ensure_connections_locked();
            return has_available_connection_locked();
        } catch (...) {
            return false;
        }
    }

    Status Apply(const XamlTaskbarStyle& style) override {
        return guard_xaml_call([this, &style]() -> Status {
            std::scoped_lock lock(mutex_);
            if (style.backdrop == XamlBackdrop::Default) {
                restore_locked();
                return Status::Ok();
            }

            const xaml_tap::FillMode mode = to_fill_mode(style.backdrop);
            if (mode == xaml_tap::FillMode::Default) {
                return Status::Error(ErrorCode::XamlDiagnosticsUnavailable,
                                     L"Unsupported XAML backdrop requested.");
            }

            ensure_connections_locked();
            if (!has_available_connection_locked()) {
                return unavailable_status_locked();
            }
            if (send_style_locked(style, mode)) {
                return Status::Ok();
            }

            // Explorer may have restarted between IsAvailable() and Apply().
            connections_.clear();
            ensure_connections_locked();
            if (!has_available_connection_locked()) {
                return unavailable_status_locked();
            }
            if (send_style_locked(style, mode)) {
                return Status::Ok();
            }
            return unavailable_status_locked();
        });
    }

    void Restore() noexcept override {
        (void)guard_xaml_call([this]() -> Status {
            std::scoped_lock lock(mutex_);
            restore_locked();
            return Status::Ok();
        });
    }

private:
    static xaml_tap::FillMode to_fill_mode(XamlBackdrop backdrop) noexcept {
        switch (backdrop) {
        case XamlBackdrop::Clear:
            return xaml_tap::FillMode::Clear;
        case XamlBackdrop::Blur:
            return xaml_tap::FillMode::Blur;
        case XamlBackdrop::Acrylic:
            return xaml_tap::FillMode::Acrylic;
        case XamlBackdrop::LiquidGlassLight:
            return xaml_tap::FillMode::LiquidGlassLight;
        case XamlBackdrop::LiquidGlassDark:
            return xaml_tap::FillMode::LiquidGlassDark;
        case XamlBackdrop::Default:
            return xaml_tap::FillMode::Default;
        }
        return xaml_tap::FillMode::Default;
    }

    bool ensure_helper_module_locked() const noexcept {
        if (helperModule_.is_valid() && hookProc_ != nullptr && injectMessage_ != 0) {
            return true;
        }

        HMODULE coreModule = nullptr;
        if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&create_xaml_diagnostics_bridge),
                &coreModule) ||
            coreModule == nullptr) {
            lastError_ = L"Unable to locate PrismBar.Core.dll directory for the XAML helper.";
            return false;
        }

        wchar_t modulePath[MAX_PATH]{};
        const DWORD moduleLength =
            GetModuleFileNameW(coreModule, modulePath, static_cast<DWORD>(std::size(modulePath)));
        if (moduleLength == 0 || moduleLength >= std::size(modulePath)) {
            lastError_ = L"Unable to resolve the PrismBar.Core.dll path.";
            return false;
        }

        std::wstring helperPath(modulePath, moduleLength);
        const std::size_t separator = helperPath.find_last_of(L"\\/");
        if (separator != std::wstring::npos) {
            helperPath.resize(separator + 1);
        } else {
            helperPath.clear();
        }
        helperPath.append(kHelperDllName);

        const DWORD attributes = GetFileAttributesW(helperPath.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            lastError_ = L"XAML helper DLL not found: " + helperPath;
            return false;
        }

        HMODULE module = LoadLibraryExW(helperPath.c_str(),
                                        nullptr,
                                        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (module == nullptr) {
            const DWORD error = GetLastError();
            lastError_ = L"Unable to load " + helperPath + L" (error " + std::to_wstring(error) + L").";
            return false;
        }

        const auto hook = resolve_proc<HOOKPROC>(module, "PrismXamlTapHookProc");
        if (hook == nullptr) {
            FreeLibrary(module);
            lastError_ = L"XAML helper DLL does not export PrismXamlTapHookProc.";
            return false;
        }

        const UINT injectMessage = RegisterWindowMessageW(xaml_tap::kInjectMessageName);
        if (injectMessage == 0) {
            FreeLibrary(module);
            lastError_ = L"Unable to register the XAML helper injection message.";
            return false;
        }

        helperModule_.reset(module);
        hookProc_ = hook;
        injectMessage_ = injectMessage;
        return true;
    }

    bool inject_into_thread(const TaskbarThread& thread) const noexcept {
        if (!helperModule_.is_valid() || hookProc_ == nullptr || injectMessage_ == 0) {
            return false;
        }

        HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, hookProc_, helperModule_.get(), thread.threadId);
        if (hook == nullptr) {
            lastError_ = L"SetWindowsHookExW(WH_CALLWNDPROC) failed (error " +
                         std::to_wstring(GetLastError()) + L").";
            return false;
        }

        DWORD_PTR result = 0;
        const LRESULT delivered = SendMessageTimeoutW(
            thread.window, injectMessage_, 0, 0, SMTO_ABORTIFHUNG, kInjectTimeoutMs, &result);
        const DWORD sendError = delivered == 0 ? GetLastError() : ERROR_SUCCESS;
        (void)UnhookWindowsHookEx(hook);

        if (delivered == 0) {
            lastError_ = L"XAML helper injection timed out or failed (error " +
                         std::to_wstring(sendError) + L").";
            return false;
        }
        return true;
    }

    HWND inject_into_process(const TaskbarProcess& process, std::wstring& problem) const noexcept {
        for (const TaskbarThread& thread : process.threads) {
            if (!inject_into_thread(thread)) {
                problem = lastError_;
                continue;
            }
            HWND control = find_control_for_process(process.processId);
            if (control != nullptr) {
                return control;
            }
            problem = L"XAML helper did not create its control window.";
        }
        return nullptr;
    }

    void ensure_connections_locked() const noexcept {
        try {
            if (!ensure_helper_module_locked()) {
                connections_.clear();
                return;
            }

            const std::vector<TaskbarProcess> processes = enumerate_taskbar_processes();
            if (processes.empty()) {
                connections_.clear();
                lastError_ = L"No explorer.exe taskbar windows were found.";
                return;
            }

            std::vector<Connection> updated;
            updated.reserve(processes.size());
            std::wstring lastProblem;

            for (const TaskbarProcess& process : processes) {
                HWND control = find_control_for_process(process.processId);
                if (control == nullptr) {
                    control = inject_into_process(process, lastProblem);
                    if (control == nullptr) {
                        continue;
                    }
                }

                DWORD_PTR reply = 0;
                if (!send_control(control, xaml_tap::kMsgQuery, 0, 0, kQueryTimeoutMs, reply)) {
                    lastProblem = L"XAML helper control window did not respond.";
                    continue;
                }
                if (xaml_tap::ReplyVersion(reply) != xaml_tap::kProtocolVersion) {
                    lastProblem = L"XAML helper protocol version mismatch.";
                    continue;
                }

                if (!xaml_tap::ReplyUnsupported(reply) && !xaml_tap::ReplyTapStarted(reply)) {
                    // Explorer may still be starting the XAML diagnostics endpoint.
                    // Re-injecting lets the helper retry the TAP initialization.
                    DWORD controlProcessId = 0;
                    const DWORD controlThreadId = GetWindowThreadProcessId(control, &controlProcessId);
                    const TaskbarThread* targetThread = nullptr;
                    for (const TaskbarThread& thread : process.threads) {
                        if (thread.threadId == controlThreadId) {
                            targetThread = &thread;
                            break;
                        }
                    }
                    if (targetThread == nullptr && !process.threads.empty()) {
                        targetThread = &process.threads.front();
                    }
                    if (targetThread == nullptr || !inject_into_thread(*targetThread)) {
                        lastProblem = lastError_;
                        continue;
                    }
                    control = find_control_for_process(process.processId);
                    if (control == nullptr ||
                        !send_control(control, xaml_tap::kMsgQuery, 0, 0, kQueryTimeoutMs, reply)) {
                        lastProblem = L"XAML helper control window did not respond after re-injection.";
                        continue;
                    }
                    if (xaml_tap::ReplyVersion(reply) != xaml_tap::kProtocolVersion) {
                        lastProblem = L"XAML helper protocol version mismatch.";
                        continue;
                    }
                }

                DWORD_PTR helloReply = 0;
                if (!send_control(control,
                                  xaml_tap::kMsgHello,
                                  static_cast<WPARAM>(GetCurrentProcessId()),
                                  0,
                                  kQueryTimeoutMs,
                                  helloReply)) {
                    lastProblem = L"XAML helper did not accept the host handshake.";
                    continue;
                }

                Connection connection{};
                connection.processId = process.processId;
                connection.control = control;
                connection.tapStarted = xaml_tap::ReplyTapStarted(reply);
                connection.unsupported = xaml_tap::ReplyUnsupported(reply);
                connection.tracked = xaml_tap::ReplyTrackedCount(reply);
                if (connection.unsupported) {
                    lastProblem = L"XAML helper reported an unsupported Windows build.";
                } else if (!connection.tapStarted) {
                    lastProblem = L"XAML helper did not initialize XAML Diagnostics yet.";
                }
                updated.push_back(connection);
            }

            connections_ = std::move(updated);
            if (has_available_connection_locked()) {
                lastError_.clear();
            } else if (!lastProblem.empty()) {
                lastError_ = std::move(lastProblem);
            }
        } catch (...) {
            connections_.clear();
            lastError_ = L"Unexpected failure while connecting to the XAML helper.";
        }
    }

    [[nodiscard]] bool has_available_connection_locked() const noexcept {
        return std::any_of(connections_.begin(), connections_.end(), [](const Connection& connection) {
            return connection.tapStarted && !connection.unsupported;
        });
    }

    bool send_style_locked(const XamlTaskbarStyle& style, xaml_tap::FillMode mode) noexcept {
        try {
            const LPARAM packed = xaml_tap::PackStyle(style.tintRgb,
                                                      style.tintOpacity,
                                                      style.specularIntensity,
                                                      style.trayCapsule);
            bool any = false;
            std::wstring lastProblem;

            for (auto it = connections_.begin(); it != connections_.end();) {
                if (!it->tapStarted || it->unsupported) {
                    ++it;
                    continue;
                }
                DWORD_PTR reply = 0;
                const bool accepted =
                    send_control(it->control,
                                 xaml_tap::kMsgSetStyle,
                                 static_cast<WPARAM>(mode),
                                 packed,
                                 kApplyTimeoutMs,
                                 reply) &&
                    xaml_tap::ReplyVersion(reply) == xaml_tap::kProtocolVersion;
                if (!accepted) {
                    lastProblem = L"XAML helper did not accept the style command.";
                    it = connections_.erase(it);
                    continue;
                }
                it->tracked = xaml_tap::ReplyTrackedCount(reply);
                it->tapStarted = xaml_tap::ReplyTapStarted(reply);
                it->unsupported = xaml_tap::ReplyUnsupported(reply);
                if (it->tapStarted && !it->unsupported) {
                    any = true;
                }
                ++it;
            }

            if (!any && !lastProblem.empty()) {
                lastError_ = std::move(lastProblem);
            }
            return any;
        } catch (...) {
            return false;
        }
    }

    void restore_locked() noexcept {
        try {
            HWND control = nullptr;
            for (;;) {
                control = FindWindowExW(HWND_MESSAGE, control, xaml_tap::kControlWindowClass, nullptr);
                if (control == nullptr) {
                    break;
                }
                DWORD_PTR reply = 0;
                (void)send_control(control, xaml_tap::kMsgRestore, 0, 0, kRestoreTimeoutMs, reply);
            }
        } catch (...) {
            // Restore is a noexcept safety boundary.
        }
    }

    [[nodiscard]] Status unavailable_status_locked() const {
        if (!lastError_.empty()) {
            return Status::Error(ErrorCode::XamlDiagnosticsUnavailable, lastError_);
        }
        return Status::Error(
            ErrorCode::XamlDiagnosticsUnavailable,
            L"XAML Diagnostics helper is not available; no XAML call was made.");
    }

    mutable std::mutex mutex_;
    mutable wil::unique_hmodule helperModule_;
    mutable HOOKPROC hookProc_{nullptr};
    mutable UINT injectMessage_{0};
    mutable std::vector<Connection> connections_;
    mutable std::wstring lastError_;
};

} // namespace

std::unique_ptr<IXamlDiagnosticsBridge> create_xaml_diagnostics_bridge() {
    return std::make_unique<XamlDiagnosticsBridge>();
}

} // namespace prism::core
