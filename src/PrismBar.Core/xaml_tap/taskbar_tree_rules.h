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

/// Windows raises foreground/minimize WinEvents for intermediate taskbar or
/// shell island windows while the user interacts with the taskbar. Those
/// transitions must not start a pill animation until a real app window wins
/// the foreground.
inline bool IsIgnoredForegroundWindowClass(std::wstring_view className) noexcept {
    return EqualsIgnoreCase(className, L"Shell_TrayWnd") ||
           EqualsIgnoreCase(className, L"Shell_SecondaryTrayWnd") ||
           EqualsIgnoreCase(className, L"XamlExplorerHostIslandWindow");
}

/// System tray / clock elements mark the right-hand boundary of the central
/// taskbar buttons that the Liquid Glass capsule must wrap. Windows 11 24H2
/// exposes them through the SystemTray.* namespace (SystemTrayFrame, OmniButton,
/// IconView, ChevronIconView, NotificationAreaIcons), alongside the legacy
/// ClockButton / Chevron names. Popups, flyouts, menus and thumbnails can also
/// host SystemTray-like classes and are rejected fail-closed.
inline bool IsTaskbarTrayMarkerClass(std::wstring_view className) noexcept {
    if (className.empty() || IsExcludedTaskbarHostClass(className)) {
        return false;
    }
    return ContainsIgnoreCase(className, L"SystemTray") ||
           ContainsIgnoreCase(className, L"ClockButton") ||
           ContainsIgnoreCase(className, L"Chevron") ||
           ContainsIgnoreCase(className, L"SystemTrayIcon") ||
           ContainsIgnoreCase(className, L"NotificationArea");
}

/// Tray elements that directly contribute to the tray/clock horizontal
/// envelope: interactive tray buttons and icon views. Namespace-only matches
/// such as SystemTray.SystemTrayFrame, SystemTray.Stack, TextIconContent or
/// NotificationAreaIcons are layout containers and are used only as a fallback
/// when no interactive anchor is found.
inline bool IsTaskbarTrayInteractiveClass(std::wstring_view className) noexcept {
    if (!IsTaskbarTrayMarkerClass(className)) {
        return false;
    }
    return EndsWithIgnoreCase(className, L"Button") ||
           ContainsIgnoreCase(className, L"IconView") ||
           ContainsIgnoreCase(className, L"Chevron") ||
           EndsWithIgnoreCase(className, L"SystemTrayIcon");
}

/// Show Desktop is the thin sliver at the very right edge of the taskbar and
/// is not part of the tray/clock capsule envelope. Matches runtime class names
/// and element names so the whole subtree can be skipped fail-closed.
inline bool IsTaskbarShowDesktopElement(std::wstring_view classNameOrName) noexcept {
    return ContainsIgnoreCase(classNameOrName, L"ShowDesktop");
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

/// Names that belong to icons, text, content presenters or running indicators
/// and must never be hidden as background artifacts.
inline bool IsBackgroundPlateExcludedName(std::wstring_view name) noexcept {
    if (IsRunningIndicatorElementName(name)) {
        return true;
    }
    return ContainsIgnoreCase(name, L"Icon") ||
           ContainsIgnoreCase(name, L"Image") ||
           ContainsIgnoreCase(name, L"Glyph") ||
           ContainsIgnoreCase(name, L"Text") ||
           ContainsIgnoreCase(name, L"Content");
}

/// Native square background/selection elements inside a TaskListButton or
/// ExperienceToggleButton (for example "BackgroundElement", "HoverBackground",
/// "SelectionBackground", "FocusVisual", "HighlightPlate", "HoverFill" or
/// "SelectionStroke") are neutralized and replaced by the injected glass
/// pill/hover highlight. Icons, glyphs, text, content presenters and
/// RunningIndicator elements are never classified as backgrounds.
inline bool IsTaskListBackgroundElementName(std::wstring_view name) noexcept {
    if (name.empty() || IsBackgroundPlateExcludedName(name)) {
        return false;
    }
    return ContainsIgnoreCase(name, L"Background") ||
           ContainsIgnoreCase(name, L"Fill") ||
           ContainsIgnoreCase(name, L"Stroke") ||
           ContainsIgnoreCase(name, L"Focus") ||
           ContainsIgnoreCase(name, L"Selection") ||
           ContainsIgnoreCase(name, L"Highlight") ||
           ContainsIgnoreCase(name, L"Hover") ||
           ContainsIgnoreCase(name, L"Plate");
}

/// Visual classes that host icons/text/running indicators and must not be
/// neutralized or descended into as background plates.
inline bool IsBackgroundPlateContentClass(std::wstring_view className) noexcept {
    return IsIconVisualClassName(className) ||
           ContainsIgnoreCase(className, L"TextBlock") ||
           ContainsIgnoreCase(className, L"ContentPresenter");
}

inline bool IsBorderElementClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"Border");
}

inline bool IsRectangleElementClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"Rectangle");
}

inline bool IsGridElementClass(std::wstring_view className) noexcept {
    return EndsWithIgnoreCase(className, L"Grid");
}

inline bool IsBackgroundPlateElementClass(std::wstring_view className) noexcept {
    return IsBorderElementClass(className) ||
           IsRectangleElementClass(className) ||
           IsGridElementClass(className);
}

inline constexpr double kBackgroundPlateMinNominalSize = 32.0;
inline constexpr double kBackgroundPlateMaxNominalSize = 52.0;
inline constexpr double kBackgroundPlateMinButtonRatio = 0.65;

/// A native selection/hover plate is roughly button-sized (~36x36 to 44x44 on
/// Windows 11 24H2 build 26100). Small icon geometry is not.
inline bool IsBackgroundPlateNearButtonSize(double width,
                                            double height,
                                            double buttonWidth,
                                            double buttonHeight) noexcept {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0 || height <= 0.0) {
        return false;
    }
    const bool nominal = width >= kBackgroundPlateMinNominalSize &&
                         width <= kBackgroundPlateMaxNominalSize &&
                         height >= kBackgroundPlateMinNominalSize &&
                         height <= kBackgroundPlateMaxNominalSize;
    if (nominal) {
        return true;
    }
    if (!std::isfinite(buttonWidth) || !std::isfinite(buttonHeight) ||
        buttonWidth <= 0.0 || buttonHeight <= 0.0) {
        return false;
    }
    return width >= buttonWidth * kBackgroundPlateMinButtonRatio &&
           height >= buttonHeight * kBackgroundPlateMinButtonRatio &&
           width <= buttonWidth * 1.35 &&
           height <= buttonHeight * 1.35;
}

/// Classifies a visual child inside a TaskListButton/ExperienceToggleButton as
/// a native background/selection plate. Border, Rectangle and Grid elements
/// with plate-like names are always candidates; any other non-content Border
/// or Rectangle matching the button footprint is a candidate as well. Generic
/// Grid layout roots are never hidden unless explicitly named as a plate.
inline bool IsBackgroundPlateCandidate(std::wstring_view className,
                                       std::wstring_view name,
                                       double width,
                                       double height,
                                       double buttonWidth,
                                       double buttonHeight) noexcept {
    if (className.empty() || IsBackgroundPlateContentClass(className)) {
        return false;
    }
    if (IsBackgroundPlateExcludedName(name)) {
        return false;
    }
    if (!IsBackgroundPlateElementClass(className)) {
        return false;
    }
    if (IsTaskListBackgroundElementName(name)) {
        return true;
    }
    if (IsGridElementClass(className)) {
        return false;
    }
    return IsBackgroundPlateNearButtonSize(width, height, buttonWidth, buttonHeight);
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
