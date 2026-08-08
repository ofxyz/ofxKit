#pragma once
//
//  TransformHandle2DSystem.h  —  ofxKit
//
//  ECS system that draws a 2D bounding-box transform handle for every entity
//  that has both a selectable_component (selected == true) and a
//  rectangle_component.  Changes are written back to the rectangle_component
//  immediately so any downstream render system sees the updated bounds.
//
//  If the entity also carries a LocalTransform (e.g. authored through an
//  ecs::Painter transform stack), the handle composes it into the canvas
//  mapping so it stays aligned with the rendered shape; edits remain in the
//  shape's local space and write straight back to the rectangle_component.
//
//  Call from your ImGui draw loop with a canvas transform:
//
//    ecs::TransformHandle2DSystem handleSys;
//
//    // In your ImGui window draw:
//    handleSys.draw(registry, drawList, panX, panY, zoom);
//
//  The pan/zoom describe how canvas-space coordinates map to screen pixels:
//    screen = origin + canvas * zoom + pan
//  where origin is the top-left of your canvas area in screen space.
//
#include "ofxEnTTKit_all.h"
#include "TransformHandle2D.h"
#include "imgui.h"

#include <unordered_map>

namespace ecs {

class TransformHandle2DSystem : public ISystem {
public:
    const char* getName() const override { return "TransformHandle2DSystem"; }

    /// Draw handles for all selected rectangle_component entities.
    /// @param registry   The ECS registry.
    /// @param dl         Target ImDrawList (pass ImGui::GetWindowDrawList()).
    /// @param originX/Y  Screen position of canvas origin (top-left of the viewport area).
    /// @param zoom       Canvas-to-screen scale factor.
    void draw(entt::registry& registry, ImDrawList* dl,
              float originX, float originY, float zoom = 1.f);

    /// Same as above, accepting an ImVec2 for origin.
    void draw(entt::registry& registry, ImDrawList* dl,
              ImVec2 origin, float zoom = 1.f) {
        draw(registry, dl, origin.x, origin.y, zoom);
    }

    // ISystem overrides (unused — call the overloads above from your ImGui code)
    void update(entt::registry&, float) override {}
    void draw(entt::registry&)          override {}

private:
    // One persistent handle widget per entity so drag state is preserved.
    std::unordered_map<entt::entity, TransformHandle2D> m_handles;
};

} // namespace ecs
