#include "ofMain.h"
#include "ofApp.h"

// example-udp — remote ECS-style entities over JSON/UDP inside ofxKit.
//
// The Runtime injects the Edit-mode overlay (CTRL+E / TAB).
// Drag circles on the main canvas or send JSON datagrams to the listen port.

int main() {
    ofGLFWWindowSettings settings;
    settings.setSize(1280, 800);
    settings.windowMode = OF_WINDOW;
    settings.resizable  = true;
    settings.title      = "ofxKit — UDP Remote";

    auto window = ofCreateWindow(settings);
    auto app    = std::make_shared<ofApp>();

    ofkitty::runtime().setAppName("UDP Remote");

    ofkitty::Runtime::attach(window, app);

    ofRunApp(window, std::move(app));
    ofRunMainLoop();
}
