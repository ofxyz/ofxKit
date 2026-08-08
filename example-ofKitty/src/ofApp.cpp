#include "ofApp.h"

using namespace ofkitty;

// ─────────────────────────────────────────────────────────────────────────────
// Setup
// ─────────────────────────────────────────────────────────────────────────────

void ofApp::setup() {
    ofBackground(18, 18, 24);
    ofSetFrameRate(60);
    ofSetVerticalSync(true);

    // Enable the full built-in panel set (Toolbar, Scene, Properties, …)
    runtime().enableAllBuiltInWindows();
    runtime().setDataSubdir("ofKitty");

    m_cam.setNearClip(1.f);
    m_cam.setFarClip(10000.f);

    // Register the main camera so the Runtime can draw a transform gizmo over
    // selected entities and drive scene navigation (orbit/pan/dolly/zoom).
    runtime().setSceneCamera(&m_cam);
    runtime().setSceneCameraDistance(550.f);

    // "Scene" top-level menu group injected between the app menu and View.
    runtime().addMenuBarGroup("Scene", [this] {
        if (ImGui::BeginMenu("Add Entity")) {
            auto addAt = [&](ecs::eMeshPrimitiveType t, const char* name, ofColor col) {
                if (ImGui::MenuItem(name)) {
                    glm::vec3 p = { ofRandom(-250.f, 250.f),
                                    ofRandom(-120.f, 120.f),
                                    ofRandom(-250.f, 250.f) };
                    addMeshEntity(t, name, p, col);
                }
            };
            addAt(ecs::MESH_BOX,       "Box",       ofColor( 80, 160, 240));
            addAt(ecs::MESH_SPHERE,    "Sphere",    ofColor(240, 120,  60));
            addAt(ecs::MESH_CONE,      "Cone",      ofColor(140, 220, 100));
            addAt(ecs::MESH_CYLINDER,  "Cylinder",  ofColor(220, 100, 180));
            addAt(ecs::MESH_ICOSPHERE, "Icosphere", ofColor(255, 220,  60));
            addAt(ecs::MESH_PLANE,     "Plane",     ofColor(160, 160, 180));
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Show Grid",  nullptr, m_showGrid)) m_showGrid = !m_showGrid;
        if (ImGui::MenuItem("Show Axes",  nullptr, m_showAxes)) m_showAxes = !m_showAxes;
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Camera")) {
            runtime().resetSceneCamera();
        }
        if (ImGui::MenuItem("Reset Scene")) {
            m_registry.clear();
            runtime().select(entt::null);
            createDemoScene();
        }
    });

    createDemoScene();

    // Register the scene renderer shared by all Viewport panels.
    // This callback must NOT set up a camera — each panel's Runtime-owned
    // ofCamera wraps the call, so panels can be orbited independently.
    runtime().setViewportRenderer([this] { drawScene(); });

    // Add a default Scene View panel (auto-named "Scene View").
    // Open more via View > New Scene View, or call addViewportWindow() again.
    runtime().addViewportWindow();

    // Resources panel — selecting an image shows its preview in Properties.
    runtime().registerWindow({
        "Resources", "View", true, true,
        [this](bool& visible) {
            m_resources.draw("Resources###ofkitty.resources", visible);
        },
    });
    runtime().addDefaultLayoutLeftDock("Resources###ofkitty.resources");
    runtime().addDefaultLayoutRightDock("Properties###ofxkit.window.properties");
}

// ─────────────────────────────────────────────────────────────────────────────
// Scene helpers
// ─────────────────────────────────────────────────────────────────────────────

void ofApp::addMeshEntity(ecs::eMeshPrimitiveType type,
                           const std::string&      name,
                           glm::vec3               pos,
                           ofColor                 col) {
    // ecs::Painter::mesh() adds node + mesh + render + selectable and applies
    // the per-type default sizes; fill() sets the mesh colour (faces).
    ecs::Painter paint(m_registry);
    ecs::Entity  e = paint.fill(col).mesh(type, name, pos);

    // Auto-select first entity so the Properties panel is populated on launch.
    if (runtime().selected() == entt::null) runtime().select(e);
}

