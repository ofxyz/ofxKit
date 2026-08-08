#include "PointInspector.h"

#include "ofxEnTTKit_all.h"
#include "ofMain.h"
#include "imgui.h"

#include <algorithm>
#include <unordered_map>

namespace ofkitty {

namespace {

std::unordered_map<SubElementKind, PointInspectorFn>& inspectorMap()
{
    static std::unordered_map<SubElementKind, PointInspectorFn> s_map;
    return s_map;
}

bool inspectMeshVertex(entt::registry& reg, const SubSelection& sel)
{
    if (!reg.valid(sel.entity)
        || !reg.all_of<ecs::mesh_component>(sel.entity)
        || !ecs::hasSpatialTransform(reg, sel.entity))
        return false;

    auto& meshComp = reg.get<ecs::mesh_component>(sel.entity);
    ofMesh& mesh   = meshComp.m_mesh;

    const int n       = mesh.getNumVertices();
    const int primary = (sel.primary >= 0 && sel.primary < n) ? sel.primary
                      : (!sel.indices.empty() && sel.indices.front() < n)
                            ? sel.indices.front() : -1;
    if (primary < 0) return false;

    const bool multi = sel.indices.size() > 1;
    bool changed = false;

    // ── Header ────────────────────────────────────────────────────────────────
    if (multi)
        ImGui::TextDisabled("%zu vertices  (primary: %d)", sel.indices.size(), primary);
    else
        ImGui::TextDisabled("Vertex %d", primary);

    // ── Position ──────────────────────────────────────────────────────────────
    // For multi-vertex selections, we display the primary vertex position and
    // apply the per-frame DELTA to every selected vertex so they all move
    // together. This avoids snapping all vertices to the same coordinate.
    static bool worldSpace = false;
    ImGui::Checkbox("World space", &worldSpace);

    const glm::mat4 world    = ecs::entityWorldMatrix(reg, sel.entity);
    const glm::mat4 invWorld = glm::inverse(world);

    const glm::vec3 localPosBefore = mesh.getVertex(primary);

    if (worldSpace) {
        glm::vec3 wpos = glm::vec3(world * glm::vec4(localPosBefore, 1.f));
        if (ImGui::DragFloat3("Position", &wpos.x, 0.5f)) {
            // World-space delta → local-space delta; apply to all selected.
            const glm::vec3 wBefore = glm::vec3(world * glm::vec4(localPosBefore, 1.f));
            const glm::vec3 wDelta  = wpos - wBefore;
            const glm::vec3 lDelta  = glm::vec3(invWorld * glm::vec4(wDelta, 0.f));
            for (int i : sel.indices)
                if (i >= 0 && i < n)
                    mesh.setVertex(i, mesh.getVertex(i) + lDelta);
            changed = true;
        }
    } else {
        glm::vec3 lpos = localPosBefore;
        if (ImGui::DragFloat3("Position", &lpos.x, 0.5f)) {
            const glm::vec3 lDelta = lpos - localPosBefore;
            for (int i : sel.indices)
                if (i >= 0 && i < n)
                    mesh.setVertex(i, mesh.getVertex(i) + lDelta);
            changed = true;
        }
    }

    // ── Per-attribute fields — only shown for single-vertex selections ─────────
    if (!multi) {
        if (mesh.getNumNormals() == n) {
            glm::vec3 norm = mesh.getNormal(primary);
            if (ImGui::DragFloat3("Normal", &norm.x, 0.005f, -1.f, 1.f)) {
                mesh.setNormal(primary, glm::normalize(norm));
                changed = true;
            }
        }

        if (mesh.getNumColors() == n) {
            ofFloatColor c  = mesh.getColor(primary);
            float col[4]    = {c.r, c.g, c.b, c.a};
            if (ImGui::ColorEdit4("Color", col)) {
                mesh.setColor(primary, ofFloatColor(col[0], col[1], col[2], col[3]));
                changed = true;
            }
        }

        if (mesh.getNumTexCoords() == n) {
            glm::vec2 uv = mesh.getTexCoord(primary);
            if (ImGui::DragFloat2("UV", &uv.x, 0.001f)) {
                mesh.setTexCoord(primary, uv);
                changed = true;
            }
        }
    }

    return changed;
}

// Built-in inspector for 2D vertex-based shapes (triangle/line/polygon/polyline)
// and parametric shapes promoted to paths. Editing the field moves the world
// anchor through ecs::Graphics2DRender, which handles LocalTransform and the
// rect/circle/ellipse -> path conversion transparently.
bool inspect2DShapePoint(entt::registry& reg, const SubSelection& sel)
{
    std::vector<glm::vec2> pts;
    if (!ecs::Graphics2DRender::entityPointsWorld2D(reg, sel.entity, pts))
        return false;

    const int n = static_cast<int>(pts.size());
    const int primary = (sel.primary >= 0 && sel.primary < n) ? sel.primary
                      : (!sel.indices.empty() && sel.indices.front() < n)
                            ? sel.indices.front() : -1;
    if (primary < 0) return false;

    ImGui::TextDisabled("Anchor %d", primary);

    glm::vec2 pos = pts[primary];
    if (ImGui::DragFloat2("Position", &pos.x, 0.5f)) {
        ecs::Graphics2DRender::setEntityPointWorld2D(reg, sel.entity, primary, pos);
        return true;
    }
    return false;
}

} // namespace

void registerPointInspector(SubElementKind kind, PointInspectorFn fn)
{
    inspectorMap()[kind] = std::move(fn);
}

bool hasPointInspector(SubElementKind kind)
{
    return inspectorMap().count(kind) != 0;
}

bool drawPointInspector(entt::registry& reg, const SubSelection& sel)
{
    if (sel.empty())
        return false;

    const auto it = inspectorMap().find(sel.kind);
    if (it == inspectorMap().end() || !it->second)
        return false;

    if (!ImGui::CollapsingHeader("Point", ImGuiTreeNodeFlags_DefaultOpen))
        return false;

    return it->second(reg, sel);
}

void registerDefaultPointInspectors()
{
    static bool once = false;
    if (once)
        return;
    once = true;
    // Vertex inspector dispatches on geometry: 3D meshes get the mesh-vertex
    // editor, 2D shapes (incl. parametric->path) get the anchor editor.
    registerPointInspector(SubElementKind::Vertex,
        [](entt::registry& reg, const SubSelection& sel) -> bool {
            if (reg.valid(sel.entity) && reg.all_of<ecs::mesh_component>(sel.entity))
                return inspectMeshVertex(reg, sel);
            return inspect2DShapePoint(reg, sel);
        });
}

void drawVertexHighlight(entt::registry& reg,
                         const ofCamera& camera,
                         const SubSelection& sel,
                         float radiusPx)
{
    if (sel.empty() || sel.kind != SubElementKind::Vertex)
        return;
    if (!reg.valid(sel.entity)
        || !reg.all_of<ecs::mesh_component>(sel.entity)
        || !ecs::hasSpatialTransform(reg, sel.entity))
        return;

    const auto& meshComp = reg.get<ecs::mesh_component>(sel.entity);
    const glm::mat4 world = ecs::entityWorldMatrix(reg, sel.entity);
    const ofRectangle vp(0.f, 0.f, ofGetWidth(), ofGetHeight());

    ofPushStyle();
    ofNoFill();
    ofSetLineWidth(2.f);

    for (int i : sel.indices) {
        if (i < 0 || i >= meshComp.m_mesh.getNumVertices())
            continue;
        const glm::vec3 wpos = glm::vec3(world * glm::vec4(meshComp.m_mesh.getVertex(i), 1.f));
        const glm::vec3 scr  = camera.worldToScreen(wpos, vp);
        ofSetColor(255, 220, 60);
        ofDrawCircle(scr.x, scr.y, radiusPx);
    }

    ofPopStyle();
}

} // namespace ofkitty
