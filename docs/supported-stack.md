# ofKitty supported stack

ofKitty is a **stack of addons**, not a single package. This file lists what ships with ofKitty: the packages we maintain, test together, and
document. For the *rules* of what belongs where, see
[addon-boundaries.md](addon-boundaries.md).

## What the tiers mean

- **Required spine** — the minimum to attach the Runtime and edit ECS scenes.
- **Shell utilities** — generic ImGui backends that ofxKit integrates (file dialog, gizmo, text widget). Not domain-specific.
- **Domain *Kit addons** — optional; each wraps a feature and integrates via `registerWith(runtime)`. One owns a workflow.
- **Embedded kit headers** — *Kit glue that lives inside a parent addon (not yet a separate folder).
- **Proposed / not yet shipped** — tracked for contributors; not in the install script.

## Required spine (every ofKitty app)

| Addon | Layer | Role |
|-------|-------|------|
| `ofxEnTT` | foundation | EnTT ECS library |
| `ofxImGui` | foundation | ImGui host for openFrameworks |
| `ofxImGuiStyle` | foundation | themes (`ImTheme`) + bundled fonts/icons (`ImFonts`) |
| `ofxEnTTKit` | data | OF types as ECS components + systems; `ofxNode`; `ecs::Entity` / `ecs::spawn` |
| `ofxEnTTInspector` | properties | per-component field UI + reflection |
| `ofxKit` | shell | Scene, Properties host, selection, undo, chrome, spatial infra |

## Shell utilities (used by ofxKit, not domain-specific)

| Addon | Used for |
|-------|----------|
| `ofxImGuiFileDialog` | `runtime().openFileDialog` / `saveFileDialog` |
| `ofxImGuizmo` | 3D transform gizmo |
| `ofxSwatches` | color swatch library (palettes; used by ofxEnTTInspector's swatch inspectors) |
| `ofxImGuiTextEdit` | `TextEditor` widget + `TextEditorPanel` / `TextEditorView` (the code editor lives here; `ofxCodeEditorKit` adds the Runtime glue) |

## Domain *Kit addons (optional, `registerWith` pattern)

| Addon | Wraps | Domain | In repo? | Example |
|-------|-------|--------|----------|---------|
| `ofxDocumentKit` | ofxEnTTKit codecs | `.ofdoc` project I/O, dirty, File menu | yes | `example-document` |
| `ofxVectorKit` | `ofxVectorEditor` | path / vector spatial editing | yes | `example-pathEditor` |
| `ofxCompositorKit` | ofxEnTTKit layers + FBO passes | layer masks, bake groups, SVG/CSS blend modes | yes | `example-compositor`; PixelPlotterv2 |
| `ofxCodeEditorKit` | `ofxImGuiTextEdit` | code / text file editor window | yes | `example-codeEditor` |
| `ofxPlotterKit` | `ofxVectorKit` + plotter libs | CNC / plotter pipeline | yes | — |
| `ofxMidiKit` | `ofxMidi` | MIDI ports + ECS | yes | — |
| `ofxDexedKit` | `ofxDexed` | Dexed synth inspector | yes | — |
| `ofxAbletonLinkKit` | `ofxAbletonLink` | Link tempo sync | yes | — |
| `ofxSQLiteKit` | `ofxSQLite` | SQLite connections / queries + result window | yes | `example-sqlite` |
| `ofxVariableFont` | ImVarFont (`varfont_gl`) | variable-font axes + ofPath / GPU preview | yes | `example/` viewer, `example-ofKitty` modulator graph |

## Related domain addons (not *Kit, ofKitty-friendly)

| Addon | Wraps | Domain | Example |
|-------|-------|--------|---------|
| `ofxSQLite` | SQLiteCpp | fluent SQLite query API | used by `ofxSQLiteKit` |
| `ofxDrawBot` | ofxBlend2D + ofxPython3 | 2D DrawBot live coding | `example-drawbot` |
| `ofxDrawBot3D` | ofxManifold + ofxPython3 | Live-scripted solid CAD (Chisel-like) | `example-drawbot3d` |
| `ofxManifold` | Manifold CSG | Solid booleans / extrude / revolve | `example-boolean` |

## Related spine addons (not shell, not *Kit)

| Addon | Role |
|-------|------|
| `ofxEnTTStateCollector` | preset / state capture via inspector reflection |

## Embedded kit headers (glue inside a parent addon)

| Header | Parent addon | Notes |
|--------|--------------|-------|
| `ofxBulletKit.h` | `ofxBullet` | ECS BulletSystem |
| `ofxPBDKit.h` | `ofxPBD` | cloth / XPBD |
| `ofxImGuiMidiMapperKit.h` | `ofxImGuiMidiMapper` | MIDI mapping UI |

## Minimal `addons.make` by app type

- **Scene editor only** — spine (`example-empty`).
- **3D DCC** — spine + shell utilities (`example-ofKitty`).
- **Vector / path app** — spine + `ofxVectorEditor` + `ofxVectorKit` (`ofxVectorKit/example-pathEditor`).
- **Layer compositing (masks / blends / bake groups)** — spine + `ofxCompositorKit` (`ofxCompositorKit/example-compositor`).
- **With a code editor** — spine + `ofxImGuiTextEdit` + `ofxCodeEditorKit` (`ofxCodeEditorKit/example-codeEditor`).
- **Live 3D CAD** — spine + `ofxManifold` + `ofxDrawBot3D` + `ofxPython3` + code editor (`ofxDrawBot3D/example-drawbot3d`).

## Maturity legend

Supported · Beta · Experimental · Proposed

## Maintenance rule

When a new *Kit addon lands or a proposed addon ships, update this file in the
**same PR**. `addon-boundaries.md` links here for the inventory; this file stays
inventory-only, boundaries stays rules-only.
