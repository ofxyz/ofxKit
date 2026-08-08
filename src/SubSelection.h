#pragma once

#include <entt.hpp>
#include <vector>

namespace ofkitty {

enum class SubElementKind {
    None,
    Vertex,
    Anchor,
    Handle,
    Edge,
    Face,
};

struct SubSelection {
    entt::entity     entity  {entt::null};
    SubElementKind   kind    {SubElementKind::None};
    std::vector<int> indices;
    int              primary {-1};
    int              sub     {-1};

    bool empty() const {
        return kind == SubElementKind::None || indices.empty();
    }

    void clear() {
        entity  = entt::null;
        kind    = SubElementKind::None;
        indices.clear();
        primary = -1;
        sub     = -1;
    }
};

} // namespace ofkitty
