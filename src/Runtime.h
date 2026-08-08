#pragma once

#include "ofMain.h"
#include "ShortcutManager.h"
#include "UndoStack.h"
#include "ofxImGui.h"
#include "GuiEventHelper.h"
#include "ofxImGuiFileDialog.h"
#include <entt.hpp>
#include <optional>

#include "Runtime_gizmo_types.h"
#include "Runtime_prefs_types.h"
#include "Runtime_statusbar_types.h"
#include "Runtime_systems_types.h"
#include "Runtime_toolbar_types.h"
#include "Runtime_viewport_types.h"
#include "Runtime_window_types.h"
#include "Runtime_workspace_types.h"
#include "SubSelection.h"
#include "TransformHandle2D.h"   // ecs::TransformHandle2D (interactive 2D handle)
#include "components/hierarchy_components.h" // ecs::LocalTransform (scale gesture snapshot)
#include "systems/base_system.h"

#include <memory>
#include <cstdint>
#include <type_traits>
#include <unordered_map>

struct ImFont;
struct ImDrawData;

namespace ofkitty {

// ============================================================================
// Runtime — ofKitty edit-mode singleton
// ============================================================================
// Public API surface. Implementation is split across Runtime_*.cpp — see
// addons/ofxKit/docs/source-map.md. Nested types live in Runtime_*_types.h
// at namespace scope and are re-exported here as Runtime::Type aliases.
// ============================================================================
// Provides the active entt::registry and injects an ImGui inspector overlay
// into an ofBaseApp sketch via OF's event system. No inheritance required.
//
// The overlay is toggled with Cmd-E (registered via ShortcutManager).
// Sketches can register additional shortcuts through runtime().keys().
// ============================================================================

class Runtime {
public:
    using RuntimeWindow    = ::ofkitty::RuntimeWindow;
    using WorkspacePreset  = ::ofkitty::WorkspacePreset;
    using AppPrefs         = ::ofkitty::AppPrefs;
    using ViewportInstance = ::ofkitty::ViewportInstance;
    using MainView2D       = ::ofkitty::MainView2D;
    using ToolbarItem      = ::ofkitty::ToolbarItem;
    using PreferencePage   = ::ofkitty::PreferencePage;
    using PrefSerializer   = ::ofkitty::PrefSerializer;
    using StatusItem       = ::ofkitty::StatusItem;
    using GizmoOperation   = ::ofkitty::GizmoOperation;
    using GizmoMode        = ::ofkitty::GizmoMode;
    using ViewportRenderer = ::ofkitty::ViewportRenderer;
    using SystemOptions    = ::ofkitty::SystemOptions;

    // -------------------------------------------------------------------------
    // Workspace presets — named snapshots of window visibility + dock layout
    // -------------------------------------------------------------------------
    // A workspace captures which panels are visible and the current ImGui dock
    // layout (panel positions and splits).  Switching workspaces restores both.
    //
    // Example — seed a preset during setup() before the first frame:
    //
    //   runtime().setWindowVisible("Generator", true);
    //   runtime().setWindowVisible("Serial / Machine", false);
    //   runtime().saveWorkspacePreset("Generate");
    //
    // Workspaces are persisted in appPrefs.json automatically.
    // -------------------------------------------------------------------------

    /// Save the current window visibility and dock layout as a named preset.
    /// Creates a new preset or overwrites an existing one with the same name.
    void saveWorkspacePreset(const std::string& name);

    /// Apply a named workspace preset (visibility + dock layout).
    /// Returns false if the preset does not exist.
    bool loadWorkspacePreset(const std::string& name);

    /// Delete a named workspace preset.
    void deleteWorkspacePreset(const std::string& name);

    /// Return the names of all saved workspace presets, in order.
    std::vector<std::string> getWorkspacePresetNames() const;

    /// The name of the most recently saved or loaded workspace preset.
    const std::string& currentWorkspaceName() const { return m_currentWorkspaceName; }

    /// Read-only access to the full preset list.
    const std::vector<WorkspacePreset>& workspacePresets() const { return m_workspaces; }

    // -------------------------------------------------------------------------
    // Menu bar injection
    // -------------------------------------------------------------------------
    using MenuBarCallback = std::function<void()>;
    // Register a top-level menu group (e.g. "File", "Edit") drawn in the main
    // menu bar between the app menu and the View menu, wrapped in BeginMenu/EndMenu.
    void addMenuBarGroup(const std::string& groupName, MenuBarCallback cb);
    const std::vector<std::pair<std::string, MenuBarCallback>>& menuBarGroups() const { return m_menuGroups; }

    // Register a raw menu bar callback — called directly inside BeginMainMenuBar,
    // not wrapped in its own BeginMenu. Use when the callback handles its own menus.
    void addMenuBarRawCallback(MenuBarCallback cb);

    // Append items inside the built-in Edit menu, after Undo / Redo.
    void addEditMenuExtra(MenuBarCallback cb);

    /// Inject items at the top of the built-in File menu (before Export).
    /// Use this for document New/Open/Save instead of a second `addMenuBarGroup("File")`.
    void addFileMenuExtra(MenuBarCallback cb);

    // Register a callback whose items are injected inside the built-in "View" menu,
    // after the Windows submenu. Replaces any previously registered callback.
    void setViewMenuExtra(MenuBarCallback cb);
    void clearViewMenuExtra() { setViewMenuExtra(nullptr); }
    // -------------------------------------------------------------------------
    // Post-setup hooks — called after ImGui is initialised (s_gui.setup),
    // before the first frame. Use to load fonts and apply styles.
    // -------------------------------------------------------------------------
    using PostSetupHook = std::function<void(ofxImGui::Gui&)>;
    void addPostSetupHook(PostSetupHook hook);

    // -------------------------------------------------------------------------
    // ImGui Gui accessor — needed by addons that load fonts / styles
    // -------------------------------------------------------------------------
    ofxImGui::Gui& gui() { return m_gui; }

    // -------------------------------------------------------------------------
    // Singleton access
    // -------------------------------------------------------------------------
    static Runtime& instance();
    bool isAttached() const { return m_attached; }

    Runtime(const Runtime&)            = delete;
    Runtime& operator=(const Runtime&) = delete;

    // -------------------------------------------------------------------------
    // Attach — call once in main.cpp after creating the window and app, before
    // ofRunApp(window, app). If setAppName() was not called, inherits
    // settings.title from the window when available.
    // -------------------------------------------------------------------------
    static void attach(shared_ptr<ofAppBaseWindow> window,
                       shared_ptr<ofBaseApp>       app);
    static void attach(shared_ptr<ofAppBaseWindow> window,
                       shared_ptr<ofBaseApp>       app,
                       entt::registry&             registry);

    // -------------------------------------------------------------------------
    // Registry
    // -------------------------------------------------------------------------
    entt::registry& registry() { return *m_registryView; }
    const entt::registry& registry() const { return *m_registryView; }

    /// Swap the active registry observed by Properties / Scene panels.
    /// Call when switching active documents (multi-doc tab support).
    void setRegistry(entt::registry& reg) { m_registryView = &reg; }

    // -------------------------------------------------------------------------
    // Keyboard shortcuts
    // -------------------------------------------------------------------------
    ShortcutManager&       keys()       { return m_shortcuts; }
    const ShortcutManager& keys() const { return m_shortcuts; }

    /// Global undo/redo stack (edit.undo / edit.redo shortcuts + Edit menu).
    UndoStack&       undoStack()       { return m_undo; }
    const UndoStack& undoStack() const { return m_undo; }

    // -------------------------------------------------------------------------
    // Edit mode
    // -------------------------------------------------------------------------
    using EditModeListener = std::function<void(bool)>;
    using EditModeListenerId = std::uint64_t;

    bool isEditMode() const { return m_editMode; }

    // Toggle only the edit-mode windows, leaving the menu bar and status bar
    // untouched. Bound to Tab by default. Equivalent to the old toggleEditMode().
    void toggleEditMode();

    // Toggle the entire UI at once: edit-mode windows + menu bar + status bar.
    // Bound to Ctrl/Cmd+E by default.  When turning off, chrome is hidden too;
    // when turning on, chrome is restored together with the windows.
    void toggleAllUI();

    /// Set edit mode and notify listeners when the value actually changes.
    void setEditMode(bool on);

    /// Subscribe to edit-mode changes. Returns a non-zero id for removal.
    EditModeListenerId addEditModeListener(EditModeListener listener);
    bool removeEditModeListener(EditModeListenerId id);

    // -------------------------------------------------------------------------
    // Chrome visibility (menu bar + status bar)
    // -------------------------------------------------------------------------
    // Normally controlled together with edit mode via toggleAllUI() / Ctrl+E.
    // Call directly when you need to hide or show the chrome independently.
    bool isChromeHidden()      const { return m_hideChrome; }
    void setHideChrome(bool v)       { m_hideChrome = v; }

