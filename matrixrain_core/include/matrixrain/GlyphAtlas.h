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

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace matrixrain {

// Approximate ink box of a glyph, in pixels (see GlyphAtlas::inkSize).
struct InkSize {
    float w{0.0f};
    float h{0.0f};
};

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

    // Disk cache I/O. Format version 2: a fixed header (magic "MRAT", version, atlas and cell sizes, glyph count,
    // brightness levels, colour variants, depth and message offsets) + pixels[]. saveToFile writes through a
    // temporary file. loadFromFile needs the metrics laid out first (buildMetricsOnly with the same inputs) and
    // takes only the pixels, after checking that the header matches that layout exactly; false on any mismatch or
    // I/O failure -- the caller falls back to build().
    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);
    // True if the file at `path` is a cache file of the current format (for pruning old ones).
    static bool isCurrentCacheFile(const std::string& path);

    // FNV-1a 64 of the bytes of the font file the given charset is drawn with (0 if no font is loaded); part of
    // the disk-cache key.
    uint64_t fontFingerprint(std::string_view charset) const;

    // The AtlasBuilder cache key of the content this atlas holds ("" after any build/layout until the builder sets
    // it). Per atlas, so one atlas' key can never stand for another's content.
    const std::string& builtKey() const noexcept { return m_builtKey; }
    void setBuiltKey(std::string key) { m_builtKey = std::move(key); }

    // Approximate ink box of a glyph, centred in its glyphW x glyphH quad: 0.85 x 0.85 em for a full-width glyph
    // (kana), 0.55 x 0.85 em for a half-width one (see isHalfWidth). Remote 641f5c6. The em is the size the glyphs
    // are rasterised at (rasterFontSize), and the box is never larger than the cell.
    InkSize inkSize(bool halfWidth) const noexcept { return halfWidth ? m_inkSizeHalf : m_inkSizeFull; }
    // Width class of glyph glyphIdx: true (half width) for ASCII glyphs, i.e. every glyph of the ascii, binary and
    // digits charsets, katakana's ten digits and the appended message glyphs; false for kana and for an index
    // outside the atlas. A per-atlas table built with the layout: lookups never allocate.
    bool isHalfWidth(int glyphIdx) const noexcept {
        return glyphIdx >= 0 && glyphIdx < static_cast<int>(m_halfWidth.size()) &&
               m_halfWidth[static_cast<std::size_t>(glyphIdx)] != 0;
    }
    // Index of the inkless glyph (the message charset's space), or -1 when the atlas has none.
    int blankGlyph() const noexcept { return m_blankGlyph; }

    // The font size the glyphs are rasterised at: the requested size, or less when the GPU texture-size clamp
    // shrank the cells.
    int rasterFontSize() const noexcept { return m_rasterFontSize; }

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
    bool layout(Color color, std::string_view colorMode, int fontSize, std::string_view charset, float fadeRate,
                bool depthEnabled, int maxTextureSize, int glyphSpacingPct, std::vector<Color>* colorsOut);

    // inkSize, the width classes and blankGlyph (remote 641f5c6 setInkMetrics); called by layout() once the cell,
    // the raster font size and m_messageGlyphOffset are set.
    void setInkMetrics(const std::u32string& chars, int msgGlyphCount);

    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::string m_builtKey;
    int m_rasterFontSize{0};
    InkSize m_inkSizeFull;
    InkSize m_inkSizeHalf;
    std::vector<uint8_t> m_halfWidth;  // per glyph (main + message glyphs): 1 = half width
    int m_blankGlyph{-1};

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
