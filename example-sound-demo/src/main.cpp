#include "ofMain.h"
#include "ofApp.h"

int main() {
    ofGLFWWindowSettings settings;
    settings.setSize(1280, 800);
    settings.windowMode = OF_WINDOW;
    settings.resizable  = true;
    settings.numSamples = 4;
    settings.title      = "ofxKit — example-sound-demo";
    auto window = ofCreateWindow(settings);

    auto app = std::make_shared<ofApp>();
    ofkitty::runtime().setAppName("example-sound-demo");
    ofkitty::Runtime::attach(window, app, app->registry());
    ofRunApp(window, std::move(app));
    ofRunMainLoop();
}