    // -------------------------------------------------------------------------
    // Built-in panel registration
    // -------------------------------------------------------------------------
    // By default Runtime registers NO built-in panels (opt-in).  Call any of
    // these before or after Runtime::attach() to add the panels you need:
    //
    //   runtime().enableBuiltInWindow("Scene")   // add one panel
    //   runtime().enableBuiltInWindows()         // Scene + Properties
    //   runtime().enableAllBuiltInWindows()      // Toolbar, Scene, Properties, …
    void registerBuiltInWindows();

    // -------------------------------------------------------------------------
    // Dockspace central node — passthrough vs opaque
    // -------------------------------------------------------------------------
    // By default the central dockspace node is transparent (PassthruCentralNode),
    // which lets the raw OpenGL scene show through the gap between docked panels.
    // Apps that render exclusively inside ImGui windows (no raw 3-D scene) should
    // call setPassthruCentralNode(false) in setup() so the central area is an
    // opaque, dockable surface instead of a hole.
    bool passthruCentralNode() const { return m_passthruCentralNode; }
    void setPassthruCentralNode(bool passthru) { m_passthruCentralNode = passthru; }

    // -------------------------------------------------------------------------
    // Rulers
    // -------------------------------------------------------------------------
    bool showRulers()         const { return m_showRulers; }
    void setShowRulers(bool v)      { m_showRulers = v; }
    void toggleRulers()             { m_showRulers = !m_showRulers; }

    // -------------------------------------------------------------------------
    // App preferences (read-only access for callers such as ruler overlays)
    // -------------------------------------------------------------------------
    // App-wide openFrameworks preferences (circle resolution, FPS, bg colour, …)
    // Fields: Runtime_prefs_types.h
    AppPrefs&       appPrefs()       { return m_prefs; }
    const AppPrefs& appPrefs() const { return m_prefs; }
    /// Persist appPrefs.json (and ImGui .ini). Safe to call after live edits.
    void persistAppPrefs() { saveAppPrefs(); }

    // ---- Audio preferences ----
    // Device / sample-rate / buffer changes require a stream restart; register
    // a callback so the owning app (or an addon like ofxAcidBox) can rebuild
    // its ofSoundStream from the saved prefs. Master volume is intentionally
    // not exposed here — it belongs to whichever addon owns the audio graph.
    int         audioSampleRate() const { return m_prefs.audioSampleRate; }
    int         audioBufferSize() const { return m_prefs.audioBufferSize; }
    const std::string& audioOutputDevice() const { return m_prefs.audioOutputDevice; }
    const std::string& audioInputDevice()  const { return m_prefs.audioInputDevice; }

    // Call this once at startup so the Audio prefs page can restart your stream.
    void setAudioRestartCallback(std::function<void()> cb) { m_audioRestartCallback = std::move(cb); }

    // ---- Test signal ---------------------------------------------------------
    // Call this from your ofApp::audioOut() to mix in the tone/noise test signal
    // that can be toggled in Audio Preferences. Safe to call every frame — it
    // is a no-op when neither signal type is active.
    //
    //   void ofApp::audioOut(ofSoundBuffer& buf) {
    //       // ... your synth fill ...
    //       runtime().mixTestSignal(buf);
    //   }
    void mixTestSignal(ofSoundBuffer& buf);

    // -------------------------------------------------------------------------
    // Viewport windows — independent FBO-based scene views
    // -------------------------------------------------------------------------
    // Each panel has its own camera (orbit/pan/zoom via ImGui mouse input) and
    // its own FBO. All panels share a single renderer callback that draws the
    // scene without setting up a camera — the Runtime wraps it.
    //
    // Example — quad-view 3-D editor:
    //
    //   runtime().setViewportRenderer([this] {
    //       if (m_showGrid) drawGrid();
    //       for (auto [e, nd, mesh, render] :
    //            m_registry.view<ecs::named_entity,
    //                            ecs::mesh_component,
    //                            ecs::render_component>().each()) {
    //           if (!render.visible) continue;
    //           ofPushMatrix();
    //           ofMultMatrix(nd.node.getGlobalTransformMatrix());
    //           ofSetColor(mesh.color);
    //           mesh.m_mesh.draw();
    //           ofPopMatrix();
    //       }
    //   });
    //
    //   runtime().addViewportWindow("Perspective");          // az=30, el=20 (default)
    //   auto* top = runtime().addViewportWindow("Top");
    //   top->elevation = 89.9f;  top->azimuth = 0.f;
    //   auto* front = runtime().addViewportWindow("Front");
    //   front->azimuth = 0.f;    front->elevation = 0.f;
    //   auto* right = runtime().addViewportWindow("Right");
    //   right->azimuth = 90.f;   right->elevation = 0.f;
    //

    // Self-contained state for one secondary viewport panel.
    // The Runtime owns the lifetime; addViewportWindow() / addViewportWindow2D()
    // return a raw pointer so you can configure the instance before the first frame.
    // Fields: Runtime_viewport_types.h

    void setViewportRenderer(ViewportRenderer fn);
    void clearViewportRenderer();

    /// Create a named 3-D orbit viewport panel.
    ViewportInstance* addViewportWindow(std::string title = "");

    /// Create a named 2-D orthographic canvas panel.
    ///
    ///   auto* vp = runtime().addViewportWindow2D("Preview", {210.f, 297.f}, "mm");
    ///   vp->renderer2D  = [this]{ drawContent(); };
    ///   vp->overlayDraw = [this](auto& vp){ drawHandles(vp); };
    ///   vp->guides      = &m_guides;
    ///
    /// Provides scroll-to-zoom around cursor, middle-mouse / Alt+LMB pan,
    /// double-click-to-fit, optional rulers, and toScreen() / toContent()
    /// coordinate converters.  editModeOnly defaults to false — the panel
    /// remains visible outside edit mode.
    ViewportInstance* addViewportWindow2D(std::string  title,
                                          glm::vec2    contentSize,
                                          std::string  contentUnit  = "px",
                                          bool         editModeOnly = false);

    /// Remove a viewport panel by title. No-op if not found.
    void removeViewportWindow(const std::string& title);

    // -------------------------------------------------------------------------
    // Main-scene 2-D view  (ofSpace pan/zoom, passthru central node)
    // -------------------------------------------------------------------------
    // Use instead of addViewportWindow2D() when the app renders content directly
    // in ofApp::draw() — no FBO, no ImGui panel wrapper.  The Runtime manages:
    //   • canvas geometry  — tracks the passthru central-node bounds each frame
    //   • pan/zoom input   — scroll, middle-drag/Alt+LMB, double-click to fit (ImGui IO)
    //   • ImGui overlay    — transparent window over the central node for DrawList + widgets
    //
    // Requires setPassthruCentralNode(true) (the default) in setup().
    //
    // ── Setup ────────────────────────────────────────────────────────────────
    //   void ofApp::setup() {
    //       ofkitty::runtime().setPassthruCentralNode(true);  // default
    //
    //       m_view = runtime().setMainView2D({docW, docH}, "mm");
    //       m_view->overlayDraw = [this](ofkitty::Runtime::MainView2D& v) {
    //           drawHandles(v);
    //       };
    //       m_view->menuBarDraw = [this]{ drawMenuExtras(); };
    //   }
    //
    // ── Keep contentSize current (ofApp::update) ─────────────────────────────
    //   // Set before the draw phase so the Runtime derives geometry correctly.
    //   m_view->view2D.contentSize = myDoc.boundsInMM();
    //
    // ── Content rendering (ofApp::draw) ──────────────────────────────────────
    //   void ofApp::draw() {
    //       if (!m_view) return;
    //       const auto& v = m_view->view2D;  // ox/oy/zoom_ already computed
    //       ofPushMatrix();
    //       ofTranslate(v.ox, v.oy);
    //       ofScale(v.zoom_);
    //       drawContent();          // draw in content units (mm/px/…), Y-DOWN
    //       ofPopMatrix();
    //   }
    //
    // ── Overlay handles (overlayDraw callback) ────────────────────────────────
    //   // Runs inside the ImGui frame; toScreen/toContent are valid.
    //   // !! With ImGuiConfigFlags_ViewportsEnable, ImDrawList vertices are in
    //   //    desktop-global coords.  Add v.imguiScreenOffset to all toScreen()
    //   //    results before passing them to an ImDrawList call.
    //   void MyApp::drawHandles(ofkitty::Runtime::MainView2D& v) {
    //       const glm::vec2 off = v.imguiScreenOffset;
    //       ImDrawList* dl = ImGui::GetWindowDrawList();
    //
    //       auto scrPt = [&](float cx, float cy) -> ImVec2 {
    //           auto p = v.view2D.toScreen(cx, cy);
    //           return { p.x + off.x, p.y + off.y };  // → desktop-global
    //       };
    //       auto cntPt = [&](float sx, float sy) {     // io.MousePos → content
    //           return v.view2D.toContent(sx - off.x, sy - off.y);
    //       };
    //
    //       dl->AddCircle(scrPt(myPoint.x, myPoint.y), 6.f, IM_COL32_WHITE);
    //
    //       if (ImGui::IsMouseClicked(0) && v.view2D.hovered) {
    //           auto c = cntPt(ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y);
    //           pickPoint(c.x, c.y);
    //       }
    //   }
    //
    // ── Built-in input ────────────────────────────────────────────────────────
    //   Scroll wheel       → zoom around cursor
    //   Middle-drag        → pan  (disable: panOnMiddle = false)
    //   Alt+LMB drag       → pan  (disable: panOnAltLMB = false)
    //   Double-click LMB   → fit (opt-in: allowDoubleClickFit; View ▸ Fit to Window)
    // -------------------------------------------------------------------------
    // Fields: Runtime_viewport_types.h

