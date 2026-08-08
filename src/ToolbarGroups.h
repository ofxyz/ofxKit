#pragma once

#include "Runtime.h"
#include "Runtime_toolbar_types.h"

#include <functional>
#include <string>
#include <vector>

namespace ofkitty {

/// Standard toolbar group ids — separators appear between groups.
namespace ToolbarGroups {
constexpr const char* Gizmo  = "gizmo";
constexpr const char* Select = "select";
constexpr const char* Ruler  = "ruler";
// "path" (Pen etc.) and "stroke" are domain groups — defined by domain kits.
} // namespace ToolbarGroups

/// Register the generic Select tool on the ofxKit Toolbar.
/// @p id Unique item id (e.g. "myapp.select").
void registerSelectToolbarItem(const std::string& id,
                               std::function<void()> onSelect,
                               std::function<bool()> isActive,
                               const std::string& group = ToolbarGroups::Select,
                               const std::string& tooltip = "Select (V)");

/// Register a toolbar button with a flyout of related tools (Illustrator-style).
/// @p headId Unique id for the group head. Flyout member ids must also be unique.
void registerToolGroup(const std::string& headId,
                       const std::string& group,
                       std::vector<ToolbarItem> flyoutMembers);

} // namespace ofkitty
