#pragma once

#include <functional>
#include <string>

namespace ofkitty {

// Status bar item descriptor — render in Runtime_statusbar.cpp.
struct StatusItem {
    std::string           id;          // unique id (e.g. "ofxkit.status.fps")
    std::string           group;       // separator clustering label
    bool                  visible {true};
    std::function<void()> draw;        // called inside the status bar
};

} // namespace ofkitty
