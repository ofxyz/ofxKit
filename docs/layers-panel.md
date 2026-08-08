# Layers Panel

`ofkitty::LayersPanel` is a generic ImGui layer-management panel for any
`entt::registry` where entities carry `ecs::layer_component` +
`ecs::Relationship`.

It renders a collapsible **tree** (rather than a flat list), supports
**drag-and-drop reparenting** with three drop zones, and exposes clean
callback hooks so domain logic stays outside the widget.

---

## Minimum setup

```cpp
// ofApp.h
ofkitty::LayersPanel m_layers;

// ofApp::setup()
m_layers.setup(&m_registry, &m_activeLayer);

// Inside a registerWindow lambda:
m_layers.draw("Layers###myapp.layers", visible);
```

`LayersPanel` reads and writes `ecs::Relationship` links directly; no other
state is required from the caller.

### Adding content (entity-centric)

Layers only manage **hierarchy**. Create drawable entities normally, then parent
them under a layer:

```cpp
auto& reg = ofkitty::runtime().registry();
ecs::Layer layer = ecs::createLayer(reg, "Stroke");

entt::entity pathEnt = reg.create();
auto& pc = reg.emplace<ecs::path_component>(pathEnt);
pc.path.moveTo(0, 0);
reg.emplace<ecs::tag_component>(pathEnt, "Stroke");

ecs::addToLayer(reg, layer, pathEnt);

// Simple apps: immediate draw
ofkitty::drawLayerContents(reg);

// Masks, bake groups, SVG blend modes — use ofxCompositorKit instead:
//   m_compositorKit.registerWith(runtime());
//   // on layers: emplace ecs::composite_pass_component { maskSource, blendMode, ... }
//   runtime().drawSystems();  // canvas phase → CompositorSystem
```

Do **not** use type-specific `addPathToLayer` helpers — membership is always
`ecs::addToLayer(reg, layer, childEntity)`.

The panel shows **layer rows** (`layer_component`) and **content rows** (child
entities without `layer_component`) in one nested tree. Type-specific UI
(stroke width, etc.) belongs in `setDrawContextMenu` / Properties on the entity.

**Compositing:** `LayersPanel` only edits hierarchy. For FBO masks, nested bake
groups (`MaskSource::None`), and `ecs::BlendMode` blits (full SVG/CSS set), add
[ofxCompositorKit](../../ofxCompositorKit/README.md) and draw with
`runtime().drawSystems()` after `registerWith`. Call
`ecs::markCompositePassDirty(reg, entity)` when pass content or mask inputs
change. Hosts can expose **Add / Edit / Remove Layer Mask** via
`setDrawContextMenu` + `setGetBadge` (see `example-svgEditor` and
`LayerMaskOps.h`).

### Same tree as the Scene panel

`ecs::Relationship` is shared with the Scene panel and `ofxNode`. Reparenting
here updates the same graph Scene uses for transforms. See [scene-window.md](scene-window.md).

**Undo:** call `setUndoEnabled(true)` to push undo steps for visibility, lock, colour, rename, reorder/reparent, and default add-layer (via `runtime().undoStack()`). Remove/clear layer and custom add/remove callbacks are not undoable yet — see [undo.md](undo.md).

**Multi-select:** Shift-click content rows (or use canvas marquee in the path
editor) to add paths to `runtime().selectedEntities()`. Shift-clicking a layer
adds all of that layer's content paths. Ancestor layers auto-expand, and every
layer containing selected content is highlighted; `activeLayer` remains the
single destination for newly created or pasted content.

---

## Binding to a domain engine

If your engine keeps its own flat DFS cache (e.g. `layerOrder`) or needs to
rebuild derived data after a structural change, override the default
behaviour with callbacks:

```cpp
m_layers.setup(&m_engine.registry, &m_engine.activeLayer);

// Called when "+" is clicked — create an entity with domain components
m_layers.setOnAddLayer([this] {
    m_engine.addLayer();
});

// Called when the trash button is clicked — remove with cleanup
m_layers.setOnRemoveLayer([this](entt::entity e) {
    m_engine.removeLayer(e);
    m_engine.rebuildFlatPaths();
});

// Called after DnD / Up / Down — rewires Relationship AND rebuilds cache
m_layers.setOnReparent([this](entt::entity child,
                               entt::entity newParent,
                               entt::entity insertBefore) {
    m_engine.reparentLayer(child, newParent, insertBefore);
    m_engine.rebuildFlatPaths();
});

// Called after visibility, lock, colour, or rename changes
m_layers.setOnLayerChanged([this] {
    m_engine.rebuildFlatPaths();
});
```

When `setOnReparent` is **not** set, the panel performs the Relationship
surgery itself (suitable for standalone use without a flat cache).

---

## Optional row customisation

