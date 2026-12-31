#pragma once

#include <cmath>
#include <cstddef>
#include <string_view>

namespace prism::core::xaml_tap {

/// ASCII case-insensitive substring search used to classify XAML runtime class
/// names without allocating.
inline bool ContainsIgnoreCase(std::wstring_view haystack, std::wstring_view needle) noexcept {
    if (needle.empty()) {
        return true;
    }
    if (haystack.size() < needle.size()) {
        return false;
    }
    const auto lower = [](wchar_t value) noexcept -> wchar_t {
        if (value >= L'A' && value <= L'Z') {
            return static_cast<wchar_t>(value - L'A' + L'a');
        }
        return value;
    };
    for (std::size_t index = 0; index + needle.size() <= haystack.size(); ++index) {
        std::size_t offset = 0;
        while (offset < needle.size() &&
               lower(haystack[index + offset]) == lower(needle[offset])) {
            ++offset;
        }
        if (offset == needle.size()) {
            return true;
        }
    }
    return false;
}

inline bool EndsWithIgnoreCase(std::wstring_view value, std::wstring_view suffix) noexcept {
    if (value.size() < suffix.size()) {
        return false;
    }
    return ContainsIgnoreCase(value.substr(value.size() - suffix.size()), suffix);
}

inline bool StartsWithIgnoreCase(std::wstring_view value, std::wstring_view prefix) noexcept {
    if (value.size() < prefix.size()) {
        return false;
    }
    return ContainsIgnoreCase(value.substr(0, prefix.size()), prefix);
}

inline bool EqualsIgnoreCase(std::wstring_view left, std::wstring_view right) noexcept {
    return left.size() == right.size() && ContainsIgnoreCase(left, right);
}

/// Thumbnail previews, flyouts, popups and menus can host their own
/// BackgroundFill/BackgroundStroke elements; they must never be treated as the
/// main taskbar.
inline bool IsExcludedTaskbarHostClass(std::wstring_view className) noexcept {
    return ContainsIgnoreCase(className, L"Thumbnail") ||
           ContainsIgnoreCase(className, L"Flyout") ||
           ContainsIgnoreCase(className, L"Popup") ||
           ContainsIgnoreCase(className, L"Menu");
}

inline bool IsMainTaskbarFrameClass(std::wstring_view className) noexcept {
    return ContainsIgnoreCase(className, L"TaskbarFrame") &&
           !IsExcludedTaskbarHostClass(className);
}

/// System tray / clock elements mark the right-hand boundary of the central
/// taskbar buttons that the Liquid Glass capsule must wrap.
inline bool IsTaskbarTrayMarkerClass(std::wstring_view className) noexcept {
    return ContainsIgnoreCase(className, L"SystemTray") ||
           ContainsIgnoreCase(className, L"ClockButton");
}

/// Buttons that belong to the taskbar itself (app buttons and the central
/// system buttons such as Start, Search and Task View).
inline bool IsTaskbarCenterButtonClass(std::wstring_view className) noexcept {
    return ContainsIgnoreCase(className, L"TaskListButton") ||
           ContainsIgnoreCase(className, L"ExperienceToggleButton") ||
           ContainsIgnoreCase(className, L"StartButton") ||
           ContainsIgnoreCase(className, L"SearchButton") ||
           ContainsIgnoreCase(className, L"TaskViewButton");
}

/// Broad fallback for taskbar buttons whose runtime class was renamed by a
/// Windows update. Matches runtime classes whose name ends with "Button".
inline bool IsTaskbarButtonClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"Button");
}

/// App buttons in the central task list (Taskbar.TaskListButton). Used to
/// identify the focused app button through its taskbar visual states.
inline bool IsTaskListButtonClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"TaskListButton");
}

/// Central system toggle buttons (Taskbar.ExperienceToggleButton) that share
/// the same native square background/selection artifacts as TaskListButton.
inline bool IsExperienceToggleButtonClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"ExperienceToggleButton");
}

