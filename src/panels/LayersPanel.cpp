#include "LayersPanel.h"
#include "layer_helpers.h"
#include "layer_undo.h"
#include "ReorderDragDrop.h"
#include "Runtime.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "ImFonts.h"
#include "IconsFontAwesome5.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <functional>

namespace {

bool isRowSelected(entt::registry& reg, entt::entity e)
{
    return reg.valid(e) && reg.all_of<ecs::selectable_component>(e)
        && reg.get<ecs::selectable_component>(e).selected;
}

bool hasSelectedContent(entt::registry& reg, entt::entity layer)
{
    if (!reg.valid(layer) || !reg.all_of<ecs::Relationship>(layer))
        return false;

    entt::entity child =
        reg.get<ecs::Relationship>(layer).first_child;
    while (child != entt::null) {
        if (!reg.valid(child)
            || !reg.all_of<ecs::Relationship>(child))
            break;
        const entt::entity next =
            reg.get<ecs::Relationship>(child).next_sibling;
        if (reg.all_of<ecs::layer_component>(child)) {
            if (hasSelectedContent(reg, child))
                return true;
        } else if (isRowSelected(reg, child)) {
            return true;
        } else if (hasSelectedContent(reg, child)) {
            return true;
        }
        child = next;
    }
    return false;
}

void selectRow(entt::registry& reg, entt::entity* activeLayer, entt::entity e)
{
    if (!reg.valid(e)) return;

    auto& rt = ofkitty::runtime();
    const ImGuiIO& io = ImGui::GetIO();
    const bool additive = io.KeyShift;

    // Layer click: set the active draw/parent layer. Do NOT multi-select every
    // path on it — that binds Pen/Pencil to those entities, so the next stroke
    // is absorbed into the last path instead of creating a new path_component
    // on the layer. Alt+click keeps the old "select all contents" behaviour.
    if (reg.all_of<ecs::layer_component>(e)) {
        if (activeLayer)
            *activeLayer = e;

        if (!io.KeyAlt) {
            if (!additive)
                rt.clearSelection();
            return;
        }

        std::vector<entt::entity> contents;
        contents.reserve(32);
        if (reg.all_of<ecs::Relationship>(e)) {
            std::function<void(entt::entity)> walk = [&](entt::entity node) {
                if (!reg.valid(node) || !reg.all_of<ecs::Relationship>(node))
                    return;
                entt::entity child = reg.get<ecs::Relationship>(node).first_child;
                while (child != entt::null) {
                    if (reg.all_of<ecs::layer_component>(child)) {
                        walk(child); // nested layer — gather its contents only
                    } else {
                        contents.push_back(child);
                        walk(child);
                    }
                    child = reg.get<ecs::Relationship>(child).next_sibling;
                }
            };
            walk(e);
        }

        if (contents.empty()) {
            if (additive)
                rt.selectToggle(e);
            else
                rt.select(e);
            return;
        }

        if (!additive) {
            rt.select(contents.front());
            for (size_t i = 1; i < contents.size(); ++i)
                rt.selectAdd(contents[i]);
        } else {
            for (entt::entity c : contents)
                rt.selectAdd(c);
        }
        return;
    }

    if (additive)
        rt.selectToggle(e);
    else
        rt.select(e);
}

void activateLayer(entt::registry& reg, entt::entity* activeLayer, entt::entity e)
{
    selectRow(reg, activeLayer, e);
}

} // namespace

