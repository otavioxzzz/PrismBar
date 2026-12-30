#include "prism/core/taskbar_surface.h"

#include <Windows.h>
#include <dwmapi.h>
#include <winternl.h>
#include <wil/resource.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

namespace prism::core {
namespace {

constexpr DWORD kAccentDisabled = 0;
constexpr DWORD kAccentEnableGradient = 1;
constexpr DWORD kAccentEnableTransparentGradient = 2;
constexpr DWORD kAccentEnableBlurBehind = 3;
constexpr DWORD kAccentEnableAcrylicBlurBehind = 4;
constexpr DWORD kWcaAccentPolicy = 19;
constexpr DWORD kDwmwaSystemBackdropType = 38;
constexpr DWORD kHostBackdropAccentFlags = 19u;
constexpr DWORD kWindows11FloatingBaseMinBuild = 22621u; // Windows 11 22H2.

struct AccentPolicy {
    DWORD accentState{};
    DWORD accentFlags{};
    DWORD gradientColor{};
    DWORD animationId{};
};

struct WindowCompositionAttributeData {
    DWORD attribute{};
    PVOID data{};
    SIZE_T sizeOfData{};
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);
using GetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);
using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);

template <typename Function>
Function resolve_proc(HMODULE module, const char* name) noexcept {
    return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

bool is_windows11_22h2_or_newer() noexcept {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll == nullptr) {
        return false;
    }
    const auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
        reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
    if (rtlGetVersion == nullptr) {
        return false;
    }
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (rtlGetVersion(&version) != 0) {
        return false;
    }
    return version.dwMajorVersion >= 10 && version.dwBuildNumber >= kWindows11FloatingBaseMinBuild;
}

bool is_taskbar_class(HWND window) noexcept {
    wchar_t className[64]{};
    const int length = GetClassNameW(window, className, static_cast<int>(std::size(className)));
    if (length <= 0) {
        return false;
    }
    return std::wcscmp(className, L"Shell_TrayWnd") == 0 ||
           std::wcscmp(className, L"Shell_SecondaryTrayWnd") == 0;
}

BOOL CALLBACK enumerate_taskbar_proc(HWND window, LPARAM parameter) {
    auto* windows = reinterpret_cast<std::vector<HWND>*>(parameter);
    if (windows != nullptr && is_taskbar_class(window)) {
        windows->push_back(window);
    }
    return TRUE;
}

std::vector<HWND> enumerate_taskbars() {
    std::vector<HWND> windows;
    EnumWindows(enumerate_taskbar_proc, reinterpret_cast<LPARAM>(&windows));
    return windows;
}

DWORD to_accent_state(AccentStyle style) noexcept {
    switch (style) {
    case AccentStyle::Gradient:
        return kAccentEnableGradient;
    case AccentStyle::TransparentGradient:
        return kAccentEnableTransparentGradient;
    case AccentStyle::BlurBehind:
        return kAccentEnableBlurBehind;
    case AccentStyle::AcrylicBlurBehind:
        return kAccentEnableAcrylicBlurBehind;
    case AccentStyle::Disabled:
        return kAccentDisabled;
    }
    return kAccentDisabled;
}

DWORD to_gradient_color(std::uint32_t rgb, double opacity) noexcept {
    const double clamped = std::clamp(std::isfinite(opacity) ? opacity : 0.0, 0.0, 1.0);
    const auto alpha = static_cast<DWORD>(std::lround(clamped * 255.0));
    const DWORD red = (rgb >> 16) & 0xFFu;
    const DWORD green = (rgb >> 8) & 0xFFu;
    const DWORD blue = rgb & 0xFFu;
    // SetWindowCompositionAttribute expects 0xAABBGGRR.
    return ((alpha & 0xFFu) << 24) | (blue << 16) | (green << 8) | red;
}

