# ofxKit — Built-in Tools

ofxKit ships two integrated shell tools that every ECS app can use regardless of
domain.

| Tool                 | Addon back-end       | Open via         |
|----------------------|----------------------|------------------|
| Select / Direct Select | (core)             | Toolbar flyout · `V` / `A` |
| Camera / Orbit       | (core)               | Toolbar · `C` · hold `Space` |
| File Dialog          | `ofxImGuiFileDialog` | API call         |
| Gizmo                | `ofxImGuizmo`        | Auto in Viewport windows; opt-in for main scene |

The **Select** (black arrow) and **Direct Selection** (white arrow) tools share
one Illustrator-style toolbar flyout (press-and-hold or right-click to switch).
Select picks whole objects; Direct Selection picks sub-objects (mesh vertices,
2D shape points). Both support click-pick and rubber-band **marquee** box-select
(hold **Shift** to add). See [point-selection.md](point-selection.md).

Domain editors are **not** in ofxKit core — they are *Kit addons that integrate
via `registerWith(runtime)` (see [addon-boundaries.md](addon-boundaries.md)):

- **Code editor** (window, find/replace, syntax highlighting) → `ofxCodeEditorKit`, built on `ofxImGuiTextEdit`.
- **Path editing** (Path Editor window, Pen / Direct Selection) → [`ofxVectorKit`](https://github.com/ofxyz/ofxVectorKit).

---

## File Dialog

A cross-platform, Dear ImGui-native file browser (no system dependencies, no
`zenity`, no OS sheet).

### Open a file

```cpp
runtime().openFileDialog(
    "open_img",               // unique key
    "Open Image",             // dialog title
    ".png,.jpg,.gif,.tga",    // filter string
    [this](const std::string& path) {
        image.load(path);
    });
```

### Save a file

```cpp
runtime().saveFileDialog(
    "save_shader",
    "Save Shader",
    ".glsl,.vert,.frag",
    "untitled.glsl",          // default file name
    [this](const std::string& path) {
        ofSaveTextFile(path, shaderSource);
    });
```

Dialogs are processed inside the ImGui block every frame — just call the API
and the dialog appears automatically. Multiple dialogs can be queued with
distinct keys; they are shown one at a time (modal).

---

## Transform Gizmo (ofxImGuizmo)

A 3-D translate/rotate/scale manipulator drawn over the selected entity's node.

### In Viewport windows

Gizmos are drawn automatically inside every Viewport window when an entity with
spatial components (`LocalTransform` / `GlobalTransform`) is selected. No extra code is needed.

### In the main OF scene

Use a plain **`ofCamera`** (not `ofEasyCam`). Supply it once in `setup()`, then
draw inside `cam.begin()` / `cam.end()` each frame:

```cpp
ofCamera cam;   // ofxKit drives navigation — do NOT use ofEasyCam here

void ofApp::setup()
{
    ofkitty::Runtime::attach(window, shared_from_this());
    runtime().setSceneCamera(&cam);
    runtime().setSceneCameraDistance(420.f);   // optional: pivot at origin, 420 back
}

void ofApp::draw()
{
    cam.begin();
    drawScene();
    cam.end();
}
```

`ofCamera::begin()` caches the oriented projection matrix; the gizmo reads it directly from the camera — no extra per-frame capture call is needed.

The gizmo is then rendered on the ImGui foreground draw list, clipped to the work area (below menu bar, above status bar).

### Scene navigation (camera controller)

ofxKit owns scene navigation through its own ImGui-routed controller, so camera
input never fights selection, the marquee, the gizmo, or ImGui panels. This
replaces `ofEasyCam` while keeping the same feel (arcball orbit, distance-scaled
pan/dolly/zoom):

| Gesture                         | Action |
|---------------------------------|--------|
| **Alt + left-drag**             | Orbit  |
| **Alt + Shift + left-drag**     | Pan (truck) |
| **Middle-drag**                 | Pan (truck) |
| **Right-drag**                  | Dolly  |
| **Scroll wheel**                | Zoom (to cursor) |
| **Plain left-drag** + Camera tool / hold **Space** | Orbit |
| **Shift + left-drag** + Camera tool / hold **Space** | Pan (truck) |

Plain left-drag is reserved for selection (click-pick / marquee). To navigate
with a plain left-drag, switch to the **Camera** tool (**C**) — it orbits, and
**Shift+left-drag** pans (handy on a trackpad with no middle button). Or just
hold **Spacebar** for a momentary orbit. Pan and dolly are always available on
middle-drag and right-drag in every tool.

**Zoom to cursor:** the scroll wheel zooms toward the world point under the
mouse and re-centres the orbit pivot there, so you can zoom into a detail and
keep orbiting around it. Turn this off (zoom toward centre) in
Preferences → openFrameworks → Camera.

App-config (pivot, distance, up-axis):

```cpp
runtime().setSceneCameraTarget({0, 0, 0});   // orbit pivot
runtime().setSceneCameraDistance(420.f);      // frame distance from target
runtime().setCameraUpAxis({0, 1, 0});         // Y-up vs Z-up scenes
runtime().resetSceneCamera();                 // restore the home framing
```

**Feel/tuning lives in Preferences → openFrameworks → Camera** (inertia,
friction, orbit/pan/zoom sensitivity, auto-frame, double-click reset, world-up
vs camera-up orbit). These persist in `appPrefs.json`. Apps can also override
them programmatically:

```cpp
runtime().enableCameraInertia(true);
runtime().setCameraDrag(0.9f);
runtime().setCameraAutoDistance(true);         // auto-frame when no distance set
runtime().setCameraDoubleClickReset(true);
runtime().setCameraOrbitSensitivity(1.f);
runtime().setCameraPanSensitivity(1.f);
runtime().setCameraZoomSensitivity(1.f);
runtime().setCameraRelativeYAxis(false);       // world-up vs camera-up orbit
```

If you don't set a distance and auto-distance is on (default), the controller
frames the scene from `ofCamera::getImagePlaneDistance()` on the first frame.

### Menu and keyboard shortcuts

In Edit mode, use **Edit →** (Translate, Rotate, Scale, Universal, World / Local) or:

| Key | Action                          |
|-----|---------------------------------|
| W   | Translate                       |
| E   | Rotate                          |
| R   | Scale                           |
| X   | Toggle World / Local space      |

The optional **Toolbar** built-in shows the same operations as icon buttons.

### API

```cpp
runtime().setGizmoOperation(Runtime::GizmoOperation::Translate);
runtime().setGizmoOperation(Runtime::GizmoOperation::Rotate);
runtime().setGizmoOperation(Runtime::GizmoOperation::Scale);
runtime().setGizmoOperation(Runtime::GizmoOperation::Universal);

runtime().setGizmoMode(Runtime::GizmoMode::World);
runtime().setGizmoMode(Runtime::GizmoMode::Local);
```

---

## Code Editor (moved to ofxCodeEditorKit)

The syntax-highlighted text/code editor window is no longer an ofxKit built-in.
The widget and its panel live in [`ofxImGuiTextEdit`](https://github.com/ofxyz/ofxImGuiTextEdit)
(backed by [ImGuiColorTextEdit](https://github.com/santaclose/ImGuiColorTextEdit)),
and the Runtime integration lives in `ofxCodeEditorKit`.

Following the [Kit integration contract](addon-boundaries.md#the-kit-integration-contract-own-by-reference-never-re-export),
you own the panel by reference instead of calling `runtime().codeEditor*`:

```cpp
#include "ofxCodeEditorKit.h"

ofxCodeEditorKit::CodeEditorKit m_codeKit;

void ofApp::setup() {
    m_codeKit.registerWith(runtime());            // wires file dialogs + window + font once
    m_codeKit.panel().setText(myShader.getSource(),
                              TextEditor::LanguageDefinitionId::Glsl);
}

// Read back edited source
std::string src = m_codeKit.panel().getText();
```

---

## Path Editor (moved to ofxVectorKit)

The bezier Path Editor window and the Pen / Direct Selection vector tools are no
longer part of ofxKit core. They live in the [`ofxVectorKit`](https://github.com/ofxyz/ofxVectorKit)
addon, which wraps `ofxVectorEditor` with ofxKit ECS glue.

- Setup and `registerWith()`: ofxVectorKit `docs/setup.md`
- Tools, modifiers, toolbar groups: ofxVectorKit `docs/toolbar.md`
- `OfPathEditSession`, ECS `path_component` binding: ofxVectorKit `docs/path-editing.md`
- Reference app: `ofxVectorKit/example-pathEditor`

---

## Adding these addons to your own project

Add them to your `addons.make`:

```
ofxImGuiFileDialog
ofxImGuiTextEdit
ofxImGuizmo
ofxKit
```

No extra include is needed in your `ofApp.h` — `ofxKit.h` pulls the tool headers
transitively. For vector path editing, also add `ofxVectorEditor` and `ofxVectorKit`.
