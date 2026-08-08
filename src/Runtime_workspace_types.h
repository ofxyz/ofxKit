#pragma once

#include <map>
#include <string>

namespace ofkitty {

// Workspace presets — named snapshots of window visibility + dock layout.
// Implementation: Runtime_workspace.cpp
struct WorkspacePreset {
    std::string name;
    std::map<std::string, bool> windowVisibility;  ///< window id → visible
    std::string imguiLayout;                       ///< from ImGui::SaveIniSettingsToMemory()
};

} // namespace ofkitty