    /// Register a managed 2D pan/zoom view for the main OF scene.
    /// Only one MainView2D is supported; calling again replaces the previous one.
    /// Returns a raw pointer valid for the Runtime lifetime.
    MainView2D* setMainView2D(glm::vec2   contentSize,
                              std::string contentUnit = "mm");

    /// Access the active main view (nullptr if not set).
    MainView2D* mainView2D() { return m_mainView2D.get(); }

    /// Remove and unregister the main view.
    void clearMainView2D();

    // -------------------------------------------------------------------------
    // Built-in window registration
    // -------------------------------------------------------------------------
    // Built-in windows are opt-in by default — except Toolbar and Preferences,
    // which are always registered (hidden). Call any of these in setup():
    //
    //   runtime().enableBuiltInWindow("Scene");       // one at a time (additive)
    //   runtime().enableBuiltInWindows();           // Scene + Properties only
    //   runtime().enableAllBuiltInWindows();        // all opt-in panels + gizmo toolbar items
    //   runtime().disableBuiltInWindows();            // reset opt-in list (Toolbar + Preferences remain)
    //
    // Toolbar: register items via registerToolbarItem() / helpers, then
    //   runtime().setWindowVisible("Toolbar", true);
    // -------------------------------------------------------------------------

    /// Register none of the built-in windows (same as the default).
    void disableBuiltInWindows();

    /// Register one specific built-in window by display name or stable ID.
    void enableBuiltInWindow(const std::string& nameOrId);

    /// Register the standard set: Scene (left) and Properties (right).
    void enableBuiltInWindows();

    /// Register all built-in windows.
    void enableAllBuiltInWindows();

    /// Register 3D gizmo tool buttons on the Toolbar (Translate, Rotate, …).
    /// Off by default — enable for scene-editor apps; path/2D editors should omit this.
    void enableToolbarGizmoTools(bool on = true);
    bool toolbarGizmoToolsEnabled() const { return m_toolbarGizmoTools; }

    // -------------------------------------------------------------------------
    // Scene editor (3-D viewports, rulers, gizmo, Edit menu)
    // -------------------------------------------------------------------------
    // On by default. Call enableSceneEditorFeatures(false) to suppress the main-
    // window gizmo overlay and rulers (e.g. for pure playback/output apps).
    bool sceneEditorFeaturesEnabled() const { return m_sceneEditorFeaturesEnabled; }
    void enableSceneEditorFeatures(bool on = true) { m_sceneEditorFeaturesEnabled = on; }

    // -------------------------------------------------------------------------
    // Selection
    // -------------------------------------------------------------------------
    entt::entity selected() const;
    void         select(entt::entity e);
    void         selectAdd(entt::entity e);
    void         selectToggle(entt::entity e);
    void         clearSelection();
    std::vector<entt::entity> selectedEntities() const;

    /// Ray-pick selectable mesh entities under a screen point (edit mode only).
    /// Pass the same camera and viewport used to render the scene.
    void pickAtScreen(const ofCamera& cam, glm::vec2 screenPx, const ofRectangle& viewport);

    /// Content-space pick of selectable 2D entities under @p contentPoint
    /// (edit mode). Selects the topmost hit, clears selection on empty space,
    /// or toggles into the current selection when @p additive (Shift+click).
    /// @p tol is an extra pick slop in content units. The built-in MainView2D
    /// click handler calls this automatically while the Select tool is active.
    void pickAtScreen2D(glm::vec2 contentPoint, float tol = 0.f, bool additive = false);

    /// Marquee select: select all selectable 2D entities whose bounds intersect
    /// @p contentRect (content units). Clears the current selection first unless
    /// @p additive (Shift). Called by the built-in MainView2D rubber-band.
    void selectInRect2D(const ofRectangle& contentRect, bool additive = false);

    // -------------------------------------------------------------------------
    // Active tool — gates the built-in MainView2D click-to-select
    // -------------------------------------------------------------------------
    // Defaults to "select" so clicking a 2D shape selects it out of the box.
    // Domains that own the canvas (pen / path editing) call setActiveTool() with
    // their own id to take over input, then setActiveTool("select") to restore
    // the standard picker. The Select toolbar button reflects this state.
    const std::string& activeTool() const { return m_activeTool; }
    void               setActiveTool(std::string id) {
        m_activeTool = std::move(id);
        // Leaving Direct Selection drops the point/vertex sub-selection so the
        // gizmo and Properties go back to whole-object mode.
        if (m_activeTool != kDirectSelectTool)
            clearSubSelection();
    }
    bool               selectToolActive() const { return m_activeTool == "select"; }
    /// Direct Selection (sub-object / point / mesh-vertex) tool is active.
    bool               directSelectToolActive() const {
        return m_activeTool == kDirectSelectTool;
    }
    /// Camera tool: plain left-drag orbits the scene (Shift+left pans) instead of
    /// selecting. Pan/dolly/zoom stay on middle/right-drag + scroll in every tool.
    bool               cameraToolActive() const { return m_activeTool == kCameraTool; }
    static constexpr const char* kDirectSelectTool = "directselect";
    static constexpr const char* kCameraTool       = "camera";

    // Diagnostic HUD for the 2D main view: when on, the edit-mode overlay draws a
    // small read-out of hover / central-node / pick state in the canvas corner.
    // Intended for debugging input gating; off in shipping apps.
    void setDebugMainView2D(bool on) { m_debugMainView2D = on; }
    bool debugMainView2D() const { return m_debugMainView2D; }

    // -------------------------------------------------------------------------
    // Sub-element (point) selection
    // -------------------------------------------------------------------------
    const SubSelection& subSelection() const { return m_subSel; }
    void                setSubSelection(SubSelection sel);
    void                clearSubSelection();
    void selectSubElement(entt::entity e, SubElementKind kind, int index, bool add = false);

    /// Edit-mode screen pick for mesh vertices. Sets sub-selection and selects
    /// the owning entity. Returns false when no vertex is within @p maxPx.
    bool pickMeshVertexAtScreen(const ofCamera& cam,
                                glm::vec2       screenPx,
                                const ofRectangle& viewport,
                                float           maxPx    = 12.f,
                                bool            addToSelection = false);

    /// Optional extra content drawn at the top of the Properties panel (e.g.
    /// plotter zones / pen when no ECS entity is selected).
    void setPropertiesSupplement(std::function<void()> draw);
    void clearPropertiesSupplement();

    /// Called when `inspectEntity()` reports a change for the selected entity.
    void setOnEntityInspectorChanged(std::function<void(entt::entity)> cb);
    void clearOnEntityInspectorChanged();

    /// Optional label for entities without node / Relationship names (e.g. plotter zones).
    using EntityTreeLabelFn = std::function<std::string(entt::registry&, entt::entity)>;
    void setEntityTreeLabelResolver(EntityTreeLabelFn fn);
    void clearEntityTreeLabelResolver();
    std::string entityTreeLabel(entt::registry& reg, entt::entity e) const;

    // -------------------------------------------------------------------------
    // UI identity
    // -------------------------------------------------------------------------
    /// Menu/status bar label. Priority: setAppName() > settings.title (on
    /// attach) > Title-Cased executable stem > "ofKitty".
    const std::string& appName() const { return m_appName; }
    void setAppName(std::string name);

    // -------------------------------------------------------------------------
    // ImGui layout file
    // -------------------------------------------------------------------------
    /// Set a custom path for ImGui's layout ini file. The Runtime owns the
    /// string so its lifetime safely outlives the ImGui context, which
    /// otherwise dereferences a dangling pointer at shutdown — producing
    /// garbled-named layout files in the working directory.
    void setImGuiIniPath(std::string path);

