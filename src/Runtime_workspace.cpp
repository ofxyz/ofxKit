// Runtime_workspace.cpp — default dock layout and workspace presets menu.
//
// Dockspace host (each frame): Runtime.cpp (drawOverlay / DockSpaceOverViewport).

#include "Runtime.h"

#include "ImFonts.h"
#include "imgui_internal.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ofkitty {

void Runtime::buildDefaultDockLayout(ImGuiID dockId)
{
    const ImVec2 size = ImGui::GetMainViewport()->WorkSize;

    auto hasWindowId = [this](const std::string& id) {
        for (const auto& w : m_windows)
            if (w.id == id)
                return true;
        return false;
    };

    ImGui::DockBuilderRemoveNode(dockId);
    ImGuiDockNodeFlags addNodeFlags = ImGuiDockNodeFlags_DockSpace;
    if (m_passthruCentralNode)
        addNodeFlags |= ImGuiDockNodeFlags_PassthruCentralNode
                     |  ImGuiDockNodeFlags_NoDockingOverCentralNode;
    ImGui::DockBuilderAddNode(dockId, addNodeFlags);
    ImGui::DockBuilderSetNodeSize(dockId, size);

    const bool hasToolbar = hasWindowId("ofxkit.window.toolbar");
    const bool hasScene   = hasWindowId("ofxkit.window.scene");
    const bool hasProps     = hasWindowId("ofxkit.window.properties")
                           || hasWindowId("ofxkit.window.shortcuts")
                           || hasWindowId("ofxkit.window.preferences")
                           || !m_defaultLayoutExtraRightDocks.empty();

    ImGuiID toolbar  = dockId;
    ImGuiID workArea = dockId;
    if (hasToolbar) {
        // Match a single-icon Toolbar column (button + window padding), not the
        // global 160px WindowMinSize floor that used to inflate this split.
        const float iconCol =
            ImFonts::ToolbarButtonSidePx() + ImGui::GetStyle().WindowPadding.x * 2.f;
        const float toolbarFrac =
            std::clamp(iconCol / std::max(size.x, 1.f), 0.02f, 0.08f);
        ImGui::DockBuilderSplitNode(dockId, ImGuiDir_Left, toolbarFrac, &toolbar,
                                    &workArea);
    }

    ImGuiID left = workArea, right = workArea, centre = workArea;
    if (hasScene)
        ImGui::DockBuilderSplitNode(workArea, ImGuiDir_Left, 0.25f, &left, &centre);
    if (hasProps)
        ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.28f, &right, &centre);

    ImGuiID bottom = centre;
    if (!m_defaultLayoutExtraBottomDocks.empty())
        ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.28f, &bottom, &centre);

    if (hasToolbar)
        ImGui::DockBuilderDockWindow("Toolbar###ofxkit.window.toolbar", toolbar);
    if (hasScene)
        ImGui::DockBuilderDockWindow("Scene###ofxkit.window.scene", left);

    ImGuiID leftTop    = left;
    ImGuiID leftBottom = left;
    if (!m_defaultLayoutExtraLeftTopDocks.empty()) {
        ImGui::DockBuilderSplitNode(left, ImGuiDir_Up, 0.42f, &leftTop, &leftBottom);
        for (const auto& name : m_defaultLayoutExtraLeftTopDocks) {
            if (!name.empty())
                ImGui::DockBuilderDockWindow(name.c_str(), leftTop);
        }
    }

    for (const auto& name : m_defaultLayoutExtraLeftDocks) {
        if (!name.empty())
            ImGui::DockBuilderDockWindow(name.c_str(), leftBottom);
    }
    if (hasWindowId("ofxkit.window.properties"))
        ImGui::DockBuilderDockWindow("Properties###ofxkit.window.properties", right);
    if (hasWindowId("ofxkit.window.shortcuts"))
        ImGui::DockBuilderDockWindow("Shortcuts###ofxkit.window.shortcuts", right);
    if (hasWindowId("ofxkit.window.preferences"))
        ImGui::DockBuilderDockWindow("Preferences###ofxkit.window.preferences", right);
    for (const auto& name : m_defaultLayoutExtraRightDocks) {
        if (!name.empty())
            ImGui::DockBuilderDockWindow(name.c_str(), right);
    }
    for (const auto& name : m_defaultLayoutExtraCenterDocks) {
        if (!name.empty())
            ImGui::DockBuilderDockWindow(name.c_str(), centre);
    }
    for (const auto& name : m_defaultLayoutExtraBottomDocks) {
        if (!name.empty())
            ImGui::DockBuilderDockWindow(name.c_str(), bottom);
    }

    ImGui::DockBuilderFinish(dockId);

    if (ImGuiDockNode* cn = ImGui::DockBuilderGetCentralNode(dockId)) {
        if (m_defaultLayoutExtraCenterDocks.empty())
            cn->LocalFlags |= ImGuiDockNodeFlags_NoTabBar;
        if (m_passthruCentralNode)
            cn->LocalFlags |= ImGuiDockNodeFlags_PassthruCentralNode
                           |  ImGuiDockNodeFlags_NoDockingOverCentralNode;
    }
}

