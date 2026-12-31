// PrismBar.XamlTap.dll
//
// Injected into explorer.exe through a thread-specific WH_CALLWNDPROC hook on a
// taskbar UI thread. It initializes XAML Diagnostics as a Tool Adapter Plugin
// (TAP), watches the taskbar visual tree for BackgroundFill/BackgroundStroke,
// applies transparent SolidColorBrush (Clear), proportional AcrylicBrush
// recipes with BackgroundSource::Backdrop that scale from zero (Blur =
// progressive colored matte with no stroke, Acrylic = crystalline glass with a
// 1px illuminated top stroke), renders the optical Liquid Glass capsule for
// liquid-glass-light/liquid-glass-dark (ultra-transparent floating capsule
// with a 1.25 px vertical organic rim scaled by specular intensity, convex lens
// overlay, 0.6 px inner bevel, composition DropShadow with ThemeShadow
// fallback, pointer-tracked specular reflection, stateful damped-spring active
// crystal pill (~400 ms on ~16 ms ticks at ~60 FPS, up to 6 px velocity stretch,
// continuous mid-flight retargeting, stops within 0.5 px and logs completed
// glides as PillAnim), secondary tray/clock capsule, neutralization of native
// square TaskListButton/ExperienceToggleButton backgrounds while keeping
// RunningIndicator ticks visible, and foreground/minimize WinEvent hooks that
// only schedule coalesced WM_APP refreshes plus 30/90/160 ms rechecks), and
// temporarily blocks Explorer's own SetWindowCompositionAttribute calls while
// an effect is active.
//
// Design notes are based on the public XAML Diagnostics TAP pattern (notably
// TranslucentTB and ClearBar, MIT). Every WinRT/XAML entry point is guarded with
// try/catch; nothing may throw into explorer.exe.

#include "liquid_glass_renderer.h"
#include "taskbar_tree.h"
#include "xaml_tap_protocol.h"

#include <Windows.h>
#include <dwmapi.h>
#include <ocidl.h>
#include <oleauto.h>
#include <winternl.h>
#include <xamlOM.h>

#include <wil/resource.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#undef GetCurrentTime
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

namespace {

namespace tap = prism::core::xaml_tap;
namespace wux = winrt::Windows::UI::Xaml;
namespace wuxm = winrt::Windows::UI::Xaml::Media;
namespace wuxs = winrt::Windows::UI::Xaml::Shapes;
namespace wf = winrt::Windows::Foundation;

// {B7B4A1E2-6F3C-4D5A-9E8B-1C2D3E4F5A6B}
constexpr CLSID kTapClassId = {0xb7b4a1e2, 0x6f3c, 0x4d5a, {0x9e, 0x8b, 0x1c, 0x2d, 0x3e, 0x4f, 0x5a, 0x6b}};

constexpr wchar_t kLogFileName[] = L"PrismBar.XamlTap.log";

constexpr DWORD kAccentPolicyAttribute = 19;
constexpr UINT kMsgProcessTreeEvents = WM_APP + 0x57;
constexpr UINT kMsgRefreshCapsule = WM_APP + 0x58;
constexpr UINT_PTR kForegroundRecheckTimerIds[] = {0x4C49u, 0x4C4Au, 0x4C4Bu};
constexpr UINT kForegroundRecheckDelaysMs[] = {30u, 90u, 160u};
constexpr DWORD kForegroundHookEvents[] = {
    EVENT_SYSTEM_FOREGROUND,
    EVENT_SYSTEM_MINIMIZESTART,
    EVENT_SYSTEM_MINIMIZEEND,
};
constexpr std::size_t kForegroundHookEventCount =
    sizeof(kForegroundHookEvents) / sizeof(kForegroundHookEvents[0]);
constexpr std::size_t kForegroundRecheckTimerCount =
    sizeof(kForegroundRecheckTimerIds) / sizeof(kForegroundRecheckTimerIds[0]);
static_assert(kForegroundRecheckTimerCount == kForegroundHookEventCount);

struct WindowCompositionAttributeData {
    int Attribute{};
    void* Data{};
    SIZE_T SizeOfData{};
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);
using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
using InitializeXamlDiagnosticsExFn = HRESULT(WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, CLSID, LPCWSTR);

bool current_process_is_explorer() noexcept {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (length == 0 || length >= std::size(path)) {
        return false;
    }
    const wchar_t* base = wcsrchr(path, L'\\');
    base = base != nullptr ? base + 1 : path;
    return _wcsicmp(base, L"explorer.exe") == 0;
}

bool query_windows_build(DWORD& build) noexcept {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll == nullptr) {
        return false;
    }
    const auto rtlGetVersion =
        reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
    if (rtlGetVersion == nullptr) {
        return false;
    }
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (rtlGetVersion(&version) != 0) {
        return false;
    }
    build = version.dwBuildNumber;
    return version.dwMajorVersion >= 10;
}

bool is_taskbar_window(HWND window) noexcept {
    if (window == nullptr) {
        return false;
    }
    wchar_t className[64]{};
    const int length = GetClassNameW(window, className, static_cast<int>(std::size(className)));
    if (length <= 0) {
        return false;
    }
    return wcscmp(className, L"Shell_TrayWnd") == 0 || wcscmp(className, L"Shell_SecondaryTrayWnd") == 0;
}