    // -------------------------------------------------------------------------
    // Persisted-data location
    // -------------------------------------------------------------------------
    /// Built-in JSON files (appPrefs / theme / uiScale / shortcuts /
    /// imgui.ini) live under `ofToDataPath(dataSubdir() + "<file>")`.
    /// Default subdir is empty, so they sit at the top of `bin/data/`.
    /// Set a non-empty subdir before `Runtime::attach()` (e.g. `"ofKitty"`)
    /// to group them in a folder. Leading/trailing slashes are normalised.
    void               setDataSubdir(const std::string& subdir);
    const std::string& dataSubdir() const { return m_dataSubdir; }

    /// Build a `bin/data/...` path that respects `setDataSubdir()`. Use
    /// this if your addon wants to drop a JSON next to ofxKit's own files.
    std::string        dataPath(const std::string& filename) const;

    /// Portable / I/O helpers — see `OfDataPath.h` and docs/data-paths.md.
    std::string normalizeDataPath(const std::string& path) const;
    std::string resolveDataPath(const std::string& path) const;
    bool        isUnderDataPath(const std::string& path) const;

    // -------------------------------------------------------------------------
    // UI scale (HiDPI / 4K)
    // -------------------------------------------------------------------------
    /// Set the global UI scale factor. 1.0 = native, 2.0 = double size for
    /// 4K screens, etc. Applies live: rescales all widgets and the global
    /// font scale. Auto-detected from the primary monitor at startup; users
    /// can override via the View ▸ UI Scale menu and the value persists in
    /// `bin/data/uiScale.json` (or `dataSubdir()/uiScale.json`).
    void setUIScale(float scale);
    float uiScale() const { return m_uiScale; }

    /// Auto-detect the OS UI scale factor for the primary monitor (delegates
    /// to `ImTheme::DetectOsScale()`). Returns 1.0 if detection fails
    /// (non-GLFW backend, headless, etc.).
    static float detectUIScale();

    // -------------------------------------------------------------------------
    // Theme
    // -------------------------------------------------------------------------
    //
    // ofxKit does not own the theme registry. Theme presets live in
    // ImTheme / ImThemeRegistry (ofxImGuiStyle). The Runtime only:
    //   - persists the selected theme id to data/theme.json
    //     (or `dataSubdir()/theme.json` if a subdir is configured),
    //   - re-applies the theme after a UI-scale change, and
    //   - exposes a Theme submenu in the View menu (full selector lives in
    //     Preferences > Appearance via ImTheme::ShowSelector).
    //
    // To register a new theme from an addon, call:
    //
    //     ImTheme::RegisterCustom({"myaddon", "Pretty Name", &myApplyFn});
    //     runtime().setTheme("myaddon");
    //
    // Valid ids include the upstream ImTheme built-ins ("Darcula",
    // "DarculaDarker", "ImGuiColorsDark", "MaterialFlat", ...) and any id
    // an addon has passed to ImTheme::RegisterCustom (e.g. "tb303").

    /// Set the active theme by its string id. Dispatches through
    /// ImTheme::ApplyByName which searches the custom registry first, then
    /// the vendored built-ins. Unknown ids fall back to kDefaultThemeId
    /// with a warning.
    void setTheme(const std::string& id);

    /// Currently selected theme id.
    const std::string& themeId() const { return m_themeId; }

    /// Default theme id used when no preference is saved and when
    /// `setTheme(id)` is called with an unknown id. Matches the upstream
    /// ImTheme name for Theme_DarculaDarker.
    static constexpr const char* kDefaultThemeId = "DarculaDarker";

    // -------------------------------------------------------------------------
    // Toolbar items
    // -------------------------------------------------------------------------
    // A single entry in the floating Toolbar window. Tools, addons and sketches
    // register items here so they appear as icon buttons in a shared panel.
    //
    // Example (with Font Awesome icons loaded):
    //
    //   runtime().registerToolbarItem({
    //       "myapp.select",
    //       ICON_FA_MOUSE_POINTER,
    //       "Select (V)",
    //       "tools",                                 // group
    //       [&]{ currentTool = SELECT; },            // onSelect
    //       [&]{ return currentTool == SELECT; }     // isActive
    //   });
    //
    // Items are drawn top-to-bottom. Those with the same non-empty `group`
    // string are clustered together; a separator is inserted between groups.
    // Fields: Runtime_toolbar_types.h

    void registerToolbarItem(ToolbarItem item);
    bool unregisterToolbarItem(const std::string& id);
    /// Draw registered toolbar items inline (same icons/behavior as the Toolbar window).
    /// When @p groups is empty, draws all items; otherwise only items in those groups.
    void drawToolbarItems(bool horizontal = true,
                          std::initializer_list<const char*> groups = {});
    std::vector<ToolbarItem>& toolbarItems() { return m_toolbarItems; }
    const std::vector<ToolbarItem>& toolbarItems() const { return m_toolbarItems; }

    // -------------------------------------------------------------------------
    // File dialogs — powered by ofxImGuiFileDialog
    // -------------------------------------------------------------------------
    // Open a file-open or file-save dialog. The dialog is rendered every frame
    // inside the ImGui block; `onConfirm` is called with the chosen path when
    // the user clicks OK. Multiple dialogs may be queued with distinct keys.
    //
    // Example:
    //   runtime().openFileDialog("open_img", "Open Image", ".png,.jpg,.gif",
    //       [this](const std::string& path) { loadImage(path); });
    //
    //   runtime().saveFileDialog("save_txt", "Save Script", ".glsl",
    //       "untitled.glsl",
    //       [this](const std::string& path) { saveScript(path); });
    // -------------------------------------------------------------------------
    void openFileDialog(const std::string& key,
                        const std::string& title,
                        const std::string& filters,
                        std::function<void(const std::string& path)> onConfirm);

    void saveFileDialog(const std::string& key,
                        const std::string& title,
                        const std::string& filters,
                        const std::string& defaultFileName,
                        std::function<void(const std::string& path)> onConfirm);

    // -------------------------------------------------------------------------
    // Notification popup
    // -------------------------------------------------------------------------
    // Show a one-button modal dialog. Safe to call from anywhere inside or
    // outside the ImGui frame — opening is deferred to the next overlay draw.
    //
    //   runtime().notify("File saved successfully.");
    //   runtime().notify("Cannot export: no image selected.", "Export Error");
    // -------------------------------------------------------------------------
    void notify(const std::string& message, const std::string& title = "Notice");

    // -------------------------------------------------------------------------
    // Confirmation popup
    // -------------------------------------------------------------------------
    // Two-button modal (confirm / cancel). Safe to call from anywhere inside or
    // outside the ImGui frame — opening is deferred to the next overlay draw.
    // Callbacks run after the popup closes, so re-entrant confirm() is safe.
    //
    //   runtime().confirm(
    //       "Discard unsaved changes?",
    //       "Open",
    //       [this] { openDocument(path); });
    // -------------------------------------------------------------------------
    void confirm(const std::string& message,
                 const std::string& title,
                 std::function<void()> onConfirm,
                 std::function<void()> onCancel = {},
                 const std::string& confirmLabel = "OK",
                 const std::string& cancelLabel  = "Cancel");

    // -------------------------------------------------------------------------
    // Three-button modal (primary / secondary / cancel). Same deferred-open
    // rules as confirm(). Typical use: Save / Don't Save / Cancel.
    // -------------------------------------------------------------------------
    void confirmThree(const std::string& message,
                      const std::string& title,
                      std::function<void()> onPrimary,
                      std::function<void()> onSecondary,
                      std::function<void()> onCancel = {},
                      const std::string& primaryLabel   = "Save",
                      const std::string& secondaryLabel = "Don't Save",
                      const std::string& cancelLabel    = "Cancel");

    // -------------------------------------------------------------------------
    // Window / canvas export (PNG / JPG / PDF)
    // -------------------------------------------------------------------------
    // Built-in File > Export menu calls these after saveFileDialog. Scope is
    // controlled by Preferences > Appearance > "Include UI / chrome when exporting".
    // -------------------------------------------------------------------------
    enum class ExportFormat { Png, Jpg, Pdf, Ply, Obj };

    void exportWindow(ExportFormat fmt, const std::string& path);

    // Export scene geometry (mesh_component entities, baked to world space) as a
    // single .ply or .obj. selectedOnly limits it to the current selection (and
    // its descendants); otherwise every mesh entity is merged. Runs immediately
    // (no frame deferral needed — it reads the ECS registry, not the screen).
    void exportMesh(ExportFormat fmt, const std::string& path, bool selectedOnly);

