#pragma once

#include "SubSelection.h"

#include "ofCamera.h"
#include <entt.hpp>
#include <functional>

namespace ofkitty {

using PointInspectorFn =
    std::function<bool(entt::registry&, const SubSelection&)>;

void registerPointInspector(SubElementKind kind, PointInspectorFn fn);
bool hasPointInspector(SubElementKind kind);
bool drawPointInspector(entt::registry& reg, const SubSelection& sel);

/// Register the built-in mesh-vertex inspector (Position / Normal / Color / UV).
void registerDefaultPointInspectors();

/// Draw billboard highlights for selected mesh vertices (world space).
void drawVertexHighlight(entt::registry& reg,
                         const ofCamera& cam,
                         const SubSelection& sel,
                         float radiusPx = 5.f);

} // namespace ofkitty
