# Source map

Where to find ofxKit Runtime implementation code. User-facing docs are in this folder; this file is the contributor index.

---

## Quick index

| Feature | User doc | Primary source | Related |
|---------|----------|----------------|---------|
| Status bar | [status-bar.md](status-bar.md) | [`src/Runtime_statusbar.cpp`](../src/Runtime_statusbar.cpp) | Called from `Runtime.cpp::drawOverlay` |
| Status bar progress slot | — | [`src/ProgressWindow.cpp`](../src/ProgressWindow.cpp) | `attachStatusBarItem`, `drawInStatusBar` |
| Status item visibility (Preferences page) | [preferences.md](preferences.md) | [`src/Runtime_preferences.cpp`](../src/Runtime_preferences.cpp) | `drawPrefsStatusBar` |
| Preferences window | [preferences.md](preferences.md) | [`src/Runtime_preferences.cpp`](../src/Runtime_preferences.cpp) | `appPrefs.json` load/save |
| Data paths / portable JSON | [data-paths.md](data-paths.md) | [`src/OfDataPath.cpp`](../src/OfDataPath.cpp) | `normalizeDataPath`, `Runtime::dataPath` |
| Main menu bar | [menu-bar.md](menu-bar.md) | [`src/Runtime.cpp`](../src/Runtime.cpp) | `renderMainMenuBar`, `renderEditMenu` |
| Dockspace host | [dockspace.md](dockspace.md) | [`src/Runtime.cpp`](../src/Runtime.cpp) | `drawOverlay`, `DockSpaceOverViewport` |
| Default dock layout / workspaces | [dockspace.md](dockspace.md) | [`src/Runtime_workspace.cpp`](../src/Runtime_workspace.cpp) | `buildDefaultDockLayout`, `drawWorkspaceMenu` |
| Full-window rulers | [rulers.md](rulers.md) | [`src/Runtime_rulers.cpp`](../src/Runtime_rulers.cpp) | F2 / View → Rulers |
| Per-panel rulers | [rulers.md](rulers.md) | [`src/RulerUtil.cpp`](../src/RulerUtil.cpp) | `drawRulersInRegion` |
| Built-in panels | [scene-window.md](scene-window.md), etc. | [`src/Runtime_panels.cpp`](../src/Runtime_panels.cpp) | Scene, Properties, Toolbar, … |
| File dialog, gizmo | [tools.md](tools.md) | [`src/Runtime_tools.cpp`](../src/Runtime_tools.cpp) | code editor extracted → `ofxImGuiTextEdit` (panel) + `ofxCodeEditorKit` (glue) |
| Theme / UI scale | [appearance.md](appearance.md) | [`src/Runtime_style.cpp`](../src/Runtime_style.cpp) | `ImTheme`, `appPrefs.json` |
| Undo / redo | [undo.md](undo.md) | [`src/UndoStack.cpp`](../src/UndoStack.cpp) | Edit menu in `Runtime.cpp` |
| Window registration API | [windows.md](windows.md) | [`src/Runtime_panels.cpp`](../src/Runtime_panels.cpp) | `registerWindow`, `registerBuiltInWindows` |
| System registry | README SystemRegistry | [`src/Runtime_systems.cpp`](../src/Runtime_systems.cpp) | `registerSystem`, `drawSystems`, Debug panel |
| Public API surface | — | [`src/Runtime.h`](../src/Runtime.h) | Singleton `ofkitty::runtime()` |

---

## `Runtime_*.cpp` split

The `Runtime` class is implemented across several translation units (all methods declared in `Runtime.h`):

```
Runtime.cpp              — lifecycle, drawOverlay, menu bar, dockspace host, main view 2D
Runtime_panels.cpp       — Scene, Properties, Toolbar, built-in window registration
Runtime_systems.cpp      — system lifecycle registry (update + named draw phases)
Runtime_tools.cpp        — file dialogs, viewport 2D, picking, gizmo
Runtime_style.cpp        — theme, UI scale, app name
Runtime_preferences.cpp  — Preferences window, page registry, appPrefs.json
Runtime_statusbar.cpp    — status bar registry and draw
Runtime_rulers.cpp       — full-window rulers
Runtime_workspace.cpp    — dock layout presets, workspace menu
Runtime_helpers.cpp      — small shared helpers (detail namespace)
```

Utility headers (declarations in `.h`, bodies in matching `.cpp`):

```
OfDataPath.cpp           — portable data-relative path normalize / resolve
ImGridGuides.cpp         — grid / margin / snap-guide overlay draw
layer_undo.cpp           — relationship snapshot undo helpers
CameraPickUtil.cpp       — camera ray pick for ECS selection
MultiPathEditBinding.cpp — merge / split path_component geometry
View2DState.cpp          — pan/zoom coordinate math
View2DMouseAdapter.cpp   — OF mouse events → View2DState
TransformHandle2DSystem.cpp — 2D bbox transform handles (ECS)
```

**Header-only exceptions:** `LayerStack.h` (templates), `Runtime.h` + `Runtime_*_types.h` (API surface), `Runtime_private.h` (detail inlines). The ImGradientHDR widget is vendored in **ofxEnTTInspector** (`widgets/ImGradientHDR.*`) and reused by the paint inspectors.

---

## `Runtime_*_types.h` split

Public data types are defined at namespace scope in topic headers. [`Runtime.h`](../src/Runtime.h) includes them and re-exports each as `Runtime::Type` so existing code using nested names keeps working.

```
Runtime_workspace_types.h  — WorkspacePreset
Runtime_window_types.h     — RuntimeWindow
Runtime_prefs_types.h      — AppPrefs, PreferencePage, PrefSerializer
Runtime_statusbar_types.h  — StatusItem
Runtime_toolbar_types.h    — ToolbarItem
Runtime_viewport_types.h   — ViewportInstance, MainView2D, ViewportRenderer
Runtime_gizmo_types.h      — GizmoOperation, GizmoMode
```

Include [`Runtime.h`](../src/Runtime.h) (or `ofxKit.h`) in app code — do not include the `*_types.h` headers directly unless you only need a struct without pulling in the full Runtime API.

---

## Adding a built-in status item

1. **Apps / addons** — call `runtime().registerStatusItem({...})` from `setup()` (see [status-bar.md](status-bar.md)).
2. **ofxKit core built-ins** — add to `Runtime::registerBuiltInStatusItems()` in [`Runtime_statusbar.cpp`](../src/Runtime_statusbar.cpp).

---

## Adding a Preferences page

Call `runtime().registerPreferencePage({...})` from your addon, or add a built-in page in `Runtime::registerBuiltInPreferencePages()` in [`Runtime_preferences.cpp`](../src/Runtime_preferences.cpp).
