# Toolbar groups

The Toolbar is a shared `registerToolbarItem()` surface. Built-in **groups** keep related tools clustered with separators between them.

## Ownership

| Group id | Constant | Owner | Tools |
|---|---|---|---|
| `gizmo` | `ToolbarGroups::Gizmo` | **ofxKit** | Translate, Rotate, Scale, Universal, World/Local |
| `select` | `ToolbarGroups::Select` | **ofxKit** | Select / Direct Selection flyout, Camera tool (+ generic callback Select) |
| `ruler` | `ToolbarGroups::Ruler` | **ofxKit** | Main canvas rulers, scene rulers (F2); panel toggles via callbacks |
| `path` | `VectorToolbarGroups::Draw` | **ofxVectorKit** | Bezier Pen (+ future vector draw tools) |
| `stroke` | `VectorToolbarGroups::Stroke` | **ofxVectorKit** | Stroke colour + width popup |
| `modify` | `VectorToolbarGroups::Modify` | **ofxVectorKit** | Smooth / Simplify / Resample / Blend (interpolation) |

3D gizmo items register only when `enableToolbarGizmoTools()` or `enableAllBuiltInWindows()` is used (call from `ofApp::setup()` before it returns).

## Subtool flyouts (`registerToolGroup`)

Cluster mutually-exclusive tools behind a single button with an Illustrator-style
flyout. Press-and-hold or right-click the button to reveal the members; the face
shows whichever member is active. ofxKit's built-in **Select / Direct Selection**
group is registered this way:

```cpp
ofkitty::registerToolGroup("ofkitty.selectgroup", ToolbarGroups::Select,
    {{"ofkitty.select",       ICON_FA_MOUSE_POINTER, "Select (V)",          "",
      onSelect, isSelectActive},
     {"ofkitty.directselect", ICON_FA_DRAW_POLYGON,  "Direct Selection (A)", "",
      onDirect, isDirectActive}});
```

The first member (or the active one) becomes the button face. See
[tools.md](tools.md) and [point-selection.md](point-selection.md).

## Vector path apps (ofxVectorKit)

Minimal setup — Select + Pen via `ofxVectorKit::registerWith()`:

```cpp
#include "ofxVectorKit.h"

ofxVectorKit::ofxVectorKit m_vectorKit;

void ofApp::setup() {
    m_vectorKit.registerWith(runtime(), {
        .pathConfig      = &m_config,
        .toolbarIdPrefix = "myapp.path",
    });
}
```

Optional stroke toolbar (binds to `path_component::strokeColor` / `strokeWidth` or any `ofColor&` + `float&`):

```cpp
ofkitty::StrokeToolbarState stroke {layerColor, m_strokeWidth};

m_vectorKit.registerWith(runtime(), {
    .pathConfig = &m_config,
    .stroke     = &stroke,
});
```

Each frame (any ImGui window):

```cpp
ofkitty::drawStrokeToolbarPopup(stroke);
```

## Plotter / path editor apps (ofxPlotterKit)

One-call composite bundle — Select + Pen + ruler + stroke:

```cpp
#include "ofxPlotterKit.h"

runtime().addPostSetupHook([this](ofxImGui::Gui&) {
    ofkitty::StrokeToolbarState stroke {layerColor, m_strokeWidth};

    plotter::kit::registerPlotterEditorToolbar({
        .pathConfig = m_vectorConfig,
        .idPrefix   = "plotter.editor",
        .panel      = &m_pathEdit.panelView(),
        .stroke     = &stroke,
        .mainView   = m_mainView,
        .runtime    = &runtime(),
    });

    runtime().setWindowVisible("Toolbar", true);
});
```

Mirror the same icon tools inside a docked path panel:

```cpp
plotter::kit::drawPlotterEditorToolbarInline();
```

## Path panel (pan / zoom / paper bounds)

`OfPathEditSession::drawPanel()` uses `PathEditorPanelView`:

- Paper rectangle stays framed in the panel (soft pan clamp).
- Scroll zoom, middle / Alt+LMB pan, double-click fit.
- Optional rulers via `panelView().showRulers` or ruler toolbar items.

```cpp
m_pathEdit.setPanelContentSize({m_paperW, m_paperH}, "mm");
```

## À la carte registration

```cpp
// ofxKit — generic Select
ofkitty::registerSelectToolbarItem("app.select", onSelect, isActive);

// ofxVectorKit — Pen (+ future draw tools)
ofkitty::registerVectorDrawToolbarItems(config, "app.draw");

// ofxKit — scene / main-view rulers (+ optional panel callbacks)
ofkitty::registerRulerToolbarItems({.mainView = mainView, .runtime = &runtime()}, "app.ruler");

// ofxVectorKit — panel ruler toggle helper
ofkitty::registerPathPanelRulerToolbar(panel, "app.panel.ruler");

// ofxVectorKit — stroke popup
ofkitty::registerStrokeToolbarItems(strokeState, "app.stroke");

runtime().setWindowVisible("Toolbar", true);
```

**Note:** `StrokeToolbarState` edits raw `ofColor&` + `float` width on a vector path. ECS `fill_component` / `stroke_component` paint references are a separate concern (paint model in **ofxEnTTKit**, editors in **ofxEnTTInspector**).
