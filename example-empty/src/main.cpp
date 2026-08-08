#include "ofMain.h"
#include "ofApp.h"

int main() {
    ofGLFWWindowSettings settings;
    settings.setSize(1024, 768);
    settings.windowMode = OF_WINDOW;
    settings.resizable  = true;
    settings.title      = "example-empty";
    auto window = ofCreateWindow(settings);

    auto app = std::make_shared<ofApp>();

    ofkitty::Runtime::attach(window, app);

    ofRunApp(window, std::move(app));
    ofRunMainLoop();
}
