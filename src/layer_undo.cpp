#include "layer_undo.h"

#include "Runtime.h"

#include <unordered_set>

namespace ofkitty {

RelationshipSnapshot captureRelationships(entt::registry& reg)
{
    RelationshipSnapshot snap;
    snap.reserve(reg.storage<ecs::Relationship>().size());
    for (auto [e, rel] : reg.view<ecs::Relationship>().each())
        snap.emplace_back(e, rel);
    return snap;
}

void applyRelationships(entt::registry& reg, const RelationshipSnapshot& snap)
{
    for (const auto& [e, rel] : snap) {
        if (reg.valid(e) && reg.all_of<ecs::Relationship>(e))
            reg.get<ecs::Relationship>(e) = rel;
    }
}

void destroyEntitiesNotInSnapshot(entt::registry& reg, const RelationshipSnapshot& keep)
{
    std::unordered_set<entt::entity> keepSet;
    keepSet.reserve(keep.size());
    for (const auto& [e, _] : keep)
        keepSet.insert(e);

    std::vector<entt::entity> toDestroy;
    for (auto [e, _] : reg.view<ecs::Relationship>().each()) {
        if (!keepSet.count(e))
            toDestroy.push_back(e);
    }
    for (auto e : toDestroy) {
        if (reg.valid(e))
            reg.destroy(e);
    }
}

void restoreRelationshipSnapshot(entt::registry& reg, const RelationshipSnapshot& snap)
{
    destroyEntitiesNotInSnapshot(reg, snap);
    applyRelationships(reg, snap);
}

void pushRelationshipUndo(entt::registry& reg,
                          std::string label,
                          RelationshipSnapshot before,
                          RelationshipSnapshot after)
{
    runtime().undoStack().pushSnapshot(
        std::move(label),
        std::move(before),
        std::move(after),
        [&](const RelationshipSnapshot& s) { restoreRelationshipSnapshot(reg, s); });
}

} // namespace ofkitty