DWORD to_backdrop_type(SystemBackdrop backdrop) noexcept {
    switch (backdrop) {
    case SystemBackdrop::Automatic:
        return 0; // DWMSBT_AUTO
    case SystemBackdrop::None:
        return 1; // DWMSBT_NONE
    case SystemBackdrop::MainWindow:
        return 2; // DWMSBT_MAINWINDOW (Mica)
    case SystemBackdrop::DesktopAcrylic:
        return 3; // DWMSBT_TRANSIENTWINDOW (Desktop Acrylic)
    }
    return 0;
}

struct WindowSnapshot {
    HWND window{};
    bool modified{false};
    bool hasAccent{false};
    AccentPolicy accent{};
    bool hasBackdrop{false};
    DWORD backdrop{};
};

class DwmTaskbarSurface final : public ITaskbarSurface {
public:
    DwmTaskbarSurface()
        : user32_(LoadLibraryExW(L"user32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (user32_) {
            setWindowCompositionAttribute_ =
                resolve_proc<SetWindowCompositionAttributeFn>(user32_.get(), "SetWindowCompositionAttribute");
            getWindowCompositionAttribute_ =
                resolve_proc<GetWindowCompositionAttributeFn>(user32_.get(), "GetWindowCompositionAttribute");
        }
    }

    ~DwmTaskbarSurface() override { RestoreAll(); }

    Status ApplyAccent(AccentStyle style,
                       std::uint32_t rgb,
                       double opacity,
                       bool hostBackdrop) override {
        if (!setWindowCompositionAttribute_) {
            return Status::Error(ErrorCode::NotSupported,
                                 L"SetWindowCompositionAttribute is unavailable on this Windows version.");
        }

        AccentPolicy policy{};
        policy.accentState = to_accent_state(style);
        // Explorer's stock XAML backdrop uses state 2 with flags 19. Regular
        // transparent gradients use flags 2 so the tint is honored.
        policy.accentFlags = hostBackdrop ? kHostBackdropAccentFlags
                                          : (style == AccentStyle::Disabled ? 0u : 2u);
        policy.gradientColor = to_gradient_color(rgb, opacity);
        policy.animationId = 0;

        return apply_accent_policy(policy);
    }

    Status ApplyFloatingBase() override {
        if (!setWindowCompositionAttribute_) {
            return Status::Error(ErrorCode::NotSupported,
                                 L"SetWindowCompositionAttribute is unavailable on this Windows version.");
        }
        if (!is_windows11_22h2_or_newer()) {
            return Status::Error(
                ErrorCode::NotSupported,
                L"Liquid Glass requires Windows 11 22H2 (build 22621) or newer for the transparent floating base.");
        }

        // ACCENT_ENABLE_TRANSPARENTGRADIENT + host-backdrop flags (19) keeps the
        // base taskbar window fully transparent on Windows 11 22H2+ so the XAML
        // capsule floats without a rectangular fill leaking past its rounded ends.
        AccentPolicy policy{};
        policy.accentState = kAccentEnableTransparentGradient;
        policy.accentFlags = kHostBackdropAccentFlags;
        policy.gradientColor = 0; // Fully transparent; the XAML capsule owns the visual.
        policy.animationId = 0;

        return apply_accent_policy(policy);
    }

    Status ApplySystemBackdrop(SystemBackdrop backdrop) override {
        const std::vector<HWND> windows = enumerate_taskbars();
        if (windows.empty()) {
            return Status::Error(ErrorCode::ExplorerUnavailable,
                                 L"No taskbar windows were found. Is explorer.exe running?");
        }

        const DWORD value = to_backdrop_type(backdrop);
        for (const HWND window : windows) {
            WindowSnapshot& snapshot = ensure_snapshot(window);

            const HRESULT result =
                DwmSetWindowAttribute(window, kDwmwaSystemBackdropType, &value, sizeof(value));
            if (FAILED(result)) {
                const ErrorCode code =
                    (result == E_INVALIDARG || result == E_NOTIMPL) ? ErrorCode::NotSupported : ErrorCode::HResultError;
                return Status::Error(code,
                                     L"DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE) failed. "
                                     L"System backdrops require Windows 11 22H2 or newer.",
                                     static_cast<HResult>(result));
            }
            snapshot.modified = true;
        }

        return Status::Ok();
    }

