# Window / canvas export

Every ofKitty app gets **File ▸ Export** from the runtime menu bar, with image,
document, and 3D-geometry formats. No per-app wiring is required.

- **Image / document** — **PNG… / JPG… / PDF…**
- **3D geometry** — **Scene as PLY… / Scene as OBJ… / Selected as PLY…**

## Scope (Include UI / chrome)

There's an **Include UI / chrome** checkbox right at the top of the **File ▸ Export**
menu (it mirrors *Preferences ▸ Appearance* and persists to `appPrefs.json`).

| Setting | PNG / JPG | PDF |
|---------|-----------|-----|
| **Off** (default) | Grabs the **scene** (passthru central-node region) — panels excluded | Vector **OF scene only** (`ofApp::draw()`) |
| **On** | Grabs the **full window** as shown (menu, panels, status bar) | OF scene + **ImGui UI** replayed into the PDF |

The scene rect is resolved every frame from the dockspace central node, so
scene-only capture works for **pure-3D apps** too (no MainView2D required).

The raster grab is deferred a couple of frames after the save dialog closes so the
modal's dimming overlay is never captured (no more greyed-out exports).

## Formats

- **PNG / JPG** — raster via `ofImage::grabScreen()` after the ImGui frame is drawn.
- **PDF** — vector via `ofBeginSaveScreenAsPDF()` / `ofEndSaveScreenAsPDF()` (requires
  openFrameworks built with Cairo / `OF_CAIRO`). When chrome is included, solid ImGui
  shapes are emitted as vector fills; font glyphs and icons use the ImGui font atlas
  (bitmap, not true vector text).
- **PLY / OBJ (3D geometry)** — every `mesh_component` entity (or just the current
  selection) is baked to **world space** via `ecs::entityWorldMatrix()` and merged
  into one mesh. PLY uses `ofMesh::save()`; OBJ is written with positions, normals, and
  triangle faces. Vertex colours and texcoords are carried into PLY when present.

## Limitations

- Custom **FBO / shader** renderers (e.g. some stroke effects) may not appear in PDF
  vector output — they still appear in PNG/JPG grabs of the backbuffer.
- PDF export is one frame behind the menu click (export begins on the next draw).
- Document kits should inject New/Open/Save via `addFileMenuExtra` into the built-in
  **File** menu (alongside Export). Prefer that over a second `addMenuBarGroup("File")`.

## API

```cpp
using EF = ofkitty::Runtime::ExportFormat;

// Image / document (scope follows appPrefs().includeChromeInExports):
runtime().exportWindow(EF::Png, path);

// 3D geometry (selectedOnly = true exports just the current selection):
runtime().exportMesh(EF::Ply, path, /*selectedOnly=*/false);
runtime().exportMesh(EF::Obj, path, /*selectedOnly=*/true);
```
