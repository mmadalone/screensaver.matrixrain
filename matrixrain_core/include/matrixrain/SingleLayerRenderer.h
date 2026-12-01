// Copyright (c) 2026 madalone. Single-layer Matrix rain renderer.
// Pure C++, stateless. By-value member on engine wrappers.
//
// THREAD CONTRACT
//   All methods called from the wrapper's render path (UCR3: render thread,
//   main thread blocked at QSG sync; Kodi: addon Render() callback). Methods
//   are const + take all state by parameter — no cross-frame data, no signals.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "RainSimulation.h"
#include "Types.h"
#include "Vertex.h"

namespace matrixrain {

class SingleLayerRenderer {
 public:
    SingleLayerRenderer() = default;
    ~SingleLayerRenderer() = default;

    // Count visible quads for the single-layer path. Resets cellDrawn and
    // fills it with priority bytes for occlusion testing as a side effect —
    // caller MUST clear cellDrawn between countVisibleQuads and renderAll.
    int countVisibleQuads(const RainSimulation& sim,
                          const AtlasView& atlas,
                          std::vector<uint8_t>& cellDrawn,
                          std::vector<int>& sortOrderScratch,
                          int glowFade) const;

    // Render the full single-layer pass: stream trails → residual cells →
    // glitch trails → message flash → message overlay.
    void renderAll(MatrixRainVertex* verts, uint16_t* ixBuf,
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
                   std::string_view colorMode) const;

 private:
    void renderStreamTrails(MatrixRainVertex* verts, uint16_t* ixBuf, int& vi, int& ii,
                            const RainSimulation& sim, const AtlasView& atlas,
                            std::vector<uint8_t>& cellDrawn,
                            std::vector<int>& sortOrderScratch,
                            std::vector<uint32_t>& streamColorScratch,
                            float colSp, float rowSp, float gw, float gh,
                            const Color& primaryColor, std::string_view colorMode) const;

    void renderResidualCells(MatrixRainVertex* verts, uint16_t* ixBuf, int& vi, int& ii,
                             const RainSimulation& sim, const AtlasView& atlas,
                             const std::vector<uint8_t>& cellDrawn,
                             float colSp, float rowSp, float gw, float gh,
                             uint32_t baseVertexColor,
                             int glowFade, bool depthGlow, int depthGlowMin) const;

    void renderGlitchTrails(MatrixRainVertex* verts, uint16_t* ixBuf, int& vi, int& ii,
                            const RainSimulation& sim, const AtlasView& atlas,
                            float colSp, float rowSp, float gw, float gh,
                            uint32_t baseVertexColor) const;

    void renderMessageFlash(MatrixRainVertex* verts, uint16_t* ixBuf, int& vi, int& ii,
                            const RainSimulation& sim, const AtlasView& atlas,
                            float colSp, float rowSp, float gw, float gh,
                            uint32_t baseVertexColor) const;

    void renderMessageOverlay(MatrixRainVertex* verts, uint16_t* ixBuf, int& vi, int& ii,
                              const RainSimulation& sim, const AtlasView& atlas,
                              float gw, float gh,
                              uint32_t baseVertexColor) const;
};

}  // namespace matrixrain
