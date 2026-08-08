#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ofkitty {

// Toolbar window item — register via Runtime::registerToolbarItem (Runtime_panels.cpp).
struct ToolbarItem {
    std::string           id;          // unique id (e.g. "myaddon.pan")
    const char*           icon {nullptr}; // FA glyph literal or short text label
    std::string           tooltip;     // shown on hover
    std::string           group;       // group name for separator clustering
    std::function<void()> onSelect;    // called on click
    std::function<bool()> isActive;    // returns true → button is highlighted
    std::vector<ToolbarItem> flyout;   // non-empty → click-and-hold / right-click flyout
    /// When set, drawn instead of the icon button (e.g. dual colour chips).
    std::function<void()> customDraw;
};

} // namespace ofkitty
