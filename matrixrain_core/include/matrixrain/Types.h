// Copyright (c) 2026 madalone. POD types shared across the Qt-free engine core.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// matrixrain_core has no Qt dependency. These POD replacements stand in for
// QColor / QRectF / QImage / QString contracts at the engine boundary. Wrappers
// (UCR3 Qt, Kodi GLES) translate at the seam.

#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace matrixrain {

// 8-bit per channel RGBA, R first, alpha last. Matches the byte order used
// when this color is later packed for vertex output (see Vertex.h packColor).
struct Color {
    uint8_t r{0};
    uint8_t g{0};
    uint8_t b{0};
    uint8_t a{255};

    constexpr Color() = default;
    constexpr Color(uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca = 255)
        : r(cr), g(cg), b(cb), a(ca) {}

    constexpr int red()   const { return r; }
    constexpr int green() const { return g; }
    constexpr int blue()  const { return b; }
    constexpr int alpha() const { return a; }
};

// Float UV rectangle. Replaces QRectF in atlas-glyph metadata where the values
// are normalized texture coordinates in [0, 1].
struct UVRect {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};

    constexpr UVRect() = default;
    constexpr UVRect(float ux, float uy, float uw, float uh)
        : x(ux), y(uy), w(uw), h(uh) {}

    constexpr float left()   const { return x; }
    constexpr float top()    const { return y; }
    constexpr float right()  const { return x + w; }
    constexpr float bottom() const { return y + h; }
};

// CPU-side image buffer (replaces QImage at the engine boundary). Pixels are
// 32-bit ARGB premultiplied, packed as four bytes [B, G, R, A] in little-endian
// memory order — i.e. the same layout QImage::Format_ARGB32_Premultiplied uses
// on little-endian platforms (UCR3 ARM64 + RPi5 are both LE; matters for
// FreeType atlas → Kodi GL upload in Phase 2).
struct Image {
    int width{0};
    int height{0};
    std::vector<uint8_t> pixels;  // size = width * height * 4

    bool empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
};

// Read-only POD view of a glyph atlas. Engine-side code consumes this instead
// of dereferencing a Qt-bound GlyphAtlas. The wrapper layer (UCR3 / Kodi)
// constructs an AtlasView once per build / upload from its concrete atlas.
//
// Lifetime: pointer fields (brightnessMap, glyphUVs) reference storage owned by
// the underlying GlyphAtlas implementation. Caller must keep that alive for the
// duration of any engine call that takes the AtlasView.
struct AtlasView {
    int glyphW{0};
    int glyphH{0};
    int charStepW{0};         // tight advance width (charset-dependent)
    int charStepH{0};         // tight advance height (no leading)
    int messageStepW{0};      // ASCII advance width for messages
    int glyphCount{0};
    int brightnessLevels{16};
    int colorVariants{1};
    bool hasDepthVariants{false};
    int depthVariantBase{0};  // index of normal/base color variant
    int messageGlyphOffset{0};
    int atlasW{0};
    int atlasH{0};

    const int*    brightnessMap{nullptr};   // size brightnessMapSize
    int           brightnessMapSize{0};
    const UVRect* glyphUVs{nullptr};        // size glyphUVsSize
    int           glyphUVsSize{0};

    bool isBuilt() const { return glyphCount > 0 && glyphW > 0 && glyphH > 0; }
};

// Resolve a color preset by name (mirrors GlyphAtlas::resolveColor in legacy
// Qt-bound code). "rainbow"/"rainbow_gradient"/"neon" return white (atlas
// renders these modes white and applies hue per-vertex). Known preset names —
// "green", "blue", "red", "amber", "white", "purple" — return their canonical
// values from s_colorPresets in src/ui/glyphatlas.cpp:40-44. Unknown names
// return `fallback`.
Color resolveColor(std::string_view colorMode, Color fallback);

// The Christmas colour modes "snow", "candy" and "lights": a fixed list of colours, one atlas colour variant each
// (streams, sparks, ripples and squares pick among them like rainbow mode's hues). count 0 for every other mode.
struct FixedPalette {
    const Color* colors{nullptr};
    int count{0};
};
FixedPalette fixedPalette(std::string_view colorMode);

// True for the colour modes drawn from a multi-colour atlas (rainbow, rainbow_gradient, neon and the fixed palettes).
bool isMultiHueMode(std::string_view colorMode);

}  // namespace matrixrain
