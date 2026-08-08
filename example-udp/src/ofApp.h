#pragma once

#include "ofMain.h"
#include "ofxKit.h"
#include "UdpRemoteBus.h"

// ofApp — remote entity control over JSON/UDP inside an ofxKit runtime.
//
// Runtime overlay (CTRL+E / TAB):
//   - Preferences → UDP Remote (ports / broadcast host / hz)
//   - Status bar item (listen + broadcast endpoints)
//   - Remote menu (restart bus / send snapshot / save state)
//
// Drag the circle when not in edit mode. JSON datagrams to :9001 control
// the same entities; state deltas broadcast on :9002.

class ofApp : public ofBaseApp {
public:
    void setup()   override;
    void update()  override;
    void draw()    override;
    void exit()    override;
    void mouseDragged(int x, int y, int button) override;
    void mouseReleased(int x, int y, int button) override;

private:
    static constexpr const char* kStateFile = "udp_remote_state.json";

    UdpRemoteBus bus_;
    ofkitty::MainView2D* view_ { nullptr };

    bool busRunning_ { false };
    bool dragging_   { false };
    std::string dragId_ { "remote_0" };

    void startBus();
    void stopBus();
    void syncBusFromFile();
    void registerRuntimeIntegration();
    void drawRemoteMenuGroup();
    void drawUdpPreferencePage();
    void drawUdpStatusItem();
};
