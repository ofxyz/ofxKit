#pragma once

#include "View2DState.h"
#include "ofEvents.h"

namespace ofkitty {

/// Drives a View2DState from OpenFrameworks mouse events.
///
/// Usage in ofApp:
///
///   void setup() {
///       m_view.contentSize = { paperW, paperH };
///       m_adapter.attach(m_view);
///       ofAddListener(ofEvents().mouseScrolled, this, &ofApp::mouseScrolled);
///       // etc.
///   }
///   void draw() {
///       // Set canvas geometry every frame from the OF window
///       m_view.canvasOrigin = { 0.f, 0.f };
///       m_view.canvasW      = ofGetWidth();
///       m_view.canvasH      = ofGetHeight();
///       m_view.updateDerived();
///       // now m_view.toScreen() / toContent() are valid
///   }
///   void mouseScrolled(ofMouseEventArgs& e) { m_adapter.mouseScrolled(e); }
///   void mouseDragged(ofMouseEventArgs& e)  { m_adapter.mouseDragged(e); }
///   void mouseDoubleClicked(ofMouseEventArgs& e) { m_adapter.mouseDoubleClicked(e); }
///
class View2DMouseAdapter {
public:
    /// Whether middle-mouse-button or Alt+LMB triggers pan.
    bool panOnMiddle = true;
    bool panOnAltLMB = true;

    void attach(View2DState& view);
    void mouseScrolled(ofMouseEventArgs& e);
    void mouseDragged(ofMouseEventArgs& e);
    void mousePressed(ofMouseEventArgs& e);
    void mouseDoubleClicked(ofMouseEventArgs& e);

private:
    View2DState* view_ = nullptr;
    float prevX_ = 0.f;
    float prevY_ = 0.f;
};

} // namespace ofkitty
