# Dockspace and Central Node

## Source files

| What | File |
|------|------|
| Dockspace host each frame | [`src/Runtime.cpp`](../src/Runtime.cpp) (`drawOverlay`) |
| Default layout + workspace presets | [`src/Runtime_workspace.cpp`](../src/Runtime_workspace.cpp) |

See also [source-map.md](source-map.md).

---

When Edit mode is active, the Runtime creates a full-screen **ImGui dockspace** via `DockSpaceOverViewport`. The dockspace divides the window into docked panels on the sides and a **central node** — the unfilled area in the middle.

---

## Default behaviour — passthrough central node

By default the central node is **transparent** (`PassthruCentralNode`). The raw OpenGL scene rendered in `ofApp::draw()` shows through the gap between docked panels. This is correct for sketches that use the OF canvas as their primary view (3-D scenes, 2-D drawing, generative graphics, etc.).

```
┌──────────────────────────────────────────────┐
│  Menu bar                                    │
├─────────┬──────────────────────┬─────────────┤
│  Scene  │                      │  Properties │
│  panel  │  Central node        │  panel      │
│  (left) │  (transparent hole)  │  (right)    │
│         │  OF canvas shows     │             │
│         │  through here        │             │
└─────────┴──────────────────────┴─────────────┘
│  Status bar                                  │
└──────────────────────────────────────────────┘
```

---

## Opaque central node — for panel-only apps

Apps that render **entirely inside ImGui panels** (e.g. a plotter tool whose Preview window is a self-contained ImGui widget) do not need the passthrough. Enabling `PassthruCentralNode` in those apps leaves the centre as a blank gap.

Call `setPassthruCentralNode(false)` in `setup()` to make the central node **opaque and dockable**:

```cpp
void ofApp::setup()
{
    ofkitty::runtime().setPassthruCentralNode(false);
    // ... rest of setup
}
```

With this flag off:

- The central area gets an opaque background (drawn by ImGui / the current theme).
- Windows can be docked **into** the central node.
- `NoDockingOverCentralNode` is also cleared, so a panel dragged to the centre will dock normally rather than being rejected.

```
┌──────────────────────────────────────────────┐
│  Menu bar                                    │
├─────────┬──────────────────────┬─────────────┤
│  Serial │                      │  Preview    │
│  panel  │  Central node        │  panel      │
│  (left) │  (opaque, dockable)  │  (right)    │
│  Image  │  Windows can dock    │             │
│  panel  │  here too            │             │
└─────────┴──────────────────────┴─────────────┘
│  Status bar                                  │
└──────────────────────────────────────────────┘
```

---

## API

```cpp
// Read current state (default: true)
bool passthru = ofkitty::runtime().passthruCentralNode();

// Disable passthrough — call before or in setup()
ofkitty::runtime().setPassthruCentralNode(false);

// Re-enable (e.g. when switching to a 3-D scene mode)
ofkitty::runtime().setPassthruCentralNode(true);
```

The flag takes effect from the next rendered frame. If the dockspace layout has already been built (ini file present), you may need to call **View → Reset Layout** to re-run `buildDefaultDockLayout` with the updated flag.

---

## Default layout seeding

`buildDefaultDockLayout` (run when no `imgui.ini` exists, or after **View → Reset Layout**) respects the same flag:

- `passthruCentralNode == true` — `DockBuilderAddNode` includes `PassthruCentralNode | NoDockingOverCentralNode`.
- `passthruCentralNode == false` — only `ImGuiDockNodeFlags_DockSpace` is used; the centre is a plain dockable node with no special flags.

Use `addDefaultLayoutLeftDock` / `addDefaultLayoutRightDock` in `setup()` to seed which windows land in the left/right splits on first launch.

---

## Layout persistence and orphan-node cleanup

The dock layout is saved to `imgui.ini` (under `dataPath("imgui.ini")`). To avoid
losing changes when quitting soon after a drag, the Runtime flushes the ini to
disk the instant a dock change settles (dirty + no mouse button held) instead of
relying on ImGui's 5-second auto-save timer or `onExit` (which ofxImGui can miss).

ImGui's own `DockContextPruneUnusedSettingsNodes` only removes *parent-less* empty
root nodes — an empty **leaf inside a split** (left behind when you drag a panel
out of a side-by-side arrangement) is kept on purpose and gets baked into the ini,
reappearing as a dead blank column on every restart.

`Runtime::pruneOrphanDockNodes()` (run each idle frame from `drawOverlay`) removes
those. `DockBuilderRemoveNode` merges the surviving sibling back up into the parent
split so neighbours reclaim the space. It only deletes a node when **all** of these
hold, so it never touches a real panel:

- it is a leaf (not a structural split),
- it is **not** the central node,
- it is **not** the root dockspace node,
- it has no live docked windows, **and**
- no saved window settings reserve its `DockId` (which would mean a hidden or
  not-yet-created panel — e.g. an `editModeOnly` panel before the first Tab — still
  owns that slot).

---

## Implementation notes

The flag is checked in three places in the Runtime:

| Location | What it controls |
|---|---|
| `Runtime::drawOverlay` — `DockSpaceOverViewport` call | Per-frame dockspace flags |
| `Runtime::drawOverlay` — central node `LocalFlags` patch | Per-frame central node flags |
| `Runtime::buildDefaultDockLayout` — `DockBuilderAddNode` + central node patch | First-run / reset layout flags |
