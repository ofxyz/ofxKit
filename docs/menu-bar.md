# Main Menu Bar

## Source files

| What | File |
|------|------|
| Menu bar render | [`src/Runtime.cpp`](../src/Runtime.cpp) (`renderMainMenuBar`, `renderEditMenu`, `renderBuiltInFileMenu`) |
| Workspace submenu | [`src/Runtime_workspace.cpp`](../src/Runtime_workspace.cpp) (`drawWorkspaceMenu`) |

See also [source-map.md](source-map.md).

---

The Runtime owns and renders a `BeginMainMenuBar` each frame. The bar is always present and has this fixed structure (left to right):

```
[App name ▾]  [File ▾]  [Edit ▾]  [custom groups...]  [raw callbacks]  [View ▾]
```

- **App name** — `runtime().setAppName("My App")` if set; otherwise `settings.title` from the window passed to `attach()`; otherwise Title-Cased from the executable name. Contains Edit mode toggle, Theme, UI Scale, and Quit.
- **File** — built-in menu. Document kits inject New/Open/Save via `addFileMenuExtra`; Export lives below those items.
- **Edit** — built-in **Undo** / **Redo** (uses `runtime().undoStack()`; see [undo.md](undo.md)). When the scene editor is enabled, gizmo mode items appear below a separator in the same menu. Extra items via `addEditMenuExtra`.
- **Custom groups** — registered with `addMenuBarGroup`.
- **Raw callbacks** — registered with `addMenuBarRawCallback`.
- **View** — built-in menu; lists every registered `RuntimeWindow` as a visibility toggle. Extra items via `setViewMenuExtra`.

## Built-in menu extras (File / Edit / View)

Prefer injecting into the built-in menus instead of registering a second top-level menu with the same name:

```cpp
// Document New/Open/Save — top of File, before Export
ofkitty::runtime().addFileMenuExtra([&]{
    if (ImGui::MenuItem("New", "Ctrl-N")) newDocument();
    if (ImGui::MenuItem("Open...", "Ctrl-O")) openDocument();
    if (ImGui::MenuItem("Save", "Ctrl-S")) saveDocument();
});

// App-specific Edit items (after Undo/Redo)
ofkitty::runtime().addEditMenuExtra([&]{
    if (ImGui::MenuItem("Select All")) selectAll();
});

// App-specific View items (after window toggles)
ofkitty::runtime().setViewMenuExtra([&]{
    if (ImGui::MenuItem("Reset Camera")) resetCamera();
});
```

Do **not** call `addMenuBarGroup("File", …)` for document I/O — that creates a second **File** entry or fights the built-in Export menu. Use `addFileMenuExtra`.

Shortcut labels on menu items should match `runtime().keys()` bindings (same pattern as Edit ▸ Undo using `Ctrl/Cmd+Z`).

## Adding a named menu group

`addMenuBarGroup` wraps your callback in its own `BeginMenu / EndMenu` call:

```cpp
ofkitty::runtime().addMenuBarGroup("Object", [&]{
    if (ImGui::MenuItem("Duplicate", "Ctrl+D")) duplicate();
});
```

Each group name must be unique — a warning is logged if you try to register the same name twice.

## Adding a raw callback

`addMenuBarRawCallback` calls your function directly inside `BeginMainMenuBar` without wrapping it in a menu. Use this when you want full control — for example, to add multiple menus at once or to insert custom widgets into the bar:

```cpp
ofkitty::runtime().addMenuBarRawCallback([&]{
    // Undo/Redo are already in the built-in Edit menu — add app-specific menus here:
    if (ImGui::BeginMenu("Object")) {
        // ...
        ImGui::EndMenu();
    }
});
```

## Ordering

Groups are drawn in the order they were registered. If you need a specific order relative to other addons, register earlier (e.g. in `main.cpp` before `ofRunApp`).

## View menu entries

Windows registered with `menuGroup == "View"` (the default) automatically appear as checkable items in the **View** menu. To put a window under a different top-level menu, set `menuGroup` to its name when calling `registerWindow` and make sure that menu group is registered via `addMenuBarGroup`.

```cpp
ofkitty::runtime().registerWindow({
    "Audio Mixer",
    "Window",    // will appear under a "Window" menu group
    true, false,
    [](bool& v){ /* ... */ }
});

ofkitty::runtime().addMenuBarGroup("Window", []{
    // any extra Window menu items here; the window toggles are injected automatically
    // if you iterate runtime().windows() yourself
});
```
