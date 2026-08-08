#pragma once

#include "ofMain.h"
#include "ofxKit.h"

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void draw() override;

private:
    ofkitty::MainView2D* m_view { nullptr };
};
