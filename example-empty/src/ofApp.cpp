#include "ofApp.h"

using namespace ofkitty;

void ofApp::setup() {
    ofSetFrameRate(60);
    ofBackground(18, 18, 24);

    runtime().setDataSubdir("ofKitty");
    runtime().enableBuiltInWindows();

    // A dockable "Debug" window (View > Windows > Debug) shows FPS, entity /
    // selection counts and the canvas mouse position, plus an opt-in toggle for
    // the 2D input-gating HUD overlay — handy while building, off by default.

    m_view = runtime().setMainView2D({ 1000.f, 1000.f }, "px");

    // Author the scene once as ECS entities. ecs::Painter adds the obvious
    // components (render + selectable) for you and parents each shape to the
    // layer, so everything below is selectable in Scene and editable in
    // Properties — no per-frame drawing needed. (The same Painter also places
    // 3D meshes — paint.box(...)/sphere(...) — see example-ofKitty.)
    //
    // Selection works out of the box: in edit mode (CTRL+E / TAB) click any
    // shape on the canvas to select it, or drag a marquee over empty space to
    // rubber-band several (Shift+click toggles, empty click clears). The
    // selected shapes get an outline + handles drawn by ofxKit's standard
    // Select tool - no app code is required.
    //
    // Direct Selection (toolbar, or press A) edits individual anchor points:
    // click the triangle, then drag one of its corner dots. The same tool picks
    // mesh vertices in a 3D scene (see example-pointPicker) — one tool, both
    // contexts. Parametric shapes (rect/circle/ellipse) also show anchors;
    // dragging one promotes the shape to an editable ofPath in place. (Rich
    // bezier/handle editing lives in ofxVectorKit, which upgrades this tool
    // automatically when that addon is in the project.)
    auto& reg   = runtime().registry();
    auto  layer = ecs::createLayer(reg, "Shapes");

    ecs::Painter paint(layer);
    paint.fill(ofColor(80, 160, 240)).noStroke();
    auto rect = paint.rect(80, 80, 200, 200);

    paint.noFill().stroke(ofColor(255, 210, 70), 2.f);
    paint.triangle({ 120, 120 }, { 300, 120 }, { 210, 240 });

    runtime().select(rect);

    // The same scene the OF-familiar way (Way B forwards to a current Painter):
    //
    //   layer.begin();
    //     ecs::fill(ofColor(80, 160, 240)); ecs::noStroke();
    //     ecs::drawRect(80, 80, 200, 200);
    //     ecs::noFill(); ecs::stroke(ofColor(255, 210, 70), 2.f);
    //     ecs::drawTriangle({ 120, 120 }, { 300, 120 }, { 210, 240 });
    //   layer.end();
}

void ofApp::draw() {
    if (!m_view) return;

    // Apply the canvas pan/zoom, then render the ECS layer tree (shapes are
    // drawn by ecs::Graphics2DRender). Note: we do NOT wrap this in
    // ofkitty::begin()/end() — that path captures immediate draws into NEW
    // entities, which is for authoring, not for replaying retained ones.
    auto& v = m_view->view2D;
    v.updateDerived();

    ofPushMatrix();
    ofTranslate(v.ox, v.oy);
    ofScale(v.zoom_, v.zoom_);
    ofkitty::drawLayerContents(runtime().registry());
    ofPopMatrix();

    if (!runtime().isEditMode()) {
        ofSetColor(255, 255, 255, 50);
        ofDrawBitmapString("CTRL+E / TAB   edit mode", 14, ofGetHeight() - 14);
    }
}