```cpp
// Right-aligned badge text per row (return "" to hide)
m_layers.setGetBadge([this](entt::entity e) -> std::string {
    auto& sc = reg.get<plotter::toolpath_stats_component>(e);
    return std::to_string(sc.totalPaths) + " paths";
});

// Extra items injected into the per-row right-click context menu
m_layers.setDrawContextMenu([this](entt::entity e) {
    if (ImGui::MenuItem("Generate this layer"))
        m_engine.generateLayer(e);
});

// Accept ResourcesPanel drag payload ("OFKIT_RESOURCE") on a layer row.
// ofxKit stays domain-agnostic — the host binds media / refuses protected layers.
m_layers.setOnResourceDrop([this](entt::entity layer, entt::entity resource) {
    m_engine.placeResourceOnLayer(layer, resource);
});
```

`ResourcesPanel` starts an ImGui drag with payload tag `OFKIT_RESOURCE`
(`uint32_t` entity id). Dropping onto a layer row invokes `setOnResourceDrop`
when set.

---

## Hierarchy — how it works

Layers are stored as entities in an `entt::registry`.  Structure is encoded
via `ecs::Relationship` (a zero-allocation doubly-linked sibling list):

```
parent (entt::null = root)
first_child  ←→  prev/next_sibling chain
children_count
```

The panel finds the **first root** (entity with
`Relationship.parent == null && Relationship.prev_sibling == null`), then
walks the sibling chain **last→first** (and children the same way) so the
**top of the list is the front** — matching `drawLayerContents` (later
siblings paint on top). Move up / drag above = bring forward.

Visibility is **inherited**: if a parent is hidden, all its descendants are
skipped by `LayerSystem::visibleLayers()` and
`ImageToPath::isEffectivelyVisible()` regardless of their own `visible` flag.

Example tree:

```
Layer 1          root
  Fill           child of Layer 1
  Mask           child of Layer 1
Layer Group      root
  Sub-layer A    child of Layer Group
Layer 2          root
```

---

## Drag-and-drop zones

Each row is split into three vertical hit zones:

| Mouse position | Zone     | Effect                                 |
|---------------|----------|----------------------------------------|
| Top third      | `Before` | Insert above in the list (bring forward / later sibling) |
| Middle third   | `Into`   | Reparent dragged as child of this row  |
| Bottom third   | `After`  | Insert below in the list (send backward / earlier sibling) |

Visual feedback: a **blue line** for `Before`/`After`, a **highlight rect**
for `Into`.

The Up ▲ / Down ▼ toolbar buttons move toward the top / bottom of the list
(bring forward / send backward).

---

## `ecs::LayerSystem`

`LayerSystem` (in `ofxEnTTKit`) does the same DFS traversal once per frame
and exposes two pre-built lists:

```cpp
auto* ls = systems.addSystem<ecs::LayerSystem>();

// In draw / render:
for (entt::entity e : ls->visibleLayers()) {
    // e and all its ancestors are visible
}

for (entt::entity e : ls->allLayers()) {
    // every layer entity in DFS order
}
```

Register it **first** in `SystemManager` so other systems can consume the
lists without re-traversing.

---

## `ofkitty::ReorderDragDrop`

The three-zone drop logic is also available as a standalone helper for any
reorderable tree or list:

```cpp
#include "ReorderDragDrop.h"

// Call once per row, immediately after the row's selectable / tree node:
auto r = ofkitty::ReorderDragDropRow(
    "MY_PAYLOAD",          // unique tag — scopes this drag-drop group
    entity,                // entity this row represents
    lc.name.c_str(),       // text shown in the drag tooltip
    rowMinY, rowMaxY);     // screen-space Y extents of the row

if (r.accepted) {
    switch (r.zone) {
    case ofkitty::DropZone::Before:
        reorder(r.dragged, r.target, /*insertBefore=*/r.target);
        break;
    case ofkitty::DropZone::Into:
        reparent(r.dragged, /*newParent=*/r.target);
        break;
    case ofkitty::DropZone::After:
        reorder(r.dragged, r.target, /*insertBefore=*/nextSiblingOf(r.target));
        break;
    }
}
```

`rowMinY` / `rowMaxY` are typically obtained by saving
`ImGui::GetCursorScreenPos().y` before the item and adding
`ImGui::GetFrameHeight()`.

For **flat index lists** (pipeline steps, effect chains, SendFx slots), use
`ReorderDragDropIndexRow` via [`ChainEditor`](chain-editor.md) instead.

---

## `ImageToPath` — layer management API

When using `ofxPlotter`, call these helpers instead of manipulating
`ecs::Relationship` directly.  Each one wires Relationship links **and**
rebuilds the internal `layerOrder` DFS cache.

```cpp
// Add a new root layer (or a child if parent is given)
entt::entity e = engine.addLayer("Fill",  entt::null);
entt::entity c = engine.addLayer("Mask",  e);          // child of Fill

// Remove a layer and all its descendants
engine.removeLayer(e);

// Move / reparent a layer
// insertBefore == entt::null  →  append as last child of newParent
engine.reparentLayer(child, newParent, insertBefore);
```
