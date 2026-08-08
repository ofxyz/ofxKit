#include "TransformHandle2DSystem.h"

namespace ecs {

void TransformHandle2DSystem::draw(
    entt::registry& registry, ImDrawList* dl,
    float ox, float oy, float zoom)
{
    if (!dl || zoom <= 0.f) return;

    auto view = registry.view<selectable_component, rectangle_component>();
    for (auto entity : view) {
        auto& sel  = view.get<selectable_component>(entity);
        if (!sel.selected) continue;

        auto& rc = view.get<rectangle_component>(entity);

        // Compose the entity's local matrix (LocalTransform + optional skew) into
        // the canvas mapping so the handle aligns with the *rendered* shape:
        // rect.x/y/w/h stay in the shape's local space (correct to write straight
        // back to rc), while the handle draws and hit-tests in world space.
        const bool hasLT = registry.all_of<LocalTransform>(entity);
        const glm::mat4 M    = hasLT ? entityLocalMatrix(registry, entity)
                                     : glm::mat4(1.f);
        const glm::mat4 Minv = hasLT ? glm::inverse(M) : glm::mat4(1.f);

        auto toScreen = [M, ox, oy, zoom](float cx, float cy) -> ImVec2 {
            const glm::vec4 w = M * glm::vec4(cx, cy, 0.f, 1.f);
            return { ox + w.x * zoom, oy + w.y * zoom };
        };
        auto toCanvas = [Minv, ox, oy, zoom](float sx, float sy) -> ImVec2 {
            const glm::vec4 l = Minv * glm::vec4((sx - ox) / zoom, (sy - oy) / zoom, 0.f, 1.f);
            return { l.x, l.y };
        };

        Rect2D r { rc.x, rc.y, rc.width, rc.height };

        m_handles[entity].draw(dl, r, toScreen, toCanvas);

        // Write back if the handle moved or resized the rect. Normalize signed
        // sizes (reflection drag) — rectangle_component stores positive extents.
        if (r.x != rc.x || r.y != rc.y || r.w != rc.width || r.h != rc.height) {
            if (r.w < 0.f) { r.x += r.w; r.w = -r.w; }
            if (r.h < 0.f) { r.y += r.h; r.h = -r.h; }
            rc.x      = r.x;  rc.y      = r.y;
            rc.width  = r.w;  rc.height = r.h;
        }
    }

    // Prune handles for entities that no longer exist.
    for (auto it = m_handles.begin(); it != m_handles.end(); ) {
        if (!registry.valid(it->first)) it = m_handles.erase(it);
        else ++it;
    }
}

} // namespace ecs