void Runtime::saveWorkspacePreset(const std::string& name)
{
    if (name.empty()) return;

    WorkspacePreset ws;
    ws.name = name;
    for (const auto& w : m_windows)
        ws.windowVisibility[w.id.empty() ? w.name : w.id] = w.visible;

    size_t iniLen = 0;
    if (const char* iniData = ImGui::SaveIniSettingsToMemory(&iniLen))
        ws.imguiLayout = std::string(iniData, iniLen);

    auto it = std::find_if(m_workspaces.begin(), m_workspaces.end(),
                           [&](const WorkspacePreset& p) { return p.name == name; });
    if (it != m_workspaces.end())
        *it = std::move(ws);
    else
        m_workspaces.push_back(std::move(ws));

    m_currentWorkspaceName = name;
    saveAppPrefs();
}

bool Runtime::loadWorkspacePreset(const std::string& name)
{
    auto it = std::find_if(m_workspaces.begin(), m_workspaces.end(),
                           [&](const WorkspacePreset& p) { return p.name == name; });
    if (it == m_workspaces.end())
        return false;

    for (auto& w : m_windows) {
        const std::string key = w.id.empty() ? w.name : w.id;
        auto vis = it->windowVisibility.find(key);
        if (vis != it->windowVisibility.end())
            w.visible = vis->second;
    }

    if (!it->imguiLayout.empty() && ImGui::GetCurrentContext())
        ImGui::LoadIniSettingsFromMemory(it->imguiLayout.c_str(),
                                        it->imguiLayout.size());

    m_currentWorkspaceName = name;
    saveAppPrefs();
    return true;
}

void Runtime::deleteWorkspacePreset(const std::string& name)
{
    auto it = std::find_if(m_workspaces.begin(), m_workspaces.end(),
                           [&](const WorkspacePreset& p) { return p.name == name; });
    if (it == m_workspaces.end()) return;

    m_workspaces.erase(it);
    if (m_currentWorkspaceName == name)
        m_currentWorkspaceName.clear();
    saveAppPrefs();
}

std::vector<std::string> Runtime::getWorkspacePresetNames() const
{
    std::vector<std::string> names;
    names.reserve(m_workspaces.size());
    for (const auto& ws : m_workspaces)
        names.push_back(ws.name);
    return names;
}

void Runtime::drawWorkspaceMenu()
{
    if (!ImGui::BeginMenu("Workspace"))
        return;

    if (m_workspaces.empty()) {
        ImGui::TextDisabled("No saved workspaces");
    } else {
        for (const auto& ws : m_workspaces) {
            bool isCurrent = (ws.name == m_currentWorkspaceName);
            if (ImGui::MenuItem(ws.name.c_str(), nullptr, isCurrent))
                loadWorkspacePreset(ws.name);
        }
    }

    ImGui::Separator();

    if (!m_currentWorkspaceName.empty()) {
        std::string overLabel = "Overwrite \"" + m_currentWorkspaceName + "\"";
        if (ImGui::MenuItem(overLabel.c_str()))
            saveWorkspacePreset(m_currentWorkspaceName);
    }

    {
        static char s_wsNameBuf[128] = "";
        const float inputW = ImGui::CalcTextSize("XXXXXXXXXXXXXXXXX").x;
        ImGui::SetNextItemWidth(inputW);
        ImGui::InputText("##ws_name", s_wsNameBuf, sizeof(s_wsNameBuf));
        ImGui::SameLine();
        const bool nameEmpty = (s_wsNameBuf[0] == '\0');
        if (nameEmpty) ImGui::BeginDisabled();
        if (ImGui::Button("Save as")) {
            saveWorkspacePreset(std::string(s_wsNameBuf));
            s_wsNameBuf[0] = '\0';
        }
        if (nameEmpty) ImGui::EndDisabled();
    }

    if (!m_currentWorkspaceName.empty()) {
        ImGui::Separator();
        std::string delLabel = "Delete \"" + m_currentWorkspaceName + "\"";
        if (ImGui::MenuItem(delLabel.c_str()))
            deleteWorkspacePreset(m_currentWorkspaceName);
    }

    ImGui::EndMenu();
}

} // namespace ofkitty