void for_each_taskbar_in_current_process(void (*callback)(HWND)) noexcept {
    if (callback == nullptr) {
        return;
    }
    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            const auto fn = reinterpret_cast<void (*)(HWND)>(parameter);
            if (is_taskbar_window(window)) {
                DWORD pid = 0;
                GetWindowThreadProcessId(window, &pid);
                if (pid == GetCurrentProcessId()) {
                    fn(window);
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(callback));
}

std::wstring_view bstr_view(BSTR value) noexcept {
    if (value == nullptr) {
        return {};
    }
    return std::wstring_view(value, SysStringLen(value));
}

bool is_unset(const wf::IInspectable& value) {
    return !value || value == wux::DependencyProperty::UnsetValue();
}

/// Append-only diagnostic log capped at 256 KiB. Logging failures are ignored.
class DiagnosticsLog {
public:
    DiagnosticsLog() = default;
    DiagnosticsLog(const DiagnosticsLog&) = delete;
    DiagnosticsLog& operator=(const DiagnosticsLog&) = delete;

    void write(const wchar_t* format, ...) noexcept {
        if (format == nullptr) {
            return;
        }
        try {
            std::scoped_lock lock(mutex_);
            if (!ensure_open()) {
                return;
            }
            wchar_t message[512]{};
            va_list arguments;
            va_start(arguments, format);
            const int messageLength = _vsnwprintf_s(message, _countof(message), _TRUNCATE, format, arguments);
            va_end(arguments);
            if (messageLength <= 0) {
                return;
            }
            wchar_t line[640]{};
            const int lineLength = swprintf_s(line, L"[PrismBar.XamlTap] %s\r\n", message);
            if (lineLength <= 0) {
                return;
            }
            char utf8[1920]{};
            const int utf8Length = WideCharToMultiByte(CP_UTF8,
                                                       0,
                                                       line,
                                                       lineLength,
                                                       utf8,
                                                       static_cast<int>(sizeof(utf8)),
                                                       nullptr,
                                                       nullptr);
            if (utf8Length <= 0) {
                return;
            }
            DWORD written = 0;
            (void)WriteFile(file_.get(), utf8, static_cast<DWORD>(utf8Length), &written, nullptr);
        } catch (...) {
        }
    }

private:
    bool ensure_open() noexcept {
        if (file_.is_valid()) {
            return true;
        }
        wchar_t tempPath[MAX_PATH]{};
        const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(tempPath)), tempPath);
        if (length == 0 || length >= std::size(tempPath)) {
            return false;
        }
        wchar_t path[MAX_PATH]{};
        if (swprintf_s(path, L"%s%s", tempPath, kLogFileName) <= 0) {
            return false;
        }
        wil::unique_hfile file(CreateFileW(path,
                                           GENERIC_WRITE,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                                           nullptr,
                                           CREATE_ALWAYS,
                                           FILE_ATTRIBUTE_NORMAL,
                                           nullptr));
        if (!file) {
            return false;
        }
        file_ = std::move(file);
        return true;
    }

    std::mutex mutex_;
    wil::unique_hfile file_;
};

/// One taskbar BackgroundFill or BackgroundStroke element tracked by the TAP.
struct Target {
    InstanceHandle handle{0};
    bool stroke{false};
    winrt::weak_ref<wuxs::Shape> shape{};
    int64_t fillToken{0};
    bool hasSaved{false};
    wf::IInspectable saved{nullptr};
};

class TapRuntime {
public:
    static TapRuntime& instance() {
        // The injected helper lives for the lifetime of explorer.exe. Keeping a
        // single process-scoped runtime behind this accessor avoids init-order
        // issues with DllMain and COM callbacks.
        static TapRuntime* const runtime = new TapRuntime();
        return *runtime;
    }

    void initialize_on_ui_thread() noexcept {
        try {
            if (!current_process_is_explorer() || initializing_) {
                return;
            }
            if (controlWindow_.load(std::memory_order_acquire) != nullptr) {
                if (!tap_started_ && !unsupported_) {
                    start_tap();
                }
                return;
            }

            initializing_ = true;
            auto clear_initializing = wil::scope_exit([this]() noexcept { initializing_ = false; });

            if (!supported_build_checked_) {
                supported_build_checked_ = true;
                DWORD build = 0;
                if (!query_windows_build(build) || build < 22000) {
                    unsupported_ = true;
                    log_.write(L"Unsupported Windows build %lu; XAML taskbar bridge disabled.", build);
                } else {
                    log_.write(L"Initializing on explorer build %lu (pid %lu).",
                               build,
                               static_cast<unsigned long>(GetCurrentProcessId()));
                }
            }

            ensure_module();
            if (!register_control_class() || !pin_module()) {
                return;
            }
            // Hidden top-level tool window instead of HWND_MESSAGE: message-only
            // windows are not guaranteed to receive WM_TIMER reliably while the
            // taskbar is handling pointer/foreground interactions.
            HWND controlWindow = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                                 tap::kControlWindowClass,
                                                 L"PrismBar.XamlTap",
                                                 WS_POPUP,
                                                 0,
                                                 0,
                                                 0,
                                                 0,
                                                 nullptr,
                                                 nullptr,
                                                 module_,
                                                 nullptr);
            if (controlWindow == nullptr) {
                log_.write(L"Failed to create control window (error %lu).", GetLastError());
                return;
            }
            controlWindow_.store(controlWindow, std::memory_order_release);
            uiThreadId_ = GetCurrentThreadId();
            if (!unsupported_) {
                install_accent_hooks(true);
                start_tap();
            }
        } catch (...) {
            log_.write(L"initialize_on_ui_thread failed unexpectedly.");
        }
    }

    HRESULT on_set_site(IUnknown* site, IVisualTreeServiceCallback2* callback) noexcept {
        try {
            if (site == nullptr) {
                if (service_ && callback_) {
                    const HRESULT hr = service_->UnadviseVisualTreeChange(callback_.get());
                    log_.write(L"UnadviseVisualTreeChange -> 0x%08X", static_cast<unsigned>(hr));
                }
                diagnostics_ = nullptr;
                service_ = nullptr;
                callback_ = nullptr;
                return S_OK;
            }
            if (callback == nullptr) {
                return E_POINTER;
            }

            winrt::com_ptr<IXamlDiagnostics> diagnostics;
            const HRESULT diagHr = site->QueryInterface(__uuidof(IXamlDiagnostics), diagnostics.put_void());
            if (FAILED(diagHr)) {
                log_.write(L"QueryInterface(IXamlDiagnostics) -> 0x%08X", static_cast<unsigned>(diagHr));
                return diagHr;
            }
            winrt::com_ptr<IVisualTreeService> service;
            const HRESULT serviceHr = site->QueryInterface(__uuidof(IVisualTreeService), service.put_void());
            if (FAILED(serviceHr)) {
                log_.write(L"QueryInterface(IVisualTreeService) -> 0x%08X", static_cast<unsigned>(serviceHr));
                return serviceHr;
            }

            diagnostics_ = std::move(diagnostics);
            service_ = std::move(service);
            callback_.copy_from(callback);

            // AdviseVisualTreeChange replays the existing tree and blocks until
            // the replay finishes; it must not run on the XAML UI thread.
            winrt::com_ptr<IVisualTreeService> adviseService = service_;
            winrt::com_ptr<IVisualTreeServiceCallback2> aliveCallback;
            aliveCallback.copy_from(callback);
            std::thread([adviseService = std::move(adviseService),
                         aliveCallback = std::move(aliveCallback)]() mutable {
                try {
                    const HRESULT hr = adviseService->AdviseVisualTreeChange(aliveCallback.get());
                    TapRuntime::instance().log_.write(L"AdviseVisualTreeChange -> 0x%08X",
                                                      static_cast<unsigned>(hr));
                } catch (...) {
                    TapRuntime::instance().log_.write(L"AdviseVisualTreeChange threw.");
                }
            }).detach();
            return S_OK;
        } catch (const winrt::hresult_error& error) {
            log_.write(L"on_set_site HRESULT 0x%08X", static_cast<unsigned>(error.code().value));
            return error.code().value;
        } catch (...) {
            log_.write(L"on_set_site threw unexpectedly.");
            return E_FAIL;
        }
    }

    HRESULT on_visual_tree_change(ParentChildRelation,
                                  VisualElement element,
                                  VisualMutationType mutationType) noexcept {
        try {
            if (mutationType != Add && mutationType != Remove) {
                return S_OK;
            }
            const bool added = mutationType == Add;
            if (glassActive_.load(std::memory_order_acquire)) {
                request_capsule_refresh();
            }
            bool stroke = false;
            if (added) {
                if (element.Name == nullptr) {
                    return S_OK;
                }
                const std::wstring_view name = bstr_view(element.Name);
                if (name == L"BackgroundFill") {
                    stroke = false;
                } else if (name == L"BackgroundStroke") {
                    stroke = true;
                } else {
                    return S_OK;
                }
            }

            if (GetCurrentThreadId() == uiThreadId_) {
                if (added) {
                    on_element_added(element.Handle, stroke);
                } else {
                    on_element_removed(element.Handle);
                }
                return S_OK;
            }

            // XAML normally raises these callbacks on the UI thread. If a replay
            // arrives on the advisor thread, marshal it to the control window so
            // all XAML object access stays on the taskbar UI thread.
            bool post = false;
            {
                std::scoped_lock lock(queueMutex_);
                post = pendingEvents_.empty();
                pendingEvents_.push_back(PendingTreeEvent{element.Handle, added, stroke});
            }
            const HWND controlWindow = controlWindow_.load(std::memory_order_acquire);
            if (post && controlWindow != nullptr) {
                if (PostMessageW(controlWindow, kMsgProcessTreeEvents, 0, 0) == FALSE) {
                    std::scoped_lock lock(queueMutex_);
                    pendingEvents_.clear();
                }
            }
            return S_OK;
        } catch (const winrt::hresult_error& error) {
            log_.write(L"OnVisualTreeChange HRESULT 0x%08X", static_cast<unsigned>(error.code().value));
            return S_OK;
        } catch (...) {
            log_.write(L"OnVisualTreeChange threw unexpectedly.");
            return S_OK;
        }
    }

