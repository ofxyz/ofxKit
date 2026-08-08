# Addon boundaries

The single source of truth for **where new code belongs** in the ofKitty stack.
For the list of addons themselves, see [supported-stack.md](supported-stack.md).

## The four layers

```mermaid
flowchart TB
  subgraph layer1 [Data]
    EnTTKit["ofxEnTTKit<br>components + systems<br>OF types as ECS"]
  end
  subgraph layer2 [Properties]
    Inspector["ofxEnTTInspector<br>scalar + custom field UI<br>binds visitFields"]
  end
  subgraph layer3 [Shell]
    Kit["ofxKit<br>Scene + Properties host<br>selection + undo + chrome<br>generic spatial infra"]
  end
  subgraph layer4 [Domain]
    DocumentKit["ofxDocumentKit<br>.ofdoc I/O + session"]
    VectorKit["ofxVectorKit<br>path pen / direct select"]
    CodeKit["ofxCodeEditorKit<br>code editor window"]
    OtherKits["other *Kit addons<br>plotter, MIDI, timeline..."]
  end
  EnTTKit --> Inspector
  Inspector --> Kit
  EnTTKit --> DocumentKit
  Kit --> DocumentKit
  Kit --> VectorKit
  Kit --> CodeKit
  Kit --> OtherKits
```

**ofxKit is the edit-mode shell, not "the editor that edits openFrameworks."**
openFrameworks is captured by the *stack*: data is ECS components (ofxEnTTKit),
fields are edited by ofxEnTTInspector, durable field codecs live next to components
in ofxEnTTKit (`visitFields` / `json::toJson`), project files are owned by
**ofxDocumentKit**, and domain manipulation comes from *Kit addons. ofxKit only
hosts the universal chrome.

## What ofxKit core ships (the rule)

ofxKit owns only universal edit-mode chrome — things every ECS app needs
regardless of domain:

- `Runtime::attach`, Edit Mode, dockspace, menus
- Scene hierarchy panel
- Properties panel **host** (calls `inspector::inspectEntity`)
- Selection + `SubSelection` hooks
- Undo stack, shortcuts, preferences, status bar
- File dialog API (open/save, like any DCC needs)
- 3D gizmo, entity pick, 2D view infra, rulers, generic Select tool
- Generic reusable widgets: LayersPanel, ChainEditor, ResourcesPanel

Everything domain-specific is **out** of core and lives in a *Kit addon:

- Path Pen / Direct Selection → `ofxVectorKit`
- Code / text file editor window → `ofxCodeEditorKit`
- Plotter pipeline UI → `ofxPlotterKit`

Default built-in set stays minimal: `runtime().enableBuiltInWindows()` registers
only Scene + Properties. Everything else is opt-in via `enableBuiltInWindow(...)`
or a domain kit's `registerWith(runtime)`.

## Three editing modes

Contributors confuse these constantly. They are not interchangeable:

1. **Property editing** — numbers, colors, enums, file paths. Owned by
   **ofxEnTTInspector**, shown in the Properties panel. A rectangle's width is a
   property.
2. **Entity-spatial editing** — move / rotate / scale a whole entity. Owned by
   **ofxKit** (gizmo, 2D handles, pick).
3. **Sub-element-spatial editing** — reshape geometry *inside* an entity (path
   anchors, mesh verts). Requires canvas tools + `SubSelection` hooks → owned by
   a **domain *Kit** (e.g. `ofxVectorKit`). A bezier's control-point topology is
   spatial, not a property.

## The Kit integration contract (own by reference, never re-export)

This is the rule that keeps "glue" minimal. When a kit adds a feature to the
shell, follow it exactly:

- **A Runtime-agnostic widget/panel lives in its widget addon, not the shell or
  the kit.** If a panel only needs ImGui + injected callbacks, it belongs in the
  ImGui widget addon (e.g. `TextEditorPanel` lives in `ofxImGuiTextEdit`).
- **A kit never re-exports the panel's methods.** It exposes at most:
  - `registerWith(Runtime&, Options)` — wire the few shell touch-points **once**
    (file dialogs, a window slot, a font), and
  - an accessor like `panel()` returning the underlying widget by reference.
  Callers talk to the panel directly; they do not go through the Runtime.
