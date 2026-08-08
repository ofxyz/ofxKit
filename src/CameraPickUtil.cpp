#include "CameraPickUtil.h"

#include <cfloat>

namespace ofkitty {

void cameraScreenToWorldRay(const ofCamera& cam,
                            glm::vec2 screenPx,
                            const ofRectangle& viewport,
                            glm::vec3& outOrigin,
                            glm::vec3& outDir)
{
    glm::mat4 mvp = cam.getModelViewProjectionMatrix(viewport);
    if (cam.isVFlipped())
        mvp = glm::scale(glm::mat4(1.f), glm::vec3(1.f, -1.f, 1.f)) * mvp;

    const float x = 2.f * (screenPx.x - viewport.x) / viewport.width - 1.f;
    const float y = 1.f - 2.f * (screenPx.y - viewport.y) / viewport.height;

    auto unproject = [&](float ndcZ) {
        const glm::vec4 h = glm::inverse(mvp) * glm::vec4(x, y, ndcZ, 1.f);
        return glm::vec3(h) / h.w;
    };

    outOrigin = unproject(0.f);
    const glm::vec3 w1 = unproject(1.f);
    outDir    = w1 - outOrigin;
    const float len = glm::length(outDir);
    if (len > 1e-6f)
        outDir /= len;
}

entt::entity pickSelectableEntity(entt::registry& registry,
                                  const ofCamera& cam,
                                  glm::vec2 screenPx,
                                  const ofRectangle& viewport)
{
    if (viewport.width <= 0.f || viewport.height <= 0.f)
        return entt::null;

    glm::vec3 w0, dir;
    cameraScreenToWorldRay(cam, screenPx, viewport, w0, dir);
    if (glm::length(dir) < 1e-6f)
        return entt::null;

    return ecs::pickSelectableEntityRay(registry, w0, dir);
}

std::vector<entt::entity> selectEntitiesInScreenRect(entt::registry& registry,
                                                     const ofCamera& cam,
                                                     const ofRectangle& viewport,
                                                     const ofRectangle& rect)
{
    std::vector<entt::entity> out;
    if (viewport.width <= 0.f || viewport.height <= 0.f)
        return out;

    auto projInside = [&](const glm::vec3& world) {
        const glm::vec3 s = cam.worldToScreen(world, viewport);
        return rect.inside(s.x, s.y);
    };

    auto view = registry.view<ecs::selectable_component>();
    for (auto e : view) {
        if (auto* render = registry.try_get<ecs::render_component>(e))
            if (!render->visible)
                continue;

        if (!ecs::hasSpatialTransform(registry, e))
            continue;

        const glm::vec3 origin = ecs::entityGlobalPosition(registry, e);
        bool hit = projInside(origin);

        // For meshes, also test the projected bounding box so large objects
        // whose origin is outside the marquee still get caught.
        if (!hit) {
            if (auto* mc = registry.try_get<ecs::mesh_component>(e)) {
                const ofMesh& mesh = mc->m_mesh;
                const int n = mesh.getNumVertices();
                if (n > 0) {
                    const glm::mat4 world = ecs::entityWorldMatrix(registry, e);
                    glm::vec3 mn(FLT_MAX), mx(-FLT_MAX);
                    for (int i = 0; i < n; ++i) {
                        const glm::vec3 v = mesh.getVertex(i);
                        mn = glm::min(mn, v);
                        mx = glm::max(mx, v);
                    }
                    const glm::vec3 corners[8] = {
                        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z},
                        {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
                        {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z},
                        {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z},
                    };
                    ofRectangle box;
                    bool first = true;
                    for (const glm::vec3& c : corners) {
                        const glm::vec3 w = glm::vec3(world * glm::vec4(c, 1.f));
                        const glm::vec3 s = cam.worldToScreen(w, viewport);
                        if (first) { box.set(s.x, s.y, 0, 0); first = false; }
                        else        { box.growToInclude(s.x, s.y); }
                    }
                    hit = box.intersects(rect);
                }
            }
        }

        if (hit)
            out.push_back(e);
    }
    return out;
}

} // namespace ofkitty