private:
    struct PendingTreeEvent {
        InstanceHandle handle{0};
        bool added{false};
        bool stroke{false};
    };

    struct HostWatch {
        wil::unique_handle process;
        HANDLE wait{nullptr};
        DWORD pid{0};

        ~HostWatch() { reset(); }

        void reset() noexcept {
            if (wait != nullptr) {
                (void)UnregisterWaitEx(wait, nullptr);
                wait = nullptr;
            }
            process.reset();
            pid = 0;
        }
    };

    struct ApplyingGuard {
        bool& flag;
        explicit ApplyingGuard(bool& value) noexcept : flag(value) { flag = true; }
        ~ApplyingGuard() { flag = false; }
    };

    /// RAII owner for the foreground/minimize WinEvent hooks used to refresh
    /// the inner glass pill when the active window or minimize state changes.
    struct WinEventHook {
        HWINEVENTHOOK handles[kForegroundHookEventCount]{};

        WinEventHook() = default;
        WinEventHook(const WinEventHook&) = delete;
        WinEventHook& operator=(const WinEventHook&) = delete;
        ~WinEventHook() { reset(); }

        void reset() noexcept {
            for (HWINEVENTHOOK& handle : handles) {
                if (handle != nullptr) {
                    (void)UnhookWinEvent(handle);
                    handle = nullptr;
                }
            }
        }
    };

    TapRuntime() {
        glass_.set_log_sink(&TapRuntime::glass_log_sink, this);
    }

    static void glass_log_sink(void* context, const wchar_t* message) noexcept {
        if (context == nullptr || message == nullptr) {
            return;
        }
        static_cast<TapRuntime*>(context)->log_.write(L"%s", message);
    }
    TapRuntime(const TapRuntime&) = delete;
    TapRuntime& operator=(const TapRuntime&) = delete;

    void ensure_module() noexcept {
        if (module_ != nullptr) {
            return;
        }
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&TapRuntime::static_wnd_proc),
                               &module)) {
            module_ = module;
        }
    }

    bool pin_module() noexcept {
        if (module_ == nullptr) {
            return false;
        }
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&TapRuntime::static_wnd_proc),
                                &pinned)) {
            log_.write(L"Failed to pin helper module (error %lu).", GetLastError());
            return false;
        }
        module_ = pinned;
        return true;
    }

    bool register_control_class() noexcept {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = &TapRuntime::static_wnd_proc;
        windowClass.hInstance = module_;
        windowClass.lpszClassName = tap::kControlWindowClass;
        if (RegisterClassExW(&windowClass) != 0) {
            return true;
        }
        return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }

    static LRESULT CALLBACK static_wnd_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
        try {
            return TapRuntime::instance().handle_message(window, message, wParam, lParam);
        } catch (...) {
            return 0;
        }
    }

    LRESULT handle_message(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
        try {
            switch (message) {
            case tap::kMsgHello:
                watch_host(static_cast<DWORD>(wParam));
                return static_cast<LRESULT>(tap::kProtocolVersion);
            case tap::kMsgQuery:
                return static_cast<LRESULT>(make_reply());
            case tap::kMsgSetStyle: {
                const auto mode = static_cast<tap::FillMode>(wParam);
                if (mode != tap::FillMode::Default && mode != tap::FillMode::Clear &&
                    mode != tap::FillMode::Blur && mode != tap::FillMode::Acrylic &&
                    !tap::IsLiquidGlassMode(mode)) {
                    return 0;
                }
                std::uint32_t rgb = 0;
                double opacity = 0.0;
                double specularIntensity = 1.0;
                bool trayCapsule = true;
                tap::UnpackStyle(lParam, rgb, opacity, specularIntensity, trayCapsule);
                set_style(mode, rgb, opacity, specularIntensity, trayCapsule);
                return static_cast<LRESULT>(make_reply());
            }
            case tap::kMsgRestore:
                restore_internal();
                return static_cast<LRESULT>(make_reply());
            case kMsgRefreshCapsule: {
                capsuleRefreshPending_.store(false, std::memory_order_release);
                refresh_capsule();
                return 0;
            }
            case WM_TIMER: {
                if (wParam == tap::kLiquidGlassAnimationTimerId) {
                    const bool stillAnimating = glass_.tick_animation();
                    if (!stillAnimating && tap::IsLiquidGlassMode(mode_)) {
                        // Taskbar buttons can still be mid-layout when the
                        // remove/add notification arrives; re-measure once the
                        // capsule/pill animation settles so the capsule hugs
                        // the final icon row. The renderer timer is already
                        // stopped at 0.5 px, so this does not keep it alive.
                        refresh_capsule();
                    }
                    return 0;
                }
                for (std::size_t index = 0; index < kForegroundRecheckTimerCount; ++index) {
                    if (wParam == kForegroundRecheckTimerIds[index]) {
                        (void)KillTimer(window, kForegroundRecheckTimerIds[index]);
                        if (tap::IsLiquidGlassMode(mode_)) {
                            // Explorer updates taskbar button visual states
                            // asynchronously after foreground/minimize events;
                            // rechecks at 30, 90 and 160 ms catch the settled state.
                            refresh_capsule();
                        }
                        return 0;
                    }
                }
                return DefWindowProcW(window, message, wParam, lParam);
            }
            case kMsgProcessTreeEvents: {
                std::vector<PendingTreeEvent> events;
                {
                    std::scoped_lock lock(queueMutex_);
                    events.swap(pendingEvents_);
                }
                for (const PendingTreeEvent& event : events) {
                    if (event.added) {
                        on_element_added(event.handle, event.stroke);
                    } else {
                        on_element_removed(event.handle);
                    }
                }
                return 0;
            }
            case tap::kMsgHostExited: {
                const DWORD exitedPid = static_cast<DWORD>(wParam);
                const DWORD watchedPid = watchedHostPid_.load(std::memory_order_acquire);
                if (exitedPid != 0 && watchedPid != exitedPid) {
                    // A newer host already reconnected; ignore the stale notification.
                    return 0;
                }
                if (watchedPid != 0) {
                    log_.write(L"Host process exited; restoring original taskbar brushes.");
                    watchedHostPid_.store(0, std::memory_order_release);
                    hostWatch_.reset();
                    restore_internal();
                }
                return 0;
            }
            case tap::kMsgReapply: {
                MSG duplicate{};
                while (PeekMessageW(&duplicate, window, tap::kMsgReapply, tap::kMsgReapply, PM_REMOVE)) {
                }
                apply_all();
                return 0;
            }
            case WM_DESTROY:
                foregroundHook_.reset();
                stop_foreground_recheck_timers(window);
                glass_.restore_all();
                if (window == controlWindow_.load(std::memory_order_acquire)) {
                    controlWindow_.store(nullptr, std::memory_order_release);
                }
                return 0;
            default:
                return DefWindowProcW(window, message, wParam, lParam);
            }
        } catch (...) {
            log_.write(L"handle_message(0x%X) threw unexpectedly.", message);
            return 0;
        }
    }

    DWORD_PTR make_reply() const noexcept {
        return tap::MakeReply(targets_.size(), tap_started_, unsupported_);
    }

    void set_style(tap::FillMode mode,
                   std::uint32_t rgb,
                   double opacity,
                   double specularIntensity,
                   bool trayCapsule) noexcept {
        if (mode == tap::FillMode::Default) {
            restore_internal();
            return;
        }
        log_.write(L"SetStyle mode=%u rgb=%06X opacity=%.3f specular=%.3f tray=%d targets=%zu tapStarted=%d.",
                   static_cast<unsigned>(mode),
                   rgb & 0x00FFFFFFu,
                   opacity,
                   specularIntensity,
                   trayCapsule ? 1 : 0,
                   targets_.size(),
                   tap_started_ ? 1 : 0);
        mode_ = mode;
        glassActive_.store(tap::IsLiquidGlassMode(mode), std::memory_order_release);
        tintRgb_ = rgb;
        tintOpacity_ = opacity;
        specularIntensity_ = specularIntensity;
        trayCapsule_ = trayCapsule;
        if (!tap_started_) {
            set_accent_override(false);
            return;
        }
        // Explorer may have loaded the taskbar modules after our first scan.
        install_accent_hooks(false);
        set_accent_override(true);
        update_foreground_hook();
        apply_all();
    }

    void restore_internal() noexcept {
        log_.write(L"Restore targets=%zu.", targets_.size());
        foregroundHook_.reset();
        stop_foreground_recheck_timers(controlWindow_.load(std::memory_order_acquire));
        glassActive_.store(false, std::memory_order_release);
        capsuleRefreshPending_.store(false, std::memory_order_release);
        mode_ = tap::FillMode::Default;
        tintRgb_ = 0;
        tintOpacity_ = 0.0;
        specularIntensity_ = 1.0;
        trayCapsule_ = true;
        apply_all();
        set_accent_override(false);
    }

    void refresh_capsule() noexcept {
        if (!tap::IsLiquidGlassMode(mode_)) {
            return;
        }
        tap::CapsuleLayout layout{};
        tap::PillLayout pill{};
        tap::CapsuleLayout tray{};
        bool hasPill = false;
        bool trayMeasured = false;
        std::size_t buttons = 0;
        double minLeft = 0.0;
        double maxRight = 0.0;
        double trayMinLeft = 0.0;
        double trayMaxRight = 0.0;
        if (glass_.refresh_layout(controlWindow_.load(std::memory_order_acquire),
                                  true,
                                  layout,
                                  pill,
                                  hasPill,
                                  buttons,
                                  minLeft,
                                  maxRight,
                                  tray,
                                  trayMeasured,
                                  trayMinLeft,
                                  trayMaxRight)) {
            log_.write(L"Liquid glass capsule refreshed: buttons=%zu minLeft=%.1f maxRight=%.1f left=%.1f width=%.1f radius=%.1f pill=%d pillLeft=%.1f pillWidth=%.1f tray=%d trayMinLeft=%.1f trayMaxRight=%.1f trayWidth=%.1f trayCapsuleLeft=%.1f trayCapsuleWidth=%.1f.",
                       buttons,
                       minLeft,
                       maxRight,
                       layout.left,
                       layout.width,
                       layout.radius,
                       hasPill ? 1 : 0,
                       pill.left,
                       pill.width,
                       trayMeasured ? 1 : 0,
                       trayMinLeft,
                       trayMaxRight,
                       trayMaxRight - trayMinLeft,
                       tray.left,
                       tray.width);
        } else {
            log_.write(L"Liquid glass capsule refresh pending: buttons=%zu minLeft=%.1f maxRight=%.1f.",
                       buttons,
                       minLeft,
                       maxRight);
        }
    }

    void apply_all() noexcept {
        try {
            if (!tap::IsLiquidGlassMode(mode_)) {
                glass_.restore_all();
            }
            for (Target& target : targets_) {
                apply_one(target);
            }
            if (tap::IsLiquidGlassMode(mode_)) {
                tap::CapsuleLayout layout{};
                tap::PillLayout pill{};
                tap::CapsuleLayout tray{};
                bool hasPill = false;
                bool trayMeasured = false;
                std::size_t buttons = 0;
                double minLeft = 0.0;
                double maxRight = 0.0;
                double trayMinLeft = 0.0;
                double trayMaxRight = 0.0;
                if (glass_.refresh_layout(controlWindow_.load(std::memory_order_acquire),
                                          true,
                                          layout,
                                          pill,
                                          hasPill,
                                          buttons,
                                          minLeft,
                                          maxRight,
                                          tray,
                                          trayMeasured,
                                          trayMinLeft,
                                          trayMaxRight)) {
                    log_.write(L"Liquid glass capsule applied: buttons=%zu minLeft=%.1f maxRight=%.1f left=%.1f width=%.1f radius=%.1f pill=%d pillLeft=%.1f pillWidth=%.1f tray=%d trayMinLeft=%.1f trayMaxRight=%.1f trayWidth=%.1f trayCapsuleLeft=%.1f trayCapsuleWidth=%.1f.",
                               buttons,
                               minLeft,
                               maxRight,
                               layout.left,
                               layout.width,
                               layout.radius,
                               hasPill ? 1 : 0,
                               pill.left,
                               pill.width,
                               trayMeasured ? 1 : 0,
                               trayMinLeft,
                               trayMaxRight,
                               trayMaxRight - trayMinLeft,
                               tray.left,
                               tray.width);
                } else {
                    log_.write(L"Liquid glass capsule geometry pending: buttons=%zu minLeft=%.1f maxRight=%.1f (no main TaskbarFrame buttons measured).",
                               buttons,
                               minLeft,
                               maxRight);
                }
            }
        } catch (...) {
            log_.write(L"apply_all threw unexpectedly.");
        }
    }

    void request_capsule_refresh() noexcept {
        try {
            if (capsuleRefreshPending_.exchange(true, std::memory_order_acq_rel)) {
                return;
            }
            const HWND controlWindow = controlWindow_.load(std::memory_order_acquire);
            if (controlWindow == nullptr ||
                PostMessageW(controlWindow, kMsgRefreshCapsule, 0, 0) == FALSE) {
                capsuleRefreshPending_.store(false, std::memory_order_release);
            }
        } catch (...) {
        }
    }

    void stop_foreground_recheck_timers(HWND window) noexcept {
        if (window == nullptr) {
            return;
        }
        for (UINT_PTR timerId : kForegroundRecheckTimerIds) {
            (void)KillTimer(window, timerId);
        }
    }

    void schedule_foreground_rechecks() noexcept {
        try {
            const HWND window = controlWindow_.load(std::memory_order_acquire);
            if (window == nullptr) {
                return;
            }
            for (std::size_t index = 0; index < kForegroundRecheckTimerCount; ++index) {
                (void)SetTimer(window,
                               kForegroundRecheckTimerIds[index],
                               kForegroundRecheckDelaysMs[index],
                               nullptr);
            }
        } catch (...) {
        }
    }

    static void CALLBACK foreground_event_proc(HWINEVENTHOOK,
                                                DWORD event,
                                                HWND window,
                                                LONG idObject,
                                                LONG idChild,
                                                DWORD,
                                                DWORD) noexcept {
        try {
            const bool relevant =
                (event == EVENT_SYSTEM_FOREGROUND || event == EVENT_SYSTEM_MINIMIZESTART ||
                 event == EVENT_SYSTEM_MINIMIZEEND) &&
                idObject == OBJID_WINDOW && idChild == CHILDID_SELF;
            if (!relevant || window == nullptr) {
                return;
            }
            wchar_t className[64]{};
            const int classNameLength =
                GetClassNameW(window, className, static_cast<int>(std::size(className)));
            if (classNameLength > 0 &&
                tap::IsIgnoredForegroundWindowClass(
                    std::wstring_view(className, static_cast<std::size_t>(classNameLength)))) {
                // Ignore intermediate taskbar/shell island transitions; wait
                // for a real foreground app window.
                return;
            }
            TapRuntime& runtime = instance();
            if (runtime.glassActive_.load(std::memory_order_acquire)) {
                // Only schedules coalesced work for the UI thread; no XAML
                // access happens inside the WinEvent callback.
                runtime.request_capsule_refresh();
                runtime.schedule_foreground_rechecks();
            }
        } catch (...) {
        }
    }

    void update_foreground_hook() noexcept {
        try {
            if (!tap_started_ || !tap::IsLiquidGlassMode(mode_)) {
                foregroundHook_.reset();
                return;
            }
            bool allInstalled = true;
            for (HWINEVENTHOOK handle : foregroundHook_.handles) {
                if (handle == nullptr) {
                    allInstalled = false;
                    break;
                }
            }
            if (allInstalled) {
                return;
            }
            foregroundHook_.reset();
            for (std::size_t index = 0; index < kForegroundHookEventCount; ++index) {
                const DWORD event = kForegroundHookEvents[index];
                const HWINEVENTHOOK hook = SetWinEventHook(event,
                                                           event,
                                                           nullptr,
                                                           &TapRuntime::foreground_event_proc,
                                                           0,
                                                           0,
                                                           WINEVENT_OUTOFCONTEXT);
                if (hook != nullptr) {
                    foregroundHook_.handles[index] = hook;
                } else {
                    log_.write(L"SetWinEventHook(0x%04X) failed (error %lu).",
                               static_cast<unsigned>(event),
                               GetLastError());
                }
            }
        } catch (...) {
            log_.write(L"update_foreground_hook threw unexpectedly.");
        }
    }

    void apply_one(Target& target) noexcept {
        try {
            const wuxs::Shape shape = target.shape.get();
            if (!shape) {
                return;
            }
            if (mode_ != tap::FillMode::Default && !tap::FindMainTaskbarFrame(shape)) {
                return;
            }
            ApplyingGuard guard(applying_);
            if (mode_ == tap::FillMode::Default) {
                if (target.hasSaved) {
                    if (is_unset(target.saved)) {
                        shape.ClearValue(wuxs::Shape::FillProperty());
                    } else {
                        shape.SetValue(wuxs::Shape::FillProperty(), target.saved);
                    }
                    target.hasSaved = false;
                    target.saved = nullptr;
                }
                return;
            }

            if (!target.hasSaved) {
                target.saved = shape.ReadLocalValue(wuxs::Shape::FillProperty());
                target.hasSaved = true;
            }

            if (tap::IsLiquidGlassMode(mode_)) {
                glass_.apply_shape(shape,
                                   target.stroke,
                                   mode_,
                                   tintOpacity_,
                                   specularIntensity_,
                                   trayCapsule_);
                return;
            }

            const bool acrylicFill = !target.stroke &&
                                     (mode_ == tap::FillMode::Blur || mode_ == tap::FillMode::Acrylic);
            if (acrylicFill) {
                shape.Fill(make_acrylic_brush(tintRgb_, tintOpacity_, mode_));
            } else if (target.stroke && mode_ == tap::FillMode::Acrylic) {
                shape.Fill(make_acrylic_stroke_brush(tintRgb_));
            } else {
                shape.Fill(make_transparent_brush());
            }
        } catch (const winrt::hresult_error& error) {
            log_.write(L"apply_one HRESULT 0x%08X", static_cast<unsigned>(error.code().value));
        } catch (...) {
            log_.write(L"apply_one threw unexpectedly.");
        }
    }

    static wuxm::SolidColorBrush make_transparent_brush() {
        wuxm::SolidColorBrush brush;
        brush.Color(winrt::Windows::UI::Color{0, 0, 0, 0});
        return brush;
    }

    static wuxm::AcrylicBrush make_acrylic_brush(std::uint32_t rgb, double opacity, tap::FillMode mode) {
        const std::uint8_t red = static_cast<std::uint8_t>((rgb >> 16) & 0xFFu);
        const std::uint8_t green = static_cast<std::uint8_t>((rgb >> 8) & 0xFFu);
        const std::uint8_t blue = static_cast<std::uint8_t>(rgb & 0xFFu);
        const tap::OpticalRecipe recipe = tap::ComputeOpticalRecipe(mode, opacity);

        wuxm::AcrylicBrush brush;
        brush.BackgroundSource(wuxm::AcrylicBackgroundSource::Backdrop);
        brush.TintColor(winrt::Windows::UI::Color{255, red, green, blue});
        brush.TintOpacity(recipe.tintOpacity);
        brush.TintLuminosityOpacity(
            winrt::box_value(recipe.tintLuminosityOpacity).as<wf::IReference<double>>());

        const std::uint8_t fallbackAlpha = tap::ComputeFallbackAlpha(mode, recipe.tintOpacity);
        brush.FallbackColor(winrt::Windows::UI::Color{fallbackAlpha, red, green, blue});
        return brush;
    }

    static wuxm::SolidColorBrush make_acrylic_stroke_brush(std::uint32_t rgb) {
        const std::uint32_t argb = tap::ComputeAcrylicStrokeArgb(rgb);
        wuxm::SolidColorBrush brush;
        brush.Color(winrt::Windows::UI::Color{static_cast<std::uint8_t>((argb >> 24) & 0xFFu),
                                              static_cast<std::uint8_t>((argb >> 16) & 0xFFu),
                                              static_cast<std::uint8_t>((argb >> 8) & 0xFFu),
                                              static_cast<std::uint8_t>(argb & 0xFFu)});
        return brush;
    }

    void on_element_added(InstanceHandle handle, bool stroke) noexcept {
        try {
            if (!diagnostics_) {
                return;
            }
            for (const Target& existing : targets_) {
                if (existing.handle == handle) {
                    return;
                }
            }

            winrt::com_ptr<::IInspectable> inspectable;
            const HRESULT hr = diagnostics_->GetIInspectableFromHandle(handle, inspectable.put());
            if (FAILED(hr) || !inspectable) {
                return;
            }
            const auto shape = inspectable.try_as<wuxs::Shape>();
            if (!shape) {
                return;
            }

            // Only touch elements that belong to the main taskbar TaskbarFrame.
            // Thumbnail previews, flyouts, popups and menus also expose elements
            // named BackgroundFill/BackgroundStroke and must be ignored completely.
            if (!tap::FindMainTaskbarFrame(shape)) {
                log_.write(L"Ignoring %s outside the main taskbar TaskbarFrame.",
                           stroke ? L"BackgroundStroke" : L"BackgroundFill");
                return;
            }

            Target target;
            target.handle = handle;
            target.stroke = stroke;
            target.shape = winrt::make_weak(shape);
            target.fillToken = shape.RegisterPropertyChangedCallback(
                wuxs::Shape::FillProperty(),
                [handle](wux::DependencyObject const&, wux::DependencyProperty const&) {
                    try {
                        TapRuntime::instance().on_fill_changed(handle);
                    } catch (...) {
                        // Property-changed callbacks run inside XAML; never throw into Explorer.
                    }
                });
            targets_.push_back(std::move(target));
            log_.write(L"Tracking %s (total %zu).",
                       stroke ? L"BackgroundStroke" : L"BackgroundFill",
                       targets_.size());
            apply_one(targets_.back());
            if (glassActive_.load(std::memory_order_acquire)) {
                request_capsule_refresh();
            }
        } catch (const winrt::hresult_error& error) {
            log_.write(L"on_element_added HRESULT 0x%08X", static_cast<unsigned>(error.code().value));
        } catch (...) {
            log_.write(L"on_element_added threw unexpectedly.");
        }
    }

    void on_element_removed(InstanceHandle handle) noexcept {
        try {
            for (auto it = targets_.begin(); it != targets_.end(); ++it) {
                if (it->handle != handle) {
                    continue;
                }
                if (const wuxs::Shape shape = it->shape.get()) {
                    shape.UnregisterPropertyChangedCallback(wuxs::Shape::FillProperty(), it->fillToken);
                    glass_.forget_shape(shape);
                }
                targets_.erase(it);
                return;
            }
        } catch (...) {
            log_.write(L"on_element_removed threw unexpectedly.");
        }
    }

    void on_fill_changed(InstanceHandle handle) noexcept {
        try {
            if (applying_ || mode_ == tap::FillMode::Default) {
                return;
            }
            for (Target& target : targets_) {
                if (target.handle != handle) {
                    continue;
                }
                if (const wuxs::Shape shape = target.shape.get()) {
                    target.saved = shape.ReadLocalValue(wuxs::Shape::FillProperty());
                    target.hasSaved = true;
                    if (const HWND controlWindow = controlWindow_.load(std::memory_order_acquire)) {
                        (void)PostMessageW(controlWindow, tap::kMsgReapply, 0, 0);
                    }
                }
                return;
            }
        } catch (...) {
            log_.write(L"on_fill_changed threw unexpectedly.");
        }
    }

    void watch_host(DWORD pid) noexcept {
        if (pid == 0 || (hostWatch_.pid == pid && hostWatch_.process.is_valid())) {
            return;
        }
        watchedHostPid_.store(0, std::memory_order_release);
        hostWatch_.reset();
        hostWatch_.process.reset(OpenProcess(SYNCHRONIZE, FALSE, pid));
        if (!hostWatch_.process) {
            return;
        }
        hostWatch_.pid = pid;
        HANDLE wait = nullptr;
        if (RegisterWaitForSingleObject(&wait,
                                        hostWatch_.process.get(),
                                        &TapRuntime::host_exited_callback,
                                        this,
                                        INFINITE,
                                        WT_EXECUTEONLYONCE)) {
            hostWatch_.wait = wait;
            watchedHostPid_.store(pid, std::memory_order_release);
            log_.write(L"Watching host pid %lu for disconnect.", static_cast<unsigned long>(pid));
        } else {
            hostWatch_.process.reset();
            hostWatch_.pid = 0;
        }
    }

    static void CALLBACK host_exited_callback(PVOID context, BOOLEAN) noexcept {
        const auto* runtime = static_cast<const TapRuntime*>(context);
        if (runtime == nullptr) {
            return;
        }
        const HWND controlWindow = runtime->controlWindow_.load(std::memory_order_acquire);
        const DWORD pid = runtime->watchedHostPid_.load(std::memory_order_acquire);
        if (controlWindow != nullptr && pid != 0) {
            (void)PostMessageW(controlWindow, tap::kMsgHostExited, static_cast<WPARAM>(pid), 0);
        }
    }

    void start_tap() noexcept {
        if (tap_started_) {
            return;
        }
        try {
            xamlModule_.reset(LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
            if (!xamlModule_) {
                log_.write(L"Windows.UI.Xaml.dll unavailable (error %lu).", GetLastError());
                return;
            }
            const auto initialize = reinterpret_cast<InitializeXamlDiagnosticsExFn>(
                reinterpret_cast<void*>(GetProcAddress(xamlModule_.get(), "InitializeXamlDiagnosticsEx")));
            if (initialize == nullptr) {
                log_.write(L"InitializeXamlDiagnosticsEx export not found.");
                return;
            }
            wchar_t modulePath[MAX_PATH]{};
            if (GetModuleFileNameW(module_, modulePath, static_cast<DWORD>(std::size(modulePath))) == 0) {
                log_.write(L"GetModuleFileNameW failed (error %lu).", GetLastError());
                return;
            }

            HRESULT result = E_FAIL;
            for (int index = 1; index <= 64; ++index) {
                wchar_t connectionName[64]{};
                if (swprintf_s(connectionName, L"VisualDiagConnection%d", index) <= 0) {
                    break;
                }
                result = initialize(connectionName,
                                    GetCurrentProcessId(),
                                    L"",
                                    modulePath,
                                    kTapClassId,
                                    nullptr);
                if (result != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                    break;
                }
            }
            tap_started_ = SUCCEEDED(result);
            log_.write(L"InitializeXamlDiagnosticsEx -> 0x%08X", static_cast<unsigned>(result));
            if (tap_started_ && mode_ != tap::FillMode::Default) {
                install_accent_hooks(false);
                set_accent_override(true);
                update_foreground_hook();
                apply_all();
            }
        } catch (...) {
            log_.write(L"start_tap threw unexpectedly.");
        }
    }

    static void write_thunk(void** slot, void* value) noexcept {
        if (slot == nullptr || value == nullptr) {
            return;
        }
        DWORD previousProtection = 0;
        if (VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &previousProtection)) {
            InterlockedExchangePointer(slot, value);
            DWORD ignored = 0;
            (void)VirtualProtect(slot, sizeof(void*), previousProtection, &ignored);
        }
    }

    static int patch_imports(HMODULE module, const char* dllPrefix, const char* functionName, void* hook) noexcept {
        if (module == nullptr || dllPrefix == nullptr || functionName == nullptr || hook == nullptr) {
            return 0;
        }
        auto* const base = reinterpret_cast<std::uint8_t*>(module);
        auto* const dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
            return 0;
        }
        auto* const nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) {
            return 0;
        }

        const std::size_t prefixLength = strlen(dllPrefix);
        int patched = 0;

        auto scan = [&](IMAGE_THUNK_DATA* names, IMAGE_THUNK_DATA* iat) noexcept {
            for (; names != nullptr && iat != nullptr && names->u1.AddressOfData != 0; ++names, ++iat) {
                if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                    continue;
                }
                const auto* const importByName =
                    reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                const char* const importedName = reinterpret_cast<const char*>(importByName->Name);
                if (strcmp(importedName, functionName) == 0) {
                    auto* const slot = reinterpret_cast<void**>(&iat->u1.Function);
                    if (*slot == hook) {
                        continue;
                    }
                    write_thunk(slot, hook);
                    ++patched;
                }
            }
        };

        const IMAGE_DATA_DIRECTORY& importDirectory =
            nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (importDirectory.VirtualAddress != 0) {
            auto* descriptor =
                reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + importDirectory.VirtualAddress);
            for (; descriptor->Name != 0; ++descriptor) {
                const char* const dllName = reinterpret_cast<const char*>(base + descriptor->Name);
                if (_strnicmp(dllName, dllPrefix, prefixLength) != 0) {
                    continue;
                }
                if (descriptor->OriginalFirstThunk == 0) {
                    continue;
                }
                scan(reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->OriginalFirstThunk),
                     reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->FirstThunk));
            }
        }

        const IMAGE_DATA_DIRECTORY& delayDirectory =
            nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
        if (delayDirectory.VirtualAddress != 0) {
            auto* descriptor =
                reinterpret_cast<IMAGE_DELAYLOAD_DESCRIPTOR*>(base + delayDirectory.VirtualAddress);
            for (; descriptor->DllNameRVA != 0; ++descriptor) {
                const char* const dllName = reinterpret_cast<const char*>(base + descriptor->DllNameRVA);
                if (_strnicmp(dllName, dllPrefix, prefixLength) != 0) {
                    continue;
                }
                scan(reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->ImportNameTableRVA),
                     reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->ImportAddressTableRVA));
            }
        }
        return patched;
    }

    static BOOL WINAPI hooked_set_window_composition_attribute(HWND window,
                                                               WindowCompositionAttributeData* data) noexcept {
        try {
            TapRuntime& runtime = instance();
            if (data != nullptr && data->Attribute == static_cast<int>(kAccentPolicyAttribute) &&
                runtime.override_active_.load(std::memory_order_acquire) && is_taskbar_window(window)) {
                return TRUE;
            }
            return runtime.real_set_window_composition_attribute_ != nullptr
                ? runtime.real_set_window_composition_attribute_(window, data)
                : FALSE;
        } catch (...) {
            return FALSE;
        }
    }

    void install_accent_hooks(bool verbose) noexcept {
        try {
            if (real_set_window_composition_attribute_ == nullptr) {
                const HMODULE user32 = GetModuleHandleW(L"user32.dll");
                if (user32 != nullptr) {
                    real_set_window_composition_attribute_ =
                        reinterpret_cast<SetWindowCompositionAttributeFn>(reinterpret_cast<void*>(
                            GetProcAddress(user32, "SetWindowCompositionAttribute")));
                }
                if (real_set_window_composition_attribute_ == nullptr) {
                    if (verbose) {
                        log_.write(L"SetWindowCompositionAttribute not found in user32.dll.");
                    }
                    return;
                }
            }

            for (const wchar_t* moduleName : {L"Taskbar.dll", L"Taskbar.View.dll", L"explorer.exe"}) {
                HMODULE module = GetModuleHandleW(moduleName);
                if (module == nullptr) {
                    continue;
                }
                const int patched = patch_imports(module,
                                                  "user32",
                                                  "SetWindowCompositionAttribute",
                                                  reinterpret_cast<void*>(
                                                      &TapRuntime::hooked_set_window_composition_attribute));
                if (verbose || patched > 0) {
                    log_.write(L"Patched %s: %d SetWindowCompositionAttribute slot(s).", moduleName, patched);
                }
            }
        } catch (...) {
            log_.write(L"install_accent_hooks threw unexpectedly.");
        }
    }

    void set_accent_override(bool enabled) noexcept {
        const bool previous = override_active_.exchange(enabled, std::memory_order_acq_rel);
        if (previous == enabled) {
            return;
        }
        log_.write(L"Accent override %s.", enabled ? L"enabled" : L"disabled");
        if (enabled) {
            return;
        }
        // Turning the override off: ask Explorer to re-apply its stock accent.
        for_each_taskbar_in_current_process([](HWND window) noexcept {
            (void)PostMessageW(window, WM_DWMCOMPOSITIONCHANGED, 0, 0);
        });
    }

    DiagnosticsLog log_;
    HMODULE module_{nullptr};
    wil::unique_hmodule xamlModule_;
    std::atomic<HWND> controlWindow_{nullptr};
    std::atomic<DWORD> watchedHostPid_{0};
    DWORD uiThreadId_{0};
    bool initializing_{false};
    bool supported_build_checked_{false};
    bool unsupported_{false};
    bool tap_started_{false};
    bool applying_{false};

    tap::FillMode mode_{tap::FillMode::Default};
    std::uint32_t tintRgb_{0};
    double tintOpacity_{0.0};
    double specularIntensity_{1.0};
    bool trayCapsule_{true};
    tap::LiquidGlassRenderer glass_;
    std::atomic<bool> glassActive_{false};
    std::atomic<bool> capsuleRefreshPending_{false};
    WinEventHook foregroundHook_;

    std::mutex queueMutex_;
    std::vector<PendingTreeEvent> pendingEvents_;
    std::vector<Target> targets_;
    winrt::com_ptr<IXamlDiagnostics> diagnostics_;
    winrt::com_ptr<IVisualTreeService> service_;
    winrt::com_ptr<IVisualTreeServiceCallback2> callback_;

    HostWatch hostWatch_;

    std::atomic<bool> override_active_{false};
    SetWindowCompositionAttributeFn real_set_window_composition_attribute_{nullptr};
};

