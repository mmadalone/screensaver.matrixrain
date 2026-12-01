// Copyright (c) 2026 madalone. Atlas builder + cache-key hashing for the engine.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/matrixrain/atlasbuilder.{h,cpp}. Two changes:
// (1) SHA1 (QCryptographicHash) → FNV-1a 64-bit (no third-party dep, deterministic).
// (2) Adds optional on-disk .atlas cache layered atop the in-memory cache.
//
// The class is all-static -- single-threaded, main-thread only, mirrors UCR3's
// thread contract (see UCR3 atlasbuilder.h lines 4-9 for the original).

#pragma once

#include "matrixrain/Types.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace matrixrain {

class GlyphAtlas;

// Inputs to an atlas build. Matches UCR3 AtlasInputs (atlasbuilder.h:24-32) but
// translated to Qt-free types (Color / std::string / float).
struct AtlasInputs {
    Color       color{};
    std::string colorMode{"green"};
    int         fontSize{16};
    std::string charset{"katakana"};
    float       fadeRate{0.88f};
    bool        depthEnabled{false};
    int         depthIntensity{50};
    // GPU texture size cap. 0 = unlimited (caller didn't query GL_MAX_TEXTURE_SIZE).
    // When non-zero, GlyphAtlas::build clamps brightness levels (and as last resort
    // glyph cell size) so the atlas image fits within maxTextureSize on both axes.
    // Excluded from cacheKey on purpose — it's a render-time GPU property, not
    // part of the atlas's logical content; caching is keyed by visible config only.
    int         maxTextureSize{0};
    // Inter-glyph spacing as % of fontSize (default 85 mirrors UCR3 GRID_STEP_RATIO).
    // Lower = tighter cells = more glyph columns per screen width.
    int         glyphSpacingPct{85};
};

// Output of buildSingle: phase timings + cache-hit flag. Mirrors UCR3
// AtlasBuildResult (atlasbuilder.h:36-41); qint64 → int64_t.
struct AtlasBuildResult {
    bool    cacheHit{false};
    int64_t cacheKeyMs{0};
    int64_t rasterMs{0};   // FreeType wall-clock (zero on cache hit)
    int64_t totalMs{0};
};

class AtlasBuilder {
 public:
    // FNV-1a 64-bit hash of the canonical 6-input string. Returns 16-char
    // lowercase hex. The 6 inputs (color, colorMode, fontSize, charset, fadeRate,
    // depthEnabled) match UCR3 atlasbuilder.cpp:13-22 byte-for-byte at the input
    // level -- depthIntensity is intentionally excluded because GlyphAtlas::build
    // ignores it (atlas content is invariant; including it would cause spurious
    // cache misses).
    static std::string cacheKey(const AtlasInputs& inputs);

    // Build outAtlas, hitting the in-memory cache (process-scoped) and optional
    // disk cache before falling back to a fresh FreeType raster:
    //
    //   1. In-memory hit  : key == s_lastKey AND outAtlas.isBuilt()  -> no work
    //   2. Disk hit       : cacheDir non-empty AND outAtlas.loadFromFile(path)
    //   3. Cache miss     : outAtlas.build() -> if cacheDir, outAtlas.saveToFile()
    //
    // outAtlas must already have any required fonts loaded via loadFont().
    static AtlasBuildResult buildSingle(GlyphAtlas& outAtlas, const AtlasInputs& inputs,
                                        std::string_view cacheDir = {});

 private:
    // Process-scoped one-slot cache key. The screensaver only ever has one
    // active atlas at a time; settings changes invalidate. Storing the key
    // string (rather than a copy of the atlas) sidesteps GlyphAtlas's
    // non-copyable PIMPL contract while preserving the same cache-hit pattern
    // for the only consumer that matters (caller owns outAtlas across calls).
    static std::string s_lastKey;
};

}  // namespace matrixrain
