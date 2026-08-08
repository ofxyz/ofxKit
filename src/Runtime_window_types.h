#pragma once

#include <functional>
#include <string>

namespace ofkitty {

// Dockable Runtime window registration — see Runtime_panels.cpp.
struct RuntimeWindow {
    std::string name;
    std::string menuGroup {"View"};
    bool visible      {true};
    bool editModeOnly {true};  // true = only drawn in Edit mode (default); false = always drawn
    std::function<void(bool& visible)> draw;
    std::string id;   // stable ImGui id, assigned by registerWindow() if empty
};

} // namespace ofkitty
