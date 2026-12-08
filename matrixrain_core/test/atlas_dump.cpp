// Copyright (c) 2026 madalone. Phase 2 visual gate harness for matrixrain_core.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads a font, builds a single-layer GlyphAtlas via AtlasBuilder, and dumps the
// rasterized atlas to a PPM file (no PNG dep -- any image viewer reads PPM).
//
// Per PLAN.md §14 P2 gate: build atlas at fontSize=16 with charset=katakana,
// dump to PNG/PPM, eyeball glyph quality. Pass = "katakana looks like katakana,
// brightness ramp is smooth."
//
// Usage: ./atlas_dump [<fontPath> [<fontSize> [<charset> [<colorMode> [<outPath>]]]]]

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

namespace {

bool writePpm(const std::string& path, const matrixrain::Image& img) {
    if (img.width <= 0 || img.height <= 0 || img.pixels.empty()) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << "P6\n" << img.width << " " << img.height << "\n255\n";
    // Atlas is ARGB premul / BGRA byte order. PPM is RGB -- skip alpha
    // (transparent pixels read as black, which matches the "blank canvas").
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(img.width)
                                + static_cast<size_t>(x)) * 4;
            const unsigned char b = img.pixels[idx + 0];
            const unsigned char g = img.pixels[idx + 1];
            const unsigned char r = img.pixels[idx + 2];
            f.put(static_cast<char>(r));
            f.put(static_cast<char>(g));
            f.put(static_cast<char>(b));
        }
    }
    return static_cast<bool>(f);
}

}  // namespace

int main(int argc, char* argv[]) {
    using namespace matrixrain;

    const char* defaultFont =
        "/home/madalone/_Claude_projects/matrix_screensaver/UC-Remote-UI/"
        "deploy/config/NotoSansMonoCJKjp.otf";

    const std::string fontPath  = (argc > 1) ? argv[1] : defaultFont;
    const int         fontSize  = (argc > 2) ? std::atoi(argv[2]) : 16;
    const std::string charset   = (argc > 3) ? argv[3] : "katakana";
    const std::string colorMode = (argc > 4) ? argv[4] : "green";
    const std::string outPath   = (argc > 5) ? argv[5] : "/tmp/matrixrain_atlas.ppm";
    const std::string symbols   = (argc > 6) ? argv[6] : "";  // the snowflakes font, for charset "snow"

    std::printf("atlas_dump: font=%s size=%d charset=%s color=%s\n",
                fontPath.c_str(), fontSize, charset.c_str(), colorMode.c_str());

    GlyphAtlas atlas;
    bool fontOk = atlas.loadFont("cjk", fontPath);
    fontOk = atlas.loadFont("mono", fontPath) && fontOk;
    if (!fontOk) {
        std::fprintf(stderr, "atlas_dump: failed to load font %s\n", fontPath.c_str());
        return 1;
    }
    if (!symbols.empty() && !atlas.loadFont("symbols", symbols)) {
        std::fprintf(stderr, "atlas_dump: failed to load font %s\n", symbols.c_str());
        return 1;
    }

    AtlasInputs inputs;
    inputs.color        = Color{0x00, 0xFF, 0x41};
    inputs.colorMode    = colorMode;
    inputs.fontSize     = fontSize;
    inputs.charset      = charset;
    inputs.fadeRate     = 0.88f;
    inputs.depthEnabled = false;

    AtlasBuildResult r = AtlasBuilder::buildSingle(atlas, inputs);
    std::printf("atlas_dump: built in %lld ms (cacheHit=%d, raster=%lld ms)\n",
                static_cast<long long>(r.totalMs),
                r.cacheHit ? 1 : 0,
                static_cast<long long>(r.rasterMs));
    std::printf("atlas_dump: atlas %dx%d  glyphs=%d  brightness=%d  variants=%d  msgOff=%d\n",
                atlas.atlasW(), atlas.atlasH(), atlas.glyphCount(),
                atlas.brightnessLevels(), atlas.colorVariants(),
                atlas.messageGlyphOffset());

    if (!atlas.isBuilt()) {
        std::fprintf(stderr, "atlas_dump: atlas not built\n");
        return 1;
    }
    if (!writePpm(outPath, atlas.image())) {
        std::fprintf(stderr, "atlas_dump: failed to write %s\n", outPath.c_str());
        return 1;
    }
    std::printf("atlas_dump: wrote %s\n", outPath.c_str());
    std::printf("atlas_dump: view with: feh %s   |   display %s   |   eog %s\n",
                outPath.c_str(), outPath.c_str(), outPath.c_str());
    return 0;
}
