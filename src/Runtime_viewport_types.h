#pragma once

#include "ofMain.h"
#include "View2DState.h"
#include "ImGridGuides.h"
#include "RulerUtil.h"   // ofkitty::GuideSet (used as GuideSet* below)

#include "imgui.h"

#include <functional>
#include <string>

namespace ofkitty {

// Self-contained state for one secondary viewport panel.
// The Runtime owns the lifetime; addViewportWindow() / addViewportWindow2D()
// return a raw pointer so you can configure the instance before the first frame.
// Implementation: Runtime_tools.cpp
struct ViewportInstance {

    // ---- Mode -----------------------------------------------------------
    enum class Mode { Orbit3D, Ortho2D };
    Mode mode = Mode::Orbit3D;

    // ---- Shared ---------------------------------------------------------
    std::string title        = "Scene View";
    bool        showRulers   = false;
    bool        editModeOnly = true;  // set false before addViewportWindow[2D]()

    // ---- Orbit3D (Mode::Orbit3D only) -----------------------------------
    float       azimuth   = 30.f;
    float       elevation = 20.f;
    float       distance  = 500.f;
    glm::vec3   target    = {0.f, 0.f, 0.f};
    bool        showGizmo = true;

    // ---- Ortho2D (Mode::Ortho2D only) -----------------------------------
    // Pan/zoom state and coordinate math — also usable standalone (ofSpace).
    // Access via vp->view2D.contentSize, vp->view2D.pan, vp->view2D.zoom.
    View2DState view2D;

    std::string contentUnit = "px";    // shown on ruler tick labels

    // Optional guide set — pass a pointer so the ruler strip creates and
    // moves draggable guides.  nullptr = no guides.
    GuideSet*      guides     = nullptr;

    // Optional grid/margin/snap-guide overlay (ImDrawList, drawn every frame).
    // Set to a local ImGridGuides instance; nullptr = no grid overlay.
    ImGridGuides*  gridGuides = nullptr;

    // ---- FBO caching ----------------------------------------------------
    // View/projection captured during the last FBO render (inside cam.begin).
    // Used by the Scene View gizmo so matrices match the rendered image.
    glm::mat4 gizmoView {1.f};
    glm::mat4 gizmoProj {1.f};

    // Set dirty = true whenever rendered content changes (paths, toggles, etc.)
    // Pan and zoom changes never require a re-render — they only affect the
    // ImGui::Image blit position and size. See docs/dirty-state.md.
    bool  dirty    = true;   ///< force FBO re-render on next frame
    float fboScale = 2.f;    ///< px per content unit (mm) — quality vs memory

    // Orbit3D: set true for STATIC scenes to skip the FBO re-render while the
    // camera and content are unchanged (huge win for heavy toolpath scenes).
    // The owner must set dirty = true whenever the rendered content changes.
    // Leave false (default) for animated scenes that need every frame.
    bool renderOnDemand = false;

    // Ortho2D renderer callbacks:
    //
    //   headerDraw()         ImGui context, runs before the canvas area.
    //                        Return true to suppress the canvas entirely
    //                        (use for progress bars, "no content" messages).
    //
    //   renderer2D()         OF context, called inside fbo.begin()…end().
    //                        Origin = content top-left, 1 unit = 1 content
    //                        unit, Y-DOWN.  Draw paths, images, etc. here.
    //
    //   overlayDraw(vp)      ImGui context, called after the FBO image is
    //                        displayed.  Use toScreen() / toContent() for
    //                        hit-testing and ImDrawList overlays.
    //   menuBarDraw()        ImGui context, called inside BeginMenuBar / EndMenuBar
    //                        before the built-in View menu.  Add BeginMenu /
    //                        SmallButton widgets here for app-specific controls.
    std::function<void()>                    menuBarDraw;
    std::function<bool()>                    headerDraw;
    std::function<void()>                    renderer2D;
    std::function<void(ViewportInstance&)> overlayDraw;

    // ---- Coordinate converters (Ortho2D — valid after each Runtime frame) --
    // Delegate to view2D; return ImVec2 overloads kept for ImGui overlayDraw use.
    ImVec2    toScreen (float cx, float cy) const noexcept
        { const auto p = view2D.toScreen(cx, cy); return { p.x, p.y }; }
    glm::vec2 toContent(float sx, float sy) const noexcept
        { return view2D.toContent(sx, sy); }
    float     contentZoom()    const noexcept { return view2D.contentZoom(); }
    ImVec2    canvasOriginPx() const noexcept
        { return { view2D.canvasOrigin.x, view2D.canvasOrigin.y }; }
    float     canvasW()        const noexcept { return view2D.canvasW; }
    float     canvasH()        const noexcept { return view2D.canvasH; }
    bool      isCanvasHovered() const noexcept { return view2D.hovered; }

    // ---- Internal (managed by Runtime — do not modify) -----------------
    ofFbo     fbo;
    ofCamera  cam;
    glm::vec2 lastPanelSize = {};
    // Camera state at the last Orbit3D FBO render (renderOnDemand tracking).
    float     lastCamAzimuth   = 1e30f;
    float     lastCamElevation = 0.f;
    float     lastCamDistance  = 0.f;
    glm::vec3 lastCamTarget    = {0.f, 0.f, 0.f};
};

using ViewportRenderer = std::function<void()>;

// Main-scene 2-D pan/zoom view (ofSpace, passthru central node).
// Implementation: Runtime.cpp
struct MainView2D {
    // Pan/zoom coordinate state — geometry filled by Runtime before each draw.
    View2DState view2D;

    std::string contentUnit = "mm";
    GuideSet*   guides      = nullptr;
    bool        showRulers  = false;

    // Built-in grid / margin / guide overlay drawn over the central node
    // (before overlayDraw). Toggle with grid.showGrid; tiers are 1/10/50
    // content units. Guides from `guides` are rendered by the rulers.
    // Set drawImGuiGrid=false when the app draws its own OF grid under content
    // (prefs.showGrid still drives the app; only the ImGui overlay is suppressed).
    ImGridGuides grid;
    bool drawImGuiGrid = true;

    // Input configuration (applied by Runtime's built-in mouse handlers).
    bool panOnMiddle = true;   ///< middle-mouse drag pans
    bool panOnAltLMB = true;   ///< Alt+LMB drag pans
    bool allowWheel = true;    ///< wheel zoom (disable when an overlay owns the canvas)
    bool allowDoubleClickFit = false; ///< off by default; use View ▸ Fit to Window

    // Built-in click-to-select for ECS 2D shapes on this view (edit mode, Select
    // tool active). On by default so selection works with zero app code; set
    // false if the app drives selection itself. The picker also steps aside
    // automatically when an overlayDraw callback is installed (the app owns the
    // canvas in that case).
    bool builtinSelect2D = true;

    // Desktop-global offset of the main window (ImGui::GetMainViewport()->Pos).
    // With ImGuiConfigFlags_ViewportsEnable, ImDrawList vertices are in desktop-
    // global coords while view2D.toScreen() returns window-relative coords.
    // Add imguiScreenOffset to any toScreen() result before passing it to an
    // ImDrawList call. Zero when viewports are disabled (single-window mode).
    glm::vec2 imguiScreenOffset = {};

    // Called inside the ImGui frame each draw — draw handles, zone grids etc.
    // view2D.toScreen() / toContent() are valid here.
    // For ImDrawList calls: screen_pos = toScreen(cx,cy) + imguiScreenOffset
    std::function<void(MainView2D&)> overlayDraw;

    // Injected into the built-in "View" menu (between app menus and View menu).
    std::function<void()> menuBarDraw;
};

} // namespace ofkitty
