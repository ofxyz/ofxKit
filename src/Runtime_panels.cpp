// Runtime_panels.cpp — built-in dockable panels (Scene, Properties, Toolbar, Shortcuts, Preferences).

#include "Runtime.h"
#include "PointInspector.h"
#include "ViewWindow.h"
#include "Runtime_private.h"
#include "ToolbarGroups.h"

#include "component_editor_registration.h"
#include "ofxEnTTKit_all.h"
#include "ofxEnTTInspector.h"
#include "IconsFontAwesome5.h"
#include "ImFonts.h"

#include <imgui.h>
#include "imgui_internal.h"

#include <algorithm>

namespace ofkitty {

namespace {

/// Left/right dock splits → vertical icon column; top/bottom → horizontal row.
bool inferToolbarHorizontalFromDock(const ImGuiDockNode* node)
{
    if (!node) return false;
    if (const ImGuiDockNode* parent = node->ParentNode) {
        if (parent->SplitAxis == ImGuiAxis_X) return false;
        if (parent->SplitAxis == ImGuiAxis_Y) return true;
    }
    return node->Size.x > node->Size.y * 1.15f;
}

void drawEntityNode(entt::registry& reg, entt::entity e)
{
    if (!reg.valid(e))
        return;

    const entt::entity selected = Runtime::instance().selected();

    std::string name;
    if (reg.all_of<ecs::Relationship, ecs::LocalTransform, ecs::GlobalTransform>(e))
        name = ofxNode::fromEntity(reg, e).getName();
    if (name.empty()) {
        if (auto* nc = reg.try_get<ecs::named_entity>(e))
            name = nc->getName();
    }
    if (name.empty())
        name = Runtime::instance().entityTreeLabel(reg, e);
    if (name.empty())
        name = "Entity " + std::to_string(static_cast<uint32_t>(e));

    auto* rel         = reg.try_get<ecs::Relationship>(e);
    bool  hasChildren = rel && rel->children_count > 0;

    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!hasChildren)
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (e == selected)
        flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(static_cast<int>(e));
    bool open = ImGui::TreeNodeEx(name.c_str(), flags);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        Runtime::instance().select(e);

