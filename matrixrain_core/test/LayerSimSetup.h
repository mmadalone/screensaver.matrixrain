// Copyright (c) 2026 madalone. Shared test set-up: one Rain-layers layer's simulation, as LayerPipeline sets it up.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "TestAccess.h"

#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <cmath>

namespace mrtest {

// One Rain-layers layer (0 far, 1 mid, 2 near) set up the way LayerPipeline does it, primary sim at its defaults
// (speed 1.0, trail 25). Seeded, then initStreams(480, height). Mirrors the remote's setupLayerSim
// (test_matrixrain.cpp); the atlas is metrics only, without a font (cell = font size, step = font size x 0.85).
inline void setupLayerSim(matrixrain::RainSimulation& sim, matrixrain::GlyphAtlas& atlas, int layerIdx, int font,
                          float density, const char* dir, int height = 800, const char* colorMode = "green",
                          unsigned seed = 42) {
    static constexpr float fontScales[]    = {matrixrain::LAYER_FAR_FONT_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_FONT_SCALE};
    static constexpr float speedScales[]   = {matrixrain::LAYER_FAR_SPEED_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_SPEED_SCALE};
    static constexpr float densityScales[] = {matrixrain::LAYER_FAR_DENSITY_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_DENSITY_SCALE};
    static constexpr int   trailPcts[]     = {matrixrain::LAYER_FAR_TRAIL_PCT, 100, matrixrain::LAYER_NEAR_TRAIL_PCT};
    sim.setSpeed(1.0f * speedScales[layerIdx]);
    sim.setDensity(density * densityScales[layerIdx]);
    sim.setTrailLength(25 * trailPcts[layerIdx] / 100);
    sim.setDirection(dir);
    if (layerIdx != 1) {
        sim.setGlitch(false);
        sim.setGlitchChaos(false);
        sim.setMessagesEnabled(false);
        sim.setSubliminal(false);
    }
    const int layerFont = std::max(8, static_cast<int>(std::lround(font * fontScales[layerIdx])));
    atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, colorMode, layerFont, sim.charset(), 0.88f);
    matrixrain::TestAccess::rng(sim).seed(seed);
    sim.initStreams(480.0f, static_cast<float>(height), atlas.view());
}

}  // namespace mrtest
