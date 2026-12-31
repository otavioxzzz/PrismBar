#pragma once

#include <string_view>

#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/base.h>

#include "taskbar_tree_rules.h"

namespace prism::core::xaml_tap {

inline constexpr int kMaxTaskbarTreeDepth = 128;

/// Walks the visual tree from `object` up to the root looking for the main
/// taskbar TaskbarFrame ancestor. Thumbnail previews, flyouts, popups and menus
/// are rejected even if they contain a TaskbarFrame-like element. Returns null
/// when no main taskbar TaskbarFrame ancestor exists.
inline winrt::Windows::UI::Xaml::FrameworkElement FindMainTaskbarFrame(
    winrt::Windows::UI::Xaml::DependencyObject const& object) noexcept {
    namespace wux = winrt::Windows::UI::Xaml;
    namespace wuxm = winrt::Windows::UI::Xaml::Media;
    try {
        if (!object) {
            return nullptr;
        }
        wux::FrameworkElement taskbarFrame{nullptr};
        wux::DependencyObject current = object;
        for (int depth = 0; depth < kMaxTaskbarTreeDepth; ++depth) {
            const wux::DependencyObject parent = wuxm::VisualTreeHelper::GetParent(current);
            if (!parent) {
                break;
            }
            const winrt::hstring className = winrt::get_class_name(parent);
            const std::wstring_view name(className.c_str(), className.size());
            if (IsExcludedTaskbarHostClass(name)) {
                return nullptr;
            }
            if (!taskbarFrame && IsMainTaskbarFrameClass(name)) {
                taskbarFrame = parent.try_as<wux::FrameworkElement>();
            }
            current = parent;
        }
        return taskbarFrame;
    } catch (...) {
        return nullptr;
    }
}

/// Walks up from the main taskbar TaskbarFrame to the highest non-excluded
/// visual ancestor that hosts the whole taskbar (for example the root Grid that
/// contains both TaskbarFrame and the parallel SystemTrayFrame branch on
/// Windows 11 24H2). Excluded hosts (popups, flyouts, menus, thumbnails) stop
/// the walk so the tray scanner can never escape into another surface. Returns
/// null when the input is null or no ancestor can be resolved.
inline winrt::Windows::UI::Xaml::DependencyObject FindMainTaskbarRoot(
    winrt::Windows::UI::Xaml::FrameworkElement const& taskbarFrame) noexcept {
    namespace wux = winrt::Windows::UI::Xaml;
    namespace wuxm = winrt::Windows::UI::Xaml::Media;
    try {
        if (!taskbarFrame) {
            return nullptr;
        }
        wux::DependencyObject root = taskbarFrame;
        wux::DependencyObject current = taskbarFrame;
        for (int depth = 0; depth < kMaxTaskbarTreeDepth; ++depth) {
            const wux::DependencyObject parent = wuxm::VisualTreeHelper::GetParent(current);
            if (!parent) {
                break;
            }
            const winrt::hstring className = winrt::get_class_name(parent);
            const std::wstring_view name(className.c_str(), className.size());
            if (IsExcludedTaskbarHostClass(name)) {
                break;
            }
            root = parent;
            current = parent;
        }
        return root;
    } catch (...) {
        return nullptr;
    }
}

} // namespace prism::core::xaml_tap
