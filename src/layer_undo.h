#pragma once

#include "layer_helpers.h"

#include <string>
#include <utility>
#include <vector>

namespace ofkitty {

using RelationshipSnapshot =
    std::vector<std::pair<entt::entity, ecs::Relationship>>;

RelationshipSnapshot captureRelationships(entt::registry& reg);
void applyRelationships(entt::registry& reg, const RelationshipSnapshot& snap);
void destroyEntitiesNotInSnapshot(entt::registry& reg, const RelationshipSnapshot& keep);
void restoreRelationshipSnapshot(entt::registry& reg, const RelationshipSnapshot& snap);
void pushRelationshipUndo(entt::registry& reg,
                          std::string label,
                          RelationshipSnapshot before,
                          RelationshipSnapshot after);

} // namespace ofkitty
