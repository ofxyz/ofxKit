// Runtime_statusbar.cpp — bottom status bar: item registry, built-ins, draw.
//
// Progress bar slot: ProgressWindow.cpp (attachStatusBarItem / drawInStatusBar).
// Status item visibility toggles: Runtime_preferences.cpp (drawPrefsStatusBar).

#include "Runtime.h"

#include "ofxEnTTKit_all.h"
#include "imgui_internal.h"

#include <ofMain.h>

#include <algorithm>

namespace ofkitty {

void Runtime::registerStatusItem(StatusItem item)
{
    if (item.id.empty()) {
        ofLogWarning("ofxKit") << "Cannot register a status item with no id.";
        return;
    }
    for (const auto& existing : m_statusItems) {
        if (existing.id == item.id) {
            ofLogWarning("ofxKit") << "Status item '" << item.id << "' is already registered.";
            return;
        }
    }
    m_statusItems.push_back(std::move(item));
}

bool Runtime::unregisterStatusItem(const std::string& id)
{
    auto it =
        std::find_if(m_statusItems.begin(), m_statusItems.end(),
                     [&](const StatusItem& s) { return s.id == id; });
    if (it == m_statusItems.end())
        return false;
    m_statusItems.erase(it);
    return true;
}

void Runtime::registerBuiltInStatusItems()
{
    if (m_builtInStatusItemsRegistered)
        return;
    m_builtInStatusItemsRegistered = true;

    registerStatusItem(
        {"ofxkit.status.editmode",
         "ofxkit",
         false,
         [this] {
             if (m_editMode)
                 ImGui::TextColored({0.39f, 0.90f, 0.50f, 1.f}, "Edit Mode");
             else
                 ImGui::TextDisabled("Edit off  (Ctrl+E)");
         }});
    registerStatusItem({"ofxkit.status.appname",
                        "ofxkit",
                        false,
                        [this] { ImGui::TextDisabled("%s", m_appName.c_str()); }});
    registerStatusItem({"ofxkit.status.entities",
                        "ofxkit.stats",
                        true,
                        [this] {
                            auto& reg = registry();
                            const size_t entityCount =
                                static_cast<size_t>(reg.storage<entt::entity>().size());
                            ImGui::TextDisabled("entities: %zu", entityCount);
                        }});
    registerStatusItem({"ofxkit.status.fps",
                        "ofxkit.stats",
                        true,
                        [] { ImGui::TextDisabled("%.0f fps", ImGui::GetIO().Framerate); }});
}

void Runtime::drawStatusBar()
{
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_MenuBar;
    float height = ImGui::GetFrameHeight();

    if (ImGui::BeginViewportSideBar("##StatusBar", nullptr, ImGuiDir_Down, height, flags)) {
        if (ImGui::BeginMenuBar()) {
            bool        first     = true;
            std::string prevGroup = "\x01";

            for (auto& item : m_statusItems) {
                if (!item.visible || !item.draw)
                    continue;

                bool newGroup =
                    !item.group.empty() && item.group != prevGroup && prevGroup != "\x01";

                if (!first) {
                    if (newGroup) {
                        ImGui::SameLine(0, 6.f);
                        ImGui::TextDisabled("|");
                    }
                    ImGui::SameLine(0, 8.f);
                }

                prevGroup = item.group;
                first     = false;
                ImGui::PushID(item.id.c_str());
                item.draw();
                ImGui::PopID();
            }

            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
}

} // namespace ofkitty
