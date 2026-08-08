#pragma once

#include "ofxEnTTKit.h"

namespace ofkitty {

void cameraScreenToWorldRay(const ofCamera& cam,
                            glm::vec2 screenPx,
                            const ofRectangle& viewport,
                            glm::vec3& outOrigin,
                            glm::vec3& outDir);

entt::entity pickSelectableEntity(entt::registry& registry,
                                  const ofCamera& cam,
                                  glm::vec2 screenPx,
                                  const ofRectangle& viewport);

/// Selectable, visible entities whose screen projection falls inside @p rect
/// (3D marquee/box-select). Tests the node origin and, for meshes, the
/// projected bounding box. @p viewport / @p rect are in screen pixels.
std::vector<entt::entity> selectEntitiesInScreenRect(entt::registry& registry,
                                                     const ofCamera& cam,
                                                     const ofRectangle& viewport,
                                                     const ofRectangle& rect);

} // namespace ofkitty
