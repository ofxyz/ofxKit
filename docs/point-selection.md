# Point (sub-element) selection in ofxKit

Generic model for selecting and inspecting **sub-elements** of an ECS entity — mesh vertices, path anchors, and future kinds (edges, faces).

## SubSelection (`SubSelection.h`)

Stored on `runtime().subSelection()`:

| Field | Meaning |
|-------|---------|
| `entity` | Owning ECS entity |
| `kind` | `Vertex`, `Anchor`, `Handle`, … |
| `indices` | Selected element indices |
| `primary` | Active index (last picked) |
| `sub` | Secondary index (e.g. path contour) |

Cleared automatically when entity selection changes (`runtime().select()` / `clearSelection()`).

API:

```cpp
runtime().setSubSelection(sel);
runtime().clearSubSelection();
runtime().selectSubElement(entity, SubElementKind::Vertex, index, /*add=*/shift);
runtime().pickMeshVertexAtScreen(cam, mousePx, viewport, maxPx, shift);
```

## Tools

Sub-element editing is gated by the active tool (see [tools.md](tools.md)):

- **Select** (`V`) — click-picks / marquee-selects whole **objects**.
- **Direct Selection** (`A`) — click-picks / marquee-selects **sub-objects**
  (mesh vertices, 2D points) on the selected entity.

The two share one toolbar flyout. Only one mode drives the gizmo at a time: the
Select tool transforms the object node; Direct Selection transforms the selected
vertices; the Camera tool shows no gizmo. Selecting a different entity clears any
stale point sub-selection.

## Mesh vertex picking

`ecs::pickMeshVertexEntity()` in `ofxEnTTKit` … `base_components.h` — screen-space nearest vertex (same idea as the stock `pointPickerExample`, with `ecs::entityWorldMatrix()`).

In Direct Selection, the Runtime tries vertex pick **before** entity pick on scene click (Edit mode, when the gizmo is not active).

## Marquee (box-select)

Plain left-drag in the scene draws a rubber-band rectangle (hold **Shift** to add):

- **Select tool** → `ecs::selectEntitiesInScreenRect` / `selectInScreenRect3D` —
  selects objects whose projected origin or bounding box falls in the rectangle.
- **Direct Selection** → `ecs::meshVerticesInScreenRect` /
  `selectMeshVerticesInScreenRect3D` — selects mesh vertices of the selected mesh.

(Alt/middle/right-drag are reserved for camera navigation, so the marquee never
fights the camera.)

## Point inspector

`registerPointInspector(kind, fn)` + `drawPointInspector()` — rendered at the top of the built-in **Properties** panel when a sub-selection is active.

Built-in handlers:

- **Vertex** — `mesh_component.m_mesh` position (local/world), normal, color, UV
- **Anchor** — registered by **ofxVectorKit** (`PathAnchorInspector.cpp`); edits the bound `OfPathEditSession` scratch path

## Path anchors (ofxVectorKit)

`OfPathEditSession::update()` mirrors the active editor’s anchor selection into `runtime().setSubSelection()`. Path apps with a custom Properties window should call `drawPointInspector(registry(), runtime().subSelection())` when appropriate (see ofxVectorKit's `example-pathEditor`).

## Vertex highlight + gizmo

- `drawVertexHighlight(registry, cam, subSelection, radiusPx)` — yellow rings at selected vertices (call after `cam.end()`).
- In **Direct Selection**, when a vertex sub-selection is active on the selected entity, the Runtime **ImGuizmo** manipulates the vertices (translate) instead of the entity's `LocalTransform`. Undo is pushed on gizmo release.
