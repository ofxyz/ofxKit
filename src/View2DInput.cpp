#include "View2DInput.h"

#include "imgui.h"
#include "imgui_internal.h"

namespace ofkitty {

bool isImGuiBlockingMainViewCanvas(const ImGuiIO& io,
                                   ImGuiID mainViewOverlayWindowId)
{
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g)
        return false;

    if (g->MovingWindow != nullptr)
        return true;

    if (g->DragDropActive)
        return true;

    // A non-overlay widget owns the pointer only while the mouse is still down
    // (slider/colour drag that drifts over the canvas). A focused InputText or
    // idle ActiveId must NOT permanently kill canvas hover / selection.
    if (g->ActiveId != 0 && g->ActiveIdWindow != nullptr) {
        const bool fromOverlay = mainViewOverlayWindowId != 0
            && g->ActiveIdWindow->ID == mainViewOverlayWindowId;
        if (!fromOverlay
            && (io.MouseDown[ImGuiMouseButton_Left]
                || io.MouseDown[ImGuiMouseButton_Right]
                || ImGui::IsMouseDragging(ImGuiMouseButton_Left)
                || ImGui::IsMouseDragging(ImGuiMouseButton_Right)))
            return true;
    }

    return false;
}

void applyView2DImGuiNavigation(View2DState&            view,
                                const ImGuiIO&          io,
                                float                   pivotSx,
                                float                   pivotSy,
                                const View2DNavOptions& opts)
{
    if (!view.hovered)
        return;

    const bool panGesture =
        (opts.panOnMiddle && io.MouseDown[ImGuiMouseButton_Middle])
        || (opts.panOnAltLMB && io.MouseDown[ImGuiMouseButton_Left] && io.KeyAlt);

    if (panGesture)
        view.applyPanDelta(io.MouseDelta.x, io.MouseDelta.y);

    const bool wheelAllowed =
        opts.wheelIgnoresImGuiCapture || !io.WantCaptureMouse;
    if (opts.allowWheel && io.MouseWheel != 0.f && wheelAllowed) {
        view.applyScrollZoom(io.MouseWheel, pivotSx, pivotSy);
        ImGuiIO& ioMut      = ImGui::GetIO();
        ioMut.MouseWheel    = 0.f;
        ioMut.MouseWheelH   = 0.f;
    }

    if (opts.allowDoubleClickFit
        && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
        && !io.KeyAlt) {
        view.fitToCanvas();
    }
}

} // namespace ofkitty
