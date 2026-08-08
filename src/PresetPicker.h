#pragma once

#include "ofMain.h"
#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

namespace ofkitty {

/// One named preset stored as arbitrary JSON (compared/applied by caller).
struct PresetEntry {
    std::string label;
    ofJson      data;
};

/// Built-in + user preset library with ImGui combo and save-as workflow.
///
/// When current values match no preset the combo shows "Custom" and a save row
/// appears so the user can store a new named preset under bin/data/.
class PresetLibrary {
public:
    void clear();
    void addBuiltin(std::string label, ofJson data);

    /// Load/save user presets from a path relative to bin/data/.
    void loadUserFromDataPath(const std::string& relativePath);

    /// Draw preset combo (+ save row when values are custom).
    /// Returns true when the user selected a preset (apply was invoked).
    bool drawPicker(const char* id,
                    std::function<ofJson()> getCurrent,
                    std::function<void(const ofJson&)> apply,
                    std::function<bool(const ofJson&, const ofJson&)> equals);

private:
    void saveUserPresets() const;
    std::vector<PresetEntry> allPresets() const;
    int findMatchingIndex(const ofJson& current,
                          const std::function<bool(const ofJson&, const ofJson&)>& equals) const;

    std::vector<PresetEntry> builtins_;
    std::vector<PresetEntry> user_;
    std::string              userPath_;
    char                     saveName_[64]{};
    /// Label of the preset the user last selected. Kept even when current values
    /// diverge (that is the "modified" state), so Save can overwrite it in place.
    std::string              selectedLabel_;
};

} // namespace ofkitty
