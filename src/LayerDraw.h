#pragma once

#include "ofxEnTTKit_all.h"

#include <functional>
#include <vector>
namespace ofkitty {

// ============================================================================
// LayerDraw — ECS layer-tree render pass
// ============================================================================
// Traverses layer_component roots and their Relationship children, drawing
// entities via ecs::Graphics2DRender::drawEntity. Visibility is inherited
// from ancestor layers (ecs::entityEffectivelyVisible).
//
//   ofkitty::drawLayerContents(runtime().registry());
// ============================================================================

struct LayerDrawOptions {
    /// When true, skip drawing this entity (e.g. hide path while editing).
    std::function<bool(entt::entity)> skipEntity;

    /// Optional hook before drawEntity (e.g. apply parent layer stroke colour).
    std::function<void(entt::registry&, entt::entity, entt::entity parentLayer)>
        beforeDrawEntity;
};

void drawLayerContents(entt::registry& reg,
                         const LayerDrawOptions& opts = {});

/// Drawable entities in the same order as drawLayerContents (first = bottom,
/// last = topmost). Empty when there is no layer tree.
std::vector<entt::entity> collectLayerDrawOrder(entt::registry& reg);

/// Ancestor layer entity for compositing visibility / style (not necessarily direct parent).
entt::entity parentLayerEntity(const entt::registry& reg, entt::entity e);

/// Pick the topmost selectable 2D entity under @p contentPoint (content units),
/// honouring the same layer-tree draw order as drawLayerContents (entities drawn
/// last win). Only entities that are effectively visible and carry an
/// ecs::selectable_component are considered. @p tol is an extra pick slop in
/// content units. Returns entt::null when nothing is hit.
entt::entity pickEntity2D(entt::registry& reg, const glm::vec2& contentPoint, float tol = 0.f);

/// Collect all selectable, effectively-visible 2D entities whose world-space
/// bounds intersect @p contentRect (content units). Used for marquee selection.
std::vector<entt::entity> pickEntitiesInRect2D(entt::registry& reg, const ofRectangle& contentRect);

} // namespace ofkitty