    // -------------------------------------------------------------------------
    // Notification popup
    // -------------------------------------------------------------------------
    // When ofxImGui initialises it replaces openFrameworks' GLFW callbacks with
    // its own, which drops the callback that drives ofApp::dragEvent.  The
    // Runtime owns the window/GUI setup, so it re-installs a chained GLFW drop
    // callback and forwards drops here.  Register a handler instead of relying
    // on ofApp::dragEvent.
    //
    //   runtime().setFileDropHandler(
    //       [this](const std::vector<std::filesystem::path>& files, glm::vec2 pos) {
    //           m_resources.acceptFileDrop(files, pos);
    //       });
    //
    // `pos` is window-relative pixels (top-left origin).
    // setFileDropHandler replaces all handlers (exclusive ownership).
    // addFileDropHandler appends so multiple kits can compose (e.g. DocumentKit
    // .ofdoc open + app media import).
    using FileDropHandler =
        std::function<void(const std::vector<std::filesystem::path>&, glm::vec2)>;
    void setFileDropHandler(FileDropHandler cb);
    void addFileDropHandler(FileDropHandler cb);

    // Internal: invoked by the chained GLFW drop callback. Invokes all handlers.
    void dispatchFileDrop(const std::vector<std::filesystem::path>& files, glm::vec2 pos);

    // -------------------------------------------------------------------------
    // 3-D transform gizmo + scene navigation — powered by ofxImGuizmo
    // -------------------------------------------------------------------------
    // Register the camera used for the gizmo overlay AND scene navigation over
    // the main OF scene. The gizmo is drawn over the selected entity in edit
    // mode; pass nullptr to disable both.
    //
    // Use a plain ofCamera (NOT ofEasyCam): ofxKit owns navigation through its
    // own ImGui-routed controller (orbit/pan/dolly/zoom), so input never fights
    // the gizmo, selection, the marquee, or ImGui panels. See the scene-camera
    // navigation API below to tune target/distance/sensitivities.
    //
    // Minimal setup:
    //   void ofApp::setup() {
    //       runtime().setSceneCamera(&m_cam);
    //       runtime().setSceneCameraDistance(420.f); // optional explicit framing
    //   }
    //   void ofApp::draw()  { m_cam.begin(); drawScene(); m_cam.end(); }
    // -------------------------------------------------------------------------
    // GizmoOperation / GizmoMode: Runtime_gizmo_types.h

    void setSceneCamera(ofCamera* cam);
    void clearSceneCamera();
    ofCamera* sceneCamera() const       { return m_sceneCamera; }

    // Returns true when the mouse is over the main OF scene and ImGui is not
    // consuming it (no panel focused/hovered, gizmo not active).
    // Useful for apps that want to do their own picking without clashing with
    // ImGui or the gizmo.
    bool isSceneHovered() const;

    // Returns true while ImGuizmo is hovered or actively being dragged.
    bool isGizmoActive() const;

    void          setGizmoOperation(GizmoOperation op)   { m_gizmoOp   = op;   }
    GizmoOperation gizmoOperation()  const               { return m_gizmoOp;   }
    void          setGizmoMode(GizmoMode mode)           { m_gizmoMode = mode; }
    GizmoMode     gizmoMode()        const               { return m_gizmoMode; }

    // -------------------------------------------------------------------------
    // Scene camera navigation (ofxKit-owned, ImGui-routed; works on any
    // ofCamera). Replaces ofEasyCam: orbit/pan/dolly are driven from ImGui input
    // so they never fight selection, the marquee, or the gizmo.
    //
    //   Alt + left-drag   orbit        (or Camera tool / Spacebar-hold: plain left-drag)
    //   middle-drag       pan
    //   right-drag        dolly
    //   scroll            zoom
    //
    // Orbit pivots around a target point at a given distance; pan/zoom scale with
    // distance so they feel constant at any zoom (matching ofEasyCam).
    // -------------------------------------------------------------------------
    void  setSceneCameraTarget(const glm::vec3& target);
    glm::vec3 sceneCameraTarget() const { return m_camTarget; }
    void  setSceneCameraDistance(float distance);
    float sceneCameraDistance() const;
    void  resetSceneCamera();                 ///< restore the home framing captured on attach

    // ofEasyCam-parity tuning. These knobs are user preferences (persisted in
    // appPrefs.json, editable in the Camera preferences page); the setters give
    // apps a programmatic override. Defaults mirror ofEasyCam.
    void  enableCameraInertia(bool on = true) { m_prefs.camInertia = on; }
    bool  cameraInertiaEnabled() const        { return m_prefs.camInertia; }
    void  setCameraDrag(float drag)           { m_prefs.camDrag = drag; }
    void  setCameraAutoDistance(bool on)      { m_prefs.camAutoDistance = on; if (on) m_camDistanceSet = false; }
    void  setCameraDoubleClickReset(bool on)  { m_prefs.camDoubleClickReset = on; }
    void  setCameraOrbitSensitivity(float s)  { m_prefs.camOrbitSensitivity = s; }
    void  setCameraPanSensitivity(float s)    { m_prefs.camPanSensitivity = s; }
    void  setCameraZoomSensitivity(float s)   { m_prefs.camZoomSensitivity = s; }
    void  setCameraRelativeYAxis(bool on)     { m_prefs.camRelativeYAxis = on; }
    // Up-axis and orbit pivot/distance are app-config, not user prefs.
    void  setCameraUpAxis(const glm::vec3& up) { m_camUpAxis = up; }

    // Screen-rectangle selection (3D marquee). Viewport is the scene rect used to
    // project world points to screen pixels.
    void selectInScreenRect3D(const ofRectangle& screenRect,
                              const ofRectangle& viewport, bool additive = false);
    void selectMeshVerticesInScreenRect3D(const ofRectangle& screenRect,
                                          const ofRectangle& viewport, bool additive = false);

    // Code editing — see ofxCodeEditorKit (TextEditorPanel + Runtime glue;
    // built on ofxImGuiTextEdit). Own the panel by reference via registerWith().

    // Path editing — see ofxVectorKit (OfPathEditSession, Path Editor window, …).

    // -------------------------------------------------------------------------
    // Systems — lifecycle registry beside the window registry
    // -------------------------------------------------------------------------
    // Systems implement ecs::ISystem (ofxEnTTKit). Update runs automatically in
    // Runtime::onUpdate (after TransformSystem). Draw is phase-named:
    //
    //   - "gui"    — Runtime calls drawSystems("gui") inside drawOverlay
    //   - "canvas" — app calls runtime().drawSystems() inside its view transform
    //   - other    — kit-defined; app/kit calls drawSystems("myphase") when ready
    //
    // Owned (Runtime owns lifetime):
    //   auto* sys = runtime().registerSystem<MySystem>({.update = true}, ctorArgs...);
    //
    // Non-owned (kit keeps the member; typical registerWith pattern):
    //   runtime().registerSystem(m_system, {.update = false, .drawPhase = "canvas"});
    // -------------------------------------------------------------------------

    /// Register a system the Runtime owns (constructed in-place).
    template <typename T, typename... Args>
    T* registerSystem(SystemOptions opts, Args&&... args);

    /// Register an externally owned system (kit member). setup() runs immediately
    /// when the Runtime is already attached.
    void registerSystem(ecs::ISystem& system, SystemOptions opts = {});

    void unregisterSystem(ecs::ISystem& system);

    template <typename T>
    T* getSystem();

    /// Invoke draw() on every enabled system whose drawPhase matches @p phase.
    /// Default phase is "canvas" — call from ofApp::draw() inside your pan/zoom.
    void drawSystems(const std::string& phase = system_phase::canvas);

    // -------------------------------------------------------------------------
    // Windows
    // -------------------------------------------------------------------------
    RuntimeWindow* registerWindow(RuntimeWindow window);
    RuntimeWindow* findWindow(const std::string& name);
    const RuntimeWindow* findWindow(const std::string& name) const;
    bool setWindowVisible(const std::string& name, bool visible);
    std::vector<RuntimeWindow>& windows() { return m_windows; }
    const std::vector<RuntimeWindow>& windows() const { return m_windows; }

    // -------------------------------------------------------------------------
    // Default dock layout — optional extras
    // -------------------------------------------------------------------------
    /// ImGui window titles as passed to ImGui::Begin (including any ###id
    /// suffix), docked into the left split of buildDefaultDockLayout() next to
    /// the Scene panel. Call from ofApp::setup() after registerWindow(). Only
    /// applied when the default layout is built (no imgui.ini on first run, or
    /// after View ▸ Reset Layout).
    void addDefaultLayoutLeftDock(std::string imguiWindowTitle);

