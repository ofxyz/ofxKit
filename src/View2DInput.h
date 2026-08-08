#pragma once

#include "View2DState.h"
#include "imgui.h"

namespace ofkitty {

struct View2DNavOptions {
    bool panOnMiddle         = true;
    bool panOnAltLMB         = true;
    bool allowWheel          = true;
    bool allowDoubleClickFit = false;

    // When the canvas lives inside an interactive ImGui overlay window (e.g. the
    // main-view path editor), hovering that window sets io.WantCaptureMouse, which
    // would otherwise suppress wheel zoom. Set true so wheel zoom relies on
    // view.hovered alone (it already excludes real panels).
    bool wheelIgnoresImGuiCapture = false;
};

// Standard 2D canvas navigation (pan / wheel zoom / double-click fit).
//
// Call from inside the ImGui frame when the pointer is over the canvas.
// @p pivotSx/Sy must be in the same coordinate space as @p view.canvasOrigin
// (window-relative for MainView2D; desktop-global for docked FBO panels).
//
// When @p allowWheel is true and the wheel is consumed, io.MouseWheel/H are cleared.
void applyView2DImGuiNavigation(View2DState&        view,
                                const ImGuiIO&       io,
                                float                pivotSx,
                                float                pivotSy,
                                const View2DNavOptions& opts = {});

// True when ImGui chrome (window move, dock drag, panel interaction) owns LMB drag
// and the main-view canvas should not marquee-select or similar.
// Pass @p mainViewOverlayWindowId = ImGui::GetID("##ofkitty_main_view2d_overlay") for MainView2D.
bool isImGuiBlockingMainViewCanvas(const ImGuiIO& io,
                                   ImGuiID mainViewOverlayWindowId = 0);

} // namespace ofkitty
