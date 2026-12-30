#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "prism/core/settings.h"
#include "prism/core/status.h"
#include "prism/core/taskbar_surface.h"
#include "prism/core/xaml_diagnostics.h"

namespace prism::core {

/// Services available to a taskbar mode while it is being applied or restored.
struct ModeContext {
    const PrismSettings& settings;
    ITaskbarSurface& surface;
    IXamlDiagnosticsBridge& xaml;

    /// Optional diagnostic sink. Must never throw; the engine wraps it defensively.
    std::function<void(std::wstring_view)> log;
};

/// Strategy/plugin contract for every taskbar mode.
///
/// Rules:
///  - Apply() may fail and must return a non-ok Status without leaking exceptions.
///  - Restore() is noexcept and must undo mode-specific state not covered by
///    ITaskbarSurface::RestoreAll() (the engine always calls both).
///  - Modes must not write settings.json or touch IPC directly.
class ITaskbarMode {
public:
    virtual ~ITaskbarMode() = default;

    [[nodiscard]] virtual std::wstring_view Id() const noexcept = 0;
    [[nodiscard]] virtual std::wstring_view DisplayName() const noexcept = 0;
    [[nodiscard]] virtual bool UsesXamlDiagnostics() const noexcept = 0;

    /// Mode-specific validation on top of validate_settings().
    [[nodiscard]] virtual Status Validate(const PrismSettings& settings) const = 0;

    virtual Status Apply(ModeContext& context) = 0;
    virtual void Restore(ModeContext& context) noexcept = 0;
};

/// Owns registered ITaskbarMode strategies. Registration is explicit; the engine
/// never switches on mode identifiers.
class TaskbarModeRegistry {
public:
    /// Throws std::invalid_argument for null, empty, or duplicate mode ids.
    void Register(std::unique_ptr<ITaskbarMode> mode);

    [[nodiscard]] ITaskbarMode* Find(std::wstring_view id) const noexcept;
    [[nodiscard]] std::vector<std::wstring> Ids() const;

private:
    std::vector<std::unique_ptr<ITaskbarMode>> modes_;
};

/// Registers the built-in strategies: default, clear, blur, acrylic,
/// liquid-glass-light and liquid-glass-dark.
void register_builtin_modes(TaskbarModeRegistry& registry);

} // namespace prism::core
