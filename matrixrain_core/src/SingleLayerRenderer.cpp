// Copyright (c) 2026 madalone. Single-layer Matrix rain renderer — implementation.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/SingleLayerRenderer.h"

#include <algorithm>
#include <numeric>

#include "matrixrain/SimContext.h"

namespace matrixrain {

namespace {

inline int isize(const std::vector<uint8_t>& v)  { return static_cast<int>(v.size()); }
inline int isize(const std::vector<int>& v)      { return static_cast<int>(v.size()); }
inline int isize(const std::vector<StreamState>& v)   { return static_cast<int>(v.size()); }
inline int isize(const std::vector<GlitchTrail>& v)   { return static_cast<int>(v.size()); }
inline int isize(const std::vector<MessageCell>& v)   { return static_cast<int>(v.size()); }

}  // namespace

int SingleLayerRenderer::countVisibleQuads(const RainSimulation& sim,
                                           const AtlasView& atlas,
                                           std::vector<uint8_t>& cellDrawn,
                                           std::vector<int>& sortOrderScratch,
                                           int glowFade) const {
    int gridCols = sim.gridCols(), gridRows = sim.gridRows();
    int cellCount = gridCols * gridRows;
    if (isize(cellDrawn) != cellCount) cellDrawn.assign(cellCount, 0);
    else std::fill(cellDrawn.begin(), cellDrawn.end(), uint8_t{0});

    const auto& streams = sim.streams();
    const auto& glitchTrails = sim.glitchTrails();
    const auto& messageBright = sim.messageBright();
    bool depthOn = sim.depthEnabled();

    auto& order = sortOrderScratch;
    order.resize(streams.size());
    std::iota(order.begin(), order.end(), 0);
    if (depthOn) {
        std::sort(order.begin(), order.end(), [&streams](int a, int b) {
            return streams[a].depthFactor < streams[b].depthFactor;
        });
    }

    int quadCount = 0;
    for (int si : order) {
        const auto& s = streams[si];
        if (!s.active) continue;
        uint8_t prio = depthOn ? depthPriority(s.depthFactor) : uint8_t{1};
        for (int step = 0; step < s.trailLength; ++step) {
            int c, r;
            s.trailPos(step, c, r);
            if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;
            int cellIdx = c * gridRows + r;
            if (cellDrawn[cellIdx] >= prio) continue;
            cellDrawn[cellIdx] = prio;
            quadCount++;
        }
    }
    for (const auto& gt : glitchTrails) {
        for (int step = 0; step < gt.length; ++step) {
            int c = gt.col - step * gt.dx, r = gt.row - step * gt.dy;
            if (c >= 0 && c < gridCols && r >= 0 && r < gridRows)
                quadCount++;
        }
    }
    for (int i = 0; i < isize(messageBright); ++i) {
        if (messageBright[i] > 0) quadCount++;
    }
    const auto& overlay = sim.messageOverlay();
    for (const auto& mc : overlay) {
        if (mc.glyphIdx < 0) continue;
        int uvIdx = mc.glyphIdx * atlas.brightnessLevels * atlas.colorVariants
                  + std::min(mc.colorVariant, std::max(0, atlas.colorVariants - 1)) * atlas.brightnessLevels;
        if (uvIdx >= 0 && uvIdx < atlas.glyphUVsSize)
            quadCount++;
    }
    const auto& cellAge = sim.cellAge();
    int bmapSize = atlas.brightnessMapSize;
    int maxGlowAge = (glowFade <= 0) ? 0
                                      : std::min(bmapSize, std::max(4, bmapSize * glowFade / 100));
    for (int i = 0; i < isize(cellAge); ++i) {
        if (cellDrawn[i] == 0 && cellAge[i] < maxGlowAge)
            quadCount++;
    }
    return quadCount;
}

void SingleLayerRenderer::renderAll(MatrixRainVertex* verts, uint16_t* ixBuf,
                                    int& vi, int& ii,
                                    const RainSimulation& sim,
                                    const AtlasView& atlas,
                                    std::vector<uint8_t>& cellDrawn,
                                    std::vector<int>& sortOrderScratch,
                                    std::vector<uint32_t>& streamColorScratch,
                                    float width, float height,
                                    uint32_t baseVertexColor,
                                    int glowFade,
                                    bool depthGlow, int depthGlowMin,
                                    const Color& primaryColor,
                                    std::string_view colorMode) const {
    int gridCols = sim.gridCols();
    int gridRows = sim.gridRows();
    float colSp = (gridCols > 1) ? width / gridCols : static_cast<float>(atlas.glyphW);
    float rowSp = (gridRows > 1) ? height / gridRows : static_cast<float>(atlas.glyphH);
    float gw = static_cast<float>(atlas.glyphW);
    float gh = static_cast<float>(atlas.glyphH);

    renderStreamTrails(verts, ixBuf, vi, ii, sim, atlas, cellDrawn,
                       sortOrderScratch, streamColorScratch,
                       colSp, rowSp, gw, gh, primaryColor, colorMode);
    renderResidualCells(verts, ixBuf, vi, ii, sim, atlas, cellDrawn,
                        colSp, rowSp, gw, gh, baseVertexColor,
                        glowFade, depthGlow, depthGlowMin);
    renderGlitchTrails(verts, ixBuf, vi, ii, sim, atlas,
                       colSp, rowSp, gw, gh, baseVertexColor);
    renderMessageFlash(verts, ixBuf, vi, ii, sim, atlas,
                       colSp, rowSp, gw, gh, baseVertexColor);
    renderMessageOverlay(verts, ixBuf, vi, ii, sim, atlas, gw, gh, baseVertexColor);
}

void SingleLayerRenderer::renderStreamTrails(MatrixRainVertex* verts, uint16_t* ixBuf,
                                             int& vi, int& ii,
                                             const RainSimulation& sim,
                                             const AtlasView& atlas,
                                             std::vector<uint8_t>& cellDrawn,
                                             std::vector<int>& sortOrderScratch,
                                             std::vector<uint32_t>& streamColorScratch,
                                             float colSp, float rowSp, float gw, float gh,
                                             const Color& primaryColor,
                                             std::string_view colorMode) const {
    int gridCols = sim.gridCols(), gridRows = sim.gridRows();
    const auto& streams = sim.streams();
    const auto& charGrid = sim.charGrid();
    const auto& glitchBright = sim.glitchBright();
    const auto& messageBright = sim.messageBright();
    bool simGlow = sim.glow(), simInvertTrail = sim.invertTrail(), simMessagePulse = sim.messagePulse();
    int bmapSize = atlas.brightnessMapSize;
    int blevels = atlas.brightnessLevels;
    bool depthOn = sim.depthEnabled();

    auto& order = sortOrderScratch;
    order.resize(streams.size());
    std::iota(order.begin(), order.end(), 0);
    Color baseColor = resolveColor(colorMode, primaryColor);
    uint32_t baseVC = depthOn ? packColor(baseColor) : 0xFFFFFFFFu;
    auto& streamColors = streamColorScratch;
    streamColors.assign(streams.size(), baseVC);
    if (depthOn) {
        std::sort(order.begin(), order.end(), [&streams](int a, int b) {
            return streams[a].depthFactor < streams[b].depthFactor;
        });
        for (int i = 0; i < isize(streams); ++i)
            streamColors[i] = depthColor(streams[i].depthFactor, baseColor, sim.depthIntensity());
    }

    for (int si : order) {
        const auto& s = streams[si];
        if (!s.active) continue;
        uint8_t prio = depthOn ? depthPriority(s.depthFactor) : uint8_t{1};
        for (int step = 0; step < s.trailLength; ++step) {
            int c, r;
            s.trailPos(step, c, r);
            if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;
            int cellIdx = c * gridRows + r;
            if (cellDrawn[cellIdx] >= prio) continue;
            cellDrawn[cellIdx] = prio;

            int dist = SimContext::trailDist(step, s.trailLength, simInvertTrail);
            int bright = (dist < bmapSize) ? atlas.brightnessMap[dist] : blevels - 1;
            if (dist == 0 && simGlow) bright = 0;

            if (s.flashFrames > 0) {
                bright = 0;
            } else {
                int gridIdx = c * gridRows + r;
                if (gridIdx >= 0 && gridIdx < isize(glitchBright) && glitchBright[gridIdx] >= 0)
                    bright = glitchBright[gridIdx];
            }

            int gridIdx = c * gridRows + r;
            if (gridIdx >= 0 && gridIdx < isize(messageBright) && messageBright[gridIdx] > 0) {
                bright = (simMessagePulse && (messageBright[gridIdx] % 4 < 2))
                    ? std::min(2, blevels - 1) : 0;
            }

            float cx = c * colSp, cy = r * rowSp;
            if (depthOn) {
                if (s.depthFactor < 0.93f)
                    cx += colSp * 0.35f;
                if (s.depthFactor < 0.93f) {
                    int minBright = blevels * 2 / 5;
                    bright = std::max(bright, minBright);
                }
                float fadeMod = 1.0f;
                if (s.depthFactor < 0.93f) fadeMod = 0.7f;
                else if (s.depthFactor > 1.07f) fadeMod = 1.3f;
                bright = std::clamp(static_cast<int>(bright * fadeMod), 0, blevels - 1);
            }

            if (gridIdx < 0 || gridIdx >= isize(charGrid)) continue;
            int glyphIdx = charGrid[gridIdx];
            if (glyphIdx < 0) continue;
            int cv = std::min(s.colorVariant, std::max(0, atlas.colorVariants - 1));
            int uvIdx = glyphIdx * blevels * atlas.colorVariants + cv * blevels + bright;
            if (uvIdx < 0 || uvIdx >= atlas.glyphUVsSize) continue;

            const UVRect& uv = atlas.glyphUVs[uvIdx];
            emitQuad(verts, ixBuf, vi, ii,
                     cx, cy, gw, gh,
                     uv.x, uv.y,
                     uv.x + uv.w, uv.y + uv.h,
                     streamColors[si]);
        }
    }
}

void SingleLayerRenderer::renderResidualCells(MatrixRainVertex* verts, uint16_t* ixBuf,
                                              int& vi, int& ii,
                                              const RainSimulation& sim,
                                              const AtlasView& atlas,
                                              const std::vector<uint8_t>& cellDrawn,
                                              float colSp, float rowSp, float gw, float gh,
                                              uint32_t baseVertexColor,
                                              int glowFade, bool depthGlow, int depthGlowMin) const {
    int gridCols = sim.gridCols(), gridRows = sim.gridRows();
    const auto& charGrid = sim.charGrid();
    const auto& cellAge = sim.cellAge();
    int bmapSize = atlas.brightnessMapSize;
    int blevels = atlas.brightnessLevels;

    int maxGlowAge = (glowFade <= 0) ? 0
                                      : std::min(bmapSize, std::max(4, bmapSize * glowFade / 100));
    for (int idx = 0; idx < isize(cellAge); ++idx) {
        if (cellDrawn[idx] > 0) continue;
        int age = cellAge[idx];
        if (age >= maxGlowAge) continue;

        int c = idx / gridRows, r = idx % gridRows;
        if (c >= gridCols) continue;

        int glyphIdx = charGrid[idx];
        if (glyphIdx < 0) continue;
        int bright = atlas.brightnessMap[age];
        int baseCV = atlas.hasDepthVariants ? atlas.depthVariantBase : 0;
        int uvIdx = glyphIdx * blevels * atlas.colorVariants + baseCV * blevels + bright;
        if (uvIdx < 0 || uvIdx >= atlas.glyphUVsSize) continue;

        float qx = c * colSp, qy = r * rowSp, qw = gw, qh = gh;
        if (depthGlow) {
            float ageFrac = static_cast<float>(age) / std::max(1, maxGlowAge);
            float minScale = depthGlowMin / 100.0f;
            float scale = 1.0f - ageFrac * (1.0f - minScale);
            qw = gw * scale;
            qh = gh * scale;
            qx += (gw - qw) * 0.5f;
            qy += (gh - qh) * 0.5f;
        }

        const UVRect& uv = atlas.glyphUVs[uvIdx];
        emitQuad(verts, ixBuf, vi, ii,
                 qx, qy, qw, qh,
                 uv.x, uv.y,
                 uv.x + uv.w, uv.y + uv.h,
                 baseVertexColor);
    }
}

void SingleLayerRenderer::renderGlitchTrails(MatrixRainVertex* verts, uint16_t* ixBuf,
                                             int& vi, int& ii,
                                             const RainSimulation& sim,
                                             const AtlasView& atlas,
                                             float colSp, float rowSp, float gw, float gh,
                                             uint32_t baseVertexColor) const {
    int gridCols = sim.gridCols(), gridRows = sim.gridRows();
    const auto& charGrid = sim.charGrid();
    const auto& glitchTrails = sim.glitchTrails();

    for (const auto& gt : glitchTrails) {
        for (int step = 0; step < gt.length; ++step) {
            int c = gt.col - step * gt.dx, r = gt.row - step * gt.dy;
            if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;

            int gridIdx = c * gridRows + r;
            if (gridIdx < 0 || gridIdx >= isize(charGrid)) continue;
            int glyphIdx = charGrid[gridIdx];
            if (glyphIdx < 0) continue;
            int cv = std::min(gt.colorVariant, std::max(0, atlas.colorVariants - 1));
            int uvIdx = glyphIdx * atlas.brightnessLevels * atlas.colorVariants
                      + cv * atlas.brightnessLevels;  // bright = 0 (full)
            if (uvIdx < 0 || uvIdx >= atlas.glyphUVsSize) continue;

            const UVRect& uv = atlas.glyphUVs[uvIdx];
            emitQuad(verts, ixBuf, vi, ii,
                     c * colSp, r * rowSp, gw, gh,
                     uv.x, uv.y,
                     uv.x + uv.w, uv.y + uv.h,
                     baseVertexColor);
        }
    }
}

void SingleLayerRenderer::renderMessageFlash(MatrixRainVertex* verts, uint16_t* ixBuf,
                                             int& vi, int& ii,
                                             const RainSimulation& sim,
                                             const AtlasView& atlas,
                                             float colSp, float rowSp, float gw, float gh,
                                             uint32_t baseVertexColor) const {
    int gridCols = sim.gridCols(), gridRows = sim.gridRows();
    const auto& charGrid = sim.charGrid();
    const auto& messageBright = sim.messageBright();
    const auto& messageColor = sim.messageColor();
    bool simMessagePulse = sim.messagePulse();

    for (int idx = 0; idx < isize(messageBright); ++idx) {
        if (messageBright[idx] <= 0) continue;
        int c = idx / gridRows, r = idx % gridRows;
        if (c >= gridCols || r >= gridRows) continue;

        int glyphIdx = charGrid[idx];
        if (glyphIdx < 0) continue;
        int cv = (idx < isize(messageColor))
            ? std::min(messageColor[idx], std::max(0, atlas.colorVariants - 1))
            : 0;
        int bright = (simMessagePulse && (messageBright[idx] % 4 < 2))
            ? std::min(2, atlas.brightnessLevels - 1) : 0;

        int uvIdx = glyphIdx * atlas.brightnessLevels * atlas.colorVariants
                  + cv * atlas.brightnessLevels + bright;
        if (uvIdx < 0 || uvIdx >= atlas.glyphUVsSize) continue;

        const UVRect& uv = atlas.glyphUVs[uvIdx];
        emitQuad(verts, ixBuf, vi, ii,
                 c * colSp, r * rowSp, gw, gh,
                 uv.x, uv.y,
                 uv.x + uv.w, uv.y + uv.h,
                 baseVertexColor);
    }
}

void SingleLayerRenderer::renderMessageOverlay(MatrixRainVertex* verts, uint16_t* ixBuf,
                                               int& vi, int& ii,
                                               const RainSimulation& sim,
                                               const AtlasView& atlas,
                                               float gw, float gh,
                                               uint32_t baseVertexColor) const {
    const auto& messageOverlay = sim.messageOverlay();
    bool simMessagePulse = sim.messagePulse();

    for (const auto& mc : messageOverlay) {
        if (mc.glyphIdx < 0) continue;
        int uvIdx = mc.glyphIdx * atlas.brightnessLevels * atlas.colorVariants
                  + std::min(mc.colorVariant, std::max(0, atlas.colorVariants - 1)) * atlas.brightnessLevels;
        if (simMessagePulse && (mc.framesLeft % 4 < 2))
            uvIdx += std::min(2, atlas.brightnessLevels - 1);
        if (uvIdx < 0 || uvIdx >= atlas.glyphUVsSize) continue;

        const UVRect& uv = atlas.glyphUVs[uvIdx];
        emitQuad(verts, ixBuf, vi, ii,
                 mc.px, mc.py, gw, gh,
                 uv.x, uv.y,
                 uv.x + uv.w, uv.y + uv.h,
                 baseVertexColor);
    }
}

}  // namespace matrixrain
