#include "ofMain.h"
#include "ofApp.h"

int main() {
    ofGLWindowSettings settings;
    settings.setSize(1280, 720);
    settings.windowMode = OF_WINDOW;
    settings.title      = "Point Picker (ofxKit)";
    auto window = ofCreateWindow(settings);

    auto app = std::make_shared<ofApp>();
    ofkitty::runtime().setAppName("Point Picker");
    ofkitty::Runtime::attach(window, app, app->registry());

    ofRunApp(window, std::move(app));
    ofRunMainLoop();
}
