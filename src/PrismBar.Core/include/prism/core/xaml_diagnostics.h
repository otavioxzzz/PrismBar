#pragma once

#include <cstdint>
#include <memory>

#include "prism/core/status.h"

namespace prism::core {

enum class XamlBackdrop {
    Default,
    Clear,
    Blur,
    Acrylic,
    LiquidGlassLight,
    LiquidGlassDark,
};

struct XamlTaskbarStyle {
    XamlBackdrop backdrop{XamlBackdrop::Default};
    std::uint32_t tintRgb{0x202020};
    double tintOpacity{0.65};
    double blurRadius{24.0};
    double specularIntensity{1.0};
    bool trayCapsule{true};
};

/// Boundary for styling the Windows 11 XAML taskbar through XAML Diagnostics.
///
/// Every implementation that touches WinRT/XAML must execute those calls inside
/// guard_xaml_call() (try/catch) and must never let an exception cross into
/// explorer.exe. Apply() must be fail-closed and Restore() must be noexcept.
class IXamlDiagnosticsBridge {
public:
    virtual ~IXamlDiagnosticsBridge() = default;

    [[nodiscard]] virtual bool IsAvailable() const noexcept = 0;
    virtual Status Apply(const XamlTaskbarStyle& style) = 0;
    virtual void Restore() noexcept = 0;
};

/// Creates the guarded XAML Diagnostics bridge for this build.
[[nodiscard]] std::unique_ptr<IXamlDiagnosticsBridge> create_xaml_diagnostics_bridge();

} // namespace prism::core
