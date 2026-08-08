#include "RulerToolbar.h"

#include "IconsFontAwesome5.h"

namespace ofkitty {

void registerRulerToolbarItems(const RulerToolbarTargets& targets,
                               const std::string& idPrefix,
                               const std::string& group) {
    auto& rt = Runtime::instance();

    if (targets.togglePanelRulers) {
        rt.registerToolbarItem({
            idPrefix + ".panel_rulers",
            ICON_FA_RULER_COMBINED,
            "Panel rulers",
            group,
            targets.togglePanelRulers,
            targets.panelRulersActive ? targets.panelRulersActive : [] { return false; },
        });
    }

    if (targets.panelFitToView) {
        rt.registerToolbarItem({
            idPrefix + ".panel_fit",
            ICON_FA_COMPRESS_ARROWS_ALT,
            "Fit panel to paper",
            group,
            targets.panelFitToView,
            [] { return false; },
        });
    }

    if (targets.mainView) {
        rt.registerToolbarItem({
            idPrefix + ".canvas_rulers",
            ICON_FA_RULER_HORIZONTAL,
            "Main canvas rulers",
            group,
            [mv = targets.mainView] { mv->showRulers = !mv->showRulers; },
            [mv = targets.mainView] { return mv->showRulers; },
        });
    }

    if (targets.runtime) {
        rt.registerToolbarItem({
            idPrefix + ".scene_rulers",
            ICON_FA_RULER,
            "Scene rulers (F2)",
            group,
            [r = targets.runtime] { r->toggleRulers(); },
            [r = targets.runtime] { return r->showRulers(); },
        });
    }
}

} // namespace ofkitty