    void RestoreAll() noexcept override {
        try {
            for (auto it = snapshots_.rbegin(); it != snapshots_.rend(); ++it) {
                if (!it->modified || !IsWindow(it->window)) {
                    continue;
                }

                if (setWindowCompositionAttribute_) {
                    AccentPolicy restorePolicy = it->hasAccent ? it->accent : AccentPolicy{};
                    if (!it->hasAccent) {
                        restorePolicy.accentState = kAccentDisabled;
                    }

                    WindowCompositionAttributeData data{};
                    data.attribute = kWcaAccentPolicy;
                    data.data = &restorePolicy;
                    data.sizeOfData = sizeof(restorePolicy);
                    (void)setWindowCompositionAttribute_(it->window, &data);
                }

                if (it->hasBackdrop) {
                    DWORD value = it->backdrop;
                    (void)DwmSetWindowAttribute(it->window, kDwmwaSystemBackdropType, &value, sizeof(value));
                }
            }
        } catch (...) {
            // RestoreAll is a noexcept safety boundary. The engine still calls it
            // during rollback and shutdown; failures here must never terminate the app.
        }
        snapshots_.clear();
    }

    [[nodiscard]] bool HasChanges() const noexcept override {
        return std::any_of(snapshots_.begin(), snapshots_.end(), [](const WindowSnapshot& snapshot) {
            return snapshot.modified;
        });
    }

private:
    Status apply_accent_policy(AccentPolicy policy) {
        const std::vector<HWND> windows = enumerate_taskbars();
        if (windows.empty()) {
            return Status::Error(ErrorCode::ExplorerUnavailable,
                                 L"No taskbar windows were found. Is explorer.exe running?");
        }

        for (const HWND window : windows) {
            WindowSnapshot& snapshot = ensure_snapshot(window);

            WindowCompositionAttributeData data{};
            data.attribute = kWcaAccentPolicy;
            data.data = &policy;
            data.sizeOfData = sizeof(policy);

            if (!setWindowCompositionAttribute_(window, &data)) {
                const DWORD error = GetLastError();
                return Status::Error(ErrorCode::Win32Error,
                                     L"SetWindowCompositionAttribute failed for a taskbar window.",
                                     static_cast<HResult>(HRESULT_FROM_WIN32(error)));
            }
            snapshot.modified = true;
        }

        return Status::Ok();
    }

    WindowSnapshot& ensure_snapshot(HWND window) {
        const auto existing = std::find_if(snapshots_.begin(), snapshots_.end(), [window](const WindowSnapshot& item) {
            return item.window == window;
        });
        if (existing != snapshots_.end()) {
            return *existing;
        }

        WindowSnapshot snapshot{};
        snapshot.window = window;

        if (getWindowCompositionAttribute_) {
            AccentPolicy current{};
            WindowCompositionAttributeData query{};
            query.attribute = kWcaAccentPolicy;
            query.data = &current;
            query.sizeOfData = sizeof(current);
            if (getWindowCompositionAttribute_(window, &query)) {
                snapshot.hasAccent = true;
                snapshot.accent = current;
            }
        }

        DWORD currentBackdrop = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(window, kDwmwaSystemBackdropType, &currentBackdrop, sizeof(currentBackdrop)))) {
            snapshot.hasBackdrop = true;
            snapshot.backdrop = currentBackdrop;
        }

        snapshots_.push_back(snapshot);
        return snapshots_.back();
    }

    wil::unique_hmodule user32_;
    SetWindowCompositionAttributeFn setWindowCompositionAttribute_{nullptr};
    GetWindowCompositionAttributeFn getWindowCompositionAttribute_{nullptr};
    std::vector<WindowSnapshot> snapshots_;
};

} // namespace

std::unique_ptr<ITaskbarSurface> create_taskbar_surface() {
    return std::make_unique<DwmTaskbarSurface>();
}

} // namespace prism::core
