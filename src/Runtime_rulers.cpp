// Runtime_rulers.cpp — full-window rulers (View → Rulers / F2).
//
// Per-panel rulers: RulerUtil.cpp (drawRulersInRegion).

#include "Runtime.h"

#include <imgui.h>
#include "imgui_internal.h"

#include <cmath>
#include <cstdio>

namespace ofkitty {

void Runtime::drawRulers()
{
    const float  scale = m_uiScale * m_prefs.rulerScale;
    const float  RS    = std::round(20.f * scale);
    const float  fs    = std::round(9.f * scale);
    constexpr ImU32 kBg    = IM_COL32(25, 25, 35, 235);
    constexpr ImU32 kBord  = IM_COL32(70, 70, 85, 255);
    constexpr ImU32 kTick  = IM_COL32(160, 160, 175, 210);
    constexpr ImU32 kLabel = IM_COL32(130, 130, 145, 255);
    constexpr ImU32 kCurs  = IM_COL32(240, 80, 80, 220);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2         org(vp->WorkPos);
    const ImVec2         size(vp->WorkSize);

    // Anchor vertical ruler + corner to the central dock node (inside side panels).
    ImVec2 leftAnchor = org;
    ImGuiID dockId = ImGui::GetID("ofxkit.DockSpace");
    if (ImGuiDockNode* cn = ImGui::DockBuilderGetCentralNode(dockId)) {
        if (cn->Size.x > 0.f)
            leftAnchor.x = cn->Pos.x;
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont*     fn = ImGui::GetFont();

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float  hRulerW = org.x + size.x - (leftAnchor.x + RS);
    const float  mx = mouse.x - leftAnchor.x - RS;
    const float  my = mouse.y - org.y - RS;

    {
        const ImVec2 rMin(leftAnchor.x + RS, org.y);
        const ImVec2 rMax(org.x + size.x, org.y + RS);
        dl->AddRectFilled(rMin, rMax, kBg);
        dl->AddLine({rMin.x, rMax.y}, {rMax.x, rMax.y}, kBord);

        for (float px = 0.f; px < hRulerW; px += 10.f) {
            const float x       = rMin.x + px;
            const bool  major   = std::fmod(px, 100.f) < 0.5f;
            const bool  mid     = std::fmod(px, 50.f) < 0.5f;
            const float tickLen = major ? RS * 0.65f : mid ? RS * 0.45f : RS * 0.22f;
            dl->AddLine({x, rMax.y - tickLen}, {x, rMax.y}, kTick);
            if (major && px > 0.f) {
                char buf[12];
                snprintf(buf, sizeof(buf), "%.0f", px);
                dl->AddText(fn, fs, {x + 2.f, org.y + 2.f}, kLabel, buf);
            }
        }

        if (mx >= 0.f && mx < hRulerW) {
            const float cx = rMin.x + mx;
            dl->AddLine({cx, org.y}, {cx, org.y + RS}, kCurs, 1.5f);

            char buf[16];
            snprintf(buf, sizeof(buf), "%.0f", mx);
            const float tw = ImGui::CalcTextSize(buf).x * (fs / ImGui::GetFontSize());
            dl->AddText(fn, fs, {cx - tw * 0.5f, org.y + 2.f}, kCurs, buf);
        }
    }

    {
        const ImVec2 rMin(leftAnchor.x, org.y + RS);
        const ImVec2 rMax(leftAnchor.x + RS, org.y + size.y);
        dl->AddRectFilled(rMin, rMax, kBg);
        dl->AddLine({rMax.x, rMin.y}, {rMax.x, rMax.y}, kBord);

        for (float py = 0.f; py < size.y - RS; py += 10.f) {
            const float y       = rMin.y + py;
            const bool  major   = std::fmod(py, 100.f) < 0.5f;
            const bool  mid     = std::fmod(py, 50.f) < 0.5f;
            const float tickLen = major ? RS * 0.65f : mid ? RS * 0.45f : RS * 0.22f;
            dl->AddLine({rMax.x - tickLen, y}, {rMax.x, y}, kTick);
            if (major && py > 0.f) {
                char buf[12];
                snprintf(buf, sizeof(buf), "%.0f", py);
                dl->AddText(fn, fs, {leftAnchor.x + 1.f, y + 2.f}, kLabel, buf);
            }
        }

        if (my >= 0.f && my < size.y - RS) {
            const float cy = rMin.y + my;
            dl->AddLine({leftAnchor.x, cy}, {leftAnchor.x + RS, cy}, kCurs, 1.5f);

            char buf[16];
            snprintf(buf, sizeof(buf), "%.0f", my);
            dl->AddText(fn, fs, {leftAnchor.x + 1.f, cy + 2.f}, kCurs, buf);
        }
    }

    {
        dl->AddRectFilled(leftAnchor, {leftAnchor.x + RS, org.y + RS}, kBg);
        dl->AddLine({leftAnchor.x + RS, org.y}, {leftAnchor.x + RS, org.y + RS}, kBord);
        dl->AddLine({leftAnchor.x, org.y + RS}, {leftAnchor.x + RS, org.y + RS}, kBord);

        if (mx >= 0.f && my >= 0.f) {
            char buf[20];
            snprintf(buf,
                     sizeof(buf),
                     "%d,%d",
                     static_cast<int>(mx),
                     static_cast<int>(my));
            const float tw =
                ImGui::CalcTextSize(buf).x * (fs / ImGui::GetFontSize());
            dl->AddText(fn, fs,
                        {mouse.x - tw * 0.5f, mouse.y - RS - 2.f}, kCurs, buf);
        }
    }
}

} // namespace ofkitty
