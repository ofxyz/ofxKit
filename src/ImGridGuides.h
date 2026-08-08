#pragma once
//
//  ImGridGuides.h  —  ofxKit
//
//  Immediate-mode grid, margin and snap-guide overlay drawn via ImDrawList.
//  Follows the Im* naming convention (no enclosing namespace).
//
//  All rendering is in screen-space using a caller-supplied content→screen
//  mapping (ox, oy, zoom):
//    screen.x = ox + content.x * zoom
//    screen.y = oy + content.y * zoom
//
//  Visible-range culling is applied automatically: only lines that fall
//  within the clip rectangle are emitted, so the line count is bounded by
//  screen pixel dimensions, never by paper size.
//
//  Usage:
//    ImGridGuides g;
//    g.showGrid = true;
//    // each frame (in overlayDraw or equivalent):
//    g.draw(dl, paperW, paperH, vp.view2D.ox, vp.view2D.oy, vp.contentZoom(),
//           vp.canvasOriginPx().x, vp.canvasOriginPx().y,
//           vp.canvasW(), vp.canvasH());
//
#include "imgui.h"

#include <vector>

struct ImGridGuides {

    // ---- Grid ---------------------------------------------------------------
    bool  showGrid          = false;
    float gridMinorStep     = 1.f;   ///< fine tier step (content units)
    float gridMajorStep     = 10.f;  ///< medium tier step
    float gridCoarseStep    = 50.f;  ///< heavy tier step
    float grid1mmZoomThresh = 3.f;   ///< zoom at which the minor tier becomes visible
    bool  showCentreLines   = true;

    // Grid colours (RGBA)
    ImU32 col1mm   = IM_COL32(200, 220, 240,  60);
    ImU32 col10mm  = IM_COL32(180, 205, 230, 100);
    ImU32 col50mm  = IM_COL32(150, 185, 215, 140);
    ImU32 colCentre= IM_COL32(200, 100, 100,  80);
    ImU32 colOrigin= IM_COL32(220,  60,  60, 180);  ///< X axis tick at origin
    ImU32 colOriginY=IM_COL32( 60, 220,  60, 180);  ///< Y axis tick at origin

    // ---- Margins ------------------------------------------------------------
    bool  showMargins  = false;
    float marginTop    = 0.f;   ///< mm from paper top
    float marginRight  = 0.f;   ///< mm from paper right
    float marginBottom = 0.f;   ///< mm from paper bottom
    float marginLeft   = 0.f;   ///< mm from paper left
    ImU32 colMargin    = IM_COL32(180, 80, 220, 180);

    // ---- User snap guides ---------------------------------------------------
    std::vector<float> guidesX;  ///< vertical lines at these content-mm X positions
    std::vector<float> guidesY;  ///< horizontal lines at these content-mm Y positions
    ImU32 colGuide = IM_COL32(0, 190, 255, 160);

    /// Paper / grid area within preview content coords (mm). When zero, the
    /// caller's paperW/H default to the full viewport content size.
    float areaOffsetX = 0.f;
    float areaOffsetY = 0.f;
    float paperW      = 0.f;
    float paperH      = 0.f;

    /// When true, paper-local Y=0 is the bottom edge (GRBL / Y+ up preview).
    bool  paperYAxisUp  = false;

    // -------------------------------------------------------------------------
    /// Draw all enabled overlays.
    /// @param dl        ImGui draw list (e.g. ImGui::GetWindowDrawList()).
    /// @param paperW/H  Content dimensions in mm (or whatever unit zoom/ox/oy use).
    /// @param ox, oy    Screen position of the content origin (0,0).
    /// @param zoom      Screen pixels per content unit.
    /// @param clipX/Y   Top-left of the visible canvas region in screen pixels.
    /// @param clipW/H   Width/height of the visible canvas region in screen pixels.
    // -------------------------------------------------------------------------
    void draw(ImDrawList* dl,
              float paperW, float paperH,
              float ox, float oy, float zoom,
              float clipX, float clipY, float clipW, float clipH) const;
};
