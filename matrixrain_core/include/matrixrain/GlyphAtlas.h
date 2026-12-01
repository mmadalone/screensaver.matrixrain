// Copyright (c) 2026 madalone. FreeType-backed glyph atlas for the Matrix rain engine.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/glyphatlas.{h,cpp}: same atlas layout, same color
// variant generation, same brightness map, same UV computation — but raster path
// is FreeType instead of QFont/QPainter/QFontDatabase. Result lands in a Qt-free
// `matrixrain::Image` (ARGB premul, BGRA byte order LE) for direct GPU upload.
//
// The class owns CPU-side state (atlas pixels, UV table, brightness map) and
// publishes a read-only `AtlasView` to engine code. FreeType resources are hidden
// behind a PIMPL — consumers don't pull `<freetype.h>` through this header.

#pragma once

#include "matrixrain/Types.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace matrixrain {

class GlyphAtlas {
 public:
    GlyphAtlas();
    ~GlyphAtlas();

    // Owns FreeType handles -- non-copyable, movable.
    GlyphAtlas(const GlyphAtlas&) = delete;
    GlyphAtlas& operator=(const GlyphAtlas&) = delete;
    GlyphAtlas(GlyphAtlas&&) noexcept;
    GlyphAtlas& operator=(GlyphAtlas&&) noexcept;

    // Load a TrueType/OpenType face from disk and register it under `alias`.
    // Subsequent build() calls select faces by charset (alias "cjk" for katakana,
    // "mono" otherwise). Idempotent per alias. Returns false on file/parse error.
    bool loadFont(std::string_view alias, std::string_view fontPath);

    // Rebuild atlas image + metadata. Mirrors UCR3 GlyphAtlas::build line-for-line:
    // - same color variant counts (rainbow=12@8, rainbow_gradient/neon=24@6, mono=1@16)
    // - same neon hue table (curated, brown-zone skipped)
    // - same square-cell sizing (`glyphH = max(fm.height, fontSize)`, `glyphW = glyphH`)
    // - same step ratios (charStep=0.85*fontSize, messageStep=0.55*fontSize)
    // - same brightness pow(fadeRate, level) ramp + 128-entry brightness map
    // - same messageGlyphOffset semantics (offset = primary glyph count for non-ASCII charsets)
    void build(Color color, std::string_view colorMode,
               int fontSize, std::string_view charset, float fadeRate,
               bool depthEnabled = false, int depthIntensity = 50,
               int maxTextureSize = 0, int glyphSpacingPct = 85);

    // Same metadata as build() but skips raster -- used on the cache-hit path
    // where the combined atlas image is loaded from a .atlas binary.
    void buildMetricsOnly(Color color, std::string_view colorMode,
                          int fontSize, std::string_view charset, float fadeRate,
                          bool depthEnabled = false, int depthIntensity = 50,
                          int maxTextureSize = 0, int glyphSpacingPct = 85);

    // Multi-layer atlas compositing: shift this layer's UVs into a combined texture.
    // Mutates the internal UV table in place (AtlasView previously returned remains
    // valid; pointer stability is guaranteed -- only element values change).
    void remapUVs(int yPixelOffset, int combinedW, int combinedH);

    // Disk cache I/O. Format: 64-byte fixed header + brightnessMap[] + glyphUVs[]
    // + pixels[]. Magic = "MRAT", version = 1. See PLAN.md §9 for the byte-level
    // spec. saveToFile produces a self-describing file; loadFromFile populates
    // ALL state directly without invoking FreeType. Returns false on any header
    // mismatch / size disagreement / I/O failure -- caller falls back to build().
    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

    // Read-only POD view -- preferred consumer interface for engine code.
    // Lifetime: pointers reference internal storage, valid through the next build()/
    // buildMetricsOnly() call (which may resize the vectors).
    AtlasView view() const noexcept;

    // CPU pixel buffer (ARGB premul, BGRA LE byte order). For Kodi GL upload.
    const Image& image() const noexcept { return m_image; }

    // Move pixels out (frees CPU memory after GPU upload). image() is empty afterwards.
    Image takeImage() noexcept;

    bool isBuilt() const noexcept { return m_glyphCount > 0; }

    int atlasW() const noexcept { return m_atlasW; }
    int atlasH() const noexcept { return m_atlasH; }
    int glyphW() const noexcept { return m_glyphW; }
    int glyphH() const noexcept { return m_glyphH; }
    int charStepW() const noexcept { return m_charStepW; }
    int charStepH() const noexcept { return m_charStepH; }
    int messageStepW() const noexcept { return m_messageStepW; }
    int glyphCount() const noexcept { return m_glyphCount; }
    int brightnessLevels() const noexcept { return m_brightnessLevels; }
    int colorVariants() const noexcept { return m_colorVariants; }
    bool hasDepthVariants() const noexcept { return m_hasDepthVariants; }
    int depthVariantBase() const noexcept { return m_depthVariantBase; }
    int messageGlyphOffset() const noexcept { return m_messageGlyphOffset; }

    const std::vector<int>& brightnessMap() const noexcept { return m_brightnessMap; }
    const std::vector<UVRect>& glyphUVs() const noexcept { return m_glyphUVs; }

 private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    Image m_image;
    std::vector<UVRect> m_glyphUVs;
    std::vector<int> m_brightnessMap;

    int m_atlasW{0};
    int m_atlasH{0};
    int m_glyphW{0};
    int m_glyphH{0};
    int m_charStepW{0};
    int m_charStepH{0};
    int m_messageStepW{0};
    int m_glyphCount{0};
    int m_brightnessLevels{16};
    int m_colorVariants{1};
    bool m_hasDepthVariants{false};
    int m_depthVariantBase{0};
    int m_messageGlyphOffset{0};
};

}  // namespace matrixrain
