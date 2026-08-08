// Runtime.cpp — Runtime lifecycle, drawOverlay, main menu bar, dockspace host, main view 2D.

#include "Runtime.h"
#include "OfDataPath.h"
#include "Runtime_export.h"
#include "PointInspector.h"
#include "ProgressWindow.h"
#include "Runtime_private.h"
#include "View2DInput.h"
#include "LayerDraw.h"

#include "ofxEnTTKit_all.h"
#include "ofJson.h"
#include "ofxImGuizmo.h"
#include "imgui_internal.h"   // DockBuilder API
#include "ImFonts.h"
#include "ImThemeRegistry.h"
#include <sstream>
#if defined(OF_CAIRO)
    #include "ofGraphicsCairo.h"
#endif

#ifndef TARGET_OPENGLES
    #include "ofAppGLFWWindow.h"   // ofGetWindowPtr() downcast target
    #define GLFW_INCLUDE_NONE      // OF already provides the GL loader
    #include <GLFW/glfw3.h>        // GLFWdropfun + glfwSetDropCallback/glfwGetCursorPos
#endif

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>

namespace ofkitty {

// File-scope static for the View-menu extra callback.
// Declared here (inside the namespace, before first use) so MenuBarCallback
// resolves without full qualification and the symbol is visible to all
// functions in this translation unit.
static Runtime::MenuBarCallback s_viewMenuExtra;

// ============================================================================
// Singleton
// ============================================================================

Runtime& Runtime::instance()
{
    static Runtime s_instance;
    return s_instance;
}

// ============================================================================
// attach
// ============================================================================

void Runtime::attach(shared_ptr<ofAppBaseWindow> window,
                     shared_ptr<ofBaseApp>       app)
{
    Runtime& rt = instance();
    rt.attachInternal(window, app, rt.m_registry);
}

void Runtime::attach(shared_ptr<ofAppBaseWindow> window,
                     shared_ptr<ofBaseApp>       app,
                     entt::registry&             registry)
{
    instance().attachInternal(window, app, registry);
}

void Runtime::attachInternal(shared_ptr<ofAppBaseWindow> window,
                             shared_ptr<ofBaseApp>       /*app*/,
                             entt::registry&             registry)
{
    if (m_attached) return;

    // Prefer an explicit setAppName(); otherwise inherit settings.title.
    if (m_appName.empty() && window) {
#ifndef TARGET_OPENGLES
        if (auto* glfw = dynamic_cast<ofAppGLFWWindow*>(window.get())) {
            const std::string& title = glfw->getSettings().title;
            if (!title.empty())
                setAppName(title);
        }
#endif
    }

    m_registryView = &registry;
    m_selected     = entt::null;
    m_attached     = true;

    ofAddListener(ofEvents().setup,      this, &Runtime::onSetup,      OF_EVENT_ORDER_AFTER_APP);
    ofAddListener(ofEvents().update,     this, &Runtime::onUpdate,     OF_EVENT_ORDER_AFTER_APP);
    ofAddListener(ofEvents().draw,       this, &Runtime::onDraw,       OF_EVENT_ORDER_AFTER_APP);
    ofAddListener(ofEvents().exit,       this, &Runtime::onExit,       OF_EVENT_ORDER_AFTER_APP);
    ofAddListener(ofEvents().keyPressed, this, &Runtime::onShortcutCaptureBeforeApp,
                  OF_EVENT_ORDER_BEFORE_APP);
    ofAddListener(ofEvents().keyPressed, this, &Runtime::onKeyPressed, OF_EVENT_ORDER_AFTER_APP);
    registerExportListeners();
}

// ============================================================================
// OS file drop — chained GLFW drop callback
// ============================================================================
// ofxImGui's imgui_impl_glfw replaces OF's GLFW callbacks during gui.setup(),
// which kills the drop callback that drives ofApp::dragEvent. We install our
// own drop callback after gui.setup() and chain whatever was there before.

#ifndef TARGET_OPENGLES
namespace {
GLFWdropfun s_prevDropCallback = nullptr;

void kittyGlfwDropCallback(GLFWwindow* win, int count, const char** paths)
{
    // Intentionally NOT forwarding to s_prevDropCallback: the previous callback
    // is typically OF's own drop_cb (imgui_impl_glfw installs none), which would
    // re-dispatch ofApp::dragEvent and duplicate the drop. Apps route drops via
    // Runtime::setFileDropHandler() instead.
    (void)s_prevDropCallback;

    if (count <= 0 || paths == nullptr)
        return;

    std::vector<std::filesystem::path> files;
    files.reserve(count);
    for (int i = 0; i < count; ++i)
        if (paths[i]) files.emplace_back(paths[i]);

    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    Runtime::instance().dispatchFileDrop(files, glm::vec2((float)mx, (float)my));
}
} // namespace
#endif

void Runtime::setFileDropHandler(FileDropHandler cb)
{
    m_fileDropHandlers.clear();
    if (cb)
        m_fileDropHandlers.push_back(std::move(cb));
}

void Runtime::addFileDropHandler(FileDropHandler cb)
{
    if (cb)
        m_fileDropHandlers.push_back(std::move(cb));
}

void Runtime::dispatchFileDrop(const std::vector<std::filesystem::path>& files, glm::vec2 pos)
{
    // Copy in case a handler re-enters and mutates the list.
    const auto handlers = m_fileDropHandlers;
    for (const auto& handler : handlers)
        if (handler)
            handler(files, pos);
}

void Runtime::installFileDropCallback()
{
#ifndef TARGET_OPENGLES
    auto* glfwWin = dynamic_cast<ofAppGLFWWindow*>(ofGetWindowPtr());
    if (!glfwWin) return;
    GLFWwindow* w = glfwWin->getGLFWWindow();
    if (!w) return;
    // Install ours last so it wins, but keep the previous one in the chain.
    s_prevDropCallback = glfwSetDropCallback(w, &kittyGlfwDropCallback);
#endif
}

// ============================================================================
// Selection
// ============================================================================

entt::entity Runtime::selected() const
{
    return m_selected;
}

void Runtime::select(entt::entity e)
{
    if (e != entt::null && !registry().valid(e))
        e = entt::null;

    if (e != m_subSel.entity)
        m_subSel.clear();

    m_selected = e;
    ecs::selectEntity(registry(), e);
}

void Runtime::selectAdd(entt::entity e)
{
    if (e == entt::null || !registry().valid(e))
        return;

    // Object-level multi-select: a point/vertex sub-selection on a different
    // entity is stale, so drop it (keeps the gizmo and Properties coherent).
    if (e != m_subSel.entity)
        m_subSel.clear();

    m_selected = e;
    ecs::selectEntityAdd(registry(), e);
}

void Runtime::selectToggle(entt::entity e)
{
    if (e == entt::null || !registry().valid(e))
        return;

    if (e != m_subSel.entity)
        m_subSel.clear();

    ecs::selectEntityToggle(registry(), e);
    if (registry().all_of<ecs::selectable_component>(e)
        && registry().get<ecs::selectable_component>(e).selected)
    {
        m_selected = e;
        return;
    }

    if (m_selected == e)
        m_selected = entt::null;

    const auto selected = selectedEntities();
    if (!selected.empty())
        m_selected = selected.back();
}

void Runtime::clearSelection()
{
    m_selected = entt::null;
    m_subSel.clear();
    ecs::clearSelection(registry());
}

std::vector<entt::entity> Runtime::selectedEntities() const
{
    std::vector<entt::entity> out;
    ecs::getSelectedEntities(const_cast<entt::registry&>(registry()), out);
    return out;
}

void Runtime::setSubSelection(SubSelection sel)
{
    m_subSel = std::move(sel);
    if (!m_subSel.empty() && m_subSel.entity != entt::null
        && registry().valid(m_subSel.entity) && m_selected != m_subSel.entity)
    {
        select(m_subSel.entity);
    }
}

void Runtime::clearSubSelection()
{
    m_subSel.clear();
}

void Runtime::selectSubElement(entt::entity e,
                               SubElementKind kind,
                               int index,
                               bool add)
{
    if (e == entt::null || !registry().valid(e) || index < 0)
        return;

    if (!add || m_subSel.empty() || m_subSel.entity != e || m_subSel.kind != kind) {
        m_subSel.entity  = e;
        m_subSel.kind    = kind;
        m_subSel.indices = {index};
        m_subSel.primary = index;
        if (m_selected != e)
            select(e);
        return;
    }

    auto& indices = m_subSel.indices;
    if (std::find(indices.begin(), indices.end(), index) == indices.end())
        indices.push_back(index);
    m_subSel.primary = index;
}

bool Runtime::pickMeshVertexAtScreen(const ofCamera& cam,
                                     glm::vec2 screenPx,
                                     const ofRectangle& viewport,
                                     float maxPx,
                                     bool addToSelection)
{
    if (!m_editMode || isGizmoActive())
        return false;

    const auto [ent, idx] =
        ecs::pickMeshVertexEntity(registry(), cam, screenPx, viewport, maxPx);
    if (ent == entt::null || idx < 0)
        return false;

    selectSubElement(ent, SubElementKind::Vertex, idx, addToSelection);
    return true;
}

// ============================================================================
// Event handlers
// ============================================================================

void Runtime::onSetup(ofEventArgs&)
{
    ensureAppName();
    registerBuiltInWindows();
    registerBuiltInComponents();
    registerBuiltInPreferencePages();
    registerBuiltInStatusItems();
    registerDefaultPointInspectors();
    ProgressWindow::instance().attachStatusBarItem();
    loadAppPrefs();

    // Systems registered before OF setup still get setup() once the registry
    // and Runtime hooks are live (late registerWith already calls setup).
    for (auto& entry : m_systems) {
        if (!entry.setupDone && entry.ptr) {
            entry.ptr->setup(registry());
            entry.setupDone = true;
        }
    }

    // F2 to toggle rulers (scene editor only)
    if (m_sceneEditorFeaturesEnabled) {
        m_shortcuts.bind(OF_KEY_F2, 0, "Toggle Rulers",
                         [this] { toggleRulers(); });
    }

    ImGuiConfigFlags imguiFlags = ImGuiConfigFlags_DockingEnable;
#ifndef TARGET_OPENGLES
    imguiFlags |= ImGuiConfigFlags_ViewportsEnable;
#endif
    m_gui.setup(nullptr, false, imguiFlags, true);

    // Load Input Sans + Font Awesome for UI. Must happen right after gui.setup()
    // before the first frame renders. (Editor/monospace fonts are loaded by the
    // owning kit, e.g. ofxCodeEditorKit, via addPostSetupHook / gui().)
    if (ImFont* font = ImFonts::LoadDefaultFonts(ImGui::GetIO().Fonts, 14.0f)) {
        m_gui.setDefaultFont(font);
    }
    m_gui.rebuildFontsTexture();

    // Register event filters that block OF mouse/keyboard events from reaching
    // the app while ImGui has claimed them.  Must happen after m_gui.setup()
    // so the ImGui context exists when the first WantCaptureMouse check fires.
    m_eventHelper.setup();

    // ofxImGui just replaced OF's GLFW callbacks (including the drop callback
    // that drives ofApp::dragEvent). Re-install a chained drop callback so file
    // drops reach apps that registered via setFileDropHandler().
    installFileDropCallback();

    // Keep docking/layout state in a stable app data location. ImGui's default
    // "imgui.ini" is relative to the process working directory, which can
    // change depending on how the example is launched.
    if (m_imguiIniPath.empty()) {
        m_imguiIniPath = dataPath("imgui.ini");
    }
    detail::createParentDirectoryIfNeeded(m_imguiIniPath);
    ImGui::GetIO().IniFilename = m_imguiIniPath.c_str();
    if (of::filesystem::exists(of::filesystem::path(m_imguiIniPath))) {
        ImGui::LoadIniSettingsFromDisk(m_imguiIniPath.c_str());
    }

    if (!m_uiScaleSet)
        loadUIScalePref();
    if (!m_uiScaleSet)
        m_uiScale = detectUIScale();

    if (!m_themeSet)
        loadThemePref();

    ImTheme::SetUIScale(m_uiScale);
    applyTheme();
    applyUIScale();

    // Built-in shortcuts first so post-setup hooks (and apps) can override them.
    // Optional merge from data/shortcuts.json (or `<dataSubdir()>/shortcuts.json`).
    m_shortcuts.setAutoSaveEnabled(false);
#ifdef TARGET_OSX
    constexpr int kToggleEditMod = OF_KEY_COMMAND;
#else
    constexpr int kToggleEditMod = OF_KEY_CONTROL;
#endif
    m_shortcuts.registerAction(
        "ofkitty.toggle_edit",
        'e',
        kToggleEditMod,
        "Toggle All UI (windows + menu bar + status bar)",
        [this] { toggleAllUI(); });

    m_shortcuts.registerAction(
        "ofkitty.toggle_edit_tab",
        OF_KEY_TAB,
        0,
        "Toggle Edit-mode windows only",
        [this] {
            // Block only when a text-input widget has focus so Tab still works
            // for toggling windows even when ImGui panels are visible.
            if (!ImGui::GetIO().WantTextInput)
                toggleEditMode();
        });

    // Standard Select tool (V) — restores the built-in click-to-select picker.
    m_shortcuts.registerAction("ofkitty.select", 'v', 0,
                               "Select tool",
                               [this] {
                                   if (m_editMode)
                                       setActiveTool("select");
                               });

    // Direct Selection tool (A) — sub-object / point / mesh-vertex picking.
    m_shortcuts.registerAction("ofkitty.directselect", 'a', 0,
                               "Direct Selection tool",
                               [this] {
                                   if (m_editMode)
                                       setActiveTool(kDirectSelectTool);
                               });

    // Camera / Orbit tool (C) — plain left-drag orbits, Shift+left pans. (Alt+drag,
    // middle/right-drag and scroll navigate in any tool; Spacebar is a momentary
    // orbit.)
    m_shortcuts.registerAction("ofkitty.camera", 'c', 0,
                               "Camera / Orbit tool",
                               [this] {
                                   if (m_editMode)
                                       setActiveTool(kCameraTool);
                               });

    // Gizmo operation shortcuts (scene editor only)
    if (m_sceneEditorFeaturesEnabled) {
        m_shortcuts.registerAction("ofkitty.gizmo_translate", 'w', 0,
                                   "Gizmo: Translate",
                                   [this] {
                                       if (m_editMode)
                                           m_gizmoOp = GizmoOperation::Translate;
                                   });
        m_shortcuts.registerAction("ofkitty.gizmo_rotate", 'e', 0,
                                   "Gizmo: Rotate",
                                   [this] {
                                       if (m_editMode)
                                           m_gizmoOp = GizmoOperation::Rotate;
                                   });
        m_shortcuts.registerAction("ofkitty.gizmo_scale", 'r', 0,
                                   "Gizmo: Scale",
                                   [this] {
                                       if (m_editMode)
                                           m_gizmoOp = GizmoOperation::Scale;
                                   });
        m_shortcuts.registerAction(
            "ofkitty.gizmo_mode_toggle",
            'x',
            0,
            "Gizmo: Toggle World/Local",
            [this] {
                if (m_editMode)
                    m_gizmoMode = (m_gizmoMode == GizmoMode::World) ? GizmoMode::Local
                                                                    : GizmoMode::World;
            });
    }

    auto skipWhenTyping = [] {
        return ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput;
    };

    m_shortcuts.registerAction(
        "edit.undo",
        'z',
        kToggleEditMod,
        "Undo",
        [this, skipWhenTyping] {
            if (skipWhenTyping()) return;
            m_undo.undo();
        });

#ifdef TARGET_OSX
    m_shortcuts.registerAction(
        "edit.redo",
        'z',
        kToggleEditMod | OF_KEY_SHIFT,
        "Redo",
        [this, skipWhenTyping] {
            if (skipWhenTyping()) return;
            m_undo.redo();
        });
#else
    m_shortcuts.registerAction(
        "edit.redo",
        'y',
        OF_KEY_CONTROL,
        "Redo",
        [this, skipWhenTyping] {
            if (skipWhenTyping()) return;
            m_undo.redo();
        });
#endif

    m_shortcuts.loadBindingsFromFile(ShortcutManager::defaultBindingsPath());
    m_shortcuts.setAutoSaveEnabled(true);

    // After defaults + JSON bindings so apps can override shortcuts / windows.
    for (auto& hook : m_postSetupHooks)
        hook(m_gui);
}

void Runtime::onUpdate(ofEventArgs&)
{
    ecs::TransformSystem::update(registry());
    updateSystems(ofGetLastFrameTime());

    // Hue shift only — do not re-ApplyByName every frame (full theme rebuild).
    if (m_hueShift >= 0.f && ImGui::GetCurrentContext())
        applyThemeHueShift();
}

void Runtime::onExit(ofEventArgs&)
{
    cleanupSystems();

    // Ensure imgui.ini and our prefs are written before the process ends.
    // ImGui's auto-save has a 5-second delay so the last docking state can
    // otherwise be lost if the window is closed quickly.
    saveFileDialogPrefs();
    saveAppPrefs();
}

void Runtime::setEditMode(bool on)
{
    if (m_editMode == on)
        return;

    m_editMode = on;

    // Snapshot ids, not callbacks: listeners may add/remove subscriptions while
    // notification is in progress. A listener removed by an earlier callback is
    // skipped, and a newly added listener starts with the next transition.
    std::vector<EditModeListenerId> ids;
    ids.reserve(m_editModeListeners.size());
    for (const auto& [id, listener] : m_editModeListeners) {
        (void)listener;
        ids.push_back(id);
    }

    for (EditModeListenerId id : ids) {
        const auto it = m_editModeListeners.find(id);
        if (it == m_editModeListeners.end())
            continue;
        EditModeListener listener = it->second;
        if (listener)
            listener(on);
    }
}

Runtime::EditModeListenerId Runtime::addEditModeListener(EditModeListener listener)
{
    if (!listener)
        return 0;

    EditModeListenerId id = m_nextEditModeListenerId++;
    while (id == 0 || m_editModeListeners.count(id) != 0)
        id = m_nextEditModeListenerId++;
    m_editModeListeners.emplace(id, std::move(listener));
    return id;
}

bool Runtime::removeEditModeListener(EditModeListenerId id)
{
    return id != 0 && m_editModeListeners.erase(id) != 0;
}

void Runtime::toggleEditMode()
{
    const int f = ofGetFrameNum();
    if (m_toggleEditLastFrame == f) {
        return;
    }
    m_toggleEditLastFrame = f;

    // Tab always reveals chrome so the menu bar and status bar stay visible.
    // This also ensures Tab works correctly when Ctrl+E previously hid everything:
    // pressing Tab brings back the full UI (chrome + windows).
    m_hideChrome = false;
    setEditMode(!isEditMode());
    ofLogNotice("ofxKit") << "Edit mode (windows) " << (m_editMode ? "ON" : "OFF");
}

void Runtime::toggleAllUI()
{
    const int f = ofGetFrameNum();
    if (m_toggleEditLastFrame == f) {
        return;
    }
    m_toggleEditLastFrame = f;

    if (m_prefs.hideAllUI) {
        // "Hide entire UI" mode: toggle chrome and windows together.
        // Use m_hideChrome as the primary toggle so this is idempotent even if
        // Tab was pressed beforehand (m_editMode may already be false).
        m_hideChrome = !m_hideChrome;
        setEditMode(!m_hideChrome);
        ofLogNotice("ofxKit") << "All UI " << (!m_hideChrome ? "shown" : "hidden");
    } else {
        // "Hide windows only" mode: same as Tab — chrome always stays visible.
        m_hideChrome = false;
        setEditMode(!isEditMode());
        ofLogNotice("ofxKit") << "Edit mode (windows) " << (m_editMode ? "ON" : "OFF");
    }
}

void Runtime::disableBuiltInWindows()
{
    m_autoRegisterBuiltIns = false;
    m_requestedBuiltInWindows.clear();
}

void Runtime::enableBuiltInWindow(const std::string& nameOrId)
{
    m_autoRegisterBuiltIns = false;
    m_requestedBuiltInWindows.insert(nameOrId);
}

void Runtime::enableBuiltInWindows()
{
    enableBuiltInWindow("Scene");
    enableBuiltInWindow("Properties");
}

void Runtime::enableAllBuiltInWindows()
{
    m_autoRegisterBuiltIns = true;
    m_requestedBuiltInWindows.clear();
    m_toolbarGizmoTools = true;
}

void Runtime::enableToolbarGizmoTools(bool on)
{
    m_toolbarGizmoTools = on;
}

void Runtime::onDraw(ofEventArgs&)
{
    if (m_windows.empty())
        return;
    drawOverlay();
}

void Runtime::onShortcutCaptureBeforeApp(ofKeyEventArgs& e)
{
    if (m_shortcuts.handleCaptureKey(e)) {
        m_skipShortcutDispatch = true;
    }
}

void Runtime::onKeyPressed(ofKeyEventArgs& e)
{
    if (m_skipShortcutDispatch) {
        m_skipShortcutDispatch = false;
        return;
    }
    m_shortcuts.dispatch(e);
}

// ============================================================================
// Overlay
// ============================================================================

void Runtime::drawOverlay()
{
    m_gui.begin();

    // Menu bar — hidden when m_hideChrome is set (toggled by Ctrl/Cmd+E via
    // toggleAllUI).  Tab clears m_hideChrome so chrome is always visible after Tab.
    const bool showChrome = !m_hideChrome;
    if (showChrome)
        renderMainMenuBar();

    // Unconditional: the edit-mode object gizmo AND the viewport camera cubes
    // (ViewManipulate, any mode) both need ImGuizmo's per-frame reset.
    ImGuizmo::BeginFrame();

    // Status bar before dockspace so the main viewport work area excludes it.
    const float statusBarHeight = showChrome ? ImGui::GetFrameHeight() : 0.f;
    if (showChrome)
        drawStatusBar();

    // The dockspace is created unconditionally on every frame so that ImGui's
    // saved-ini dock state (node IDs, splits, window positions) is always
    // backed by a live dockspace.  Without this, ImGui loads the dock nodes
    // from the .ini file but never finds the host window, which can leave
    // orphaned nodes in an inconsistent state and segfault on early frames.
    //
    // In non-edit mode the central node is forced to PassthruCentralNode so
    // the OF background renders through cleanly; in edit mode the app's own
    // m_passthruCentralNode preference is honoured.
    {
        ImGuiDockNodeFlags dsFlags = ImGuiDockNodeFlags_None;
        if (!m_editMode || m_passthruCentralNode)
            dsFlags |= ImGuiDockNodeFlags_PassthruCentralNode
                    |  ImGuiDockNodeFlags_NoDockingOverCentralNode;

        ImGuiViewport* vp = ImGui::GetMainViewport();
        // Dock host: from below main menu (WorkPos) to above status bar (explicit).
        const ImVec2 dockPos(vp->WorkPos.x, vp->WorkPos.y);
        const float dockBottom =
            vp->Pos.y + vp->Size.y - (showChrome ? statusBarHeight : 0.f);
        ImVec2 dockSize(vp->WorkSize.x, std::max(0.f, dockBottom - dockPos.y));

        ImGui::SetNextWindowPos(dockPos);
        ImGui::SetNextWindowSize(dockSize);
        ImGui::SetNextWindowViewport(vp->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGuiWindowFlags hostFlags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus
            | ImGuiWindowFlags_NoDocking;
        if (!m_editMode || m_passthruCentralNode)
            hostFlags |= ImGuiWindowFlags_NoBackground;
        ImGui::Begin("##ofxkit.DockHost", nullptr, hostFlags);
        ImGui::PopStyleVar(3);
        ImGuiID dockId = ImGui::DockSpace(ImGui::GetID("ofxkit.DockSpace"), ImVec2(0.f, 0.f), dsFlags);

        if (!m_defaultLayoutBuilt) {
            bool noIni = true;
            if (const char* iniPath = ImGui::GetIO().IniFilename)
                noIni = !of::filesystem::exists(of::filesystem::path(iniPath));

            if (noIni || m_layoutResetPending) {
                buildDefaultDockLayout(dockId);
                m_layoutResetPending = false;
            }
            m_defaultLayoutBuilt = true;
        }

        if (ImGuiDockNode* cn = ImGui::DockBuilderGetCentralNode(dockId)) {
            // Only suppress the tab bar when no app windows are seeded into the
            // central node. When a window like Preview is docked there it needs
            // its own title/menu bar to be visible.
            if (m_defaultLayoutExtraCenterDocks.empty())
                cn->LocalFlags |= ImGuiDockNodeFlags_NoTabBar;
            if (!m_editMode || m_passthruCentralNode)
                cn->LocalFlags |= ImGuiDockNodeFlags_PassthruCentralNode
                               |  ImGuiDockNodeFlags_NoDockingOverCentralNode;
        }

        if (m_editMode) {
            if (m_sceneEditorFeaturesEnabled && m_showRulers)
                drawRulers();
            if (m_sceneEditorFeaturesEnabled)
                drawGizmoOverlay();
        }
        ImGui::End(); // ##ofxkit.DockHost
    }

    // Gui-phase systems (e.g. tanim editor) while the ImGui frame is open.
    drawSystems(system_phase::gui);

    for (auto& window : m_windows) {
        if (window.visible && window.draw) {
            if (!window.editModeOnly || m_editMode) {
                bool prev = window.visible;
                ImGui::PushID(window.id.c_str());
                window.draw(window.visible);
                ImGui::PopID();
                if (window.visible != prev)
                    saveAppPrefs();
            }
        }
    }

    processFileDialogs();

    // Clean up empty dock nodes left by drags so a dead column can't get baked
    // into imgui.ini and reappear on every restart. Runs after windows are
    // submitted (so live panels have populated their nodes) and while idle.
    pruneOrphanDockNodes();

    // Cache the passthru central-node bounds every frame (used by the scene-only
    // export rect and the 2D overlay) — independent of whether a MainView2D exists.
    cacheCentralNodeRect();
    cacheStableMainViewCanvasRect();

    // Main-scene 2D overlay (handles, zone grids etc. drawn over the OF scene).
    drawMainView2DOverlay();

    drawNotifyPopup();
    drawConfirmPopup();

    // ImGui::EndFrame() (inside m_gui.end()) zeroes io.MouseWheel for next frame,
    // but the scene-camera input runs after the frame — so grab the wheel now,
    // after every panel has had its chance to consume it (a hovered panel leaves
    // it zeroed). handleSceneCameraInput() reads and clears m_pendingSceneScroll.
    m_pendingSceneScroll = ImGui::GetIO().MouseWheel;

    m_gui.end();

    if (m_pdfExportActive)
        finishPdfExport(ImGui::GetDrawData());

    m_gui.draw();

    processPendingExportAfterGui();

    // Persist the dock layout the instant a change settles instead of waiting out
    // ImGui's 5-second auto-save timer. ofxImGui hijacks GLFW's close callback, so
    // ofExit (and our onExit ini flush) can be missed — meaning a dock/undock done
    // shortly before quitting would otherwise never reach disk ("layout doesn't
    // survive restart"). We save once the user releases the drag (dirty + no mouse
    // button held) so there's no per-frame disk churn while dragging a panel.
    if (ImGuiContext* g = ImGui::GetCurrentContext()) {
        if (g->SettingsDirtyTimer > 0.0f && !ImGui::IsAnyMouseDown()) {
            if (const char* ini = ImGui::GetIO().IniFilename) {
                detail::createParentDirectoryIfNeeded(ini);
                ImGui::SaveIniSettingsToDisk(ini);
            }
            g->SettingsDirtyTimer = 0.0f;
        }
    }

    if (m_sceneCamera) {
        // Pick / camera / marquee must share ImGui's coordinate space (io.MousePos).
        // Under ViewportsEnable that is desktop-global via GetMainViewport()->Pos.
        // Do NOT use getMainWindowViewportRect(true,…): it adds ofGetWindowPosition(),
        // which can diverge from iv->Pos and shows up as a constant selection offset.
        // Also, ofxImGui's dockingViewport looks for the default "DockSpace" host, but
        // ofxKit uses "ofxkit.DockSpace" — so that path never sees our central node.
        //
        // Projection rect matches ofApp::draw()'s cam.begin() (full client). Hover is
        // gated to the passthru central hole so side panels don't steal navigation.
        const ImGuiViewport* iv = ImGui::GetMainViewport();
        const ofRectangle sceneRect = iv
            ? ofRectangle(iv->Pos.x, iv->Pos.y, iv->Size.x, iv->Size.y)
            : ofRectangle(0.f, 0.f,
                          static_cast<float>(ofGetWidth()),
                          static_cast<float>(ofGetHeight()));

        ofRectangle hoverRect = sceneRect;
        if (m_editMode && iv
            && m_mainViewCentralW > 1.f && m_mainViewCentralH > 1.f) {
            hoverRect = ofRectangle(
                iv->Pos.x + m_mainViewCentralX,
                iv->Pos.y + m_mainViewCentralY,
                m_mainViewCentralW,
                m_mainViewCentralH);
        }

        m_sceneViewport.update(*m_sceneCamera, hoverRect);
        initSceneCameraFraming(sceneRect);

        const bool hovered = m_sceneViewport.isHovered() && !isGizmoActive();

        // Selection (plain left-drag = marquee / click-pick) takes the left
        // button; the camera owns Alt+left (orbit), middle (pan), right (dolly),
        // scroll (zoom), plus plain-left while the Camera tool or Spacebar is held.
        handleSceneSelectionInput(sceneRect, hovered);
        handleSceneCameraInput(sceneRect, hovered);

        if (m_view3dMarqueeActive) {
            // Marquee is tracked in ImGui desktop space; OF draws window-local.
            const ImVec2 vpOrigin = iv ? iv->Pos : ImVec2(0.f, 0.f);
            const glm::vec2 a = m_view3dMarqueeStart - glm::vec2(vpOrigin.x, vpOrigin.y);
            const glm::vec2 b = m_view3dMarqueeCur   - glm::vec2(vpOrigin.x, vpOrigin.y);
            const float x = std::min(a.x, b.x), y = std::min(a.y, b.y);
            const float w = std::abs(b.x - a.x), h = std::abs(b.y - a.y);
            ofPushStyle();
            ofFill();
            ofSetColor(80, 170, 255, 40);
            ofDrawRectangle(x, y, w, h);
            ofNoFill();
            ofSetLineWidth(1.f);
            ofSetColor(120, 200, 255, 200);
            ofDrawRectangle(x, y, w, h);
            ofPopStyle();
        }
    }
}

void Runtime::renderEditMenu()
{
    if (!ImGui::BeginMenu("Edit"))
        return;

    const bool typing = ImGui::GetIO().WantTextInput;

    if (!m_undo.canUndo()) ImGui::BeginDisabled();
    std::string undoLabel = "Undo";
    if (!m_undo.undoLabel().empty()) undoLabel += " " + m_undo.undoLabel();
    if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl/Cmd+Z", false, !typing) && !typing)
        m_undo.undo();
    if (!m_undo.canUndo()) ImGui::EndDisabled();

    if (!m_undo.canRedo()) ImGui::BeginDisabled();
    std::string redoLabel = "Redo";
    if (!m_undo.redoLabel().empty()) redoLabel += " " + m_undo.redoLabel();
#ifdef TARGET_OSX
    const char* redoAccel = "Cmd+Shift+Z";
#else
    const char* redoAccel = "Ctrl+Y";
#endif
    if (ImGui::MenuItem(redoLabel.c_str(), redoAccel, false, !typing) && !typing)
        m_undo.redo();
    if (!m_undo.canRedo()) ImGui::EndDisabled();

    if (!m_editMenuExtras.empty()) {
        ImGui::Separator();
        for (const auto& callback : m_editMenuExtras)
            if (callback) callback();
    }

    if (m_editMode && m_sceneEditorFeaturesEnabled) {
        ImGui::Separator();

    if (ImGui::MenuItem("Translate", "W", m_gizmoOp == GizmoOperation::Translate))
        m_gizmoOp = GizmoOperation::Translate;
    if (ImGui::MenuItem("Rotate", "E", m_gizmoOp == GizmoOperation::Rotate))
        m_gizmoOp = GizmoOperation::Rotate;
    if (ImGui::MenuItem("Scale", "R", m_gizmoOp == GizmoOperation::Scale))
        m_gizmoOp = GizmoOperation::Scale;
    if (ImGui::MenuItem("Universal", nullptr, m_gizmoOp == GizmoOperation::Universal))
        m_gizmoOp = GizmoOperation::Universal;

    ImGui::Separator();

    if (ImGui::MenuItem("World Space", nullptr, m_gizmoMode == GizmoMode::World))
        m_gizmoMode = GizmoMode::World;
    if (ImGui::MenuItem("Local Space", nullptr, m_gizmoMode == GizmoMode::Local))
        m_gizmoMode = GizmoMode::Local;

    ImGui::Separator();

    if (ImGui::MenuItem("Toggle World / Local", "X"))
        m_gizmoMode = (m_gizmoMode == GizmoMode::World) ? GizmoMode::Local
                                                          : GizmoMode::World;
    }

    ImGui::EndMenu();
}

void Runtime::renderMainMenuBar()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5, 8));
    if (ImGui::BeginMainMenuBar()) {
        ImGui::PopStyleVar();

        if (ImGui::BeginMenu(m_appName.c_str())) {
            if (m_editMode) {
                if (ImGui::MenuItem("Hide Edit Mode", "Ctrl/Cmd+E")) {
                    setEditMode(false);
                }
            } else {
                if (ImGui::MenuItem("Show Edit Mode", "Ctrl/Cmd+E")) {
                    setEditMode(true);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Preferences...")) {
                setWindowVisible("Preferences", true);
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Theme")) {
                // Quick-pick subset of ImTheme built-ins. The full selector
                // (all 17 built-ins + addon-registered customs) lives in
                // Preferences > Appearance via ImTheme::ShowSelector.
                struct QuickPick { ImTheme::Theme_ id; const char* label; };
                static constexpr QuickPick picks[] = {
                    {ImTheme::Theme_DarculaDarker,   "Darcula Darker"},
                    {ImTheme::Theme_Darcula,         "Darcula"},
                    {ImTheme::Theme_ImGuiColorsDark, "ImGui Dark"},
                    {ImTheme::Theme_MaterialFlat,    "Material Flat"},
                    {ImTheme::Theme_LightRounded,    "Light Rounded"},
                    {ImTheme::Theme_ImGuiColorsLight,"ImGui Light"},
                };
                for (const auto& p : picks) {
                    const char* id = ImTheme::Name(p.id);
                    if (ImGui::MenuItem(p.label, nullptr, m_themeId == id))
                        setTheme(id);
                }
                ImGui::Separator();
                ImGui::MenuItem("More themes in Preferences \xe2\x80\xa6", nullptr, false, false);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("UI Scale")) {
                float scale = m_uiScale;
                if (ImGui::SliderFloat("##scale", &scale, 0.5f, 3.0f, "%.2f x")) {
                    setUIScale(scale);
                }
                ImGui::Separator();
                struct {
                    const char* label;
                    float       value;
                } presets[] = {
                    {"1.0x  (native)", 1.0f},
                    {"1.25x (mid HiDPI)", 1.25f},
                    {"1.5x  (HiDPI)", 1.5f},
                    {"2.0x  (4K)", 2.0f},
                    {"2.5x  (4K large)", 2.5f},
                };
                for (auto& p : presets) {
                    bool sel = std::fabs(m_uiScale - p.value) < 0.01f;
                    if (ImGui::MenuItem(p.label, nullptr, sel))
                        setUIScale(p.value);
                }
                ImGui::Separator();
                float       autoScale = detectUIScale();
                std::string autoLabel =
                    "Auto-detect (" + ofToString(autoScale, 2) + "x)";
                if (ImGui::MenuItem(autoLabel.c_str()))
                    setUIScale(autoScale);
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) {
                ofExit();
            }
            ImGui::EndMenu();
        }

        renderBuiltInFileMenu();

        for (auto& [groupName, cb] : m_menuGroups) {
            if (ImGui::BeginMenu(groupName.c_str())) {
                ImGui::PushID(groupName.c_str());
                cb();
                ImGui::PopID();
                ImGui::EndMenu();
            }
        }

        for (size_t i = 0; i < m_menuBarRawCallbacks.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            m_menuBarRawCallbacks[i]();
            ImGui::PopID();
        }

        // Main-scene 2D view menu/toolbar (zoom controls, overlay toggles, …).
        if (m_mainView2D && m_mainView2D->menuBarDraw) {
            ImGui::PushID("ofkitty.mainview2d.menubar");
            m_mainView2D->menuBarDraw();
            ImGui::PopID();
        }

        renderEditMenu();

        if (ImGui::BeginMenu("View")) {
            if (ImGui::BeginMenu("Windows")) {
                for (auto& window : m_windows) {
                    if (window.menuGroup == "View") {
                        bool prev = window.visible;
                        ImGui::MenuItem(window.name.c_str(), nullptr, &window.visible);
                        if (window.visible != prev)
                            saveAppPrefs();
                    }
                }
                ImGui::EndMenu();
            }
            drawWorkspaceMenu();
            if (s_viewMenuExtra) {
                ImGui::PushID("ofkitty.viewMenuExtra");
                s_viewMenuExtra();
                ImGui::PopID();
            }
            if (m_mainView2D) {
                ImGui::Separator();
                if (ImGui::MenuItem("Fit to Window"))
                    m_mainView2D->view2D.fitToCanvas();
            }
            if (m_editMode && m_sceneEditorFeaturesEnabled) {
                ImGui::Separator();
                if (ImGui::MenuItem("New Scene View")) {
                    addViewportWindow();
                }
                ImGui::Separator();
                ImGui::MenuItem("Rulers", "F2", &m_showRulers);
                ImGui::Separator();
                if (ImGui::MenuItem("Reset Layout")) {
                    m_defaultLayoutBuilt = false;
                    m_layoutResetPending = true;
                }
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    } else {
        ImGui::PopStyleVar();
    }
}

Runtime::RuntimeWindow* Runtime::registerWindow(RuntimeWindow window)
{
    if (window.name.empty()) {
        ofLogWarning("ofxKit") << "Cannot register a window with no name.";
        return nullptr;
    }
    if (window.id.empty())
        window.id =
            "ofxkit.window." + detail::makeImGuiIdFromLabel(window.name);

    for (auto& existing : m_windows) {
        if (existing.id == window.id) {
            ofLogWarning("ofxKit") << "Window id '" << window.id << "' is already registered.";
            return &existing;
        }
    }

    if (auto* existing = findWindow(window.name)) {
        ofLogWarning("ofxKit") << "Window '" << window.name << "' is already registered.";
        return existing;
    }

    auto it = m_savedWindowVisibility.find(window.id);
    if (it == m_savedWindowVisibility.end())
        it = m_savedWindowVisibility.find(window.name);
    if (it != m_savedWindowVisibility.end())
        window.visible = it->second;

    m_windows.push_back(std::move(window));
    return &m_windows.back();
}

Runtime::RuntimeWindow* Runtime::findWindow(const std::string& name)
{
    for (auto& window : m_windows) {
        if (window.name == name)
            return &window;
    }
    return nullptr;
}

const Runtime::RuntimeWindow* Runtime::findWindow(const std::string& name) const
{
    for (const auto& window : m_windows) {
        if (window.name == name)
            return &window;
    }
    return nullptr;
}

bool Runtime::setWindowVisible(const std::string& name, bool visible)
{
    if (auto* window = findWindow(name)) {
        window->visible = visible;
        return true;
    }
    return false;
}

void Runtime::addDefaultLayoutLeftDockTop(std::string imguiWindowTitle)
{
    if (imguiWindowTitle.empty())
        return;
    for (const auto& existing : m_defaultLayoutExtraLeftTopDocks) {
        if (existing == imguiWindowTitle)
            return;
    }
    m_defaultLayoutExtraLeftTopDocks.push_back(std::move(imguiWindowTitle));
}

void Runtime::addDefaultLayoutLeftDock(std::string imguiWindowTitle)
{
    if (imguiWindowTitle.empty())
        return;
    for (const auto& existing : m_defaultLayoutExtraLeftDocks) {
        if (existing == imguiWindowTitle)
            return;
    }
    m_defaultLayoutExtraLeftDocks.push_back(std::move(imguiWindowTitle));
}

void Runtime::addDefaultLayoutRightDock(std::string imguiWindowTitle)
{
    if (imguiWindowTitle.empty())
        return;
    for (const auto& existing : m_defaultLayoutExtraRightDocks) {
        if (existing == imguiWindowTitle)
            return;
    }
    m_defaultLayoutExtraRightDocks.push_back(std::move(imguiWindowTitle));
}

void Runtime::addDefaultLayoutCenterDock(std::string imguiWindowTitle)
{
    if (imguiWindowTitle.empty())
        return;
    for (const auto& existing : m_defaultLayoutExtraCenterDocks) {
        if (existing == imguiWindowTitle)
            return;
    }
    m_defaultLayoutExtraCenterDocks.push_back(std::move(imguiWindowTitle));
}

void Runtime::addDefaultLayoutBottomDock(std::string imguiWindowTitle)
{
    if (imguiWindowTitle.empty())
        return;
    for (const auto& existing : m_defaultLayoutExtraBottomDocks) {
        if (existing == imguiWindowTitle)
            return;
    }
    m_defaultLayoutExtraBottomDocks.push_back(std::move(imguiWindowTitle));
}

void Runtime::addMenuBarGroup(const std::string& groupName, MenuBarCallback cb)
{
    for (auto& [name, existing] : m_menuGroups) {
        if (name == groupName) {
            ofLogWarning("ofxKit") << "Menu group '" << groupName << "' is already registered.";
            return;
        }
    }
    m_menuGroups.emplace_back(groupName, std::move(cb));
}

void Runtime::addPostSetupHook(PostSetupHook hook)
{
    m_postSetupHooks.push_back(std::move(hook));
}

// ============================================================================
// Notification popup
// ============================================================================

void Runtime::notify(const std::string& message, const std::string& title)
{
    m_notifyMessage = message;
    m_notifyTitle   = title + "###ofxkit.notify";
    m_notifyPending = true;
}

void Runtime::confirm(const std::string& message,
                      const std::string& title,
                      std::function<void()> onConfirm,
                      std::function<void()> onCancel,
                      const std::string& confirmLabel,
                      const std::string& cancelLabel)
{
    m_confirmMessage   = message;
    m_confirmTitle     = title + "###ofxkit.confirm";
    m_confirmLabel     = confirmLabel.empty() ? "OK" : confirmLabel;
    m_secondaryLabel.clear();
    m_cancelLabel      = cancelLabel.empty() ? "Cancel" : cancelLabel;
    m_onConfirm        = std::move(onConfirm);
    m_onSecondary      = nullptr;
    m_onCancel         = std::move(onCancel);
    m_confirmThreeWay  = false;
    m_confirmPending   = true;
}

void Runtime::confirmThree(const std::string& message,
                           const std::string& title,
                           std::function<void()> onPrimary,
                           std::function<void()> onSecondary,
                           std::function<void()> onCancel,
                           const std::string& primaryLabel,
                           const std::string& secondaryLabel,
                           const std::string& cancelLabel)
{
    m_confirmMessage   = message;
    m_confirmTitle     = title + "###ofxkit.confirm";
    m_confirmLabel     = primaryLabel.empty() ? "Save" : primaryLabel;
    m_secondaryLabel   = secondaryLabel.empty() ? "Don't Save" : secondaryLabel;
    m_cancelLabel      = cancelLabel.empty() ? "Cancel" : cancelLabel;
    m_onConfirm        = std::move(onPrimary);
    m_onSecondary      = std::move(onSecondary);
    m_onCancel         = std::move(onCancel);
    m_confirmThreeWay  = true;
    m_confirmPending   = true;
}

void Runtime::drawNotifyPopup()
{
    if (m_notifyPending) {
        ImGui::OpenPopup("###ofxkit.notify");
        m_notifyPending = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(m_notifyTitle.c_str(), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(m_notifyMessage.c_str());
        ImGui::Spacing();
        const float btnW = std::max(120.f, ImGui::CalcTextSize(m_notifyMessage.c_str()).x * 0.5f);
        ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - btnW) * 0.5f);
        if (ImGui::Button("OK", {btnW, 0}))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Runtime::drawConfirmPopup()
{
    if (m_confirmPending) {
        ImGui::OpenPopup("###ofxkit.confirm");
        m_confirmPending = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(m_confirmTitle.c_str(), nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::TextUnformatted(m_confirmMessage.c_str());
    ImGui::Spacing();

    const float btnW = std::max(100.f,
        std::max({ImGui::CalcTextSize(m_confirmLabel.c_str()).x,
                  ImGui::CalcTextSize(m_secondaryLabel.c_str()).x,
                  ImGui::CalcTextSize(m_cancelLabel.c_str()).x}) + 24.f);
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int nButtons = m_confirmThreeWay ? 3 : 2;
    const float totalW = btnW * static_cast<float>(nButtons)
        + spacing * static_cast<float>(nButtons - 1);
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - totalW) * 0.5f);

    enum class Choice { None, Primary, Secondary, Cancel };
    Choice choice = Choice::None;
    if (ImGui::Button(m_confirmLabel.c_str(), {btnW, 0}))
        choice = Choice::Primary;
    ImGui::SameLine();
    if (m_confirmThreeWay) {
        if (ImGui::Button(m_secondaryLabel.c_str(), {btnW, 0}))
            choice = Choice::Secondary;
        ImGui::SameLine();
    }
    if (ImGui::Button(m_cancelLabel.c_str(), {btnW, 0}))
        choice = Choice::Cancel;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        choice = Choice::Cancel;

    if (choice != Choice::None)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();

    if (choice != Choice::None) {
        std::function<void()> cb;
        if (choice == Choice::Primary)
            cb = std::move(m_onConfirm);
        else if (choice == Choice::Secondary)
            cb = std::move(m_onSecondary);
        else
            cb = std::move(m_onCancel);
        m_onConfirm   = nullptr;
        m_onSecondary = nullptr;
        m_onCancel    = nullptr;
        m_confirmThreeWay = false;
        if (cb) cb();
    }
}

void Runtime::addMenuBarRawCallback(MenuBarCallback cb)
{
    m_menuBarRawCallbacks.push_back(std::move(cb));
}

void Runtime::addEditMenuExtra(MenuBarCallback cb)
{
    m_editMenuExtras.push_back(std::move(cb));
}

void Runtime::addFileMenuExtra(MenuBarCallback cb)
{
    m_fileMenuExtras.push_back(std::move(cb));
}

void Runtime::setViewMenuExtra(MenuBarCallback cb)
{
    s_viewMenuExtra = std::move(cb);
}

void Runtime::setImGuiIniPath(std::string path)
{
    m_imguiIniPath = std::move(path);
    if (ImGui::GetCurrentContext()) {
        if (!m_imguiIniPath.empty())
            detail::createParentDirectoryIfNeeded(m_imguiIniPath);
        ImGui::GetIO().IniFilename =
            m_imguiIniPath.empty() ? nullptr : m_imguiIniPath.c_str();
        if (!m_imguiIniPath.empty()
            && of::filesystem::exists(of::filesystem::path(m_imguiIniPath))) {
            ImGui::LoadIniSettingsFromDisk(m_imguiIniPath.c_str());
        }
    }
}

void Runtime::setDataSubdir(const std::string& subdir)
{
    m_dataSubdir = subdir;
    while (!m_dataSubdir.empty()
           && (m_dataSubdir.front() == '/' || m_dataSubdir.front() == '\\'))
        m_dataSubdir.erase(0, 1);
    while (!m_dataSubdir.empty()
           && (m_dataSubdir.back() == '/' || m_dataSubdir.back() == '\\'))
        m_dataSubdir.pop_back();
}

std::string Runtime::dataPath(const std::string& filename) const
{
    if (m_dataSubdir.empty())
        return ofToDataPath(filename, true);
    return ofToDataPath(m_dataSubdir + "/" + filename, true);
}

std::string Runtime::normalizeDataPath(const std::string& path) const
{
    return ofkitty::normalizeDataPath(path);
}

std::string Runtime::resolveDataPath(const std::string& path) const
{
    return ofkitty::resolveDataPath(path);
}

bool Runtime::isUnderDataPath(const std::string& path) const
{
    return ofkitty::isUnderDataPath(path);
}

void Runtime::setAppName(std::string name)
{
    if (!name.empty())
        m_appName = std::move(name);
}

// ============================================================================
// MainView2D — pan/zoom for the OF main window (ofSpace)
// ============================================================================

Runtime::MainView2D* Runtime::setMainView2D(glm::vec2 contentSize, std::string contentUnit)
{
    if (m_mainView2D)
        unregisterMainViewListeners();

    m_mainView2D = std::make_unique<MainView2D>();
    m_mainView2D->view2D.contentSize = contentSize;
    m_mainView2D->contentUnit        = std::move(contentUnit);
    registerMainViewListeners();
    applyMainViewGridFromPrefs();
    return m_mainView2D.get();
}

void Runtime::clearMainView2D()
{
    if (!m_mainView2D) return;
    unregisterMainViewListeners();
    m_mainView2D.reset();
}

void Runtime::registerMainViewListeners()
{
    ofAddListener(ofEvents().draw, this, &Runtime::onMainViewPreDraw,
                  OF_EVENT_ORDER_BEFORE_APP);
}

void Runtime::unregisterMainViewListeners()
{
    ofRemoveListener(ofEvents().draw, this, &Runtime::onMainViewPreDraw,
                     OF_EVENT_ORDER_BEFORE_APP);
}

// Runs BEFORE ofApp::draw() — publish last-frame's stable canvas geometry so the
// app transform in draw() does not jump when edit-mode panels or chrome toggle.
void Runtime::onMainViewPreDraw(ofEventArgs&)
{
    if (!m_mainView2D) return;
    auto& v = m_mainView2D->view2D;

    if (m_stableCanvasW > 0.f && m_stableCanvasH > 0.f) {
        v.canvasOrigin = { m_stableCanvasX, m_stableCanvasY };
        v.canvasW      = m_stableCanvasW;
        v.canvasH      = m_stableCanvasH;
    } else {
        v.canvasOrigin = { 0.f, 0.f };
        v.canvasW      = static_cast<float>(ofGetWidth());
        v.canvasH      = static_cast<float>(ofGetHeight());
    }

    if (m_mainViewCentralW > 0.f && m_mainViewCentralH > 0.f) {
        v.interactionOrigin = { m_mainViewCentralX, m_mainViewCentralY };
        v.interactionW      = m_mainViewCentralW;
        v.interactionH      = m_mainViewCentralH;
    } else {
        v.interactionOrigin = v.canvasOrigin;
        v.interactionW      = v.canvasW;
        v.interactionH      = v.canvasH;
    }

    v.hovered = m_mainViewHovered;
    v.updateDerived();
}

// Resolve the passthru central-node bounds (what's left after docked side panels
// take their space) and cache them in window-relative pixels. Runs every frame
// regardless of whether a MainView2D is installed, so the scene-only export rect
// is correct for pure-3D apps too. Must be called inside the ImGui frame, after
// the dockspace for this frame has been submitted.
//
// With ViewportsEnable, iv->Pos is the window's desktop position; subtracting it
// converts desktop-global ImGui coords → window-relative OF draw() coords.
void Runtime::cacheCentralNodeRect()
{
    const ImGuiViewport* iv = ImGui::GetMainViewport();

    ImVec2 centralPos  = iv->WorkPos;   // fallback: full work area
    ImVec2 centralSize = iv->WorkSize;

    ImGuiID dockId = ImGui::GetID("ofxkit.DockSpace");
    if (ImGuiDockNode* cn = ImGui::DockBuilderGetCentralNode(dockId)) {
        // Only trust the central node when it has a sane positive size. A
        // degenerate node (e.g. from a corrupt/legacy imgui.ini) would otherwise
        // shrink the canvas hit-region and break hover-gated picking/pan.
        if (cn->Size.x > 1.f && cn->Size.y > 1.f) {
            centralPos  = cn->Pos;
            centralSize = cn->Size;
        }
    }

    m_mainViewCentralX = centralPos.x  - iv->Pos.x;
    m_mainViewCentralY = centralPos.y  - iv->Pos.y;
    m_mainViewCentralW = centralSize.x;
    m_mainViewCentralH = centralSize.y;
}

// Window-relative rect for MainView2D pan/zoom transform. Matches the dock host:
// below the main menu and above the status bar when chrome is visible; full
// viewport when chrome is hidden (setHideChrome). Must run inside the ImGui frame.
void Runtime::cacheStableMainViewCanvasRect()
{
    const ImGuiViewport* iv = ImGui::GetMainViewport();
    m_stableCanvasX = 0.f;
    m_stableCanvasW = iv->Size.x;

    if (m_hideChrome) {
        // No menu / status bar — grid and OF content fill the whole window.
        m_stableCanvasY = 0.f;
        m_stableCanvasH = std::max(1.f, iv->Size.y);
        return;
    }

    // Use WorkPos for the real menu height (BeginMainMenuBar may be taller than
    // the default GetFrameHeight via FramePadding). Status bar matches drawOverlay.
    const float statusH = ImGui::GetFrameHeight();
    m_stableCanvasY = iv->WorkPos.y - iv->Pos.y;
    m_stableCanvasH = std::max(1.f, iv->Size.y - m_stableCanvasY - statusH);
}

// Prune empty leaf dock nodes orphaned by interactive drags. ImGui's own
// DockContextPruneUnusedSettingsNodes() only removes *parent-less* empty roots
// (imgui.cpp), so an empty leaf that's a sibling in a split (e.g. a 228 px dead
// column between Scene and the viewport) survives every reload. We delete those
// here; DockBuilderRemoveNode() merges the surviving sibling up into the parent
// split, so neighbours reclaim the space. Must run inside the ImGui frame.
void Runtime::pruneOrphanDockNodes()
{
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g)
        return;
    // Don't fight a drag in progress — clean up once the button is released.
    if (ImGui::IsAnyMouseDown())
        return;

    // A node reserved by saved window settings belongs to a panel that is merely
    // hidden or not yet created this session (e.g. the editModeOnly Scene panel
    // before the first Tab). Its node must survive so the panel re-docks to its
    // old slot instead of floating free.
    auto reservedBySettings = [g](ImGuiID id) {
        for (ImGuiWindowSettings* ws = g->SettingsWindows.begin();
             ws != nullptr; ws = g->SettingsWindows.next_chunk(ws))
            if (ws->DockId == id)
                return true;
        return false;
    };

    ImGuiDockContext* dc = &g->DockContext;
    ImVector<ImGuiID> orphans;
    for (int n = 0; n < dc->Nodes.Data.Size; ++n) {
        auto* node = static_cast<ImGuiDockNode*>(dc->Nodes.Data[n].val_p);
        if (!node)                        continue;
        if (!node->IsLeafNode())          continue;  // splits are structural
        if (node->IsCentralNode())        continue;  // the OF scene renders here
        if (node->ParentNode == nullptr)  continue;  // never the root dockspace
        if (node->Windows.Size > 0)       continue;  // a live window is docked here
        if (reservedBySettings(node->ID)) continue;  // a hidden/lazy panel owns it
        orphans.push_back(node->ID);
    }

    for (ImGuiID id : orphans)
        ImGui::DockBuilderRemoveNode(id);

    if (!orphans.empty())
        ImGui::MarkIniSettingsDirty();   // persist the cleaned tree this frame
}

// Called from onDraw() inside the ImGui frame.
void Runtime::drawMainView2DOverlay()
{
    if (!m_mainView2D) return;

    const ImGuiViewport* iv = ImGui::GetMainViewport();

    // Central-node bounds were cached this frame by cacheCentralNodeRect().
    const ImVec2 centralPos(m_mainViewCentralX + iv->Pos.x,
                            m_mainViewCentralY + iv->Pos.y);
    const ImVec2 centralSize(m_mainViewCentralW, m_mainViewCentralH);
    const float cx = m_mainViewCentralX;
    const float cy = m_mainViewCentralY;
    const float cw = m_mainViewCentralW;
    const float ch = m_mainViewCentralH;

    // Update transform canvas (stable) and interaction rect (central passthru hole).
    // When rulers are on, inset like Viewport2D so strips sit beside content, not over it.
    auto& v = m_mainView2D->view2D;
    const float RS = m_mainView2D->showRulers
        ? std::round(20.f * uiScale() * appPrefs().rulerScale)
        : 0.f;

    if (RS > 0.f && cw > RS + 4.f && ch > RS + 4.f) {
        const float canvasX = cx + RS;
        const float canvasY = cy + RS;
        const float canvasW = cw - RS;
        const float canvasH = ch - RS;
        v.canvasOrigin = { canvasX, canvasY };
        v.canvasW      = canvasW;
        v.canvasH      = canvasH;
        v.interactionOrigin = v.canvasOrigin;
        v.interactionW      = canvasW;
        v.interactionH      = canvasH;
        // Persist for ofApp::draw via onMainViewPreDraw.
        m_stableCanvasX = canvasX;
        m_stableCanvasY = canvasY;
        m_stableCanvasW = canvasW;
        m_stableCanvasH = canvasH;
    } else if (m_stableCanvasW > 0.f && m_stableCanvasH > 0.f) {
        v.canvasOrigin = { m_stableCanvasX, m_stableCanvasY };
        v.canvasW      = m_stableCanvasW;
        v.canvasH      = m_stableCanvasH;
        v.interactionOrigin = { cx, cy };
        v.interactionW      = cw;
        v.interactionH      = ch;
    } else {
        v.canvasOrigin = { cx, cy };
        v.canvasW      = cw;
        v.canvasH      = ch;
        v.interactionOrigin = { cx, cy };
        v.interactionW      = cw;
        v.interactionH      = ch;
    }

    // Hover: pointer over the passthru central node. Any docked/floating ImGui
    // panel under the cursor (Preferences, Properties, …) blocks pan/zoom — only
    // the transparent main-view overlay is exempt so wheel zoom still works on the
    // canvas when no other panel is hovered.
    const ImGuiIO& io = ImGui::GetIO();
    const bool mouseInCentral =
        io.MousePos.x >= centralPos.x && io.MousePos.x < centralPos.x + centralSize.x &&
        io.MousePos.y >= centralPos.y && io.MousePos.y < centralPos.y + centralSize.y;
    // Top-level window id. NOTE: ImGui::GetID() seeds with the *current*
    // window's IDStack, but a top-level window's real id is ImHashStr(name) with
    // seed 0 (see Begin / FindWindowByName). Using GetID() here would never match
    // g->HoveredWindow->ID, so when an overlay window exists (overlayDraw set) the
    // pointer would be misread as "over a blocking panel" — killing pan/zoom.
    const ImGuiID overlayWinId = ImHashStr("##ofkitty_main_view2d_overlay");
    const bool imguiChromeBlocks =
        isImGuiBlockingMainViewCanvas(io, overlayWinId);
    bool imGuiPanelBlocksNav = false;
    if (ImGuiContext* g = ImGui::GetCurrentContext(); g && g->HoveredWindow != nullptr) {
        imGuiPanelBlocksNav = (g->HoveredWindow->ID != overlayWinId);
    } else if (!mouseInCentral) {
        imGuiPanelBlocksNav =
            io.WantCaptureMouse || ImGui::IsAnyItemActive()
            || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow);
    }
    // Keep pan/zoom/pick off while a docked/popup widget is active even if the
    // cursor drifts over the central overlay (stroke width slider, colour pickers).
    m_mainViewHovered = mouseInCentral && !imguiChromeBlocks && !imGuiPanelBlocksNav;
    v.hovered         = m_mainViewHovered;

    v.updateDerived();

    // Pan/zoom via ImGui IO (GuiEventHelper blocks OF mouse events when the overlay
    // window is hovered). Pivot is window-relative to match canvasOrigin.
    View2DNavOptions nav;
    nav.panOnMiddle = m_mainView2D->panOnMiddle;
    nav.panOnAltLMB = m_mainView2D->panOnAltLMB;
    nav.allowWheel = m_mainView2D->allowWheel;
    nav.allowDoubleClickFit = m_mainView2D->allowDoubleClickFit;
    // The overlay window captures the mouse when hovered (sets WantCaptureMouse),
    // so wheel zoom must rely on v.hovered, which already excludes real panels.
    nav.wheelIgnoresImGuiCapture = true;
    applyView2DImGuiNavigation(
        v, io,
        io.MousePos.x - iv->Pos.x,
        io.MousePos.y - iv->Pos.y,
        nav);

    // Built-in selection input (click / marquee) is handled inside the overlay
    // window below, where ImGui::IsWindowHovered() reliably reports whether the
    // cursor is over the canvas (and not over a docked panel). Relying on
    // v.hovered here is fragile once the overlay window always exists in edit
    // mode, so the marquee is only reset when the Select tool is unavailable.
    const bool selectToolAvailable =
        m_editMode
        && m_activeTool == "select"
        && m_mainView2D->builtinSelect2D
        && !m_mainView2D->overlayDraw
        && !io.KeyAlt;
    if (!selectToolAvailable)
        m_view2dMarqueeActive = false;

    // Direct Selection edits individual anchor points of the selected 2D shapes.
    const bool directSelectAvailable =
        m_editMode
        && directSelectToolActive()
        && m_mainView2D->builtinSelect2D
        && !m_mainView2D->overlayDraw
        && !io.KeyAlt;

    applyMainViewGridFromPrefs();
    const bool wantsGrid = m_mainView2D->grid.showGrid
        || m_mainView2D->grid.showMargins
        || !m_mainView2D->grid.guidesX.empty()
        || !m_mainView2D->grid.guidesY.empty();
    // Selection chrome (outline + handles + marquee) needs the overlay window even
    // when the app draws no grid/rulers/overlay of its own (e.g. example-empty).
    const bool wantsSelectionChrome =
        m_editMode && m_mainView2D->builtinSelect2D && !m_mainView2D->overlayDraw;
    if (!m_mainView2D->overlayDraw && !wantsGrid && !m_mainView2D->showRulers
        && !wantsSelectionChrome)
        return;

    // ---- Draw overlay -------------------------------------------------------
    // The overlay window covers only the central passthru node (not docked side
    // panels) so path editing on the main OF view works without blocking panel UI.
    // DrawList vertices are in desktop-global coords (ViewportsEnable). Callers
    // that draw to ImDrawList must add iv->Pos to window-relative screen coords
    // from toScreen() to convert to desktop-global. This offset is exposed via
    // MainView2D::imguiScreenOffset so overlayDraw callbacks can use it.
    m_mainView2D->imguiScreenOffset = { iv->Pos.x, iv->Pos.y };

    ImGui::SetNextWindowPos(centralPos);
    ImGui::SetNextWindowSize(centralSize);
    ImGui::SetNextWindowViewport(iv->ID);
    ImGui::SetNextWindowBgAlpha(0.f);
    // NoInputs is omitted so overlayDraw can host interactive widgets (path editor,
    // marquee selection, etc.) on the OF main view. NoDecoration keeps it chromeless.
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration
        | ImGuiWindowFlags_NoBringToFrontOnFocus
        | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoNav
        | ImGuiWindowFlags_NoMove;
    if (ImGui::Begin("##ofkitty_main_view2d_overlay", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Interactive transform handles for the current selection: drag the body
        // to move, drag a corner/edge to scale. Runs before click/marquee input so
        // grabbing a handle takes priority over (re)selection. Draws the selection
        // chrome too, so no separate outline pass is needed.
        bool handleActive = false;
        if (wantsSelectionChrome) {
            // Direct Selection edits anchor points; Select transforms the bbox.
            handleActive = directSelectToolActive()
                ? drawDirectSelectHandles2D(dl, v, iv->Pos)
                : drawSelectionHandles2D(dl, v, iv->Pos);
        }

        // Built-in selection input on the canvas. IsWindowHovered() is the
        // reliable "cursor is over the OF main view (and not a panel)" test: the
        // overlay window covers exactly the central passthru node, so a hovered
        // overlay means the canvas is hovered. A simple click selects the topmost
        // shape (Shift toggles); dragging from empty space rubber-bands a marquee.
        // Skipped while a handle is dragging so moving a shape doesn't re-pick it.
        if (selectToolAvailable && !handleActive) {
            const bool canvasHovered = ImGui::IsWindowHovered(
                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            const glm::vec2 c = v.toContent(io.MousePos.x - iv->Pos.x,
                                            io.MousePos.y - iv->Pos.y);
            const float tol = (v.zoom_ > 0.f) ? 4.f / v.zoom_ : 0.f;

            if (canvasHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                // Pressing empty space starts a marquee; pressing on a shape is
                // left for a click-release pick so a simple click still selects.
                if (ofkitty::pickEntity2D(registry(), c, tol) == entt::null) {
                    m_view2dMarqueeActive = true;
                    m_view2dMarqueeStart  = c;
                    m_view2dMarqueeCur    = c;
                }
            }
            if (m_view2dMarqueeActive && ImGui::IsMouseDown(ImGuiMouseButton_Left))
                m_view2dMarqueeCur = c;

            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                if (m_view2dMarqueeActive) {
                    const glm::vec2 a = m_view2dMarqueeStart;
                    const glm::vec2 b = m_view2dMarqueeCur;
                    const ofRectangle marquee(std::min(a.x, b.x), std::min(a.y, b.y),
                                              std::abs(b.x - a.x), std::abs(b.y - a.y));
                    const float minContent = 3.f / (v.zoom_ > 0.f ? v.zoom_ : 1.f);
                    if (marquee.width > minContent || marquee.height > minContent)
                        selectInRect2D(marquee, io.KeyShift);
                    else if (!io.KeyShift)
                        clearSelection();   // click on empty space clears
                    m_view2dMarqueeActive = false;
                } else if (canvasHovered && detail::isClickWithoutDrag()) {
                    pickAtScreen2D(c, tol, io.KeyShift);  // click a shape selects it
                }
            }
        }

        // Direct Selection: when no anchor point was grabbed, a click on a shape
        // body selects it (so its points appear); a click on empty space clears.
        if (directSelectAvailable && !handleActive) {
            const bool canvasHovered = ImGui::IsWindowHovered(
                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            const glm::vec2 c = v.toContent(io.MousePos.x - iv->Pos.x,
                                            io.MousePos.y - iv->Pos.y);
            const float tol = (v.zoom_ > 0.f) ? 4.f / v.zoom_ : 0.f;
            if (canvasHovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left)
                && detail::isClickWithoutDrag()) {
                const entt::entity hit = ofkitty::pickEntity2D(registry(), c, tol);
                clearSubSelection();
                if (hit != entt::null)
                    select(hit);
            }
        }

        // Optional input-gating diagnostics (setDebugMainView2D(true)).
        if (m_debugMainView2D) {
            const bool winHov = ImGui::IsWindowHovered(
                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            const glm::vec2 cc = v.toContent(io.MousePos.x - iv->Pos.x,
                                             io.MousePos.y - iv->Pos.y);
            const float dtol = (v.zoom_ > 0.f) ? 4.f / v.zoom_ : 0.f;
            const entt::entity under = ofkitty::pickEntity2D(registry(), cc, dtol);
            int selCount = 0;
            for (auto [e, s] : registry().view<ecs::selectable_component>().each())
                if (s.selected) ++selCount;
            const char* hovName = "(null)";
            if (ImGuiContext* g = ImGui::GetCurrentContext(); g && g->HoveredWindow)
                hovName = g->HoveredWindow->Name;

            char buf[512];
            std::snprintf(buf, sizeof(buf),
                "MainView2D debug\n"
                "tool=%s editMode=%d builtinSel=%d\n"
                "v.hovered=%d IsWindowHovered=%d mouseInCentral=%d\n"
                "canvas origin=(%.0f,%.0f) size=(%.0f,%.0f)\n"
                "interaction pos=(%.0f,%.0f) size=(%.0f,%.0f)\n"
                "mouse desktop=(%.0f,%.0f) content=(%.1f,%.1f)\n"
                "HoveredWindow=%s\n"
                "pickUnderCursor=%d selectedCount=%d marquee=%d",
                m_activeTool.c_str(), (int)m_editMode, (int)m_mainView2D->builtinSelect2D,
                (int)v.hovered, (int)winHov, (int)mouseInCentral,
                v.canvasOrigin.x, v.canvasOrigin.y, v.canvasW, v.canvasH,
                centralPos.x, centralPos.y, centralSize.x, centralSize.y,
                io.MousePos.x, io.MousePos.y, cc.x, cc.y,
                hovName,
                (under == entt::null ? -1 : (int)static_cast<std::uint32_t>(under)),
                selCount, (int)m_view2dMarqueeActive);

            const ImVec2 p0(centralPos.x + 8.f, centralPos.y + 8.f);
            const ImVec2 sz = ImGui::CalcTextSize(buf);
            dl->AddRectFilled(ImVec2(p0.x - 4.f, p0.y - 4.f),
                              ImVec2(p0.x + sz.x + 4.f, p0.y + sz.y + 4.f),
                              IM_COL32(0, 0, 0, 180));
            dl->AddText(p0, IM_COL32(120, 255, 160, 255), buf);
        }

        // Grid / margins / snap guides under the app overlay. DrawList coords
        // are desktop-global, so shift window-relative ox/oy by iv->Pos.
        if (wantsGrid) {
            m_mainView2D->grid.draw(
                dl,
                v.contentSize.x, v.contentSize.y,
                v.ox + iv->Pos.x, v.oy + iv->Pos.y, v.zoom_,
                centralPos.x, centralPos.y, cw, ch);
        }

        if (m_mainView2D->overlayDraw)
            m_mainView2D->overlayDraw(*m_mainView2D);

        // Active marquee rubber-band (selection chrome is drawn by the handles).
        if (wantsSelectionChrome)
            drawSelectionOverlay2D(dl, v, iv->Pos);

        // Rulers along the central-node edges, strips reserved via canvas inset above.
        // Use the overlay window draw list (not ForegroundDrawList) so rulers stay
        // inside the central docking node and do not paint over side panels.
        if (m_mainView2D->showRulers && v.zoom_ > 0.f) {
            const ImVec2 contentTL(
                v.ox - v.canvasOrigin.x,
                v.oy - v.canvasOrigin.y);
            drawRulersInRegion(
                dl,
                centralPos,
                centralSize,
                io.MousePos,
                v.zoom_,
                m_mainView2D->contentUnit.c_str(),
                uiScale(),
                appPrefs().rulerScale,
                m_mainView2D->guides,
                contentTL);
        }
    }
    ImGui::End();
}

bool Runtime::drawSelectionHandles2D(ImDrawList* dl, const View2DState& v, const ImVec2& off)
{
    if (v.zoom_ <= 0.f)
        return false;

    // The handle works in content/world units; toScreen/toCanvas map to and from
    // desktop-global screen pixels (off = iv->Pos under multi-viewport ImGui).
    const float ox   = v.ox + off.x;
    const float oy   = v.oy + off.y;
    const float zoom = v.zoom_;
    auto toScreen = [ox, oy, zoom](float cx, float cy) -> ImVec2 {
        return { ox + cx * zoom, oy + cy * zoom };
    };
    auto toCanvas = [ox, oy, zoom](float sx, float sy) -> ImVec2 {
        return { (sx - ox) / zoom, (sy - oy) / zoom };
    };

    bool anyDragging = false;

    for (auto [e, sel] : registry().view<ecs::selectable_component>().each()) {
        if (!sel.selected) continue;

        ofRectangle b;   // current world-space AABB (LocalTransform already applied)
        if (!ecs::Graphics2DRender::entityBounds2D(registry(), e, b))
            continue;

        ecs::Rect2D r { b.x, b.y, b.width, b.height };
        const ecs::Rect2D frameBounds = r;

        ecs::TransformHandle2D& h = m_view2dHandles[e];
        const bool wasDragging = h.isDragging();
        const ImGuiID overlayWinId = ImHashStr("##ofkitty_main_view2d_overlay");
        const bool interactHandles =
            !isImGuiBlockingMainViewCanvas(ImGui::GetIO(), overlayWinId);
        h.draw(dl, r, toScreen, toCanvas,
               IM_COL32(64, 200, 255, 220),
               m_prefs.handleRadiusPx,
               interactHandles);
        const bool nowDragging = h.isDragging();
        if (nowDragging)
            anyDragging = true;

        if (!wasDragging && nowDragging) {
            m_selHandleGesture.active      = true;
            m_selHandleGesture.entity      = e;
            m_selHandleGesture.startBounds = frameBounds;
            m_selHandleGesture.hadLt       = registry().all_of<ecs::LocalTransform>(e);
            m_selHandleGesture.startLt     = m_selHandleGesture.hadLt
                ? registry().get<ecs::LocalTransform>(e)
                : ecs::LocalTransform{};
        }

        if (nowDragging && m_selHandleGesture.active
            && m_selHandleGesture.entity == e
            && r != m_selHandleGesture.startBounds) {
            // Absolute sx/sy from drag-start (signed → reflection). Do not
            // multiply against the live positive AABB — that fights the flip.
            ecs::LocalTransform lt = m_selHandleGesture.startLt;
            const ecs::Rect2D& sb = m_selHandleGesture.startBounds;
            const float fx = (std::abs(sb.w) > 1e-6f) ? r.w / sb.w : 1.f;
            const float fy = (std::abs(sb.h) > 1e-6f) ? r.h / sb.h : 1.f;
            lt.position.x = r.x - fx * (sb.x - lt.position.x);
            lt.position.y = r.y - fy * (sb.y - lt.position.y);
            lt.scale.x    = m_selHandleGesture.startLt.scale.x * fx;
            lt.scale.y    = m_selHandleGesture.startLt.scale.y * fy;
            registry().emplace_or_replace<ecs::LocalTransform>(e, lt);
        } else if (!nowDragging && wasDragging
                   && m_selHandleGesture.entity == e) {
            m_selHandleGesture = {};
        }
    }

    if (!anyDragging && m_selHandleGesture.active)
        m_selHandleGesture = {};

    // Drop handle state for entities that are gone (or were deselected long ago).
    for (auto it = m_view2dHandles.begin(); it != m_view2dHandles.end(); ) {
        if (!registry().valid(it->first)) it = m_view2dHandles.erase(it);
        else ++it;
    }

    return anyDragging;
}

bool Runtime::drawDirectSelectHandles2D(ImDrawList* dl, const View2DState& v,
                                        const ImVec2& off)
{
    if (v.zoom_ <= 0.f)
        return false;

    const float ox = v.ox + off.x, oy = v.oy + off.y, zoom = v.zoom_;
    auto toScreen = [ox, oy, zoom](float cx, float cy) -> ImVec2 {
        return { ox + cx * zoom, oy + cy * zoom };
    };

    const ImVec2    mp = ImGui::GetMousePos();
    const glm::vec2 mc = v.toContent(mp.x - off.x, mp.y - off.y);
    const float     radiusPx = m_prefs.handleRadiusPx;
    const float     pickTol  = radiusPx / zoom;   // content units

    auto& reg = registry();

    // Draw an anchor handle at every editable point of each selected vertex-based
    // shape, and find the nearest point under the cursor.
    bool         anyPoints = false;
    entt::entity hoverEnt  = entt::null;
    int          hoverIdx  = -1;
    float        hoverDist = pickTol;

    for (auto [e, sc] : reg.view<ecs::selectable_component>().each()) {
        if (!sc.selected) continue;

        std::vector<glm::vec2> pts;
        if (!ecs::Graphics2DRender::entityPointsWorld2D(reg, e, pts))
            continue;
        anyPoints = true;

        ofRectangle b;   // faint outline for context
        if (ecs::Graphics2DRender::entityBounds2D(reg, e, b)) {
            dl->AddRect(toScreen(b.x, b.y),
                        toScreen(b.x + b.width, b.y + b.height),
                        IM_COL32(64, 200, 255, 70));
        }

        for (int i = 0; i < static_cast<int>(pts.size()); ++i) {
            const ImVec2 sp = toScreen(pts[i].x, pts[i].y);
            const bool   subbed = !m_subSel.empty()
                && m_subSel.entity == e
                && m_subSel.kind == SubElementKind::Vertex
                && m_subSel.primary == i;
            dl->AddCircleFilled(sp, radiusPx,
                                subbed ? IM_COL32(255, 210, 70, 255)
                                       : IM_COL32(255, 255, 255, 230));
            dl->AddCircle(sp, radiusPx, IM_COL32(40, 60, 90, 220), 0, 1.5f);

            const float d = glm::distance(mc, pts[i]);
            if (d < hoverDist) { hoverDist = d; hoverEnt = e; hoverIdx = i; }
        }
    }

    if (!anyPoints) {
        m_view2dPointDragging = false;
        return false;
    }

    const bool canvasHovered = ImGui::IsWindowHovered(
        ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (canvasHovered && hoverEnt != entt::null)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

    const bool wasDragging = m_view2dPointDragging;

    if (canvasHovered && hoverEnt != entt::null
        && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        selectSubElement(hoverEnt, SubElementKind::Vertex, hoverIdx, false);
        m_view2dPointDragging = true;
    }

    if (m_view2dPointDragging && ImGui::IsMouseDown(ImGuiMouseButton_Left)
        && !m_subSel.empty() && m_subSel.kind == SubElementKind::Vertex) {
        ecs::Graphics2DRender::setEntityPointWorld2D(
            reg, m_subSel.entity, m_subSel.primary, mc);
    }

    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        m_view2dPointDragging = false;

    // Report active across the whole press→release so a click on a point doesn't
    // fall through to the object-pick (which would clear the point sub-selection).
    return wasDragging || m_view2dPointDragging;
}

void Runtime::drawSelectionOverlay2D(ImDrawList* dl, const View2DState& v, const ImVec2& off)
{
    if (m_view2dMarqueeActive) {
        const glm::vec2 s = v.toScreen(m_view2dMarqueeStart.x, m_view2dMarqueeStart.y);
        const glm::vec2 e = v.toScreen(m_view2dMarqueeCur.x,   m_view2dMarqueeCur.y);
        const ImVec2 a(std::min(s.x, e.x) + off.x, std::min(s.y, e.y) + off.y);
        const ImVec2 c(std::max(s.x, e.x) + off.x, std::max(s.y, e.y) + off.y);
        dl->AddRectFilled(a, c, IM_COL32(60, 140, 240, 40));
        dl->AddRect(a, c, IM_COL32(60, 140, 240, 200));
    }
}

// ============================================================================
// Window / canvas export
// ============================================================================

void Runtime::registerExportListeners()
{
    ofAddListener(ofEvents().draw, this, &Runtime::onExportPreDraw,
                  OF_EVENT_ORDER_BEFORE_APP);
}

void Runtime::unregisterExportListeners()
{
    ofRemoveListener(ofEvents().draw, this, &Runtime::onExportPreDraw,
                     OF_EVENT_ORDER_BEFORE_APP);
}

ofRectangle Runtime::exportCaptureRect(bool includeChrome) const
{
    // Scene-only export grabs the passthru central node (where the OF scene
    // renders, panels excluded); chrome export grabs the whole window. The
    // central rect is cached every frame for both 2D and 3D apps, so this no
    // longer depends on a MainView2D being installed.
    if (includeChrome
        || m_mainViewCentralW <= 1.f
        || m_mainViewCentralH <= 1.f) {
        return ofRectangle(0.f, 0.f,
                           static_cast<float>(ofGetWidth()),
                           static_cast<float>(ofGetHeight()));
    }
    return ofRectangle(m_mainViewCentralX, m_mainViewCentralY,
                       m_mainViewCentralW, m_mainViewCentralH);
}

std::string Runtime::defaultExportFileName(const char* ext) const
{
    std::string base = m_appName.empty() ? "export" : m_appName;
    for (char& c : base) {
        if (c == ' ' || c == '/' || c == '\\')
            c = '_';
    }
    return base + ext;
}

void Runtime::exportWindow(ExportFormat fmt, const std::string& path)
{
    if (path.empty())
        return;

    PendingExport pending;
    pending.fmt           = fmt;
    pending.path          = path;
    pending.includeChrome = m_prefs.includeChromeInExports;
    // The save dialog is modal: on the frame it confirms, its dimming overlay was
    // still drawn this frame, so a same-frame grab captures a greyed-out window.
    // Defer a couple of frames (and wait out any open modal) before grabbing.
    pending.delayFrames   = 2;
    m_pendingExport       = pending;
}

void Runtime::onExportPreDraw(ofEventArgs&)
{
    if (!m_pendingExport || m_pendingExport->fmt != ExportFormat::Pdf || m_pdfExportActive)
        return;

#if defined(OF_CAIRO)
    const ofRectangle outRect(0.f, 0.f,
                              static_cast<float>(ofGetWidth()),
                              static_cast<float>(ofGetHeight()));
    ofBeginSaveScreenAsPDF(m_pendingExport->path, false, false, outRect);
    m_pdfExportActive = true;
#else
    notify("PDF export requires openFrameworks built with Cairo support.",
           "Export Error");
    m_pendingExport.reset();
#endif
}

void Runtime::finishPdfExport(const ImDrawData* drawData)
{
#if defined(OF_CAIRO)
    if (m_pendingExport && m_pendingExport->includeChrome && drawData)
        export_detail::replayImGuiDrawData(drawData);

    ofEndSaveScreenAsPDF();
    m_pdfExportActive = false;

    const std::string path = m_pendingExport ? m_pendingExport->path : std::string();
    m_pendingExport.reset();

    notify(path.empty() ? "PDF export failed." : ("Saved PDF:\n" + path),
           path.empty() ? "Export Error" : "Export PDF");
#else
    (void)drawData;
    m_pdfExportActive = false;
    m_pendingExport.reset();
#endif
}

void Runtime::processPendingExportAfterGui()
{
    if (!m_pendingExport)
        return;

    if (m_pendingExport->fmt == ExportFormat::Pdf)
        return; // handled in finishPdfExport
    if (m_pendingExport->fmt == ExportFormat::Ply
        || m_pendingExport->fmt == ExportFormat::Obj)
        return; // mesh export runs synchronously from the dialog callback

    // Wait out the file-dialog modal + its dimming overlay so the grab is clean.
    if (ImGui::GetTopMostPopupModal() != nullptr)
        return;
    if (m_pendingExport->delayFrames > 0) {
        --m_pendingExport->delayFrames;
        return;
    }

    const PendingExport job = *m_pendingExport;
    m_pendingExport.reset();

    const ofRectangle rect = exportCaptureRect(job.includeChrome);
    const int x = static_cast<int>(std::floor(rect.x));
    const int y = static_cast<int>(std::floor(rect.y));
    const int w = std::max(1, static_cast<int>(std::ceil(rect.width)));
    const int h = std::max(1, static_cast<int>(std::ceil(rect.height)));

    ofImage img;
    img.grabScreen(x, y, w, h);

    const bool ok = img.save(job.path);
    notify(ok ? ("Saved:\n" + job.path) : ("Could not save:\n" + job.path),
           ok ? "Export" : "Export Error");
}

bool Runtime::gatherSceneMesh(ofMesh& out, bool selectedOnly) const
{
    out.clear();
    out.setMode(OF_PRIMITIVE_TRIANGLES);

    auto appendEntity = [&out](const ecs::mesh_component& mc,
                               const glm::mat4& world) {
        const ofMesh& src = mc.m_mesh;
        const std::size_t n = src.getNumVertices();
        if (n == 0)
            return;

        const ImU32 base = static_cast<ImU32>(out.getNumVertices());
        const glm::mat3 nrm = glm::transpose(glm::inverse(glm::mat3(world)));

        for (std::size_t i = 0; i < n; ++i)
            out.addVertex(glm::vec3(world * glm::vec4(src.getVertex(i), 1.f)));

        if (src.getNumNormals() == n)
            for (std::size_t i = 0; i < n; ++i)
                out.addNormal(glm::normalize(nrm * src.getNormal(i)));
        if (src.getNumColors() == n)
            for (std::size_t i = 0; i < n; ++i)
                out.addColor(src.getColor(i));
        if (src.getNumTexCoords() == n)
            for (std::size_t i = 0; i < n; ++i)
                out.addTexCoord(src.getTexCoord(i));

        if (src.getNumIndices() > 0) {
            for (ofIndexType idx : src.getIndices())
                out.addIndex(base + idx);
        } else {
            for (std::size_t i = 0; i < n; ++i)
                out.addIndex(base + static_cast<ImU32>(i));
        }
    };

    const entt::registry& reg = registry();
    auto view = reg.view<const ecs::mesh_component>();
    for (auto e : view) {
        if (selectedOnly && e != m_selected)
            continue;
        if (!ecs::hasSpatialTransform(reg, e))
            continue;
        const auto& mc = view.get<const ecs::mesh_component>(e);
        appendEntity(mc, ecs::entityWorldMatrix(reg, e));
    }

    return out.getNumVertices() > 0;
}

bool Runtime::writeMeshObj(const ofMesh& mesh, const std::string& path)
{
    std::ostringstream os;
    os << "# Exported by ofxKit\n";

    const std::size_t nv = mesh.getNumVertices();
    const bool hasN = mesh.getNumNormals() == nv;
    for (std::size_t i = 0; i < nv; ++i) {
        const glm::vec3& v = mesh.getVertex(i);
        os << "v " << v.x << ' ' << v.y << ' ' << v.z << '\n';
    }
    if (hasN)
        for (std::size_t i = 0; i < nv; ++i) {
            const glm::vec3& n = mesh.getNormal(i);
            os << "vn " << n.x << ' ' << n.y << ' ' << n.z << '\n';
        }

    auto emitFace = [&](ImU32 a, ImU32 b, ImU32 c) {
        // OBJ indices are 1-based.
        if (hasN)
            os << "f " << a + 1 << "//" << a + 1 << ' '
               << b + 1 << "//" << b + 1 << ' '
               << c + 1 << "//" << c + 1 << '\n';
        else
            os << "f " << a + 1 << ' ' << b + 1 << ' ' << c + 1 << '\n';
    };

    if (mesh.getNumIndices() >= 3) {
        const auto& idx = mesh.getIndices();
        for (std::size_t i = 0; i + 2 < idx.size(); i += 3)
            emitFace(idx[i], idx[i + 1], idx[i + 2]);
    } else {
        for (std::size_t i = 0; i + 2 < nv; i += 3)
            emitFace(static_cast<ImU32>(i),
                     static_cast<ImU32>(i + 1),
                     static_cast<ImU32>(i + 2));
    }

    ofBuffer buf;
    buf.set(os.str());
    return ofBufferToFile(path, buf, false);
}

void Runtime::exportMesh(ExportFormat fmt, const std::string& path, bool selectedOnly)
{
    if (path.empty())
        return;

    ofMesh merged;
    if (!gatherSceneMesh(merged, selectedOnly)) {
        notify(selectedOnly
                   ? "No mesh geometry in the current selection to export."
                   : "No mesh geometry in the scene to export.",
               "Export");
        return;
    }

    bool ok = false;
    if (fmt == ExportFormat::Obj)
        ok = writeMeshObj(merged, path);
    else
        merged.save(path), ok = of::filesystem::exists(of::filesystem::path(path));

    notify(ok ? ("Saved geometry (" + std::to_string(merged.getNumVertices())
                 + " verts):\n" + path)
              : ("Could not save:\n" + path),
           ok ? "Export" : "Export Error");
}

void Runtime::renderBuiltInFileMenu()
{
    if (!ImGui::BeginMenu("File"))
        return;

    if (!m_fileMenuExtras.empty()) {
        for (const auto& callback : m_fileMenuExtras)
            callback();
        ImGui::Separator();
    }

    if (ImGui::BeginMenu("Export")) {
        // Per-export capture scope toggle (mirrors Preferences > Appearance).
        // Off = scene/central canvas only; On = full window incl. UI panels.
        if (ImGui::Checkbox("Include UI / chrome", &m_prefs.includeChromeInExports))
            saveAppPrefs();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(
                "Off: PNG/JPG grab the scene (central canvas); PDF is the OF scene only.\n"
                "On: capture the full window including ImGui panels.");

        ImGui::SeparatorText("Image / document");
        if (ImGui::MenuItem("PNG...")) {
            saveFileDialog(
                "ofxkit.export.png", "Export PNG", ".png",
                defaultExportFileName(".png"),
                [this](const std::string& path) { exportWindow(ExportFormat::Png, path); });
        }
        if (ImGui::MenuItem("JPG...")) {
            saveFileDialog(
                "ofxkit.export.jpg", "Export JPG", ".jpg",
                defaultExportFileName(".jpg"),
                [this](const std::string& path) { exportWindow(ExportFormat::Jpg, path); });
        }
        if (ImGui::MenuItem("PDF...")) {
            saveFileDialog(
                "ofxkit.export.pdf", "Export PDF", ".pdf",
                defaultExportFileName(".pdf"),
                [this](const std::string& path) { exportWindow(ExportFormat::Pdf, path); });
        }

        ImGui::SeparatorText("3D geometry");
        const bool hasSel = m_selected != entt::null && registry().valid(m_selected);
        if (ImGui::MenuItem("Scene as PLY...")) {
            saveFileDialog(
                "ofxkit.export.ply", "Export PLY", ".ply",
                defaultExportFileName(".ply"),
                [this](const std::string& path) { exportMesh(ExportFormat::Ply, path, false); });
        }
        if (ImGui::MenuItem("Scene as OBJ...")) {
            saveFileDialog(
                "ofxkit.export.obj", "Export OBJ", ".obj",
                defaultExportFileName(".obj"),
                [this](const std::string& path) { exportMesh(ExportFormat::Obj, path, false); });
        }
        if (ImGui::MenuItem("Selected as PLY...", nullptr, false, hasSel)) {
            saveFileDialog(
                "ofxkit.export.ply.sel", "Export Selected PLY", ".ply",
                defaultExportFileName(".ply"),
                [this](const std::string& path) { exportMesh(ExportFormat::Ply, path, true); });
        }
        ImGui::EndMenu();
    }

    ImGui::EndMenu();
}

} // namespace ofkitty
