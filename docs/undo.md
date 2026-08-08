# Undo / Redo

`ofkitty::UndoStack` (via `runtime().undoStack()`) provides a **command-based** undo history shared by the whole application. The Runtime registers **edit.undo** and **edit.redo** shortcuts and adds **Edit → Undo / Redo** to the main menu bar.

When an edit also changes the project, call DocumentKit `session().markDirty()` after pushing the undo command. See [dirty-state.md](dirty-state.md).

See also: [Keyboard shortcuts](shortcuts.md), [Main menu bar](menu-bar.md).

## Quick start

Push one undo step when an edit **finishes** (not every frame during a drag):

```cpp
#include "ofxKit.h"

void onFootprintMoved(int index, glm::vec2 before, glm::vec2 after) {
    const auto& fp = board.footprints[index];
    const std::string ref = fp.reference.empty() ? fp.libId : fp.reference;

    ofkitty::runtime().undoStack().pushSnapshot(
        "Move " + ref,
        before,
        after,
        [this, index](const glm::vec2& p) { board.setFootprintPosition(index, p); });
}
```

Clear the stack when loading a new document:

```cpp
ofkitty::runtime().undoStack().clear();
```

## Built-in shortcuts

| Action | Windows / Linux | macOS |
|--------|-----------------|-------|
| Undo   | Ctrl+Z          | Cmd+Z |
| Redo   | Ctrl+Y          | Cmd+Shift+Z |

Action ids: `edit.undo`, `edit.redo` — remappable in the **Shortcuts** window like other named actions.

Undo/redo is **skipped** while `ImGui::GetIO().WantTextInput` is true so text fields, layer rename, and the Code Editor keep their own editing behavior.

## API

```cpp
ofkitty::UndoStack& stack = ofkitty::runtime().undoStack();

stack.push("Label", [&]{ /* undo */ }, [&]{ /* redo */ });

stack.pushSnapshot("Label", beforeState, afterState, [&](const State& s) {
    applyState(s);
});

stack.undo();
stack.redo();
stack.clear();

stack.canUndo();
stack.canRedo();
stack.undoLabel();  // e.g. "Move R1" for menu text
stack.setLimit(100);
```

## Commands vs snapshots

| Style | Use when |
|-------|----------|
| **`push(undo, redo)`** | You can express inverse operations directly |
| **`pushSnapshot(before, after, apply)`** | State is small and **copyable** (`glm::vec2`, visibility map, etc.) |

Avoid copying huge trees (full PCB files, entire registries) on every small edit. Prefer targeted commands.

## Gesture coalescing

During a drag:

1. **mousePressed** — store `before` state  
2. **mouseDragged** — update live preview only  
3. **mouseReleased** — if changed, **one** `push` with before/after  

Do not call `push` inside `mouseDragged` — that creates dozens of undo steps per second.

## Layer visibility (optional pattern)

Before a bulk visibility change from the Layers panel:

```cpp
std::unordered_map<std::string, bool> before;
for (auto [e, lc] : reg.view<ecs::layer_component>().each())
    before[lc.name] = lc.visible;

// ... apply KiCad context menu / toggles ...

stack.push("Layer visibility", [&, before]{
    restoreVisibility(before);
}, [&, after]{
    restoreVisibility(after);
});
```

## Anti-patterns

- Pushing undo every frame or every mouse-drag event  
- Full-document snapshot per nudge (memory + slow)  
- Undoing camera pan/zoom unless you intentionally build a view history  
- Forgetting `clear()` after Open / New / load — users undo into a previous file  

## Example in the repo

[ofxKiCad `example-pcb`](../../ofxKiCad/example-pcb) — footprint move undo on mouse release.