    /// Dock into the top portion of the left column (above addDefaultLayoutLeftDock
    /// windows, which share the bottom tab stack). Requires a vertical split when
    /// the default layout is built.
    void addDefaultLayoutLeftDockTop(std::string imguiWindowTitle);

    /// Same as addDefaultLayoutLeftDock, but for the right split (Properties /
    /// Shortcuts / Preferences stack). Call after registerWindow().
    void addDefaultLayoutRightDock(std::string imguiWindowTitle);

    /// Same as addDefaultLayoutLeftDock, but docks the window into the central
    /// node (the area between the left and right splits). When at least one
    /// window is seeded here the central node's NoTabBar flag is cleared so
    /// the tab bar / title bar is visible. Call after registerWindow().
    void addDefaultLayoutCenterDock(std::string imguiWindowTitle);

    /// Dock a window into a bottom split below the central area. Call after
    /// registerWindow().
    void addDefaultLayoutBottomDock(std::string imguiWindowTitle);

    // -------------------------------------------------------------------------
    // Preference pages — two-pane category/page Preferences window
    // -------------------------------------------------------------------------
    // Register a page that appears in the Preferences window. Pages are grouped
    // by a slash-separated category path (e.g. "openFrameworks/Rendering").
    // The draw callback is called when the page is selected; it should emit
    // ImGui widgets directly, no Begin/End needed.
    //
    // Built-in pages ("openFrameworks/General", …) are always registered first.
    // Addons should register in their setup() or kit-init helper:
    //
    //   ofkitty::runtime().registerPreferencePage({
    //       "MyAddon/Settings",                         // category path
    //       "MyAddon",                                  // display name
    //       "myapp.prefs.myaddon",                      // unique id
    //       [&]() {                                     // draw
    //           ImGui::Checkbox("Enable feature", &myFeature);
    //       }
    //   });
    // -------------------------------------------------------------------------
    // Fields: Runtime_prefs_types.h

    void registerPreferencePage(PreferencePage page);
    bool unregisterPreferencePage(const std::string& id);
    const std::vector<PreferencePage>& preferencePages() const { return m_preferencePages; }

    /// Show Preferences and select the page with the given id.
    /// Returns false if no page with that id is registered.
    bool openPreferencePage(const std::string& id);

    // -------------------------------------------------------------------------
    // Pref serializers — extension hook for addons to round-trip JSON into
    // appPrefs.json without ofxKit having to know about their fields.
    //
    // Each registered serializer contributes a save() lambda (called inside
    // saveAppPrefs after the built-in block) and a load() lambda (called
    // inside loadAppPrefs after the built-in block). Use a stable, unique id
    // so duplicate registrations are detected and re-registration replaces
    // the previous entry.
    //
    // Typical addon pattern — keep your settings in a struct on your addon
    // object and ferry it through ofJson:
    //
    //   runtime().registerPrefSerializer(
    //       "myaddon",
    //       [this](ofJson& j) {
    //           j["myaddon"] = {
    //               {"someInt",  m_settings.someInt},
    //               {"someStr",  m_settings.someStr},
    //           };
    //       },
    //       [this](const ofJson& j) {
    //           if (!j.contains("myaddon")) return;
    //           const auto& s = j["myaddon"];
    //           if (s.contains("someInt")) m_settings.someInt = s["someInt"];
    //           if (s.contains("someStr")) m_settings.someStr = s["someStr"].get<std::string>();
    //       });
    //
    // Addons that prefer a separate file (e.g. ofxMidiKit's midiPrefs.json)
    // do not need this API; it exists for addons that want to live inside
    // the main appPrefs.json alongside the built-in keys.
    // -------------------------------------------------------------------------

    void registerPrefSerializer(std::string id,
                                std::function<void(ofJson&)>       save,
                                std::function<void(const ofJson&)> load);
    bool unregisterPrefSerializer(const std::string& id);
    const std::vector<PrefSerializer>& prefSerializers() const { return m_prefSerializers; }

    // -------------------------------------------------------------------------
    // Status bar items
    // -------------------------------------------------------------------------
    // Register a widget rendered inside the bottom status bar.
    // Items with the same non-empty `group` are clustered with a separator.
    // The draw callback should emit compact ImGui widgets (text, small buttons);
    // it is called inside an already-begun menu-bar context.
    //
    // Example:
    //
    //   ofkitty::runtime().registerStatusItem({
    //       "myaddon.statusbar.fps",               // unique id
    //       "My Addon",                            // group
    //       true,                                  // visible by default
    //       [&]() {                                // draw
    //           ImGui::Text("FPS: %.0f", ofGetFrameRate());
    //       }
    //   });
    // -------------------------------------------------------------------------
    // Fields: Runtime_statusbar_types.h

    void registerStatusItem(StatusItem item);
    bool unregisterStatusItem(const std::string& id);
    std::vector<StatusItem>& statusItems() { return m_statusItems; }
    const std::vector<StatusItem>& statusItems() const { return m_statusItems; }

private:
    Runtime() = default;

    void attachInternal(shared_ptr<ofAppBaseWindow> window,
                        shared_ptr<ofBaseApp>       app,
                        entt::registry&             registry);

    void onSetup(ofEventArgs&);
    void onUpdate(ofEventArgs&);
    void onDraw(ofEventArgs&);
    void onExit(ofEventArgs&);
    void onShortcutCaptureBeforeApp(ofKeyEventArgs&);
    void onKeyPressed(ofKeyEventArgs&);

    void drawOverlay();
    void renderMainMenuBar();
    void renderBuiltInFileMenu();
    void renderEditMenu();
    void drawWorkspaceMenu();
    void drawSceneWindow(bool& visible);
    void drawPropertiesWindow(bool& visible);
    void drawShortcutsWindow(bool& visible);
    void drawDebugWindow(bool& visible);
    void drawToolbarWindow(bool& visible);
    void ensureAppName();
    void applyUIScale();
    void loadUIScalePref();
    void saveUIScalePref();

    void applyTheme();
    void applyThemeHueShift();
    void loadThemePref();
    void saveThemePref();

    void registerBuiltInComponents();
    void drawStatusBar();
    void buildDefaultDockLayout(ImGuiID dockId);
    // Remove empty leaf dock nodes left behind by interactive drags (ImGui keeps
    // them on purpose). Guarded so only true orphans go — never the central node,
    // the root dockspace, or a node reserved by a hidden / not-yet-created panel.
    void pruneOrphanDockNodes();

    void drawPreferencesWindow(bool& visible);
    void drawRulers();
    void loadAppPrefs();
    void saveAppPrefs();
    /// Push AppPrefs::numberFieldDigits into the inspector's global numeric-field
    /// sizing standard. Call on prefs load and whenever the value changes.
    void applyNumberFieldDigits();
    void applyMainViewGridFromPrefs();

    void registerBuiltInPreferencePages();
    void drawPreferencePageList();
    void drawPreferencePageContent();
    void registerBuiltInStatusItems();

    // Preference sub-pages
    void drawPrefsAppearance();
    void drawPrefsGeneral();
    void drawPrefsRendering();
    void drawPrefsLogging();
    void drawPrefsStatusBar();
    void drawPrefsAudio();
    void drawPrefsCamera();

    void drawViewportWindow(ViewportInstance& vp, bool& visible);
    void drawViewportWindow2D(ViewportInstance& vp, bool& visible);
    void updateViewportCamera(ViewportInstance& vp);

    // Tool windows
    void processFileDialogs();
    void ensureFileDialogPrefsLoaded();
    void restoreFileDialogPlaces();
    void saveFileDialogPrefs();
    IGFD::FileDialogConfig makeFileDialogConfig() const;
    void drawGizmoOverlay();
    void drawGizmoInViewport(ViewportInstance& vp, const ofRectangle& imgScreenRect);
    void manipulateVertexGizmo(const ofCamera& cam,
                               const ofRectangle& sceneRect,
                               GizmoOperation op,
                               GizmoMode mode,
                               const float* view = nullptr,
                               const float* proj = nullptr);
    void finishVertexGizmoDrag();

    // What the transform gizmo should operate on, given the active tool/selection.
    // Enforces one mode at a time: object (Select), mesh vertices (Direct Select
    // with a matching vertex sub-selection), or nothing (Camera tool / mismatch).
    enum class GizmoTarget { None, Object, Vertex };
    GizmoTarget currentGizmoTarget() const;

