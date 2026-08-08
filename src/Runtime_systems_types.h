#pragma once

#include <string>

namespace ofkitty {

/// Built-in named draw phases for Runtime::drawSystems / SystemOptions::drawPhase.
/// Kits may use any string; ofxKit only auto-invokes "gui".
namespace system_phase {
inline constexpr const char* canvas = "canvas"; ///< App calls drawSystems("canvas") inside its view transform
inline constexpr const char* gui    = "gui";    ///< Invoked inside drawOverlay while the ImGui frame is open
}

/// Options for Runtime::registerSystem.
struct SystemOptions {
    int         priority {0};     ///< Lower runs earlier; registration order breaks ties
    bool        update   {true};  ///< Call ISystem::update each frame in Runtime::onUpdate
    std::string drawPhase {};     ///< Empty = no draw; "canvas" / "gui" are built in
};

} // namespace ofkitty
