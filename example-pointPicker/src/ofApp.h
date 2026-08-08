#pragma once

#include "ofMain.h"
#include "ofxKit.h"

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void draw() override;

    entt::registry& registry() { return m_registry; }

private:
    entt::registry m_registry;
    ofCamera       m_cam;   // navigation handled by ofxKit's scene-camera controller
    entt::entity   m_bunnyEntity {entt::null};
};