namespace ofkitty {

// ============================================================================
// Default reparent (Relationship surgery only — no flat-cache rebuild)
// ============================================================================

void LayersPanel::defaultReparent(entt::entity child,
                                  entt::entity newParent,
                                  entt::entity insertBefore)
{
    if (!reg_) return;
    ecs::reparent(*reg_, child, newParent, insertBefore);
}

void LayersPanel::reparentWithUndo(entt::entity child,
                                   entt::entity newParent,
                                   entt::entity insertBefore,
                                   const char* label)
{
    if (!reg_) return;
    auto& reg = *reg_;

    RelationshipSnapshot before;
    if (undoEnabled_)
        before = captureRelationships(reg);

    if (onReparent_)
        onReparent_(child, newParent, insertBefore);
    else
        defaultReparent(child, newParent, insertBefore);

    if (undoEnabled_)
        pushRelationshipUndo(reg, label, std::move(before), captureRelationships(reg));
}

// ============================================================================
// Helpers
// ============================================================================

entt::entity LayersPanel::findFirstRoot() const
{
    if (!reg_) return entt::null;
    return ecs::findFirstLayerRoot(*reg_);
}

void LayersPanel::setup(entt::registry* reg, entt::entity* activeLayer)
{
    reg_         = reg;
    activeLayer_ = activeLayer;
}

void LayersPanel::setOnAddLayer(std::function<void()> cb)
    { onAdd_ = std::move(cb); }

void LayersPanel::setOnRemoveLayer(std::function<void(entt::entity)> cb)
    { onRemove_ = std::move(cb); }

void LayersPanel::setOnClearAll(std::function<void()> cb)
    { onClearAll_ = std::move(cb); }

void LayersPanel::setOnReparent(
    std::function<void(entt::entity, entt::entity, entt::entity)> cb)
    { onReparent_ = std::move(cb); }

void LayersPanel::setOnLayerChanged(std::function<void()> cb)
    { onChanged_ = std::move(cb); }

void LayersPanel::setGetBadge(std::function<std::string(entt::entity)> cb)
    { getBadge_ = std::move(cb); }

void LayersPanel::setDrawContextMenu(std::function<void(entt::entity)> cb)
    { drawContextMenu_ = std::move(cb); }

void LayersPanel::setDrawPanelContextMenu(std::function<void()> cb)
    { drawPanelContextMenu_ = std::move(cb); }

void LayersPanel::setOnResourceDrop(std::function<void(entt::entity, entt::entity)> cb)
    { onResourceDrop_ = std::move(cb); }

// ============================================================================
// Row draw helper
// ============================================================================

void LayersPanel::drawLayerRow(entt::entity e, int depth, float totalW,
                               bool showToggleCol)
{
    if (!reg_->valid(e)) return;

    auto& reg = *reg_;
    auto& lc  = reg.get<ecs::layer_component>(e);
    auto& rel = reg.get<ecs::Relationship>(e);
    const bool hasChildren = rel.first_child != entt::null;
    const uint32_t eKey    = entt::to_integral(e);

    ImGui::PushID((int)eKey);

    const ImVec2 rowScreenPos = ImGui::GetCursorScreenPos();
    const float  rowH         = ImGui::GetFrameHeight();
    const entt::entity runtimeSel = ofkitty::runtime().selected();
    const bool         selected    = isRowSelected(reg, e)
        || hasSelectedContent(reg, e)
        || (activeLayer_ && *activeLayer_ == e)
        || (runtimeSel == entt::null && activeLayer_ && e == *activeLayer_);

    // Selection highlight
    if (selected) {
        ImGui::GetWindowDrawList()->AddRectFilled(
            rowScreenPos,
            ImVec2(rowScreenPos.x + totalW, rowScreenPos.y + rowH),
            ImGui::GetColorU32(ImGuiCol_Header));
    }

    // Depth indent
    const float indentW = 14.f;
    if (depth > 0) ImGui::Indent(depth * indentW);

    // Collapse / expand toggle (or alignment spacer for leaves) —
    // only rendered when the tree actually has hierarchy.
    if (showToggleCol) {
        if (hasChildren) {
            // Missing key → collapsed (layers start closed; user expands to look in).
            const auto it = collapsed_.find(eKey);
            const bool collapsed = (it == collapsed_.end()) ? true : it->second;
            if (ImFonts::IconButtonGhost(
                    collapsed ? ICON_FA_CARET_RIGHT : ICON_FA_CARET_DOWN, "##tog"))
                collapsed_[eKey] = !collapsed;
        } else {
            // Non-interactive spacer to keep eye/lock/swatch aligned with toggled rows
            ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
        }
        ImGui::SameLine();
    }

    // Eye
    if (ImFonts::IconButtonGhost(
            lc.visible ? ICON_FA_EYE : ICON_FA_EYE_SLASH, "##eye")) {
        const bool before = lc.visible;
        lc.visible = !lc.visible;
        if (undoEnabled_) {
            runtime().undoStack().pushSnapshot(
                "Layer visibility", before, lc.visible,
                [e, &reg](bool v) { reg.get<ecs::layer_component>(e).visible = v; });
        }
        if (onChanged_) onChanged_();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(lc.visible ? "Hide layer" : "Show layer");
    ImGui::SameLine();

    // Lock
    if (ImFonts::IconButtonGhost(
            lc.locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, "##lock")) {
        const bool before = lc.locked;
        lc.locked = !lc.locked;
        if (undoEnabled_) {
            runtime().undoStack().pushSnapshot(
                "Layer lock", before, lc.locked,
                [e, &reg](bool v) { reg.get<ecs::layer_component>(e).locked = v; });
        }
        if (onChanged_) onChanged_();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(lc.locked ? "Unlock layer" : "Lock layer");
    ImGui::SameLine();

    // Colour swatch
    {
        const float swSz = ImGui::GetFrameHeight();
        ImVec4 col(lc.color.r / 255.f, lc.color.g / 255.f,
                   lc.color.b / 255.f, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Button,        col);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  col);
        if (ImGui::Button("##sw", ImVec2(swSz, swSz)))
            ImGui::OpenPopup("##colpop");
        ImGui::PopStyleColor(3);

        if (ImGui::BeginPopup("##colpop")) {
            float c[3] = { col.x, col.y, col.z };
            if (ImGui::ColorPicker3("##cp", c)) {
                const ofColor before = lc.color;
                lc.color.r = (unsigned char)(c[0] * 255.f);
                lc.color.g = (unsigned char)(c[1] * 255.f);
                lc.color.b = (unsigned char)(c[2] * 255.f);
                if (undoEnabled_) {
                    runtime().undoStack().pushSnapshot(
                        "Layer colour", before, lc.color,
                        [e, &reg](ofColor col) {
                            reg.get<ecs::layer_component>(e).color = col;
                        });
                }
                if (onChanged_) onChanged_();
            }
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine();

    const float nameX  = ImGui::GetCursorPosX();
    const float rightX = ImGui::GetContentRegionMax().x;

    // Badge
    std::string badgeStr;
    if (getBadge_) badgeStr = getBadge_(e);
    const float badgeW = badgeStr.empty()
        ? 0.f
        : ImGui::CalcTextSize(badgeStr.c_str()).x
          + ImGui::GetStyle().ItemSpacing.x;

    // Transparent selectable — covers the full name area for click + DnD.
    // Pass selected=false to suppress Selectable's own background draw;
    // our manual AddRectFilled above is the sole selection visual.
    // AllowDoubleClick lets us detect rename in the same callback.
    const float selectW = rightX - nameX;
    if (ImGui::Selectable("##sel", false,
            ImGuiSelectableFlags_AllowOverlap
            | ImGuiSelectableFlags_AllowDoubleClick,
            ImVec2(selectW, 0))) {
        if (ImGui::IsMouseDoubleClicked(0)) {
            renaming_          = e;
            justStartedRename_ = true;
            std::strncpy(renameBuf_, lc.name.c_str(), sizeof(renameBuf_) - 1);
            renameBuf_[sizeof(renameBuf_) - 1] = '\0';
        } else {
            activateLayer(reg, activeLayer_, e);
        }
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Double-click to rename");

    // 3-zone DnD (layer reorder)
    {
        auto r = ReorderDragDropRow("OFKIT_LAYER", e, lc.name.c_str(),
                                    rowScreenPos.y, rowScreenPos.y + rowH);
        if (r.accepted && r.dragged != r.target) {
            entt::entity tgtParent = reg.get<ecs::Relationship>(r.target).parent;
            entt::entity insertBefore = entt::null;

            // List is front-to-back: UI "Before" (above) = later in sibling chain.
            switch (r.zone) {
            case DropZone::Before:
                insertBefore = reg.get<ecs::Relationship>(r.target).next_sibling;
                break;
            case DropZone::After:
                insertBefore = r.target;
                break;
            case DropZone::Into:
                tgtParent    = r.target;
                insertBefore = entt::null;
                break;
            }

            reparentWithUndo(r.dragged, tgtParent, insertBefore, "Reorder layer");

            if (onChanged_) onChanged_();
        }
        if (onResourceDrop_ && r.resourceDropped != entt::null) {
            onResourceDrop_(e, r.resourceDropped);
            if (onChanged_) onChanged_();
        }
    }

    // Name / rename
    ImGui::SameLine(nameX);
    const float maxNameW = selectW - badgeW - ImGui::GetStyle().ItemSpacing.x;

    if (renaming_ == e) {
        ImGui::SetNextItemWidth(maxNameW > 40.f ? maxNameW : 40.f);
        if (justStartedRename_) {
            ImGui::SetKeyboardFocusHere();
            justStartedRename_ = false;
            renameGrace_ = 3;
        }
        if (ImGui::InputText("##rename", renameBuf_, sizeof(renameBuf_),
                ImGuiInputTextFlags_EnterReturnsTrue
                | ImGuiInputTextFlags_AutoSelectAll)) {
            if (renameBuf_[0] != '\0') {
                const std::string before = lc.name;
                lc.name = renameBuf_;
                if (undoEnabled_) {
                    runtime().undoStack().pushSnapshot(
                        "Rename layer", before, lc.name,
                        [e, &reg](const std::string& name) {
                            reg.get<ecs::layer_component>(e).name = name;
                        });
                }
            }
            renaming_    = entt::null;
            renameGrace_ = 0;
            if (onChanged_) onChanged_();
        }
        if (renameGrace_ > 0) {
            renameGrace_--;
        } else if (!ImGui::IsItemActive() && !ImGui::IsItemFocused()) {
            renaming_ = entt::null;
        }
    } else {
        if (!lc.visible)
            ImGui::PushStyleColor(ImGuiCol_Text,
                ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));

        ImGui::PushClipRect(
            ImVec2(ImGui::GetWindowPos().x + nameX,              rowScreenPos.y),
            ImVec2(ImGui::GetWindowPos().x + rightX - badgeW,    rowScreenPos.y + rowH),
            true);
        ImGui::TextUnformatted(lc.name.c_str());
        ImGui::PopClipRect();

        if (!lc.visible) ImGui::PopStyleColor();
    }

    // Badge
    if (!badgeStr.empty()) {
        ImGui::SameLine(rightX - badgeW + ImGui::GetStyle().ItemSpacing.x);
        ImGui::PushStyleColor(ImGuiCol_Text,
            ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(badgeStr.c_str());
        ImGui::PopStyleColor();
    }

    // Per-row context menu
    if (ImGui::BeginPopupContextItem("##ctx")) {
        if (drawContextMenu_) drawContextMenu_(e);
        ImGui::EndPopup();
    }

    if (depth > 0) ImGui::Unindent(depth * indentW);

    ImGui::PopID();
}

void LayersPanel::drawContentRow(entt::entity e, int depth, float totalW,
                                   bool showToggleCol)
{
    if (!reg_->valid(e)) return;

    auto& reg = *reg_;
    const bool effectivelyVisible = ecs::entityEffectivelyVisible(reg, e);
    const std::string displayName = ecs::entityDisplayName(reg, e);
    const uint32_t eKey = entt::to_integral(e);

    ImGui::PushID((int)eKey);

    const ImVec2 rowScreenPos = ImGui::GetCursorScreenPos();
    const float  rowH         = ImGui::GetFrameHeight();
    const bool selected = isRowSelected(reg, e);

    if (selected) {
        ImGui::GetWindowDrawList()->AddRectFilled(
            rowScreenPos,
            ImVec2(rowScreenPos.x + totalW, rowScreenPos.y + rowH),
            ImGui::GetColorU32(ImGuiCol_Header));
    }

    const float indentW = 14.f;
    if (depth > 0) ImGui::Indent(depth * indentW);

    if (showToggleCol) {
        ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
        ImGui::SameLine();
    }

  const float nameX = ImGui::GetCursorPosX();
    const float rightX = ImGui::GetContentRegionMax().x;
    const float selectW = rightX - nameX;

    if (ImGui::Selectable("##sel", false,
            ImGuiSelectableFlags_AllowOverlap
            | ImGuiSelectableFlags_AllowDoubleClick,
            ImVec2(selectW, 0))) {
        if (ImGui::IsMouseDoubleClicked(0)) {
            renaming_          = e;
            justStartedRename_ = true;
            std::strncpy(renameBuf_, displayName.c_str(), sizeof(renameBuf_) - 1);
            renameBuf_[sizeof(renameBuf_) - 1] = '\0';
        } else {
            selectRow(reg, activeLayer_, e);
        }
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click to select; Shift-click to add/remove from selection");

    {
        auto r = ReorderDragDropRow("OFKIT_LAYER", e, displayName.c_str(),
                                    rowScreenPos.y, rowScreenPos.y + rowH);
        if (r.accepted && r.dragged != r.target) {
            entt::entity tgtParent = reg.get<ecs::Relationship>(r.target).parent;
            entt::entity insertBefore = entt::null;

            // List is front-to-back: UI "Before" (above) = later in sibling chain.
            switch (r.zone) {
            case DropZone::Before:
                insertBefore = reg.get<ecs::Relationship>(r.target).next_sibling;
                break;
            case DropZone::After:
                insertBefore = r.target;
                break;
            case DropZone::Into:
                tgtParent    = r.target;
                insertBefore = entt::null;
                break;
            }

            reparentWithUndo(r.dragged, tgtParent, insertBefore, "Reorder layer");

            if (onChanged_) onChanged_();
        }
    }

    ImGui::SameLine(nameX);
    const float maxNameW = selectW - ImGui::GetStyle().ItemSpacing.x;

    if (renaming_ == e) {
        ImGui::SetNextItemWidth(maxNameW > 40.f ? maxNameW : 40.f);
        if (justStartedRename_) {
            ImGui::SetKeyboardFocusHere();
            justStartedRename_ = false;
            renameGrace_ = 3;
        }
        if (ImGui::InputText("##rename", renameBuf_, sizeof(renameBuf_),
                ImGuiInputTextFlags_EnterReturnsTrue
                | ImGuiInputTextFlags_AutoSelectAll)) {
            if (renameBuf_[0] != '\0') {
                if (reg.all_of<ecs::tag_component>(e)) {
                    auto& tc = reg.get<ecs::tag_component>(e);
                    const std::string before = tc.primary();
                    tc.setPrimary(renameBuf_);
                    if (undoEnabled_) {
                        runtime().undoStack().pushSnapshot(
                            "Rename", before, tc.primary(),
                            [e, &reg](const std::string& name) {
                                reg.get<ecs::tag_component>(e).setPrimary(name);
                            });
                    }
                } else if (reg.all_of<ecs::named_entity>(e)) {
                    const std::string before = reg.get<ecs::named_entity>(e).getName();
                    reg.get<ecs::named_entity>(e).setName(renameBuf_);
                    if (undoEnabled_) {
                        runtime().undoStack().pushSnapshot(
                            "Rename", before, reg.get<ecs::named_entity>(e).getName(),
                            [e, &reg](const std::string& name) {
                                reg.get<ecs::named_entity>(e).setName(name);
                            });
                    }
                }
            }
            renaming_    = entt::null;
            renameGrace_ = 0;
            if (onChanged_) onChanged_();
        }
        if (renameGrace_ > 0) {
            renameGrace_--;
        } else if (!ImGui::IsItemActive() && !ImGui::IsItemFocused()) {
            renaming_ = entt::null;
        }
    } else {
        if (!effectivelyVisible)
            ImGui::PushStyleColor(ImGuiCol_Text,
                ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));

        const float winX = ImGui::GetWindowPos().x;
        ImGui::PushClipRect(
            ImVec2(winX + nameX, rowScreenPos.y),
            ImVec2(winX + rightX, rowScreenPos.y + rowH),
            true);
        ImGui::TextUnformatted(displayName.c_str());
        ImGui::PopClipRect();

        if (!effectivelyVisible) ImGui::PopStyleColor();
    }

    if (ImGui::BeginPopupContextItem("##ctx")) {
        if (drawContextMenu_) drawContextMenu_(e);
        ImGui::EndPopup();
    }

    if (depth > 0) ImGui::Unindent(depth * indentW);

    ImGui::PopID();
}

// ============================================================================
// Draw
// ============================================================================

void LayersPanel::draw(const char* imguiTitle, bool& visible)
{
    if (!reg_ || !activeLayer_) return;
    if (!ImGui::Begin(imguiTitle, &visible)) { ImGui::End(); return; }

    auto& reg = *reg_;

    entt::entity runtimeSel = runtime().selected();
    if (runtimeSel != entt::null && reg.valid(runtimeSel)
        && reg.all_of<ecs::layer_component>(runtimeSel))
        *activeLayer_ = runtimeSel;

    // ---- Toolbar -----------------------------------------------------------
    const size_t totalLayers = reg.storage<ecs::layer_component>().size();
    const bool   canRemove   = totalLayers > 1;

    // Panel lists front-to-back (last sibling at top of list). Up/Down move
    // toward the top/bottom of that list = later/earlier in the sibling chain.
    bool canUp = false, canDown = false;
    if (*activeLayer_ != entt::null && reg.valid(*activeLayer_)
        && reg.all_of<ecs::Relationship>(*activeLayer_))
    {
        auto& ar = reg.get<ecs::Relationship>(*activeLayer_);
        canUp    = ar.next_sibling != entt::null;
        canDown  = ar.prev_sibling != entt::null;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.f, 2.f));

    if (ImGui::Button(ICON_FA_PLUS "##add")) {
        RelationshipSnapshot before;
        if (undoEnabled_ && !onAdd_)
            before = captureRelationships(reg);

        if (onAdd_) onAdd_();
        else {
            ecs::Layer layer = ecs::createLayer(reg);
            activateLayer(reg, activeLayer_, layer.entity());
        }

        if (undoEnabled_ && !onAdd_)
            pushRelationshipUndo(reg, "Add layer", std::move(before), captureRelationships(reg));

        if (onChanged_) onChanged_();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add layer");

    ImGui::SameLine();
    if (!canRemove) ImGui::BeginDisabled();
    if (ImGui::Button(ICON_FA_TRASH_ALT "##remove")) {
        entt::entity target = *activeLayer_;
        if (onRemove_) {
            onRemove_(target);
        } else {
            ecs::destroySubtree(reg, target);
            entt::entity fr = findFirstRoot();
            if (fr != entt::null) *activeLayer_ = fr;
        }
        if (onChanged_) onChanged_();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Remove layer");
    if (!canRemove) ImGui::EndDisabled();

    ImGui::SameLine();
    if (!canUp) ImGui::BeginDisabled();
    if (ImGui::Button(ICON_FA_ARROW_UP "##up")) {
        // Toward top of list = bring forward = later in sibling / draw order.
        entt::entity active = *activeLayer_;
        if (reg.valid(active) && reg.all_of<ecs::Relationship>(active)) {
            auto& ar = reg.get<ecs::Relationship>(active);
            entt::entity next = ar.next_sibling;
            if (next != entt::null) {
                entt::entity insertBefore =
                    reg.get<ecs::Relationship>(next).next_sibling;
                reparentWithUndo(active, ar.parent, insertBefore, "Move layer up");
                if (onChanged_) onChanged_();
            }
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Move up (bring forward)");
    if (!canUp) ImGui::EndDisabled();

    ImGui::SameLine();
    if (!canDown) ImGui::BeginDisabled();
    if (ImGui::Button(ICON_FA_ARROW_DOWN "##down")) {
        // Toward bottom of list = send backward = earlier in sibling / draw order.
        entt::entity active = *activeLayer_;
        if (reg.valid(active) && reg.all_of<ecs::Relationship>(active)) {
            auto& ar = reg.get<ecs::Relationship>(active);
            entt::entity prev = ar.prev_sibling;
            if (prev != entt::null) {
                reparentWithUndo(active, ar.parent, prev, "Move layer down");
                if (onChanged_) onChanged_();
            }
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Move down (send backward)");
    if (!canDown) ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
    ImGui::SameLine();
    if (ImGui::Button("Clear all##layers_clear")) {
        if (onClearAll_) {
            onClearAll_();
        } else {
            std::vector<entt::entity> toDestroy;
            toDestroy.reserve(totalLayers);
            {
                auto view = reg.view<ecs::layer_component>();
                for (auto e : view)
                    toDestroy.push_back(e);
            }
            for (auto e : toDestroy) {
                if (!reg.valid(e)) continue;
                ecs::destroySubtree(reg, e);
            }
            ecs::Layer layer = ecs::createLayer(reg);
            activateLayer(reg, activeLayer_, layer.entity());
        }
        if (onChanged_) onChanged_();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Remove all layers and start with one empty layer");

    ImGui::PopStyleVar();
    ImGui::Separator();

    // ---- Build DFS traversal list (pre-collect so DnD mods take next frame) -
    struct LayerRow { entt::entity e; int depth; };
    std::vector<LayerRow> rows;
    rows.reserve((int)totalLayers);

    // Show the collapse-toggle column only when there is actual hierarchy
    // (at least one entity has children). A flat list skips the column to
    // avoid the empty left margin.
    bool showToggleCol = false;
    {
        for (auto [ent, rel] : reg.view<ecs::Relationship>().each()) {
            if (rel.first_child != entt::null) {
                showToggleCol = true;
                break;
            }
        }
    }

    // Photoshop-style: top of list = front (drawn last). Walk siblings
    // last→first so later draw-order entities appear above earlier ones.
    auto lastSibling = [&reg](entt::entity first) {
        entt::entity cur = first;
        while (cur != entt::null && reg.valid(cur)
               && reg.all_of<ecs::Relationship>(cur)) {
            const entt::entity next =
                reg.get<ecs::Relationship>(cur).next_sibling;
            if (next == entt::null) break;
            cur = next;
        }
        return cur;
    };

    std::function<void(entt::entity, int)> collect = [&](entt::entity e, int d) {
        if (!reg.valid(e)) return;
        rows.push_back({e, d});
        auto& rel = reg.get<ecs::Relationship>(e);
        if (rel.first_child == entt::null)
            return;
        // Missing key → collapsed by default (only expand when the user opens it).
        const uint32_t eKey = entt::to_integral(e);
        const auto it = collapsed_.find(eKey);
        const bool collapsed = (it == collapsed_.end()) ? true : it->second;
        if (collapsed)
            return;
        entt::entity child = lastSibling(rel.first_child);
        while (child != entt::null) {
            collect(child, d + 1);
            child = reg.get<ecs::Relationship>(child).prev_sibling;
        }
    };

    entt::entity firstRoot = findFirstRoot();
    entt::entity root = lastSibling(firstRoot);
    while (root != entt::null) {
        collect(root, 0);
        root = reg.get<ecs::Relationship>(root).prev_sibling;
    }

    // ---- Draw rows (scrollable; toolbar stays fixed above) ------------------
    const float totalW = ImGui::GetContentRegionAvail().x;
    const ImGuiWindowFlags scrollFlags =
        ImGuiWindowFlags_AlwaysVerticalScrollbar;
    if (ImGui::BeginChild("##layerScroll", ImVec2(0.f, 0.f), ImGuiChildFlags_None, scrollFlags)) {
        for (auto& row : rows) {
            if (reg.all_of<ecs::layer_component>(row.e))
                drawLayerRow(row.e, row.depth, totalW, showToggleCol);
            else
                drawContentRow(row.e, row.depth, totalW, showToggleCol);
        }
        if (drawPanelContextMenu_
            && ImGui::BeginPopupContextWindow("##layerPanelCtx", ImGuiPopupFlags_MouseButtonRight)) {
            drawPanelContextMenu_();
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

} // namespace ofkitty