/// COM TAP object handed to XAML Diagnostics.
class TapSite final : public IObjectWithSite, public IVisualTreeServiceCallback2 {
public:
    TapSite() = default;
    TapSite(const TapSite&) = delete;
    TapSite& operator=(const TapSite&) = delete;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) noexcept override {
        if (object == nullptr) {
            return E_POINTER;
        }
        *object = nullptr;
        if (riid == IID_IUnknown || riid == IID_IObjectWithSite) {
            *object = static_cast<IObjectWithSite*>(this);
        } else if (riid == __uuidof(IVisualTreeServiceCallback) || riid == __uuidof(IVisualTreeServiceCallback2)) {
            *object = static_cast<IVisualTreeServiceCallback2*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() noexcept override {
        return static_cast<ULONG>(InterlockedIncrement(&references_));
    }

    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const LONG remaining = InterlockedDecrement(&references_);
        if (remaining == 0) {
            delete this;
        }
        return static_cast<ULONG>(remaining);
    }

    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) noexcept override {
        try {
            return TapRuntime::instance().on_set_site(site, this);
        } catch (...) {
            return E_FAIL;
        }
    }

    HRESULT STDMETHODCALLTYPE GetSite(REFIID, void** site) noexcept override {
        if (site != nullptr) {
            *site = nullptr;
        }
        return E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation,
                                                 VisualElement element,
                                                 VisualMutationType mutationType) noexcept override {
        try {
            return TapRuntime::instance().on_visual_tree_change(relation, element, mutationType);
        } catch (...) {
            return S_OK;
        }
    }

    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,
                                                    VisualElementState,
                                                    LPCWSTR) noexcept override {
        return S_OK;
    }

