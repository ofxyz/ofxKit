#include "Runtime_export.h"

#include "ofMain.h"

#include "imgui.h"

#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace ofkitty {
namespace export_detail {
namespace {

ofColor imU32ToOfColor(ImU32 col)
{
    return ofColor(
        static_cast<int>((col >> IM_COL32_R_SHIFT) & 0xFF),
        static_cast<int>((col >> IM_COL32_G_SHIFT) & 0xFF),
        static_cast<int>((col >> IM_COL32_B_SHIFT) & 0xFF),
        static_cast<int>((col >> IM_COL32_A_SHIFT) & 0xFF));
}

ofColor averageVertexColor(const ImDrawVert& a,
                           const ImDrawVert& b,
                           const ImDrawVert& c)
{
    const ImU32 cols[3] = {a.col, b.col, c.col};
    int r = 0, g = 0, bl = 0, al = 0;
    for (ImU32 col : cols) {
        r  += static_cast<int>((col >> IM_COL32_R_SHIFT) & 0xFF);
        g  += static_cast<int>((col >> IM_COL32_G_SHIFT) & 0xFF);
        bl += static_cast<int>((col >> IM_COL32_B_SHIFT) & 0xFF);
        al += static_cast<int>((col >> IM_COL32_A_SHIFT) & 0xFF);
    }
    return ofColor(r / 3, g / 3, bl / 3, al / 3);
}

void drawSolidTriangle(const ImDrawVert& a,
                       const ImDrawVert& b,
                       const ImDrawVert& c)
{
    ofPath tri;
    tri.setFilled(true);
    tri.setStrokeWidth(0.f);
    tri.moveTo(a.pos.x, a.pos.y);
    tri.lineTo(b.pos.x, b.pos.y);
    tri.lineTo(c.pos.x, c.pos.y);
    tri.close();

    const ofColor col = averageVertexColor(a, b, c);
    ofFill();
    ofSetColor(col);
    tri.draw();
}

#ifndef TARGET_OPENGLES
bool readGlTextureToPixels(ImTextureID texId, ofPixels& out)
{
    const GLuint id = static_cast<GLuint>(texId);
    if (!id)
        return false;

    GLint w = 0, h = 0;
    glBindTexture(GL_TEXTURE_2D, id);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    if (w <= 0 || h <= 0) {
        glBindTexture(GL_TEXTURE_2D, 0);
        return false;
    }

    out.allocate(w, h, OF_PIXELS_RGBA);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out.getData());
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}
#endif

bool quadIsAxisAligned(const ImDrawVert& v0,
                       const ImDrawVert& v1,
                       const ImDrawVert& v2,
                       const ImDrawVert& v3,
                       float eps = 0.5f)
{
    const ImVec2 p[4] = {v0.pos, v1.pos, v2.pos, v3.pos};
    const bool sameX01 = std::abs(p[0].x - p[1].x) < eps;
    const bool sameX23 = std::abs(p[2].x - p[3].x) < eps;
    const bool sameY01 = std::abs(p[0].y - p[1].y) < eps;
    const bool sameY23 = std::abs(p[2].y - p[3].y) < eps;
    const bool sameX02 = std::abs(p[0].x - p[2].x) < eps;
    const bool sameX13 = std::abs(p[1].x - p[3].x) < eps;
    const bool sameY02 = std::abs(p[0].y - p[2].y) < eps;
    const bool sameY13 = std::abs(p[1].y - p[3].y) < eps;
    return (sameX01 && sameX23 && sameY02 && sameY13)
        || (sameY01 && sameY23 && sameX02 && sameX13);
}

void drawAtlasQuad(const ofPixels& atlas,
                   const ImDrawVert& v0,
                   const ImDrawVert& v1,
                   const ImDrawVert& v2,
                   const ImDrawVert& v3)
{
    const ImVec2 p[4] = {v0.pos, v1.pos, v2.pos, v3.pos};
    float minX = p[0].x, maxX = p[0].x;
    float minY = p[0].y, maxY = p[0].y;
    for (int i = 1; i < 4; ++i) {
        minX = std::min(minX, p[i].x);
        maxX = std::max(maxX, p[i].x);
        minY = std::min(minY, p[i].y);
        maxY = std::max(maxY, p[i].y);
    }

    const ImVec2 uv[4] = {v0.uv, v1.uv, v2.uv, v3.uv};
    float minU = uv[0].x, maxU = uv[0].x;
    float minV = uv[0].y, maxV = uv[0].y;
    for (int i = 1; i < 4; ++i) {
        minU = std::min(minU, uv[i].x);
        maxU = std::max(maxU, uv[i].x);
        minV = std::min(minV, uv[i].y);
        maxV = std::max(maxV, uv[i].y);
    }

    const float atlasW = static_cast<float>(atlas.getWidth());
    const float atlasH = static_cast<float>(atlas.getHeight());
    if (atlasW <= 0.f || atlasH <= 0.f)
        return;

    ofSetColor(255, 255, 255, 255);
    ofGetCurrentRenderer()->draw(
        atlas,
        minX, minY, 0.f,
        maxX - minX, maxY - minY,
        minU * atlasW, minV * atlasH,
        (maxU - minU) * atlasW, (maxV - minV) * atlasH);
}

void replayTexturedCommand(const ImDrawList* cmdList,
                           const ImDrawCmd& cmd,
                           const ofPixels& atlas)
{
    const ImDrawIdx* idx = cmdList->IdxBuffer.Data + cmd.IdxOffset;
    const ImDrawVert* vtx = cmdList->VtxBuffer.Data;

    for (unsigned int i = 0; i + 5 < cmd.ElemCount; i += 6) {
        const ImDrawVert& v0 = vtx[idx[i + 0]];
        const ImDrawVert& v1 = vtx[idx[i + 1]];
        const ImDrawVert& v2 = vtx[idx[i + 2]];
        const ImDrawVert& v3 = vtx[idx[i + 5]];

        if (quadIsAxisAligned(v0, v1, v2, v3)) {
            drawAtlasQuad(atlas, v0, v1, v2, v3);
            continue;
        }

        drawSolidTriangle(v0, v1, v2);
        drawSolidTriangle(v0, v2, v3);
    }

    const unsigned int rem = cmd.ElemCount % 6;
    const unsigned int base = cmd.ElemCount - rem;
    for (unsigned int i = 0; i + 2 < rem; i += 3) {
        drawSolidTriangle(vtx[idx[base + i + 0]],
                          vtx[idx[base + i + 1]],
                          vtx[idx[base + i + 2]]);
    }
}

void replaySolidCommand(const ImDrawList* cmdList, const ImDrawCmd& cmd)
{
    const ImDrawIdx* idx = cmdList->IdxBuffer.Data + cmd.IdxOffset;
    const ImDrawVert* vtx = cmdList->VtxBuffer.Data;

    for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3) {
        drawSolidTriangle(vtx[idx[i + 0]], vtx[idx[i + 1]], vtx[idx[i + 2]]);
    }
}

} // namespace

