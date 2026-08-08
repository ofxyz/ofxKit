#include "ofApp.h"
#include "inspectors/interaction_inspectors.h"
#include "imgui.h"

using namespace ofkitty;

void ofApp::setup()
{
    ofSetFrameRate(60);
    ofBackground(18, 18, 24);

    runtime().setAppName("example-ui");
    runtime().setDataSubdir("ofKitty");
    runtime().enableBuiltInWindows();

    // General click_bind writes via PropertyReflector (label keys like "On").
    inspector::installClickBindReflectorHook();

    runtime().registerSystem<ecs::ClickableSystem>({ .update = true });

    m_view = runtime().setMainView2D({ 1000.f, 1000.f }, "px");

    auto& reg   = runtime().registry();
    auto  layer = ecs::createLayer(reg, "UI");

    // Scene flag the button will toggle.
    m_lamp = reg.create();
    reg.emplace<ecs::named_entity>(m_lamp, "Lamp");
    reg.emplace<ecs::flag_component>(m_lamp).on = false;
    ecs::addToLayer(reg, layer, m_lamp);

    ecs::Painter paint(layer);

    // Visual for the lamp (circle fill follows flag.on).
    paint.fill(ofColor(60, 60, 70)).noStroke();
    m_glow = paint.circle(500.f, 280.f, 80.f).entity();
    reg.get_or_emplace<ecs::named_entity>(m_glow).name = "Lamp Glow";

    // Clickable button → Lamp / On
    paint.fill(ofColor(80, 140, 220)).noStroke();
    m_button = paint.rect(400.f, 450.f, 200.f, 64.f).entity();
    reg.get_or_emplace<ecs::named_entity>(m_button).name = "Toggle Button";
    reg.emplace<ecs::clickable_component>(m_button);
    auto& bind = reg.emplace<ecs::click_bind_component>(m_button);
    bind.targetEntity = m_lamp;
    bind.targetKey    = "On";
    bind.action       = ecs::ClickBindAction::ToggleBool;
}

void ofApp::update()
{
    auto& reg = runtime().registry();

    if (m_view) {
        auto& v = m_view->view2D;
        const glm::vec2 content = v.toContent(
            static_cast<float>(ofGetMouseX()),
            static_cast<float>(ofGetMouseY()));
        // Edit mode / ImGui chrome keep the mouse; play mode drives clickables.
        bool play = !runtime().isEditMode();
        if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse)
            play = false;
        reg.ctx().insert_or_assign(ecs::clickable_pointer_ctx{
            content,
            ofGetMousePressed(OF_MOUSE_BUTTON_LEFT),
            play
        });
    }

    bool on = false;
    if (reg.valid(m_lamp)) {
        if (auto* f = reg.try_get<ecs::flag_component>(m_lamp))
            on = f->on;
    }

    if (reg.valid(m_glow))
        ecs::setShapeFillColor(reg, m_glow, on ? ofColor(255, 220, 80)
                                               : ofColor(60, 60, 70));

    if (reg.valid(m_button)) {
        ofColor btnCol(80, 140, 220);
        if (auto* c = reg.try_get<ecs::clickable_component>(m_button)) {
            if (c->pressed)      btnCol = ofColor(40, 90, 160);
            else if (c->hovered) btnCol = ofColor(110, 170, 240);
        }
        if (on)
            btnCol = ofColor(btnCol.r, std::min(255, btnCol.g + 40), btnCol.b);
        ecs::setShapeFillColor(reg, m_button, btnCol);
    }
}

void ofApp::draw()
{
    if (!m_view) return;

    auto& v = m_view->view2D;
    v.updateDerived();

    ofPushMatrix();
    ofTranslate(v.ox, v.oy);
    ofScale(v.zoom_, v.zoom_);
    ofkitty::drawLayerContents(runtime().registry());
    ofPopMatrix();

    bool on = false;
    auto& reg = runtime().registry();
    if (reg.valid(m_lamp)) {
        if (auto* f = reg.try_get<ecs::flag_component>(m_lamp))
            on = f->on;
    }

    ofSetColor(220);
    ofDrawBitmapString(
        on ? "Lamp: ON  (click button in play mode)"
           : "Lamp: off (click button in play mode)",
        14, 28);
    if (runtime().isEditMode()) {
        ofSetColor(255, 200, 80);
        ofDrawBitmapString("EDIT MODE — TAB / Ctrl+E for play clicks", 14, 48);
    } else {
        ofSetColor(255, 255, 255, 60);
        ofDrawBitmapString("TAB / Ctrl+E  edit mode", 14, ofGetHeight() - 14);
    }
}
