#include "ofApp.h"

using namespace ofkitty;

void ofApp::setup() {
    ofSetVerticalSync(true);
    ofSetFrameRate(60);
    ofSetBackgroundColor(18, 18, 24);

    runtime().enableAllBuiltInWindows();
    runtime().enableToolbarGizmoTools();
    runtime().enableSceneEditorFeatures(true);
    runtime().setDataSubdir("pointPicker");

    m_cam.setNearClip(1.f);
    m_cam.setFarClip(10000.f);
    runtime().setSceneCamera(&m_cam);
    runtime().setSceneCameraDistance(420.f);   // orbit pivot at origin, 420 units back

    ofMesh bunny;
    bunny.load("lofi-bunny.ply");

    m_bunnyEntity = m_registry.create();
    m_registry.emplace<ecs::named_entity>(m_bunnyEntity, "Bunny");
    m_registry.emplace<ecs::Relationship>(m_bunnyEntity);
    m_registry.emplace<ecs::LocalTransform>(m_bunnyEntity);
    m_registry.emplace<ecs::GlobalTransform>(m_bunnyEntity);

    auto& meshComp         = m_registry.emplace<ecs::mesh_component>(m_bunnyEntity);
    meshComp.primitiveType = ecs::MESH_CUSTOM;
    meshComp.m_mesh        = bunny;
    meshComp.drawWireframe = true;
    meshComp.drawFaces     = false;
    meshComp.color         = ofColor(190, 190, 200);

    m_registry.emplace<ecs::render_component>(m_bunnyEntity).visible = true;
    m_registry.emplace<ecs::selectable_component>(m_bunnyEntity, false);
    m_registry.emplace<ecs::tag_component>(m_bunnyEntity, "Bunny");

    runtime().select(m_bunnyEntity);

    // Start in Direct Selection (toolbar: the polygon icon next to Select, or
    // press A) so clicking picks individual mesh vertices. The plain Select tool
    // (V) picks the whole object. Both ship standard with ofxKit.
    runtime().setActiveTool(Runtime::kDirectSelectTool);
}

void ofApp::draw() {
    ofBackgroundGradient(ofColor(40, 42, 52), ofColor(12, 12, 16));

    m_cam.begin();
    ofEnableDepthTest();

    if (m_registry.valid(m_bunnyEntity)
        && m_registry.all_of<ecs::mesh_component, ecs::LocalTransform>(m_bunnyEntity))
    {
        const auto& meshComp = m_registry.get<ecs::mesh_component>(m_bunnyEntity);

        ofPushMatrix();
        ofMultMatrix(ecs::entityWorldMatrix(m_registry, m_bunnyEntity));
        ofSetColor(meshComp.color);
        if (meshComp.drawWireframe)
            meshComp.m_mesh.drawWireframe();
        if (meshComp.drawFaces)
            meshComp.m_mesh.draw();

#ifndef TARGET_EMSCRIPTEN
        glPointSize(2.f);
#endif
        ofSetColor(255);
        meshComp.m_mesh.drawVertices();
        ofPopMatrix();
    }

    ofDisableDepthTest();
    m_cam.end();

    drawVertexHighlight(m_registry, m_cam, runtime().subSelection(), 5.f);

    if (!runtime().isEditMode()) {
        ofSetColor(255, 255, 255, 80);
        ofDrawBitmapString(
            "TAB — edit mode  |  click a vertex to inspect / move with gizmo",
            14,
            ofGetHeight() - 14);
    }
}