void replayImGuiDrawData(const ImDrawData* drawData)
{
    if (!drawData || drawData->CmdListsCount <= 0)
        return;

#ifndef TARGET_OPENGLES
    std::unordered_map<uintptr_t, ofPixels> atlasCache;

    for (int n = 0; n < drawData->CmdListsCount; ++n) {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        for (int cmd_i = 0; cmd_i < cmdList->CmdBuffer.Size; ++cmd_i) {
            const ImDrawCmd& cmd = cmdList->CmdBuffer[cmd_i];
            if (cmd.UserCallback)
                continue;

            ofEnableAlphaBlending();

            const ImTextureID texId = cmd.GetTexID();
            if (texId != ImTextureID(0)) {
                const auto key = static_cast<uintptr_t>(texId);
                if (atlasCache.find(key) == atlasCache.end()) {
                    ofPixels px;
                    if (readGlTextureToPixels(texId, px))
                        atlasCache.emplace(key, std::move(px));
                }
                const auto it = atlasCache.find(key);
                if (it != atlasCache.end())
                    replayTexturedCommand(cmdList, cmd, it->second);
                else
                    replaySolidCommand(cmdList, cmd);
            } else {
                replaySolidCommand(cmdList, cmd);
            }
        }
    }
#else
    (void)drawData;
#endif
}

} // namespace export_detail
} // namespace ofkitty
