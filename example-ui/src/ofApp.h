#pragma once

#include "ofMain.h"
#include "ofxKit.h"
#include "ofxEnTTKit_all.h"

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void update() override;
    void draw() override;

private:
    ofkitty::Runtime::MainView2D* m_view { nullptr };
    entt::entity m_lamp   { entt::null }; ///< flag_component target
    entt::entity m_glow   { entt::null }; ///< circle reflecting lamp state
    entt::entity m_button { entt::null }; ///< clickable rectangle
};
