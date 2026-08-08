#include "View2DState.h"

namespace ofkitty {

float View2DState::fitZoom() const
{
    if (contentSize.x <= 0.f || contentSize.y <= 0.f) return 1.f;
    return std::min(canvasW / contentSize.x, canvasH / contentSize.y);
}

void View2DState::updateDerived()
{
    const float fz = fitZoom();
    zoom_ = fz * zoom;
    ox = canvasOrigin.x + canvasW * 0.5f + pan.x - contentSize.x * zoom_ * 0.5f;
    oy = canvasOrigin.y + canvasH * 0.5f + pan.y - contentSize.y * zoom_ * 0.5f;
}

void View2DState::applyScrollZoom(float scrollDelta, float pivotSx, float pivotSy)
{
    if (scrollDelta == 0.f) return;
    const float factor  = (scrollDelta > 0.f) ? 1.15f : 1.f / 1.15f;
    const float fz      = fitZoom();
    const float zoomOld = fz * zoom;
    const float pxOld   = canvasW * 0.5f + pan.x - contentSize.x * zoomOld * 0.5f;
    const float pyOld   = canvasH * 0.5f + pan.y - contentSize.y * zoomOld * 0.5f;
    const float mu      = (pivotSx - canvasOrigin.x - pxOld) / zoomOld;
    const float mv      = (pivotSy - canvasOrigin.y - pyOld) / zoomOld;
    zoom                = std::clamp(zoom * factor, zoomMin, zoomMax);
    const float zoomNew = fz * zoom;
    pan.x = pivotSx - canvasOrigin.x - mu * zoomNew - canvasW * 0.5f + contentSize.x * zoomNew * 0.5f;
    pan.y = pivotSy - canvasOrigin.y - mv * zoomNew - canvasH * 0.5f + contentSize.y * zoomNew * 0.5f;
    updateDerived();
}

void View2DState::applyPanDelta(float dx, float dy)
{
    pan.x += dx;
    pan.y += dy;
    updateDerived();
}

void View2DState::fitToCanvas()
{
    pan  = {};
    zoom = 1.f;
    updateDerived();
}

} // namespace ofkitty
