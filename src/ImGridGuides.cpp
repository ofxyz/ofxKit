#include "ImGridGuides.h"

#include <algorithm>
#include <cmath>

void ImGridGuides::draw(ImDrawList* dl,
                        float paperW, float paperH,
                        float ox, float oy, float zoom,
                        float clipX, float clipY, float clipW, float clipH) const
{
    if (!dl || zoom <= 0.f) return;

    // Visible content range (in mm / content units)
    const float visXmin = (clipX - ox) / zoom;
    const float visXmax = (clipX + clipW - ox) / zoom;
    const float visYmin = (clipY - oy) / zoom;
    const float visYmax = (clipY + clipH - oy) / zoom;

    // Paper-local range (0..paperW/H within the preview content frame).
    const float localXmin = std::max(0.f, visXmin - areaOffsetX);
    const float localXmax = std::min(paperW, visXmax - areaOffsetX);
    const float localYmin = std::max(0.f, visYmin - areaOffsetY);
    const float localYmax = std::min(paperH, visYmax - areaOffsetY);

    // Helper: screen coords from paper-local coords (Y-down content space).
    auto sx = [&](float cx) { return ox + (areaOffsetX + cx) * zoom; };
    auto sy = [&](float cy) {
        const float localY = paperYAxisUp ? (paperH - cy) : cy;
        return oy + (areaOffsetY + localY) * zoom;
    };

    // Helper: draw one tier of grid lines
    auto drawGridTier = [&](float step, ImU32 col, float thickness) {
        if (step <= 0.f) return;
        // Vertical lines
        const float xFirst = std::ceil(localXmin / step) * step;
        for (float x = xFirst; x <= localXmax + 1e-4f; x += step)
            dl->AddLine({sx(x), sy(localYmin)}, {sx(x), sy(localYmax)}, col, thickness);
        // Horizontal lines
        const float yFirst = std::ceil(localYmin / step) * step;
        for (float y = yFirst; y <= localYmax + 1e-4f; y += step)
            dl->AddLine({sx(localXmin), sy(y)}, {sx(localXmax), sy(y)}, col, thickness);
    };

    if (showGrid) {
        // Minor lines — only when zoomed in enough
        if (zoom >= grid1mmZoomThresh)
            drawGridTier(gridMinorStep, col1mm, 0.5f);

        drawGridTier(gridMajorStep,  col10mm, 1.0f);
        drawGridTier(gridCoarseStep, col50mm, 1.5f);

        // Centre lines (full paper width/height)
        if (showCentreLines) {
            if (paperW * 0.5f >= localXmin && paperW * 0.5f <= localXmax)
                dl->AddLine({sx(paperW * 0.5f), sy(localYmin)},
                            {sx(paperW * 0.5f), sy(localYmax)}, colCentre, 1.5f);
            if (paperH * 0.5f >= localYmin && paperH * 0.5f <= localYmax)
                dl->AddLine({sx(localXmin), sy(paperH * 0.5f)},
                            {sx(localXmax), sy(paperH * 0.5f)}, colCentre, 1.5f);
        }

        // Origin cross (small tick marks at paper top-left)
        const float ms = 5.f; // tick length in mm
        if (localXmin <= 0.f && ms <= localXmax)
            dl->AddLine({sx(0.f), sy(0.f)}, {sx(ms), sy(0.f)}, colOrigin,  2.f);
        if (localYmin <= 0.f && ms <= localYmax)
            dl->AddLine({sx(0.f), sy(0.f)}, {sx(0.f), sy(ms)}, colOriginY, 2.f);
    }

    // Margins
    if (showMargins) {
        const float ml = marginLeft,  mr = paperW - marginRight;
        const float mt = marginTop,   mb = paperH - marginBottom;
        dl->AddRect({sx(ml), sy(mt)}, {sx(mr), sy(mb)}, colMargin, 0.f, 0, 1.5f);
    }

    // User snap guides
    if (!guidesX.empty() || !guidesY.empty()) {
        for (float gx : guidesX)
            if (gx >= visXmin && gx <= visXmax)
                dl->AddLine({sx(gx), sy(visYmin)}, {sx(gx), sy(visYmax)},
                            colGuide, 1.f);
        for (float gy : guidesY)
            if (gy >= visYmin && gy <= visYmax)
                dl->AddLine({sx(visXmin), sy(gy)}, {sx(visXmax), sy(gy)},
                            colGuide, 1.f);
    }
}
