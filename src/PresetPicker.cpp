#include "PresetPicker.h"

#include "IconsFontAwesome5.h"

#include <algorithm>

namespace ofkitty {

void PresetLibrary::clear()
{
    builtins_.clear();
    user_.clear();
    userPath_.clear();
    saveName_[0] = '\0';
    selectedLabel_.clear();
}

void PresetLibrary::addBuiltin(std::string label, ofJson data)
{
    builtins_.push_back({ std::move(label), std::move(data) });
}

void PresetLibrary::loadUserFromDataPath(const std::string& relativePath)
{
    userPath_ = relativePath;
    user_.clear();

    const std::string path = ofToDataPath(relativePath, true);
    if (!ofFile::doesFileExist(path)) return;

    const ofJson j = ofLoadJson(path);
    if (j.is_null()) return;

    const ofJson& arr = j.contains("presets") ? j["presets"] : j;
    if (!arr.is_array()) return;

    for (const auto& item : arr) {
        if (!item.is_object()) continue;
        if (!item.contains("label") || !item.contains("data")) continue;
        PresetEntry e;
        e.label = item["label"].get<std::string>();
        e.data  = item["data"];
        if (!e.label.empty()) user_.push_back(std::move(e));
    }
}

void PresetLibrary::saveUserPresets() const
{
    if (userPath_.empty()) return;

    ofJson root;
    ofJson arr = ofJson::array();
    for (const auto& e : user_) {
        arr.push_back({ { "label", e.label }, { "data", e.data } });
    }
    root["presets"] = arr;

    const std::string path = ofToDataPath(userPath_, true);
    ofSavePrettyJson(path, root);
}

std::vector<PresetEntry> PresetLibrary::allPresets() const
{
    std::vector<PresetEntry> out;
    out.reserve(builtins_.size() + user_.size());
    out.insert(out.end(), builtins_.begin(), builtins_.end());
    out.insert(out.end(), user_.begin(), user_.end());
    return out;
}

int PresetLibrary::findMatchingIndex(
    const ofJson& current,
    const std::function<bool(const ofJson&, const ofJson&)>& equals) const
{
    const auto all = allPresets();
    for (int i = 0; i < (int)all.size(); ++i) {
        if (equals(current, all[(size_t)i].data)) return i;
    }
    return -1;
}

bool PresetLibrary::drawPicker(const char* id,
                               std::function<ofJson()> getCurrent,
                               std::function<void(const ofJson&)> apply,
                               std::function<bool(const ofJson&, const ofJson&)> equals)
{
    const ofJson current = getCurrent();
    const auto   all     = allPresets();

    // Resolve the active selection: an explicit prior selection wins; otherwise
    // fall back to matching current values against a preset (auto-detect).
    int selIndex = -1;
    if (!selectedLabel_.empty()) {
        for (int i = 0; i < (int)all.size(); ++i)
            if (all[(size_t)i].label == selectedLabel_) { selIndex = i; break; }
    }
    if (selIndex < 0) {
        selIndex = findMatchingIndex(current, equals);
        selectedLabel_ = (selIndex >= 0) ? all[(size_t)selIndex].label : std::string();
    }

    const bool hasSelection = (selIndex >= 0);
    const bool dirty        = hasSelection && !equals(current, all[(size_t)selIndex].data);
    // Built-ins are listed first; anything past them is an overwritable user preset.
    const int  userSel      = (hasSelection && selIndex >= (int)builtins_.size())
                            ? selIndex - (int)builtins_.size() : -1;

    bool selectionChanged = false;

    ImGui::PushID(id);

    // ── selector ────────────────────────────────────────────────────────────
    std::string header = hasSelection
        ? all[(size_t)selIndex].label + (dirty ? " *" : "")
        : std::string("Custom");

    ImGui::SetNextItemWidth(-1.f);
    if (ImGui::BeginCombo("##preset", header.c_str())) {
        for (int i = 0; i < (int)all.size(); ++i) {
            const bool selected = (i == selIndex);
            if (ImGui::Selectable(all[(size_t)i].label.c_str(), selected)) {
                apply(all[(size_t)i].data);
                selectedLabel_   = all[(size_t)i].label;
                selectionChanged = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        // Detach from any preset (start a fresh unnamed set of values).
        if (ImGui::Selectable("Custom…", !hasSelection))
            selectedLabel_.clear();
        ImGui::EndCombo();
    }

    // ── overwrite / revert (only meaningful once values diverge) ─────────────
    if (dirty && hasSelection) {
        if (userSel >= 0) {
            if (ImGui::SmallButton(ICON_FA_SAVE " Save")) {
                user_[(size_t)userSel].data = current; // overwrite in place — no duplicate
                saveUserPresets();
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Overwrite \"%s\" with the current values.",
                                  all[(size_t)selIndex].label.c_str());
        } else {
            ImGui::TextDisabled("built-in");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Built-in presets can't be overwritten — use Save As.");
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Revert")) {
            apply(all[(size_t)selIndex].data);
            selectionChanged = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(modified)");
    }

    // ── save as (new name, or overwrite an existing user preset by name) ─────
    if (dirty || !hasSelection) {
        const float btnW = ImGui::CalcTextSize("Save As").x
                         + ImGui::GetStyle().FramePadding.x * 2.f;
        ImGui::SetNextItemWidth(-(btnW + ImGui::GetStyle().ItemSpacing.x + 4.f));
        ImGui::InputTextWithHint("##preset_name", "New preset name",
                                 saveName_, sizeof(saveName_));
        ImGui::SameLine();
        const bool canSave = saveName_[0] != '\0';
        if (!canSave) ImGui::BeginDisabled();
        if (ImGui::Button("Save As")) {
            const std::string name = saveName_;
            int existing = -1;
            for (int i = 0; i < (int)user_.size(); ++i)
                if (user_[(size_t)i].label == name) { existing = i; break; }
            if (existing >= 0)
                user_[(size_t)existing].data = current; // replace, don't duplicate
            else
                user_.push_back({ name, current });
            saveUserPresets();
            selectedLabel_ = name;
            saveName_[0]   = '\0';
        }
        if (!canSave) ImGui::EndDisabled();
    }

    ImGui::PopID();
    return selectionChanged;
}

} // namespace ofkitty
