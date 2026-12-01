// Copyright (c) 2026 madalone. A font-free AtlasView for simulation and renderer tests.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The simulation only reads the atlas' metrics (cell step, glyph count, brightness levels, colour variants, the
// brightness map); the renderer also reads the UV table. This stands in for a GlyphAtlas so tests need no font.

#pragma once

#include "matrixrain/Types.h"

#include <cstddef>
#include <vector>

namespace mrtest {

struct MockAtlas {
    int glyphW           = 16;
    int glyphH           = 16;
    int charStepW        = 14;
    int charStepH        = 14;
    int messageStepW     = 9;
    int glyphCount       = 8;
    int brightnessLevels = 16;
    int colorVariants    = 1;

    std::vector<int>                brightnessMap;
    std::vector<matrixrain::UVRect> glyphUVs;

    MockAtlas() { rebuildTables(); }

    // Call after changing glyphCount, brightnessLevels or colorVariants.
    void rebuildTables() {
        brightnessMap.assign(128, brightnessLevels - 1);
        for (int i = 0; i < brightnessLevels && i < static_cast<int>(brightnessMap.size()); ++i)
            brightnessMap[static_cast<std::size_t>(i)] = i;
        glyphUVs.assign(static_cast<std::size_t>(glyphCount * brightnessLevels * colorVariants),
                        matrixrain::UVRect{0.0f, 0.0f, 0.125f, 0.125f});
    }

    matrixrain::AtlasView view() const {
        matrixrain::AtlasView v{};
        v.glyphW             = glyphW;
        v.glyphH             = glyphH;
        v.charStepW          = charStepW;
        v.charStepH          = charStepH;
        v.messageStepW       = messageStepW;
        v.glyphCount         = glyphCount;
        v.brightnessLevels   = brightnessLevels;
        v.colorVariants      = colorVariants;
        v.hasDepthVariants   = false;
        v.depthVariantBase   = 0;
        v.messageGlyphOffset = 0;
        v.atlasW             = 128;
        v.atlasH             = 128;
        v.brightnessMap      = brightnessMap.data();
        v.brightnessMapSize  = static_cast<int>(brightnessMap.size());
        v.glyphUVs           = glyphUVs.data();
        v.glyphUVsSize       = static_cast<int>(glyphUVs.size());
        return v;
    }
};

}  // namespace mrtest