- **The shell (ofxKit) owns none of it** — no member, no forwarders, no
  registration for domain features.

### Anti-pattern (what we removed)

The Code Editor used to be owned by the Runtime, which re-exported ~13
`codeEditor*` forwarders (`codeEditorSetText`, `codeEditorGetText`, …) onto a
hidden `m_codeEditor` member. That is glue that scales with
`methods × consumers`.

### Pattern (what to do instead)

```cpp
// ofxImGuiTextEdit (widget addon) — owns the panel, no Runtime dependency.
class TextEditorPanel { /* setText/getText/draw/... */ };

// ofxCodeEditorKit (kit) — the ENTIRE integration surface.
class CodeEditorKit {
public:
    void registerWith(ofkitty::Runtime& rt, Options = {}); // dialogs + window + font, once
    TextEditorPanel& panel();                              // direct access, no re-export
};

// App code — talk to the panel directly.
m_codeKit.registerWith(runtime());
m_codeKit.panel().setText(src, TextEditor::LanguageDefinitionId::Glsl);
```

`ofxVectorEditor → ofxVectorKit` and `ofxImGuiTextEdit → ofxCodeEditorKit` are the
two reference implementations of this contract.

## Kit addon checklist (`ofx-X-Kit`)

A domain kit may contain:

- components (if not already in `ofxEnTTKit`) + `ecs::registerComponent<T>()`
- systems registered against the active registry
- domain windows / canvas tools
- a `registerWith(runtime)` entry point following the contract above

A domain kit must **not** add domain windows/tools to ofxKit core.

## Coverage matrix: component → inspector → document → spatial kit

"Picker registry ≠ inspector dispatch." A component can exist and even have a
`registerProperties` overload, yet not be dispatched in
[entity_inspector.cpp](../../ofxEnTTInspector/src/entity_inspector.cpp).

Durable fields are defined once in ofxEnTTKit (`visitFields` + JSON codecs).
ofxDocumentKit registers thin binders; ofxEnTTInspector binds UI labels from the
same tables where practical.

| Component family | Inspector | DocumentKit | Spatial kit |
|------------------|-----------|-------------|-------------|
| Hierarchy / transform / layer / paints | yes | yes | ofxKit gizmo |
| Properties-wired 2D (`path`, `polyline`, shapes, `sprite`, `text_2d`, …) | yes | yes | `ofxVectorKit` for path |
| Extended 2D (`grid`, `star`, `arrow`, …) | yes | yes | — |
| Filters / generators / animation / music / hardware / … | yes (where dispatched) | yes (POD durable) | — |

Currently wired in Properties (2D graphics): `path`, `polyline`,
`rectangle`, `circle`, `ellipse`, `line`, `triangle`, `polygon`, `arc`,
`bezier_curve`, `spline`, `sprite`, `text_2d`, `star`, `regular_polygon`,
`ring`, `cross`, `heart`, `vesica_piscis`, `flower_of_life`, `metatrons_cube`,
`soft_mask`, `grid`, `progress_bar`, `arrow`.

Spatial reshape (anchors/handles) for `path` is **not** a Properties feature — it
requires `ofxVectorKit` canvas tools.

## FAQ

**Why isn't the vector editor in ofxKit core?** Path pen / direct selection is
sub-element-spatial editing — domain-specific. It lives in `ofxVectorKit` and
registers via `registerWith(runtime)`.

**Why isn't the code editor in ofxKit core?** Same reason, symmetric answer: a
file/text editor is a domain tool. The widget+panel live in `ofxImGuiTextEdit`;
the Runtime integration is `ofxCodeEditorKit`.

**Where do I add support for a new OF type?** Component in `ofxEnTTKit` → field
UI in `ofxEnTTInspector` (and dispatch it in `entity_inspector.cpp`) → add a
domain *Kit only if it needs canvas manipulation beyond scalar fields.

**How do invalidate / dirty flags work?** Dirty-only — see
[dirty-state.md](dirty-state.md). Document unsaved edits use DocumentKit’s
`DirtyTracker`; entity caches use `ecs::dirty_component` or a `bool dirty` field.