    // Scene camera controller (implemented in Runtime_tools.cpp).
    void  initSceneCameraFraming(const ofRectangle& area);
    void  handleSceneCameraInput(const ofRectangle& area, bool hovered);
    void  handleSceneSelectionInput(const ofRectangle& area, bool hovered);
    void  orbitSceneCamera(const glm::vec2& mouseNow, const ofRectangle& area);
    void  panSceneCamera(const glm::vec2& delta, const ofRectangle& area);
    void  dollySceneCamera(float amount, const ofRectangle& area);
    void  zoomSceneCamera(float amount, const glm::vec2& mouse, const ofRectangle& area);
    void  applySceneCameraInertia(const ofRectangle& area);
    void  beginCameraGesture(int gesture, int button, const glm::vec2& mouse, const ofRectangle& area);
    void drawNotifyPopup();
    void drawConfirmPopup();

    bool             m_editMode   {false};
    std::unordered_map<EditModeListenerId, EditModeListener> m_editModeListeners;
    EditModeListenerId m_nextEditModeListenerId {1};
    bool             m_hideChrome {false};  ///< hides menu bar + status bar (set by toggleAllUI)
    bool             m_autoRegisterBuiltIns {false};
    std::unordered_set<std::string> m_requestedBuiltInWindows;
    bool             m_passthruCentralNode {true};
    int              m_toggleEditLastFrame {-1};
    bool             m_attached  {false};
    bool             m_skipShortcutDispatch {false};
    bool             m_builtInWindowsRegistered {false};
    entt::entity     m_selected  {entt::null};
    SubSelection     m_subSel;
    std::string      m_activeTool {"select"};  ///< gates built-in 2D click-pick

    // Built-in MainView2D rubber-band (marquee) selection state.
    bool             m_view2dMarqueeActive {false};
    glm::vec2        m_view2dMarqueeStart  {};   ///< content units
    glm::vec2        m_view2dMarqueeCur    {};   ///< content units
    bool             m_debugMainView2D     {false}; ///< draw 2D input-gating HUD
    // Per-entity interactive transform-handle state (drag persists across frames).
    std::unordered_map<entt::entity, ecs::TransformHandle2D> m_view2dHandles;
    // Absolute scale gesture: entityBounds2D always returns a positive AABB, so
    // incremental r/liveAABB flips fight mid-reflection. Snapshot start bounds +
    // LocalTransform on drag begin and apply signed sx/sy from that baseline.
    struct SelectionHandleGesture2D {
        bool                 active {false};
        entt::entity         entity {entt::null};
        ecs::Rect2D          startBounds {};
        ecs::LocalTransform  startLt {};
        bool                 hadLt {false};
    };
    SelectionHandleGesture2D m_selHandleGesture;
    // Direct Selection (2D point editing) drag state.
    bool             m_view2dPointDragging {false};
    bool             m_gizmoVertexDrag {false};
    bool             m_gizmoWasUsing   {false};
    // Local-space snapshots for undo (one entry per selected index, same order).
    std::vector<glm::vec3> m_gizmoVertexUndoBefore;
    // World-space snapshots taken at drag start; rebuilt each frame to avoid
    // floating-point accumulation error for rotate/scale operations.
    std::vector<glm::vec3> m_gizmoSavedWorldPos;
    glm::vec3              m_gizmoInitialCentroid {0.f};
    // Cumulative gizmo matrix fed into ImGuizmo each frame (starts as T(centroid)).
    glm::mat4              m_gizmoCurrentMatrix   {1.f};
    entt::registry   m_registry;
    entt::registry*  m_registryView {&m_registry};
    ShortcutManager  m_shortcuts;
    UndoStack        m_undo;
    std::string      m_appName;
    // m_imguiIniPath MUST be declared before m_gui so its destructor runs
    // after m_gui's — ImGui flushes its layout on shutdown and would
    // otherwise dereference a dangling const char*.
    std::string      m_imguiIniPath;
    std::string      m_dataSubdir;   ///< prefix under bin/data/ for ofxKit JSONs (empty = root)
    std::vector<RuntimeWindow> m_windows;

    // -------------------------------------------------------------------------
    // Systems registry (see Runtime_systems.cpp)
    // -------------------------------------------------------------------------
    struct SystemEntry {
        ecs::ISystem*                 ptr {nullptr};
        std::unique_ptr<ecs::ISystem> owned;
        SystemOptions                 opts;
        size_t                        seq {0};
        bool                          setupDone {false};
    };
    std::vector<SystemEntry> m_systems;
    size_t                   m_systemSeq {0};
    bool                     m_systemsDirty {false};

    void ensureSystemsSorted();
    void registerSystemEntry(SystemEntry entry);
    void updateSystems(float deltaTime);
    void cleanupSystems();
    std::vector<std::string>   m_defaultLayoutExtraLeftTopDocks;
    std::vector<std::string>   m_defaultLayoutExtraLeftDocks;
    std::vector<std::string>   m_defaultLayoutExtraRightDocks;
    std::vector<std::string>   m_defaultLayoutExtraCenterDocks;
    std::vector<std::string>   m_defaultLayoutExtraBottomDocks;
    // Visibility states loaded from disk before windows are registered.
    // registerWindow() applies the saved state so addon windows also restore.
    std::unordered_map<std::string, bool> m_savedWindowVisibility;

    // Workspace presets
    std::vector<WorkspacePreset> m_workspaces;
    std::string                  m_currentWorkspaceName;
    std::vector<ToolbarItem>   m_toolbarItems;
    bool                       m_toolbarHorizontal {false};
    bool                       m_toolbarFloating   {true};
    bool                       m_toolbarOrientationInferred {false};
    ImGuiID                    m_toolbarDockNodeId {0};
    bool                       m_toolbarGizmoTools {false};
    std::vector<std::pair<std::string, MenuBarCallback>> m_menuGroups;
    std::vector<MenuBarCallback> m_menuBarRawCallbacks;
    std::vector<MenuBarCallback> m_editMenuExtras;
    std::vector<MenuBarCallback> m_fileMenuExtras;
    std::vector<PostSetupHook>  m_postSetupHooks;

    // UI scale & theme state. ImTheme (ofxImGuiStyle) owns the unscaled
    // baseline through ImTheme::CaptureBaseStyle; ofxKit only persists the
    // chosen scale/theme id and applies editor-window policy on top.
    float            m_uiScale     {1.0f};
    bool             m_uiScaleSet  {false};
    bool             m_themeSet    {false};
    std::string      m_themeId     {kDefaultThemeId};
    float            m_hueShift    {-1.f};  // -1 = off; else cycles/sec through hue wheel
    // Unshifted theme colours captured after ApplyByName, used by applyThemeHueShift
    // so per-frame hue animation doesn't need a full theme rebuild.
    ImVec4           m_themeBaseColors[ImGuiCol_COUNT] {};
    bool             m_themeBaseColorsValid {false};

    ofxImGui::Gui    m_gui;

    bool             m_componentMenuFinalized {false};

    AppPrefs         m_prefs;
    bool             m_showRulers         {false};
    bool             m_sceneEditorFeaturesEnabled {true};
    bool             m_defaultLayoutBuilt {false};
    bool             m_layoutResetPending {false};

    // Audio device cache (ASIO probing is slow — only scan once, refresh on demand)
    struct AudioDeviceInfo { std::string name; int inputChannels{0}; int outputChannels{0}; };
    std::vector<AudioDeviceInfo> m_cachedAudioDevices;
    bool                         m_audioDeviceListDirty {true};
    std::function<void()>        m_audioRestartCallback;

    // Test signal (mixed by mixTestSignal(), toggled from Audio Preferences UI)
    bool   m_testToneActive   {false};
    bool   m_testNoiseActive  {false};
    float  m_testToneFreq     {440.f};
    float  m_testSignalLevel  {0.1f};
    double m_testTonePhase    {0.0};

    std::vector<PreferencePage> m_preferencePages;
    bool             m_builtInPreferencePagesRegistered {false};
    std::string      m_selectedPreferencePage;          // id of selected page
    // Cached unique categories for the prefs sidebar (invalidated on register/unregister).
    std::vector<std::string> m_preferenceCategories;
    bool             m_preferenceCategoriesDirty {true};

    // Addon-supplied pref serializers, invoked by load/saveAppPrefs.
    std::vector<PrefSerializer> m_prefSerializers;

    std::vector<StatusItem> m_statusItems;
    bool             m_builtInStatusItemsRegistered {false};

    std::function<void()> m_propertiesSupplement;
    std::function<void(entt::entity)> m_onEntityInspectorChanged;
    EntityTreeLabelFn m_entityTreeLabelResolver;

    // Viewport panels — one entry per addViewportWindow() call.
    // Stored as unique_ptr so the heap address is stable even if the vector
    // reallocates; lambdas capture the raw pointer safely.
    ViewportRenderer m_viewportRenderer;
    std::vector<std::unique_ptr<ViewportInstance>> m_viewportInstances;

