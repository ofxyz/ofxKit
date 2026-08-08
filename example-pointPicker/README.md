# Point Picker Example (ofxKit)

Demonstrates **sub-element (vertex) selection** on a 3D mesh using the ofxKit Runtime model:

1. The bunny (`lofi-bunny.ply`) lives on an ECS entity with `mesh_component`.
2. Press **Tab** to enter Edit mode.
3. **Click** near a vertex to select it (screen-space nearest pick).
4. The **Properties** panel shows the **Point** section (index, position, normal/color/uv when present).
5. Drag the **ImGuizmo** translate handle at the vertex to move it (undo: Ctrl/Cmd+Z).

This replaces the stock openFrameworks tutorial loop with the shared `SubSelection` + `PointInspector` pipeline used by path anchor editing in ofxVectorKit.

## Build (MSYS2)

```bash
cd examples/3d/pointPickerExample
make Release
make run
```

See `addons/ofxKit/docs/point-selection.md`.
