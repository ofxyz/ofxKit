#pragma once

#include "ofMain.h"

namespace ofkitty {

/// Pan/zoom coordinate state for a 2D canvas view.
///
/// Shared by both usage patterns:
///   - ViewportInstance (ImGui FBO panel) — Runtime::drawViewportWindow2D populates it
///   - OF-space main viewport — app drives it directly from ofMouseEventArgs
///
/// Coordinate convention (Y-DOWN, matching both OF screen and ImGui):
///   screen  = (ox + content.x * zoom,  oy + content.y * zoom)
///   content = ((screen.x - ox) / zoom, (screen.y - oy) / zoom)
///
/// "Content" units are whatever the renderer uses (mm, px, …).
/// "Screen" units are window pixels (the same space as ofGetMouseX/Y).
struct View2DState {

    // ---- Configuration (set once) -------------------------------------------

    /// Logical size of the content in content units (e.g. paper mm).
    glm::vec2 contentSize = {200.f, 200.f};

    /// Minimum / maximum zoom multiplier (on top of the computed fit zoom).
    float zoomMin = 0.1f;
    float zoomMax = 50.f;

    // ---- Persistent state (survives frames) ----------------------------------

    /// Pan offset in screen pixels from the fitted-centre position.
    glm::vec2 pan  = {};

    /// Zoom multiplier on top of the "fit" zoom.
    /// 1.0 = content fills the viewport; >1 = zoomed in.
    float     zoom = 1.f;

    // ---- Per-frame viewport geometry (set by the driver each frame) ----------

    /// Top-left corner of the canvas area in screen pixels.
    glm::vec2 canvasOrigin = {};
    /// Canvas width and height in screen pixels (transform / fit-zoom).
    float     canvasW = 1.f;
    float     canvasH = 1.f;

    /// Passthru central-node bounds for overlay input (hover, pan/zoom window).
    /// May differ from canvasOrigin/W/H when edit panels dock over the scene.
    glm::vec2 interactionOrigin = {};
    float     interactionW = 0.f;
    float     interactionH = 0.f;

    // ---- Derived state (recomputed each frame by updateDerived) --------------

    /// Origin and zoom in screen-pixel space.
    float ox   = 0.f;
    float oy   = 0.f;
    float zoom_ = 1.f;  ///< absolute zoom (fitZoom * zoom)

    /// True when the pointer is over the canvas (set by the driver).
    bool  hovered = false;

    // ---- Core math ----------------------------------------------------------

    float fitZoom() const;
    void updateDerived();
    void applyScrollZoom(float scrollDelta, float pivotSx, float pivotSy);
    void applyPanDelta(float dx, float dy);
    void fitToCanvas();

    // ---- Coordinate converters (valid after updateDerived) ------------------

    glm::vec2 toScreen (float cx, float cy) const noexcept
        { return { ox + cx * zoom_, oy + cy * zoom_ }; }

    glm::vec2 toContent(float sx, float sy) const noexcept
        { return (zoom_ > 0.f) ? glm::vec2{ (sx - ox) / zoom_, (sy - oy) / zoom_ }
                                : glm::vec2{}; }

    float contentZoom() const noexcept { return zoom_; }
};

} // namespace ofkitty