    // Main-scene 2D view (ofSpace pan/zoom)
    std::unique_ptr<MainView2D> m_mainView2D;
    bool  m_mainViewHovered       {false}; ///< set in ImGui frame, read in onPreDraw
    // Central-node bounds cached from the ImGui frame (interaction / overlay).
    // Window-relative coords (desktop-global minus iv->Pos).
    float m_mainViewCentralX {0.f};
    float m_mainViewCentralY {0.f};
    float m_mainViewCentralW {0.f};  ///< 0 = not yet known (fallback to full window)
    float m_mainViewCentralH {0.f};
    // Stable transform canvas — full work area minus fixed chrome insets.
    // Unchanged by edit-mode panel toggles so content framing does not jump.
    float m_stableCanvasX {0.f};
    float m_stableCanvasY {0.f};
    float m_stableCanvasW {0.f};
    float m_stableCanvasH {0.f};

    void onMainViewPreDraw(ofEventArgs&);
    void drawMainView2DOverlay();
    /// Interactive transform handles (outline + corner/edge scale + body move) for
    /// the current 2D selection, drawn into the main-view overlay drawlist. Move /
    /// scale is applied via each entity's LocalTransform so it works for every 2D
    /// shape type (rect, triangle, path, …). Returns true while a handle is being
    /// dragged so the caller can suppress click/marquee selection. @p off is
    /// iv->Pos (desktop-global shift).
    bool drawSelectionHandles2D(ImDrawList* dl, const View2DState& v, const ImVec2& off);
    /// Direct Selection (point editing) for the 2D canvas: draws an anchor-point
    /// handle at every editable vertex of the selected vertex-based shapes
    /// (triangle, line, polygon, polyline) and lets you drag them. The dragged
    /// point is recorded in m_subSel (kind Vertex). Returns true while a point is
    /// being dragged so the caller can suppress object click/marquee selection.
    bool drawDirectSelectHandles2D(ImDrawList* dl, const View2DState& v, const ImVec2& off);
    /// Active marquee rubber-band rectangle, drawn into the main-view overlay.
    void drawSelectionOverlay2D(ImDrawList* dl, const View2DState& v, const ImVec2& off);
    void registerMainViewListeners();
    void unregisterMainViewListeners();

    // ── Tool state ────────────────────────────────────────────────────────────
    // OS file drop — chained GLFW drop callback installed after m_gui.setup().
    void installFileDropCallback();
    std::vector<FileDropHandler> m_fileDropHandlers;

    std::string m_notifyMessage;
    std::string m_notifyTitle;
    bool        m_notifyPending {false};

    std::string              m_confirmMessage;
    std::string              m_confirmTitle;
    std::string              m_confirmLabel {"OK"};
    std::string              m_secondaryLabel;
    std::string              m_cancelLabel  {"Cancel"};
    bool                     m_confirmPending {false};
    bool                     m_confirmThreeWay {false};
    std::function<void()>    m_onConfirm;
    std::function<void()>    m_onSecondary;
    std::function<void()>    m_onCancel;

    // File dialogs
    std::unordered_map<std::string, std::function<void(const std::string&)>> m_fileDialogCbs;
    bool        m_fileDialogPrefsLoaded {false};
    std::string m_fileDialogPlacesSerialized;
    std::string m_fileDialogLastPath;

    // Gizmo / navigation — main scene camera (plain ofCamera, driven by ofxKit)
    ofCamera*          m_sceneCamera    {nullptr};
    ofxImGui::Viewport m_sceneViewport;             // tracks WantCaptureMouse for the scene
    GizmoOperation     m_gizmoOp        {GizmoOperation::Translate};
    GizmoMode          m_gizmoMode      {GizmoMode::World};

    // --- Scene camera controller state (ofEasyCam-parity) --------------------
    // User-tunable feel (inertia/drag/auto-distance/double-click/sensitivities/
    // relative-Y) lives in m_prefs (AppPrefs) so it persists; only app-config
    // and transient runtime state is held here.
    glm::vec3 m_camTarget       {0.f, 0.f, 0.f};
    glm::vec3 m_camUpAxis       {0.f, 1.f, 0.f};  // app-config (Y-up vs Z-up scenes)
    bool      m_camDistanceSet  {false};
    bool      m_camFramed       {false};   // home framing captured for this camera
    // Home framing for resetSceneCamera()/double-click.
    glm::vec3 m_camHomePos      {0.f, 0.f, 0.f};
    glm::quat m_camHomeOrient   {1.f, 0.f, 0.f, 0.f};
    glm::vec3 m_camHomeTarget   {0.f, 0.f, 0.f};
    // Active drag gesture: 0 none, 1 orbit, 2 pan, 3 dolly. Button is the
    // ImGuiMouseButton that started it (so a left-drag pan from the Hand tool is
    // tracked on the left button, a middle-drag pan on the middle, etc.).
    int       m_camGesture      {0};
    int       m_camGestureButton{-1};
    glm::vec2 m_camPressMouse   {};
    glm::vec2 m_camPrevMouse    {};
    glm::vec3 m_camPressAxisX   {1.f, 0.f, 0.f};
    glm::vec3 m_camPressAxisY   {0.f, 1.f, 0.f};
    glm::vec3 m_camPressAxisZ   {0.f, 0.f, 1.f};
    glm::vec3 m_camPressPos     {};
    glm::quat m_camPressOrient  {1.f, 0.f, 0.f, 0.f};
    glm::vec3 m_camPressTarget  {};
    bool      m_camInsideArcball{true};
    glm::vec3 m_camRotVel       {0.f};   // inertia (orbit)
    glm::vec3 m_camMoveVel      {0.f};   // inertia (pan/dolly), camera-axis space
    bool      m_camApplyInertia {false};
    float     m_camLastClickTime{-1.f};
    float     m_pendingSceneScroll{0.f}; // wheel captured pre-EndFrame, consumed by camera input

    // Built-in 3D scene rubber-band (marquee) selection state (screen pixels).
    bool      m_view3dMarqueeActive {false};
    glm::vec2 m_view3dMarqueeStart  {};
    glm::vec2 m_view3dMarqueeCur    {};

    ofxImGui::GuiEventHelper m_eventHelper;

    // Window export — keep new state at end of class so incremental builds stay
    // ABI-safe when Runtime.h grows (do not insert members above m_fileDropHandlers).
    void onExportPreDraw(ofEventArgs&);
    void registerExportListeners();
    void unregisterExportListeners();

    struct PendingExport {
        ExportFormat fmt;
        std::string  path;
        bool         includeChrome {false};
        int          delayFrames   {0};   // wait out the file-dialog modal/dim
    };

    ofRectangle exportCaptureRect(bool includeChrome) const;
    std::string defaultExportFileName(const char* ext) const;
    void processPendingExportAfterGui();
    void finishPdfExport(const ImDrawData* drawData);
    bool gatherSceneMesh(ofMesh& out, bool selectedOnly) const;
    static bool writeMeshObj(const ofMesh& mesh, const std::string& path);
    void cacheCentralNodeRect();        // central dock-node bounds (window-relative px)
    void cacheStableMainViewCanvasRect(); // transform canvas (window-relative px)

    std::optional<PendingExport> m_pendingExport;
    bool                         m_pdfExportActive {false};
};

template <typename T, typename... Args>
T* Runtime::registerSystem(SystemOptions opts, Args&&... args)
{
    static_assert(std::is_base_of_v<ecs::ISystem, T>,
                  "registerSystem<T>: T must derive from ecs::ISystem");
    auto owned = std::make_unique<T>(std::forward<Args>(args)...);
    T*   ptr   = owned.get();
    SystemEntry entry;
    entry.ptr   = ptr;
    entry.owned = std::move(owned);
    entry.opts  = std::move(opts);
    registerSystemEntry(std::move(entry));
    return ptr;
}

template <typename T>
T* Runtime::getSystem()
{
    ensureSystemsSorted();
    for (auto& entry : m_systems) {
        if (auto* typed = dynamic_cast<T*>(entry.ptr))
            return typed;
    }
    return nullptr;
}

// Convenience free function
inline Runtime& runtime() { return Runtime::instance(); }

// Workspace preset convenience wrappers
inline void        saveWorkspacePreset(const std::string& name) { runtime().saveWorkspacePreset(name); }
inline bool        loadWorkspacePreset(const std::string& name) { return runtime().loadWorkspacePreset(name); }
inline void        deleteWorkspacePreset(const std::string& name) { runtime().deleteWorkspacePreset(name); }
inline std::vector<std::string> getWorkspacePresetNames()        { return runtime().getWorkspacePresetNames(); }
inline const std::string& currentWorkspaceName()                 { return runtime().currentWorkspaceName(); }

} // namespace ofkitty
