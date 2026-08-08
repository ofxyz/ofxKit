#include "ToolbarGroups.h"

#include "IconsFontAwesome5.h"
#include "ofMain.h"

namespace ofkitty {

void registerSelectToolbarItem(const std::string& id,
                               std::function<void()> onSelect,
                               std::function<bool()> isActive,
                               const std::string& group,
                               const std::string& tooltip) {
    Runtime::instance().registerToolbarItem({
        id,
        ICON_FA_MOUSE_POINTER,
        tooltip,
        group,
        std::move(onSelect),
        std::move(isActive),
    });
}

void registerToolGroup(const std::string& headId,
                       const std::string& group,
                       std::vector<ToolbarItem> flyoutMembers) {
    if (flyoutMembers.empty()) {
        ofLogWarning("ofxKit") << "registerToolGroup: no flyout members for '" << headId << "'.";
        return;
    }
    for (auto& m : flyoutMembers)
        m.group = group;
    ToolbarItem head;
    head.id    = headId;
    head.group = group;
    head.flyout = std::move(flyoutMembers);
    const ToolbarItem& first = head.flyout.front();
    head.icon    = first.icon;
    head.tooltip = first.tooltip;
    head.onSelect = first.onSelect;
    head.isActive = first.isActive;
    for (const auto& m : head.flyout) {
        if (m.isActive && m.isActive()) {
            head.icon     = m.icon;
            head.tooltip  = m.tooltip;
            head.onSelect = m.onSelect;
            head.isActive = m.isActive;
            break;
        }
    }
    Runtime::instance().registerToolbarItem(std::move(head));
}

} // namespace ofkitty
