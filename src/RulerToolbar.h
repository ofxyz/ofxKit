#pragma once

#include "Runtime.h"
#include "ToolbarGroups.h"

#include <functional>
#include <string>

namespace ofkitty {

/// Targets for ruler / fit toolbar actions (ofxKit-native; no vector-panel type).
struct RulerToolbarTargets {
    Runtime::MainView2D* mainView {nullptr};
    Runtime*             runtime  {nullptr};

    /// Optional panel ruler toggle — wire from ofxVectorKit PathEditorPanelView.
    std::function<void()> togglePanelRulers;
    std::function<bool()> panelRulersActive;
    /// Optional fit-to-paper for a docked path panel.
    std::function<void()> panelFitToView;
};

void registerRulerToolbarItems(const RulerToolbarTargets& targets,
                               const std::string& idPrefix = "ofxkit.ruler",
                               const std::string& group = ToolbarGroups::Ruler);

} // namespace ofkitty
