// Copyright (c) 2026 madalone. Frame-cost benchmark: the add-on's per-frame CPU work at given settings.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs what CMatrixRainScreensaver::Render() does on the CPU (layer sync + rain step, quad count, vertex fill) for
// a 1920x1080 screen and prints the mean and worst time per frame. Not a CTest target: a manual tool to compare
// builds on the Raspberry Pi (no GL needed).
//
//   bench_frame <font.otf> [layers 0|1] [fontSize] [glyphSpacing] [density%] [frames] [colorMode]
// Defaults are the Kodi box's settings: Rain layers and Color layers on, font 28, spacing 64, density 100,
// glitch + chaos + messages + subliminals on.

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"
#include "matrixrain/SingleLayerRenderer.h"
#include "matrixrain/Types.h"
#include "matrixrain/Vertex.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
    using namespace matrixrain;
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <font.otf> [layers 0|1] [fontSize] [spacing] [density%%] [frames] [colorMode]\n", argv[0]);
        return 2;
    }
    const char* font   = argv[1];
    const bool layers  = argc > 2 ? std::atoi(argv[2]) != 0 : true;
    const int fontSize = argc > 3 ? std::atoi(argv[3]) : 28;
    const int spacing  = argc > 4 ? std::atoi(argv[4]) : 64;
    const int density  = argc > 5 ? std::atoi(argv[5]) : 100;
    const int frames   = argc > 6 ? std::atoi(argv[6]) : 600;
    constexpr float W = 1920.0f, H = 1080.0f;

    AtlasInputs in;
    in.color = Color{0x00, 0xFF, 0x41};
    in.colorMode = (argc > 7) ? argv[7] : "green";
    in.fontSize = fontSize;
    in.charset = "katakana";
    in.fadeRate = 0.85f;
    in.depthEnabled = true;
    in.maxTextureSize = 4096;
    in.glyphSpacingPct = spacing;

    RainSimulation sim;
    sim.setSpeed(0.6f);
    sim.setDensity(static_cast<float>(density) / 100.0f);
    sim.setTrailLength(25);
    sim.setDepthEnabled(true);
    sim.setGlitch(true);
    sim.setGlitchChaos(true);
    sim.setGlitchChaosFrequency(100);
    sim.setMessages(U"WAKE UP,FOLLOW THE WHITE RABBIT");
    sim.setMessagesEnabled(true);
    sim.setMessageInterval(5);
    sim.setSubliminal(true);

    GlyphAtlas atlas;
    atlas.loadFont("cjk", font);
    atlas.loadFont("mono", font);
    AtlasBuilder::buildSingle(atlas, in);
    sim.initStreams(W, H, atlas.view());

    LayerPipeline pipe;
    if (layers) {
        pipe.setEnabled(true);
        pipe.loadFont("cjk", font);
        pipe.loadFont("mono", font);
        BuildTimings t;
        pipe.build(in, t);
        pipe.syncLayerConfig(sim, 30);
        pipe.initAllLayers(W, H);
    }

    SingleLayerRenderer renderer;
    std::vector<MatrixRainVertex> verts;
    std::vector<uint16_t> indices;
    std::vector<uint8_t> cellDrawn;
    std::vector<int> sortOrder;
    std::vector<uint32_t> streamColors;
    const Color primary{0x00, 0xFF, 0x41};

    double sumUs = 0.0, worstUs = 0.0;
    long long quads = 0;
    for (int f = 0; f < frames; ++f) {
        const auto t0 = std::chrono::steady_clock::now();
        if (layers) {
            pipe.syncLayerConfig(sim, 30);
            pipe.advanceTick();
        }
        sim.advanceSimulation(atlas.view());
        int n = layers ? pipe.countVisibleQuads(50, sortOrder)
                       : renderer.countVisibleQuads(sim, atlas.view(), cellDrawn, sortOrder, 50);
        n = std::min(n, MAX_EMIT_VERTICES / 4);
        if (static_cast<int>(verts.size()) < n * 4) verts.resize(static_cast<std::size_t>(n) * 4);
        if (static_cast<int>(indices.size()) < n * 6) indices.resize(static_cast<std::size_t>(n) * 6);
        int vi = 0, ii = 0;
        if (n > 0) {
            if (layers) {
                pipe.renderAll(verts.data(), indices.data(), vi, ii, W, H, packColor(primary), sortOrder,
                               streamColors, 50, primary, "green");
            } else {
                std::fill(cellDrawn.begin(), cellDrawn.end(), uint8_t{0});
                renderer.renderAll(verts.data(), indices.data(), vi, ii, sim, atlas.view(), cellDrawn, sortOrder,
                                   streamColors, W, H, packColor(primary), 50, false, 40, primary, "green");
            }
        }
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        if (f >= 60) {  // the first two seconds fill the screen
            sumUs += us;
            worstUs = std::max(worstUs, us);
            quads += vi / 4;
        }
    }
    const int measured = std::max(1, frames - 60);
    std::printf("layers=%d font=%d spacing=%d density=%d grid=%dx%d: mean %.2f ms, worst %.2f ms per step+frame, "
                "%lld quads/frame\n",
                layers ? 1 : 0, fontSize, spacing, density, sim.gridCols(), sim.gridRows(), sumUs / measured / 1000.0,
                worstUs / 1000.0, quads / measured);
    return 0;
}