private:
    LONG references_{1};
};

class TapClassFactory final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) noexcept override {
        if (object == nullptr) {
            return E_POINTER;
        }
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *object = static_cast<IClassFactory*>(this);
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return 2; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return 1; }

    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID riid, void** object) noexcept override {
        if (object == nullptr) {
            return E_POINTER;
        }
        *object = nullptr;
        if (outer != nullptr) {
            return CLASS_E_NOAGGREGATION;
        }
        auto* site = new (std::nothrow) TapSite();
        if (site == nullptr) {
            return E_OUTOFMEMORY;
        }
        const HRESULT result = site->QueryInterface(riid, object);
        site->Release();
        return result;
    }

    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};

TapClassFactory g_class_factory;

} // namespace

extern "C" HRESULT STDAPICALLTYPE DllGetClassObject(REFCLSID classId, REFIID interfaceId, void** object) {
    try {
        if (object == nullptr) {
            return E_POINTER;
        }
        *object = nullptr;
        if (classId == kTapClassId) {
            return g_class_factory.QueryInterface(interfaceId, object);
        }
        return CLASS_E_CLASSNOTAVAILABLE;
    } catch (...) {
        return E_FAIL;
    }
}

extern "C" HRESULT STDAPICALLTYPE DllCanUnloadNow(void) {
    return S_FALSE;
}

extern "C" LRESULT CALLBACK PrismXamlTapHookProc(int code, WPARAM wParam, LPARAM lParam) {
    try {
        if (code == HC_ACTION) {
            static const UINT injectMessage = RegisterWindowMessageW(tap::kInjectMessageName);
            const auto* const message = reinterpret_cast<const CWPSTRUCT*>(lParam);
            if (message != nullptr && injectMessage != 0 && message->message == injectMessage) {
                TapRuntime::instance().initialize_on_ui_thread();
            }
        }
    } catch (...) {
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