void ofApp::createDemoScene() {
    // One Painter, one shared state — the same object that draws 2D rects can
    // place 3D meshes. fill() colours the faces; positions are world-space.
    ecs::Painter paint(m_registry);
    ecs::Entity first = paint.fill(ofColor( 80, 160, 240)).box      ("Box",      {-200.f,   0.f, 0.f}, 100.f);
                        paint.fill(ofColor(240, 120,  60)).sphere   ("Sphere",   {   0.f,   0.f, 0.f}, 55.f);
                        paint.fill(ofColor(140, 220, 100)).cone     ("Cone",     { 200.f,   0.f, 0.f}, 45.f, 130.f);
                        paint.fill(ofColor(220, 100, 180)).cylinder ("Cylinder", {-100.f, 180.f, 0.f}, 40.f, 120.f);
                        paint.fill(ofColor(255, 220,  60)).icosphere("Gem",      { 100.f, 180.f, 0.f}, 60.f);
    runtime().select(first);

    // Camera entity — ECS metadata only (not the render camera; that's m_cam).
    auto cam_e = m_registry.create();
    m_registry.emplace<ecs::named_entity>(cam_e, std::string("Camera"));
    m_registry.emplace<ecs::Relationship>(cam_e);
    m_registry.emplace<ecs::LocalTransform>(cam_e, ecs::LocalTransform{
        .position = {0.f, -200.f, 400.f},
    });
    m_registry.emplace<ecs::GlobalTransform>(cam_e);
    m_registry.emplace<ecs::tag_component>(cam_e, std::string("camera"));
    m_registry.emplace<ecs::camera_component>(cam_e);
}

// ─────────────────────────────────────────────────────────────────────────────
// Update
// ─────────────────────────────────────────────────────────────────────────────

void ofApp::update() {
    m_time += ofGetLastFrameTime();

    int idx = 0;
    for (auto [e, lt, mesh] :
         m_registry.view<ecs::LocalTransform, ecs::mesh_component>().each()) {
        (void)mesh;
        float s = 0.30f + idx * 0.06f;
        const glm::quat yaw = glm::angleAxis(glm::radians(s), glm::vec3(0, 1, 0));
        const glm::quat pitch = glm::angleAxis(glm::radians(s * 0.5f), glm::vec3(1, 0, 0));
        lt.rotation = glm::normalize(yaw * pitch * lt.rotation);
        ++idx;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw  (Runtime overlay fires after this at OF_EVENT_ORDER_AFTER_APP)
// ─────────────────────────────────────────────────────────────────────────────

void ofApp::draw() {
    m_cam.begin();
    ofEnableDepthTest();
    drawScene();
    ofDisableDepthTest();
    m_cam.end();

    // When the Edit-mode overlay is hidden, show a subtle hint so the user
    // knows the editor exists. The Runtime draws its own UI on top of this.
    if (!runtime().isEditMode()) {
        ofSetColor(255, 255, 255, 50);
        ofDrawBitmapString("CTRL+E / TAB   edit mode", 14, ofGetHeight() - 14);
    }
}

// Shared scene draw — used by both the main camera (draw()) and the Runtime's
// orbit Viewport panels (setViewportRenderer). Must not set up a camera.
void ofApp::drawScene() {
    if (m_showGrid) drawGrid();
    if (m_showAxes) drawAxes();
    ecs::drawMeshes(m_registry);
}

// ─────────────────────────────────────────────────────────────────────────────
// Scene decoration helpers
// ─────────────────────────────────────────────────────────────────────────────

void ofApp::drawGrid() {
    constexpr int   lines = 24;
    constexpr float step  = 50.f;
    constexpr float half  = lines * step * 0.5f;
    ofSetColor(55, 55, 68, 110);
    ofSetLineWidth(1.f);
    for (int i = 0; i <= lines; ++i) {
        float t = -half + i * step;
        ofDrawLine( t, 0, -half,  t, 0,  half);
        ofDrawLine(-half, 0, t,   half, 0, t);
    }
}

void ofApp::drawAxes() {
    ofSetLineWidth(2.f);
    ofSetColor(220,  60,  60); ofDrawLine({0,0,0}, {120,  0,  0});
    ofSetColor( 80, 200,  80); ofDrawLine({0,0,0}, {  0,120,  0});
    ofSetColor( 60, 120, 240); ofDrawLine({0,0,0}, {  0,  0,120});
    ofSetLineWidth(1.f);
}
