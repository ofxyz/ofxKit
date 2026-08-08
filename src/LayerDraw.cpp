#include "LayerDraw.h"

#include "systems/graphics2d_system.h"

namespace ofkitty {

namespace {

void drawSubtree(entt::registry& reg,
                 entt::entity e,
                 const LayerDrawOptions& opts,
                 entt::entity parentLayer)
{
    if (!ecs::entityEffectivelyVisible(reg, e)) return;

    if (reg.all_of<ecs::layer_component>(e)) {
        const entt::entity layerEnt = e;
        auto& rel = reg.get<ecs::Relationship>(e);
        entt::entity child = rel.first_child;
        while (child != entt::null) {
            drawSubtree(reg, child, opts, layerEnt);
            child = reg.get<ecs::Relationship>(child).next_sibling;
        }
        return;
    }

    if (opts.skipEntity && opts.skipEntity(e)) return;

    if (opts.beforeDrawEntity)
        opts.beforeDrawEntity(reg, e, parentLayer);

    ecs::Graphics2DRender::drawEntity(reg, e);
}

} // namespace

entt::entity parentLayerEntity(const entt::registry& reg, entt::entity e)
{
    if (!reg.valid(e) || !reg.all_of<ecs::Relationship>(e)) return entt::null;

    entt::entity cur = reg.get<ecs::Relationship>(e).parent;
    while (cur != entt::null && reg.valid(cur)) {
        if (reg.all_of<ecs::layer_component>(cur)) return cur;
        if (!reg.all_of<ecs::Relationship>(cur)) break;
        cur = reg.get<ecs::Relationship>(cur).parent;
    }
    return entt::null;
}

void drawLayerContents(entt::registry& reg, const LayerDrawOptions& opts)
{
    entt::entity root = ecs::findFirstLayerRoot(reg);
    while (root != entt::null) {
        drawSubtree(reg, root, opts, entt::null);
        if (!reg.all_of<ecs::Relationship>(root)) break;
        root = reg.get<ecs::Relationship>(root).next_sibling;
    }
}

namespace {

// Collects drawable, effectively-visible entities in the same order
// drawLayerContents renders them (draw order — last is topmost).
void collectDrawOrder(entt::registry& reg, entt::entity e,
                      std::vector<entt::entity>& out)
{
    if (!ecs::entityEffectivelyVisible(reg, e)) return;

    if (reg.all_of<ecs::layer_component>(e)) {
        auto&        rel   = reg.get<ecs::Relationship>(e);
        entt::entity child = rel.first_child;
        while (child != entt::null) {
            collectDrawOrder(reg, child, out);
            child = reg.get<ecs::Relationship>(child).next_sibling;
        }
        return;
    }
    out.push_back(e);
}

} // namespace

std::vector<entt::entity> collectLayerDrawOrder(entt::registry& reg)
{
    std::vector<entt::entity> drawOrder;
    entt::entity root = ecs::findFirstLayerRoot(reg);
    while (root != entt::null) {
        collectDrawOrder(reg, root, drawOrder);
        if (!reg.all_of<ecs::Relationship>(root)) break;
        root = reg.get<ecs::Relationship>(root).next_sibling;
    }
    return drawOrder;
}

entt::entity pickEntity2D(entt::registry& reg, const glm::vec2& contentPoint, float tol)
{
    const std::vector<entt::entity> drawOrder = collectLayerDrawOrder(reg);

    // Walk back-to-front so the visually topmost shape wins.
    for (auto it = drawOrder.rbegin(); it != drawOrder.rend(); ++it) {
        const entt::entity e = *it;
        if (!reg.all_of<ecs::selectable_component>(e)) continue;
        if (ecs::Graphics2DRender::hitTestEntity(reg, e, contentPoint, tol))
            return e;
    }
    return entt::null;
}

std::vector<entt::entity> pickEntitiesInRect2D(entt::registry& reg, const ofRectangle& contentRect)
{
    const std::vector<entt::entity> drawOrder = collectLayerDrawOrder(reg);

    std::vector<entt::entity> out;
    for (const entt::entity e : drawOrder) {
        if (!reg.all_of<ecs::selectable_component>(e)) continue;
        ofRectangle b;
        if (ecs::Graphics2DRender::entityBounds2D(reg, e, b) && contentRect.intersects(b))
            out.push_back(e);
    }
    return out;
}

} // namespace ofkitty