    if (open && hasChildren) {
        if (reg.all_of<ecs::Relationship, ecs::LocalTransform, ecs::GlobalTransform>(e)) {
            ofxNode node = ofxNode::fromEntity(reg, e);
            node.forEachChild([&](ofxNode child) {
                drawEntityNode(reg, child.entity());
            });
        } else {
            entt::entity child = rel->first_child;
            while (child != entt::null) {
                drawEntityNode(reg, child);
                auto* cr = reg.try_get<ecs::Relationship>(child);
                child = cr ? cr->next_sibling : entt::null;
            }
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void drawSwatchLibraryNode(entt::registry& reg, entt::entity e)
{
    if (!reg.valid(e) || !reg.all_of<ecs::swatch_library_component>(e))
        return;

    auto& lib = reg.get<ecs::swatch_library_component>(e);
    const entt::entity selected = Runtime::instance().selected();

    std::string name = lib.libraryName.empty() ? "Swatch Library" : lib.libraryName;
    name += " (" + std::to_string(lib.count()) + " colors)";

    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (lib.empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (e == selected)
        flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(static_cast<int>(e));
    const bool open = ImGui::TreeNodeEx(name.c_str(), flags);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        Runtime::instance().select(e);

    if (open && !lib.empty()) {
        for (int i = 0; i < lib.count(); i++) {
            ImGui::PushID(i + 40000);
            const std::string& swName = lib.colors[i].getDisplayName();
            ImGuiTreeNodeFlags leafFlags =
                ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen
                | ImGuiTreeNodeFlags_SpanAvailWidth;
            ImGui::TreeNodeEx(swName.c_str(), leafFlags);
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
                Runtime::instance().select(e);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

} // anonymous namespace

void Runtime::registerToolbarItem(ToolbarItem item)
{
    if (item.id.empty()) {
        ofLogWarning("ofxKit") << "Cannot register a toolbar item with no id.";
        return;
    }
    for (const auto& existing : m_toolbarItems) {
        if (existing.id == item.id) {
            ofLogWarning("ofxKit") << "Toolbar item '" << item.id << "' is already registered.";
            return;
        }
    }
    m_toolbarItems.push_back(std::move(item));
}

bool Runtime::unregisterToolbarItem(const std::string& id)
{
    auto it = std::find_if(m_toolbarItems.begin(), m_toolbarItems.end(),
                           [&](const ToolbarItem& t) { return t.id == id; });
    if (it == m_toolbarItems.end())
        return false;
    m_toolbarItems.erase(it);
    return true;
}

void Runtime::drawToolbarItems(bool horizontal,
                               std::initializer_list<const char*> groups)
{
    (void)horizontal; // layout flows by available width within each section
    const float fs         = ImGui::GetFontSize();
    const float chromePad  = std::max(2.f, fs * 0.12f);
    const float chromeSide = fs + chromePad * 2.f;
    const float toolSide   = ImFonts::ToolbarButtonSidePx();
    const float btnSide    = std::max(chromeSide, toolSide);

    const bool filterGroups = groups.size() > 0;
    auto groupMatches = [&](const ToolbarItem& item) {
        if (!filterGroups)
            return true;
        if (item.group.empty())
            return false;
        for (const char* g : groups) {
            if (item.group == g)
                return true;
        }
        return false;
    };

    auto pickFlyoutFace = [](const ToolbarItem& item) -> const ToolbarItem* {
        if (item.flyout.empty())
            return &item;
        for (const auto& m : item.flyout) {
            if (m.isActive && m.isActive())
                return &m;
        }
        return &item.flyout.front();
    };

    auto isItemActive = [&](const ToolbarItem& item) -> bool {
        if (!item.flyout.empty()) {
            for (const auto& m : item.flyout) {
                if (m.isActive && m.isActive())
                    return true;
            }
            return false;
        }
        return item.isActive && item.isActive();
    };

    auto drawGroupSeparator = [&](bool afterFirst) {
        if (!afterFirst)
            return;
        // Section break always starts a new line (horizontal or vertical toolbar).
        ImGui::Separator();
    };

    ImGui::BeginGroup();

    const ImVec4 activeCol(0.2f, 0.6f, 0.9f, 1.0f);
    std::string  prevGroup = "\x01";
    bool         firstTool = true;
    bool         rowStart  = true;
    const float  toolGap   = 2.f;
    float        prevBtnMaxX = 0.f;

    // Right edge available for buttons — wrap decisions measure against this.
    const float rowRightX =
        ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;

    for (const auto& item : m_toolbarItems) {
        if (!groupMatches(item))
            continue;

        const bool newGroup =
            !item.group.empty() && item.group != prevGroup
            && prevGroup != "\x01";
        if (newGroup) {
            drawGroupSeparator(!firstTool);
            rowStart = true;
        }
        prevGroup = item.group;

        // Within a section, flow left-to-right and wrap when the row is full.
        // The *whole* next button must fit beside the previous one; comparing
        // GetContentRegionAvail() here would measure the fresh (empty) line and
        // let a clipped button start on a row that cannot hold it.
        if (!rowStart) {
            if (prevBtnMaxX + toolGap + btnSide <= rowRightX + 0.5f)
                ImGui::SameLine(0.f, toolGap);
            else
                rowStart = true;
        }

        const ToolbarItem* face = pickFlyoutFace(item);
        const bool active = isItemActive(item);

        ImGui::PushID(item.id.c_str());
        if (item.customDraw) {
            item.customDraw();
            prevBtnMaxX = ImGui::GetItemRectMax().x;
            ImGui::PopID();
            const std::string& tip = item.tooltip;
            if (!tip.empty() && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tip.c_str());
            firstTool = false;
            rowStart  = false;
            continue;
        }

        if (active)
            ImGui::PushStyleColor(ImGuiCol_Button, activeCol);

        bool clicked = false;
        const char* icon =
            (face->icon && face->icon[0] != '\0') ? face->icon : item.icon;
        if (icon && icon[0] != '\0') {
            clicked = ImFonts::ToolbarToolIconButton(icon, "##tool");
        } else {
            clicked = ImGui::Button(item.id.c_str(), ImVec2(btnSide, btnSide));
        }
        prevBtnMaxX = ImGui::GetItemRectMax().x;

        if (!item.flyout.empty()) {
            const ImVec2 bmin = ImGui::GetItemRectMin();
            const ImVec2 bmax = ImGui::GetItemRectMax();
            ImDrawList*  dl   = ImGui::GetWindowDrawList();
            // Small corner tick (not a big torn-sticker fold).
            const float  s    = std::max(3.f, btnSide * 0.14f);
            const ImVec2 p0(bmax.x - 2.f, bmax.y - 2.f);
            dl->AddTriangleFilled(
                p0, ImVec2(p0.x - s, p0.y), ImVec2(p0.x, p0.y - s),
                IM_COL32(170, 175, 185, 200));

            const std::string popupId = item.id + ".flyout";
            const bool rightClick     = ImGui::IsItemClicked(ImGuiMouseButton_Right);
            const bool holdOpen =
                ImGui::IsItemHovered()
                && ImGui::IsMouseDown(ImGuiMouseButton_Left)
                && ImGui::GetIO().MouseDownDuration[ImGuiMouseButton_Left] > 0.35f;
            if (rightClick || holdOpen)
                ImGui::OpenPopup(popupId.c_str());

            ImGui::SetNextWindowPos(ImVec2(bmin.x, bmax.y + 2.f), ImGuiCond_Appearing);
            if (ImGui::BeginPopup(popupId.c_str())) {
                for (const auto& member : item.flyout) {
                    ImGui::PushID(member.id.c_str());
                    const bool memActive = member.isActive && member.isActive();
                    if (memActive)
                        ImGui::PushStyleColor(ImGuiCol_Button, activeCol);
                    bool memClicked = false;
                    if (member.icon && member.icon[0] != '\0')
                        memClicked = ImFonts::ToolbarToolIconButton(member.icon, "##fly");
                    else
                        memClicked = ImGui::Button(member.id.c_str(),
                                                   ImVec2(btnSide, btnSide));
                    if (memActive)
                        ImGui::PopStyleColor();
                    if (memClicked && member.onSelect) {
                        member.onSelect();
                        ImGui::CloseCurrentPopup();
                    }
                    if (!member.tooltip.empty() && ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", member.tooltip.c_str());
                    ImGui::PopID();
                }
                ImGui::EndPopup();
            }

            if (clicked && face->onSelect)
                face->onSelect();
        } else if (clicked && item.onSelect) {
            item.onSelect();
        }
        ImGui::PopID();

        if (active)
            ImGui::PopStyleColor();

        const std::string& tip =
            !item.flyout.empty() && face->tooltip.size() ? face->tooltip : item.tooltip;
        if (!tip.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tip.c_str());

        firstTool = false;
        rowStart  = false;
    }

    ImGui::EndGroup();
}

void Runtime::drawToolbarWindow(bool& visible)
{
    const float fs        = ImGui::GetFontSize();
    const float chromePad = std::max(2.f, fs * 0.12f);
    const float chromeSide = fs + chromePad * 2.f;
    const float toolSide   = ImFonts::ToolbarButtonSidePx();
    const float btnSide    = std::max(chromeSide, toolSide);
    const float padX       = ImGui::GetStyle().WindowPadding.x;
    const float padY       = ImGui::GetStyle().WindowPadding.y;
    const float chromeExtra = btnSide + 8.f;
    const float narrowW = btnSide + padX * 2.f + chromeExtra;
    const float narrowH = btnSide + padY * 2.f + 8.f;

    // When docked vertically the chrome buttons (grip + close) are hidden,
    // so the minimum width only needs to fit a single icon column.
    const float dockedNarrowW = btnSide + padX * 2.f;

    int visibleTools = 0;
    int groupBreaks  = 0;
    std::string prevGroup = "\x01";
    for (const auto& item : m_toolbarItems) {
        if (!item.group.empty() && item.group != prevGroup && prevGroup != "\x01")
            ++groupBreaks;
        prevGroup = item.group;
        ++visibleTools;
    }
    const float rowW = visibleTools * (btnSide + 2.f) + groupBreaks * 8.f + padX * 2.f
                     + (m_toolbarFloating ? chromeExtra : 0.f);
    const float colH = visibleTools * (btnSide + 2.f) + groupBreaks * 8.f + padY * 2.f
                     + (m_toolbarFloating ? 8.f : 0.f);

    // Initial constraints (refined inside Begin once dock orientation is known).
    // Min stays one icon; max is open so a side dock can widen into multi-column
    // sections and a top dock can grow taller when tools wrap.
    if (!m_toolbarHorizontal) {
        ImGui::SetNextWindowSizeConstraints(ImVec2(dockedNarrowW, 32.f),
                                            ImVec2(FLT_MAX, FLT_MAX));
    } else {
        ImGui::SetNextWindowSizeConstraints(ImVec2(32.f, narrowH),
                                            ImVec2(FLT_MAX, FLT_MAX));
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 10, vp->WorkPos.y + 50),
                            ImGuiCond_FirstUseEver);

    // AlwaysAutoResize only when floating — when docked the dock node owns the
    // size and auto-resize fights the constraints on empty/minimal content.
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoTitleBar;
    if (m_toolbarFloating)
        flags |= ImGuiWindowFlags_AlwaysAutoResize;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(7, 7));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3, 3));
    // Global WindowMinSize (~160) fights a single-icon docked column (~40). Drop
    // the floor for this window so vertical docks can stay narrow and be resized
    // back down after a wide jump.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(dockedNarrowW, 24.f));

    if (ImGui::Begin("Toolbar###ofxkit.window.toolbar", &visible, flags)) {
        const bool wasFloating = m_toolbarFloating;
        const bool floating = (ImGui::GetWindowDockID() == 0);
        m_toolbarFloating = floating;

        const ImGuiID dockId = ImGui::GetWindowDockID();
        if (dockId != 0 && dockId != m_toolbarDockNodeId) {
            m_toolbarDockNodeId = dockId;
            m_toolbarOrientationInferred = false;
        }
        if (dockId == 0)
            m_toolbarDockNodeId = 0;

        bool horizontal = m_toolbarHorizontal;
        if (ImGuiDockNode* dockNode = ImGui::GetWindowDockNode()) {
            // Re-infer every frame from the dock split axis so a momentary wide
            // size cannot freeze the toolbar as "horizontal" (max width FLT_MAX).
            horizontal = inferToolbarHorizontalFromDock(dockNode);
            m_toolbarOrientationInferred = true;
        } else {
            m_toolbarOrientationInferred = false;
            const ImVec2 sz = ImGui::GetWindowSize();
            horizontal      = sz.x > sz.y * 1.25f;
        }

        m_toolbarHorizontal = horizontal;

        // Re-dock keeps the previous node size (often a fat leftover from a
        // horizontal layout). Snap the cross-axis to one icon column/row.
        if (wasFloating && !floating && dockId != 0) {
            if (ImGuiDockNode* dockNode = ImGui::GetWindowDockNode()) {
                if (horizontal) {
                    ImGui::DockBuilderSetNodeSize(
                        dockId, ImVec2(dockNode->Size.x, narrowH));
                } else {
                    ImGui::DockBuilderSetNodeSize(
                        dockId, ImVec2(dockedNarrowW, dockNode->Size.y));
                }
            }
        }

        if (floating) {
            // AlwaysAutoResize drives the real size; these are just floors. Pin
            // the cross-axis so a vertical column doesn't get forced as wide as a
            // full horizontal row (and vice-versa) — that was the "doesn't fit".
            if (horizontal)
                ImGui::SetNextWindowSizeConstraints(ImVec2(rowW, narrowH),
                                                      ImVec2(FLT_MAX, FLT_MAX));
            else
                ImGui::SetNextWindowSizeConstraints(ImVec2(dockedNarrowW, colH),
                                                      ImVec2(FLT_MAX, FLT_MAX));
        } else if (horizontal) {
            ImGui::SetNextWindowSizeConstraints(ImVec2(32.f, narrowH),
                                                  ImVec2(FLT_MAX, FLT_MAX));
        } else {
            ImGui::SetNextWindowSizeConstraints(ImVec2(dockedNarrowW, 32.f),
                                                  ImVec2(FLT_MAX, FLT_MAX));
        }

        if (floating) {
            const char* gripIcon =
                horizontal ? ICON_FA_GRIP_HORIZONTAL : ICON_FA_GRIP_VERTICAL;
            ImFonts::ToolbarIconButton(gripIcon, "##drag", true);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    "Drag to move / dock (top or bottom for a row, left or right "
                    "for a column)");
            }
            // Hand the press off to ImGui's real window-move flow. A plain
            // SetWindowPos only slides the window around and never shows dock
            // previews, so a NoTitleBar toolbar could be moved but never docked.
            // StartMouseMovingWindow() is exactly what the title-bar drag uses:
            // it sets g.MovingWindow so dock targets/preview appear and a drop
            // onto a node docks the toolbar.
            if (ImGui::IsItemActivated())
                ImGui::StartMouseMovingWindow(ImGui::GetCurrentWindow());

            // Vertical column: close sits below the grip so the toolbar stays one
            // icon wide. Horizontal row: keep grip + close side-by-side.
            if (horizontal)
                ImGui::SameLine(0.f, 4.f);

            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  ImVec4(0.7f, 0.2f, 0.2f, 0.7f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                                  ImVec4(0.9f, 0.1f, 0.1f, 1.0f));
            if (ImFonts::ToolbarIconButton(ICON_FA_TIMES, "##close", true))
                visible = false;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Close Toolbar");
            ImGui::PopStyleColor(2);

            if (horizontal) {
                ImGui::SameLine(0.f, 4.f);
                ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
                ImGui::SameLine(0.f, 4.f);
            } else {
                ImGui::Separator();
            }
        }

        drawToolbarItems(horizontal);
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void Runtime::applyNumberFieldDigits()
{
    inspector::ComponentInspector::setNumberFieldDigits(m_prefs.numberFieldDigits);
}

void Runtime::applyMainViewGridFromPrefs()
{
    if (!m_mainView2D)
        return;
    auto& g = m_mainView2D->grid;
    g.showGrid          = m_prefs.showGrid && m_mainView2D->drawImGuiGrid;
    g.gridMinorStep     = m_prefs.gridMinorStep;
    g.gridMajorStep     = m_prefs.gridMajorStep;
    g.gridCoarseStep    = m_prefs.gridCoarseStep;
    g.grid1mmZoomThresh = m_prefs.gridMinorZoomThresh;
    g.showCentreLines   = m_prefs.gridShowCentre;
}

void Runtime::registerBuiltInWindows()
{
    if (m_builtInWindowsRegistered)
        return;

    // Returns true when the window should be registered: either auto-registration
    // is on (default), or the app explicitly requested this window via
    // addBuiltInWindow() using its display name or stable ID.
    auto wantWindow = [&](const std::string& name, const std::string& id) -> bool {
        if (m_autoRegisterBuiltIns) return true;
        return m_requestedBuiltInWindows.count(name) > 0
            || m_requestedBuiltInWindows.count(id)   > 0;
    };

    // Selection subtool group (Illustrator-style flyout): Select (V) is the
    // black-arrow object picker; Direct Selection (A) is the white-arrow point /
    // mesh-vertex editor. Press-and-hold or right-click the button to switch; the
    // face shows whichever subtool is active. Both ship standard so object and
    // point editing are always discoverable.
    registerToolGroup("ofkitty.selectgroup", ToolbarGroups::Select,
                      {{"ofkitty.select",
                        ICON_FA_MOUSE_POINTER,
                        "Select (V)",
                        "",
                        [this] { setActiveTool("select"); },
                        [this] { return m_activeTool == "select"; }},
                       {"ofkitty.directselect",
                        ICON_FA_DRAW_POLYGON,
                        "Direct Selection (A)",
                        "",
                        [this] { setActiveTool(kDirectSelectTool); },
                        [this] { return directSelectToolActive(); }}});

    // Camera / Orbit tool — plain left-drag orbits, Shift+left-drag pans. Middle-
    // drag (pan), right-drag (dolly) and the scroll wheel (zoom-to-cursor) always
    // navigate regardless of tool; holding Spacebar is a momentary orbit override.
    registerToolbarItem({"ofkitty.camera",
                         ICON_FA_VIDEO,
                         "Camera / Orbit (C)  -  left-drag orbits, Shift+left pans; "
                         "middle pans, right dollies, scroll zooms to cursor",
                         ToolbarGroups::Select,
                         [this] { setActiveTool(kCameraTool); },
                         [this] { return cameraToolActive(); }});

    if (m_toolbarGizmoTools) {
        registerToolbarItem({"ofkitty.gizmo_translate",
                             ICON_FA_ARROWS_ALT,
                             "Translate (W)",
                             ToolbarGroups::Gizmo,
                             [this] { m_gizmoOp = GizmoOperation::Translate; },
                             [this] { return m_gizmoOp == GizmoOperation::Translate; }});
        registerToolbarItem({"ofkitty.gizmo_rotate",
                             ICON_FA_SYNC_ALT,
                             "Rotate (E)",
                             ToolbarGroups::Gizmo,
                             [this] { m_gizmoOp = GizmoOperation::Rotate; },
                             [this] { return m_gizmoOp == GizmoOperation::Rotate; }});
        registerToolbarItem({"ofkitty.gizmo_scale",
                             ICON_FA_EXPAND_ALT,
                             "Scale (R)",
                             ToolbarGroups::Gizmo,
                             [this] { m_gizmoOp = GizmoOperation::Scale; },
                             [this] { return m_gizmoOp == GizmoOperation::Scale; }});
        registerToolbarItem({"ofkitty.gizmo_universal",
                             ICON_FA_CROSSHAIRS,
                             "Universal",
                             ToolbarGroups::Gizmo,
                             [this] { m_gizmoOp = GizmoOperation::Universal; },
                             [this] { return m_gizmoOp == GizmoOperation::Universal; }});
        registerToolbarItem({"ofkitty.gizmo_world",
                             ICON_FA_GLOBE,
                             "World space",
                             "gizmo_mode",
                             [this] { m_gizmoMode = GizmoMode::World; },
                             [this] { return m_gizmoMode == GizmoMode::World; }});
        registerToolbarItem({"ofkitty.gizmo_local",
                             ICON_FA_CUBE,
                             "Local space",
                             "gizmo_mode",
                             [this] { m_gizmoMode = GizmoMode::Local; },
                             [this] { return m_gizmoMode == GizmoMode::Local; }});
    }

    // Always registered (hidden by default) so setWindowVisible("Toolbar", true)
    // works and the shipped Select tool has a home. But it's only listed in
    // View > Windows when the app opted in (auto-register on, or
    // enableBuiltInWindow("Toolbar")): a window you never opted into shouldn't
    // appear in the menu. Same pattern as Preferences (menuGroup left empty).
    registerWindow(makeViewWindow(
        "Toolbar",
        [this](bool& visible) { drawToolbarWindow(visible); },
        {.menuGroup = wantWindow("Toolbar", "ofxkit.window.toolbar") ? "View" : "",
         .visible   = false,
         .id        = "ofxkit.window.toolbar"}));

    if (wantWindow("Scene", "ofxkit.window.scene")) {
        registerWindow(makeViewWindow(
            "Scene",
            [this](bool& visible) { drawSceneWindow(visible); },
            {.id = "ofxkit.window.scene"}));
    }

    if (wantWindow("Properties", "ofxkit.window.properties")) {
        registerWindow(makeViewWindow(
            "Properties",
            [this](bool& visible) { drawPropertiesWindow(visible); },
            {.id = "ofxkit.window.properties"}));
    }

    if (wantWindow("Shortcuts", "ofxkit.window.shortcuts")) {
        registerWindow(makeViewWindow(
            "Shortcuts",
            [this](bool& visible) { drawShortcutsWindow(visible); },
            {.visible = false, .id = "ofxkit.window.shortcuts"}));
    }

    if (wantWindow("Debug", "ofxkit.window.debug")) {
        registerWindow(makeViewWindow(
            "Debug",
            [this](bool& visible) { drawDebugWindow(visible); },
            {.visible = false, .editModeOnly = false, .id = "ofxkit.window.debug"}));
    }

    // Always registered (hidden by default): the app menu always shows a
    // "Preferences..." item, which would otherwise silently do nothing when
    // the window was never opted in.
    registerWindow(makeViewWindow(
        "Preferences",
        [this](bool& visible) { drawPreferencesWindow(visible); },
        {.menuGroup    = "",
         .visible      = false,
         .editModeOnly = false,
         .id           = "ofxkit.window.preferences"}));

    m_builtInWindowsRegistered = true;
}

void Runtime::drawSceneWindow(bool& visible)
{
    auto& reg = registry();

    // FirstUseEver (not Once): only seed pos/size when there's no saved imgui.ini
    // entry. ImGuiCond_Once fires once per session regardless of the ini, so it
    // would re-assert this floating pos/size every launch and override the docked
    // position restored from disk — making Scene the one window that won't stick.
    ImGui::SetNextWindowPos(ImVec2(10, 40), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(280, 500), ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("Scene###ofxkit.window.scene", &visible)) {
        ImGui::End();
        return;
    }

    int total = static_cast<int>(reg.storage<entt::entity>().free_list());
    ImGui::TextDisabled("%d entities", total);
    ImGui::Separator();
    ImGui::Spacing();

    for (auto [e, rel] : reg.view<ecs::Relationship>().each())
        if (rel.parent == entt::null)
            drawEntityNode(reg, e);

    for (auto [e, nc] : reg.view<ecs::named_entity>().each())
        if (!reg.all_of<ecs::Relationship>(e))
            drawEntityNode(reg, e);

    for (auto [e, _] : reg.view<ecs::selectable_component>().each()) {
        if (reg.all_of<ecs::Relationship>(e) || reg.all_of<ecs::named_entity>(e))
            continue;
        if (!Runtime::instance().entityTreeLabel(reg, e).empty())
            drawEntityNode(reg, e);
    }

    for (auto [e, _] : reg.view<ecs::swatch_library_component>().each()) {
        if (reg.all_of<ecs::Relationship>(e) || reg.all_of<ecs::named_entity>(e))
            continue;
        drawSwatchLibraryNode(reg, e);
    }

    ImGui::End();
}

void Runtime::drawPropertiesWindow(bool& visible)
{
    auto& reg = registry();

    if (ImGui::Begin("Properties###ofxkit.window.properties", &visible)) {
        const bool hasEntity =
            m_selected != entt::null && reg.valid(m_selected);

        if (m_propertiesSupplement) {
            m_propertiesSupplement();
            if (hasEntity) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }
        }

        if (hasEntity) {
            if (!m_subSel.empty() && m_subSel.entity == m_selected
                && hasPointInspector(m_subSel.kind))
            {
                if (drawPointInspector(reg, m_subSel)) {
                    if (m_onEntityInspectorChanged)
                        m_onEntityInspectorChanged(m_selected);
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            if (inspector::inspectEntity(reg, m_selected)) {
                if (m_onEntityInspectorChanged)
                    m_onEntityInspectorChanged(m_selected);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("+ Add Component", {-1.f, 0.f}))
                ImGui::OpenPopup("##addComponentPopup");

            if (ImGui::BeginPopup("##addComponentPopup")) {
                ImGui::TextDisabled("── Add Component ──");
                ImGui::Separator();

                std::string lastCat;
                for (const auto& desc : ecs::componentMenuEntries()) {
                    if (desc.category != lastCat) {
                        if (!lastCat.empty())
                            ImGui::Separator();
                        ImGui::TextDisabled("%s", desc.category.c_str());
                        lastCat = desc.category;
                    }

                    bool alreadyHas = desc.has && desc.has(reg, m_selected);
                    if (alreadyHas) {
                        ImGui::PushStyleColor(ImGuiCol_Text,
                                              ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                        ImGui::MenuItem(("  " + desc.name).c_str(), nullptr, false, false);
                        ImGui::PopStyleColor();
                    } else {
                        if (ImGui::MenuItem(("  " + desc.name).c_str())) {
                            if (desc.add)
                                desc.add(reg, m_selected);
                        }
                    }
                    if (!desc.description.empty() && ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", desc.description.c_str());
                }
                ImGui::EndPopup();
            }
        } else if (!m_propertiesSupplement) {
            ImGui::TextDisabled("Select an entity in the Scene window.");
        }
    }
    ImGui::End();
}

void Runtime::drawShortcutsWindow(bool& visible)
{
    ImGui::SetNextWindowPos(ImVec2(10, 550), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Shortcuts###ofxkit.window.shortcuts", &visible)) {
        ImGui::TextWrapped("Named shortcuts can be remapped below; changes are saved to %s",
                           ShortcutManager::defaultBindingsPath().c_str());
        ImGui::Spacing();

        if (ImGui::BeginTable("shortcut_rows", 3, ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Binding", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 90.f);
            ImGui::TableHeadersRow();

            for (const auto& s : m_shortcuts.all()) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(s.description.c_str());
                ImGui::TableSetColumnIndex(1);
                const bool capturing =
                    m_shortcuts.isCapturing() && m_shortcuts.captureActionId() == s.actionId;
                if (capturing) {
                    ImGui::TextColored(ImVec4(1.f, 0.85f, 0.2f, 1.f),
                                       "Press new shortcut... (Esc cancel)");
                } else {
                    ImGui::TextUnformatted(
                        ShortcutManager::formatBindingLabel(s.key, s.modifiers).c_str());
                }
                ImGui::TableSetColumnIndex(2);
                if (!s.actionId.empty()) {
                    ImGui::PushID(s.actionId.c_str());
                    if (capturing) {
                        if (ImGui::Button("Cancel"))
                            m_shortcuts.cancelCapture();
                    } else if (ImGui::Button("Change...")) {
                        m_shortcuts.beginCapture(s.actionId);
                    }
                    ImGui::PopID();
                } else {
                    ImGui::TextDisabled("—");
                }
            }
            ImGui::EndTable();
        }

        if (!m_shortcuts.lastCaptureError().empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.f, 0.35f, 0.35f, 1.f), "%s",
                               m_shortcuts.lastCaptureError().c_str());
        }

        ImGui::Spacing();
        if (ImGui::Button("Save bindings now"))
            m_shortcuts.saveBindingsToFile(ShortcutManager::defaultBindingsPath());
        ImGui::SameLine();
        if (ImGui::Button("Reload from disk"))
            m_shortcuts.loadBindingsFromFile(ShortcutManager::defaultBindingsPath());
    }
    ImGui::End();
}

void Runtime::drawDebugWindow(bool& visible)
{
    ImGui::SetNextWindowPos(ImVec2(10, 600), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Debug###ofxkit.window.debug", &visible)) {
        auto& reg = registry();

        ImGui::SeparatorText("Frame");
        ImGui::Text("FPS:        %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Frame time: %.2f ms", 1000.f / std::max(1.f, ImGui::GetIO().Framerate));

        ImGui::SeparatorText("Editor");
        ImGui::Text("Edit mode:  %s", m_editMode ? "on" : "off");
        ImGui::Text("Active tool: %s",
                    m_activeTool.empty() ? "(none)" : m_activeTool.c_str());

        int total = static_cast<int>(reg.storage<entt::entity>().free_list());
        int selCount = 0;
        for (auto [e, s] : reg.view<ecs::selectable_component>().each())
            if (s.selected) ++selCount;
        ImGui::Text("Entities:   %d", total);
        ImGui::Text("Selected:   %d", selCount);

        if (m_mainView2D) {
            ImGui::SeparatorText("MainView2D");
            const ImVec2 m = ImGui::GetMousePos();
            ImGuiViewport* vp = ImGui::GetMainViewport();
            const glm::vec2 c = m_mainView2D->view2D.toContent(
                m.x - vp->Pos.x, m.y - vp->Pos.y);
            ImGui::Text("Zoom:    %.3f", m_mainView2D->view2D.zoom_);
            ImGui::Text("Mouse:   %.1f, %.1f %s", c.x, c.y,
                        m_mainView2D->contentUnit.c_str());
            ImGui::Checkbox("Input-gating HUD overlay", &m_debugMainView2D);
        }

        ImGui::SeparatorText("Systems");
        ensureSystemsSorted();
        if (m_systems.empty()) {
            ImGui::TextDisabled("(none registered)");
        } else {
            ImGui::TextDisabled("priority | update | draw phase");
            for (auto& entry : m_systems) {
                if (!entry.ptr)
                    continue;
                ImGui::PushID(entry.ptr);
                bool enabled = entry.ptr->isEnabled();
                if (ImGui::Checkbox(entry.ptr->getName(), &enabled))
                    entry.ptr->setEnabled(enabled);
                ImGui::SameLine();
                ImGui::TextDisabled("%d  %s  %s",
                                    entry.opts.priority,
                                    entry.opts.update ? "upd" : "—",
                                    entry.opts.drawPhase.empty()
                                        ? "—"
                                        : entry.opts.drawPhase.c_str());
                ImGui::PopID();
            }
        }
    }
    ImGui::End();
}

} // namespace ofkitty
