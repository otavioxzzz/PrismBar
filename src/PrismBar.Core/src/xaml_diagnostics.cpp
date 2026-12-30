#include "prism/core/xaml_diagnostics.h"

#include "xaml_guard.h"

#include <string>

namespace prism::core {
namespace {

/// Guarded boundary for Windows 11 XAML taskbar styling.
///
/// The bootstrap build deliberately fails closed: no code is injected into
/// explorer.exe and no WinRT/XAML call is attempted. The Explorer TAP helper
/// (XAML Diagnostics consumer + injected visual-tree watcher) is the next
/// milestone; it must plug in behind this class and keep every WinRT/XAML call
/// inside guard_xaml_call().
class XamlDiagnosticsBridge final : public IXamlDiagnosticsBridge {
public:
    [[nodiscard]] bool IsAvailable() const noexcept override {
        return false;
    }

    Status Apply(const XamlTaskbarStyle& style) override {
        return guard_xaml_call([&style]() -> Status {
            if (style.backdrop == XamlBackdrop::Default) {
                return Status::Ok();
            }
            return Status::Error(
                ErrorCode::XamlDiagnosticsUnavailable,
                L"XAML Diagnostics bridge is not enabled in this build; "
                L"the Explorer TAP helper is not deployed. No XAML call was made.");
        });
    }

    void Restore() noexcept override {
        (void)guard_xaml_call([]() noexcept -> Status { return Status::Ok(); });
    }
};

} // namespace

std::unique_ptr<IXamlDiagnosticsBridge> create_xaml_diagnostics_bridge() {
    return std::make_unique<XamlDiagnosticsBridge>();
}

} // namespace prism::core