/// Buttons whose internal native square backgrounds are neutralized while
/// Liquid Glass is active.
inline bool IsLiquidGlassButtonHostClass(std::wstring_view className) noexcept {
    return IsTaskListButtonClass(className) || IsExperienceToggleButtonClass(className);
}

/// Visual classes that represent icons/content and must never be neutralized
/// as background artifacts.
inline bool IsIconVisualClassName(std::wstring_view className) noexcept {
    return ContainsIgnoreCase(className, L"Image") ||
           ContainsIgnoreCase(className, L"Icon") ||
           ContainsIgnoreCase(className, L"Glyph");
}

/// WinUI taskbar app buttons expose the foreground window through two visual
/// state groups: RunningIndicatorStates (ActiveRunningIndicator versus
/// InactiveRunningIndicator / NoRunningIndicator) and CommonStates
/// (ActiveNormal / ActivePointerOver / ActivePressed versus Inactive*).
/// Only an explicit active state highlights the inner glass pill; anything
/// else fails closed to "no active button".
inline bool IsActiveRunningIndicatorState(std::wstring_view stateName) noexcept {
    return EqualsIgnoreCase(stateName, L"ActiveRunningIndicator");
}

inline bool IsActiveCommonState(std::wstring_view stateName) noexcept {
    return StartsWithIgnoreCase(stateName, L"Active") &&
           !StartsWithIgnoreCase(stateName, L"ActiveRunningIndicator");
}

inline bool IsActiveTaskbarVisualState(std::wstring_view groupName,
                                       std::wstring_view stateName) noexcept {
    if (EqualsIgnoreCase(groupName, L"RunningIndicatorStates")) {
        return IsActiveRunningIndicatorState(stateName);
    }
    if (EqualsIgnoreCase(groupName, L"CommonStates")) {
        return IsActiveCommonState(stateName);
    }
    return false;
}

/// Native running-indicator ticks inside a TaskListButton (for example
/// "RunningIndicator" / "RunningIndicatorElement"). They stay visible while
/// Liquid Glass is active so open-app ticks remain crisp inside the capsule.
inline bool IsRunningIndicatorElementName(std::wstring_view name) noexcept {
    return !name.empty() && ContainsIgnoreCase(name, L"RunningIndicator");
}

/// Native square background/selection elements inside a TaskListButton or
/// ExperienceToggleButton (for example "BackgroundElement", "HoverBackground",
/// "SelectionBackground") are neutralized and replaced by the injected glass
/// pill/hover highlight. Icons, glyphs and RunningIndicator elements are never
/// classified as backgrounds.
inline bool IsTaskListBackgroundElementName(std::wstring_view name) noexcept {
    if (name.empty() || IsRunningIndicatorElementName(name)) {
        return false;
    }
    if (ContainsIgnoreCase(name, L"Icon") ||
        ContainsIgnoreCase(name, L"Image") ||
        ContainsIgnoreCase(name, L"Glyph") ||
        ContainsIgnoreCase(name, L"Text")) {
        return false;
    }
    return ContainsIgnoreCase(name, L"Background") ||
           ContainsIgnoreCase(name, L"Hover") ||
           ContainsIgnoreCase(name, L"Selection");
}

/// A closing/recycled button can remain briefly in the tree with an off-screen
/// transform (for example x = -10044 on Windows 11 24H2). Only buttons inside
/// the TaskbarFrame horizontal bounds belong to the visible icon row.
inline bool IsWithinTaskbarFrame(double left,
                                 double right,
                                 double frameWidth,
                                 double tolerance = 0.5) noexcept {
    return std::isfinite(left) && std::isfinite(right) && std::isfinite(frameWidth) &&
           frameWidth > 0.0 && right > left &&
           left >= -tolerance && right <= (frameWidth + tolerance);
}

} // namespace prism::core::xaml_tap
