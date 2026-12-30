#pragma once

#include <cstdint>
#include <memory>

#include "prism/core/status.h"

namespace prism::core {

/// Window-composition accent styles supported by the DWM/User32 compatibility path.
enum class AccentStyle {
    Gradient,
    TransparentGradient,
    BlurBehind,
    AcrylicBlurBehind,
    Disabled,
};

/// DWM system backdrop values (DWMWA_SYSTEMBACKDROP_TYPE, Windows 11 22H2+).
enum class SystemBackdrop {
    Automatic,
    None,
    MainWindow,
    DesktopAcrylic,
};

/// Abstraction over taskbar windows. Production uses DwmTaskbarSurface; tests use
/// an in-memory fake to verify snapshot/restore and rollback semantics.
class ITaskbarSurface {
public:
    virtual ~ITaskbarSurface() = default;

    virtual Status ApplyAccent(AccentStyle style,
                               std::uint32_t rgb,
                               double opacity,
                               bool hostBackdrop = false) = 0;

    /// Configures the base taskbar window for a floating XAML capsule: applies
    /// ACCENT_ENABLE_TRANSPARENTGRADIENT with host-backdrop flags on Windows 11
    /// 22H2+ (build 22621+) so no rectangular base fill leaks behind the
    /// capsule ends. Returns NotSupported on older builds.
    virtual Status ApplyFloatingBase() = 0;

    virtual Status ApplySystemBackdrop(SystemBackdrop backdrop) = 0;

    /// Must be noexcept: restores every snapshotted window and clears state.
    virtual void RestoreAll() noexcept = 0;

    [[nodiscard]] virtual bool HasChanges() const noexcept = 0;
};

/// Creates the production DWM/User32 surface implementation.
[[nodiscard]] std::unique_ptr<ITaskbarSurface> create_taskbar_surface();

} // namespace prism::core
