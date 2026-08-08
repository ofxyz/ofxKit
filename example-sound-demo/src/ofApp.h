#pragma once

#include "ofMain.h"
#include "ofxKit.h"
#include "AcidSoundDemo.h"

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void update() override;
    void draw() override;
    void exit() override;

    entt::registry& registry() { return m_registry; }

private:
    void setupPanels();

    entt::registry m_registry;
    sound_demo::AcidSoundDemo m_sound;
    int m_demoCellIndex = 0;
};
