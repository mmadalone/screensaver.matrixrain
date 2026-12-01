// Copyright (c) 2026 madalone. FreeType-backed glyph atlas implementation.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/glyphatlas.cpp. The algorithms (color variants,
// brightness map, UV table, messageGlyphOffset, remapUVs) are line-for-line
// equivalent; the raster path is FreeType FT_Render_Glyph (FT_RENDER_MODE_NORMAL,
// 8-bit alpha) composited into a CPU-side ARGB premul buffer using the same
// BGRA byte order as QImage::Format_ARGB32_Premultiplied on little-endian.

#include "matrixrain/GlyphAtlas.h"

#include "matrixrain/Charsets.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>

namespace matrixrain {

namespace {

// Atlas-related named constants — values mirror UCR3 src/ui/glyphatlas.cpp:19-24.
constexpr int SINGLE_BRIGHTNESS        = 16;
constexpr int RAINBOW_BRIGHTNESS       = 8;
constexpr int RAINBOW_PLUS_BRIGHTNESS  = 6;
constexpr int RAINBOW_HUES             = 12;
constexpr int RAINBOW_PLUS_HUES        = 24;
constexpr int BRIGHTNESS_MAP_SIZE      = 128;

constexpr float GRID_STEP_RATIO    = 0.85f;
constexpr float MESSAGE_STEP_RATIO = 0.55f;

// Wikipedia "HSL and HSV" reference impl. h, s, l in [0, 1]. Replaces
// QColor::fromHslF — used by rainbow / rainbow_gradient / neon color modes.
Color hslToColor(float h, float s, float l) {
    auto hueToChannel = [](float p, float q, float t) -> float {
        if (t < 0.0f) t += 1.0f;
        if (t > 1.0f) t -= 1.0f;
        if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
        if (t < 1.0f / 2.0f) return q;
        if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
        return p;
    };

    float r;
    float g;
    float b;
    if (s == 0.0f) {
        r = g = b = l;
    } else {
        const float q = (l < 0.5f) ? (l * (1.0f + s)) : (l + s - l * s);
        const float p = 2.0f * l - q;
        r = hueToChannel(p, q, h + 1.0f / 3.0f);
        g = hueToChannel(p, q, h);
        b = hueToChannel(p, q, h - 1.0f / 3.0f);
    }

    auto toByte = [](float v) {
        return static_cast<uint8_t>(std::clamp(static_cast<int>(v * 255.0f + 0.5f), 0, 255));
    };
    return Color{toByte(r), toByte(g), toByte(b), 255};
}

}  // namespace

struct GlyphAtlas::Impl {
    FT_Library library{nullptr};
    std::unordered_map<std::string, FT_Face> faces;  // alias -> face

    Impl() {
        if (FT_Init_FreeType(&library) != 0) {
            library = nullptr;  // defensive: leave in unusable state on init failure
        }
    }

    ~Impl() {
        for (auto& kv : faces) {
            if (kv.second) FT_Done_Face(kv.second);
        }
        if (library) FT_Done_FreeType(library);
    }

    // Charset → font-alias mapping. CJK katakana goes to "cjk" face; everything
    // else (ascii, binary, digits) goes to "mono". Falls back to whichever face
    // is available if the preferred alias isn't loaded.
    FT_Face faceFor(std::string_view charset) const {
        const std::string preferred = (charset == "katakana" || charset == "cjk") ? "cjk" : "mono";
        auto it = faces.find(preferred);
        if (it != faces.end()) return it->second;
        const std::string fallback = (preferred == "cjk") ? "mono" : "cjk";
        it = faces.find(fallback);
        return (it != faces.end()) ? it->second : nullptr;
    }
};

GlyphAtlas::GlyphAtlas() : m_impl(std::make_unique<Impl>()) {}
GlyphAtlas::~GlyphAtlas() = default;
GlyphAtlas::GlyphAtlas(GlyphAtlas&&) noexcept = default;
GlyphAtlas& GlyphAtlas::operator=(GlyphAtlas&&) noexcept = default;

bool GlyphAtlas::loadFont(std::string_view alias, std::string_view fontPath) {
    if (!m_impl || !m_impl->library) return false;

    const std::string aliasStr(alias);
    const std::string pathStr(fontPath);

    // Free any prior face under this alias before replacing.
    auto it = m_impl->faces.find(aliasStr);
    if (it != m_impl->faces.end()) {
        if (it->second) FT_Done_Face(it->second);
        m_impl->faces.erase(it);
    }

    FT_Face face = nullptr;
    if (FT_New_Face(m_impl->library, pathStr.c_str(), 0, &face) != 0 || face == nullptr) {
        return false;
    }
    m_impl->faces.emplace(aliasStr, face);
    return true;
}

void GlyphAtlas::build(Color color, std::string_view colorMode,
                       int fontSize, std::string_view charset, float fadeRate,
                       bool depthEnabled, int depthIntensity,
                       int maxTextureSize, int glyphSpacingPct) {
    (void)depthIntensity;
    const float effectiveGridStep = std::clamp(glyphSpacingPct, 20, 100) / 100.0f;

    const std::u32string& chars = charsetString(charset);
    m_glyphCount = static_cast<int>(chars.size());

    FT_Face face = m_impl ? m_impl->faceFor(charset) : nullptr;

    int cellH = fontSize;
    if (face != nullptr) {
        if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(fontSize)) == 0) {
            // FT_Size_Metrics::height is 26.6 fixed point (>> 6 = pixels).
            const int ftHeight = static_cast<int>(face->size->metrics.height >> 6);
            cellH = std::max(ftHeight, fontSize);
        }
    }
    m_glyphH = cellH;
    m_glyphW = cellH;  // square cells (mirrors UCR3 line 97)

    m_charStepW = std::max(1, static_cast<int>(fontSize * effectiveGridStep));
    m_charStepH = m_charStepW;
    m_messageStepW = std::max(1, static_cast<int>(fontSize * MESSAGE_STEP_RATIO));

    // Color variants. Algorithm and constants mirror UCR3 lines 109-154
    // byte-for-byte (same hue counts, same brightness counts, same neon table,
    // same per-mode lightness rules).
    std::vector<Color> colors;
    m_hasDepthVariants = false;
    m_depthVariantBase = 0;

    if (colorMode == "rainbow") {
        m_colorVariants = RAINBOW_HUES;
        m_brightnessLevels = RAINBOW_BRIGHTNESS;
        colors.reserve(RAINBOW_HUES);
        for (int i = 0; i < RAINBOW_HUES; ++i) {
            colors.push_back(hslToColor(static_cast<float>(i) / RAINBOW_HUES, 1.0f, 0.5f));
        }
    } else if (colorMode == "rainbow_gradient") {
        m_colorVariants = RAINBOW_PLUS_HUES;
        m_brightnessLevels = RAINBOW_PLUS_BRIGHTNESS;
        colors.reserve(RAINBOW_PLUS_HUES);
        for (int i = 0; i < RAINBOW_PLUS_HUES; ++i) {
            colors.push_back(hslToColor(static_cast<float>(i) / RAINBOW_PLUS_HUES, 1.0f, 0.5f));
        }
    } else if (colorMode == "neon") {
        m_colorVariants = RAINBOW_PLUS_HUES;
        m_brightnessLevels = RAINBOW_PLUS_BRIGHTNESS;
        // Curated neon hues (matches src/ui/glyphatlas.cpp:122-132 verbatim).
        // Skips the 20-50° brown zone, emphasizes bright yellows at higher lightness.
        constexpr float kNeonHues[RAINBOW_PLUS_HUES] = {
              0.0f,  15.0f,
             55.0f,  60.0f,  75.0f,
             90.0f, 110.0f, 130.0f, 150.0f,
            170.0f, 180.0f, 195.0f,
            210.0f, 225.0f, 240.0f,
            255.0f, 270.0f, 285.0f,
            300.0f, 315.0f, 330.0f,
            340.0f, 350.0f, 355.0f
        };
        colors.reserve(RAINBOW_PLUS_HUES);
        for (int i = 0; i < RAINBOW_PLUS_HUES; ++i) {
            const float h = kNeonHues[i] / 360.0f;
            const float l = (kNeonHues[i] >= 50.0f && kNeonHues[i] <= 80.0f) ? 0.85f : 0.75f;
            colors.push_back(hslToColor(h, 1.0f, l));
        }
    } else {
        m_brightnessLevels = SINGLE_BRIGHTNESS;
        m_colorVariants = 1;
        m_hasDepthVariants = depthEnabled;
        const Color base = resolveColor(colorMode, color);
        if (depthEnabled) {
            // White atlas: per-vertex color carries hue + depth tint (engine
            // multiplies texture(white) × vertColor; matches UCR3 line 150).
            colors.push_back(Color{0xFF, 0xFF, 0xFF, 0xFF});
        } else {
            colors.push_back(base);
        }
    }

    // Message-charset offset: append CHARS_MESSAGE for non-ASCII charsets so
    // injected ASCII messages always have rendered glyphs available.
    int msgGlyphCount = 0;
    if (charset != "ascii") {
        m_messageGlyphOffset = m_glyphCount;
        msgGlyphCount = static_cast<int>(CHARS_MESSAGE.size());
    } else {
        m_messageGlyphOffset = 0;
    }
    const int totalGlyphs = m_glyphCount + msgGlyphCount;

    // Atlas dimension overflow guard (mirrors UCR3 lines 167-173).
    if (totalGlyphs <= 0 || m_glyphW <= 0 || m_glyphH <= 0
        || m_colorVariants <= 0 || m_brightnessLevels <= 0) {
        return;
    }

    // GPU texture-size cap (RPi5 V3D reports GL_MAX_TEXTURE_SIZE=4096). For
    // rainbow / neon at fontSize 28 the unclamped atlas would be ~4676×5904 —
    // glTexImage2D silently fails / truncates above the limit and the screen
    // goes blank. Reduce brightnessLevels first (visually graceful: fewer fade
    // steps, hues preserved) and only fall back to shrinking glyph cells if
    // brightness can't go any lower. maxTextureSize == 0 means caller didn't
    // query GL_MAX_TEXTURE_SIZE → no cap applied.
    if (maxTextureSize > 0) {
        // Cap brightness levels so colorVariants × brightnessLevels × glyphH ≤ maxTextureSize.
        const int maxRowsByH = std::max(1, maxTextureSize / m_glyphH);
        const int maxBL = std::max(2, maxRowsByH / std::max(1, m_colorVariants));
        if (maxBL < m_brightnessLevels) {
            m_brightnessLevels = maxBL;
        }
        // If atlas is still too tall or too wide, shrink square glyph cells.
        // Glyphs end up smaller than fontSize requested but at least render.
        int needH = m_colorVariants * m_brightnessLevels * m_glyphH;
        int needW = totalGlyphs * m_glyphW;
        if (needH > maxTextureSize || needW > maxTextureSize) {
            const int rows = std::max(1, m_colorVariants * m_brightnessLevels);
            const int maxByH = std::max(1, maxTextureSize / rows);
            const int maxByW = std::max(1, maxTextureSize / std::max(1, totalGlyphs));
            const int newCell = std::max(8, std::min({m_glyphH, maxByH, maxByW}));
            m_glyphH = newCell;
            m_glyphW = newCell;
        }
    }

    const int rows = m_colorVariants * m_brightnessLevels;
    if (rows <= 0 || totalGlyphs > INT_MAX / m_glyphW || rows > INT_MAX / m_glyphH) {
        return;
    }

    const int atlasW = totalGlyphs * m_glyphW;
    const int atlasH = rows * m_glyphH;
    m_atlasW = atlasW;
    m_atlasH = atlasH;

    // Allocate transparent canvas. Format = ARGB premul, BGRA byte order in
    // little-endian memory — same layout QImage::Format_ARGB32_Premultiplied
    // produces on UCR3 ARM64 / RPi5 (both LE).
    m_image.width = atlasW;
    m_image.height = atlasH;
    m_image.pixels.assign(static_cast<size_t>(atlasW) * static_cast<size_t>(atlasH) * 4, 0);

    m_glyphUVs.assign(static_cast<size_t>(totalGlyphs * m_brightnessLevels * m_colorVariants),
                      UVRect{});

    // Composite a single FreeType-rendered glyph (8-bit alpha) into the atlas
    // cell at (cellX, cellY). Visually centers the rendered bbox within the
    // square cell — mimics UCR3's `p.drawText(rect, AlignCenter, char)`.
    auto rasterCell = [&](int cellX, int cellY, char32_t cp, Color penColor) {
        if (face == nullptr) return;
        if (FT_Load_Char(face, static_cast<FT_ULong>(cp), FT_LOAD_DEFAULT) != 0) return;
        if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) return;

        const FT_Bitmap& bm = face->glyph->bitmap;
        if (bm.buffer == nullptr || bm.pixel_mode != FT_PIXEL_MODE_GRAY) return;

        const int gw = static_cast<int>(bm.width);
        const int gh = static_cast<int>(bm.rows);
        const int dstX = cellX + (m_glyphW - gw) / 2;
        const int dstY = cellY + (m_glyphH - gh) / 2;

        for (int py = 0; py < gh; ++py) {
            const int y = dstY + py;
            if (y < 0 || y >= atlasH) continue;
            const uint8_t* srcRow = bm.buffer + py * static_cast<int>(bm.pitch);
            for (int px = 0; px < gw; ++px) {
                const int x = dstX + px;
                if (x < 0 || x >= atlasW) continue;
                const uint8_t a = srcRow[px];
                if (a == 0) continue;
                const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(atlasW)
                                    + static_cast<size_t>(x)) * 4;
                m_image.pixels[idx + 0] = static_cast<uint8_t>((penColor.b * a) / 255);  // B
                m_image.pixels[idx + 1] = static_cast<uint8_t>((penColor.g * a) / 255);  // G
                m_image.pixels[idx + 2] = static_cast<uint8_t>((penColor.r * a) / 255);  // R
                m_image.pixels[idx + 3] = a;                                              // A
            }
        }
    };

    // Outer loops: color variant × brightness level. Inner: every glyph cell.
    // UV table is laid out as `[g][cv][b]` flat array (mirrors UCR3 line 208).
    for (int cv = 0; cv < m_colorVariants; ++cv) {
        const Color base = colors[cv];
        for (int b = 0; b < m_brightnessLevels; ++b) {
            const float br = std::pow(fadeRate, static_cast<float>(b));
            const Color penColor{
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.r * br), 0, 255)),
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.g * br), 0, 255)),
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.b * br), 0, 255)),
                255
            };
            const int row = cv * m_brightnessLevels + b;

            for (int g = 0; g < m_glyphCount; ++g) {
                const int cellX = g * m_glyphW;
                const int cellY = row * m_glyphH;
                rasterCell(cellX, cellY, chars[static_cast<size_t>(g)], penColor);
                const int uvIdx = g * m_brightnessLevels * m_colorVariants
                                  + cv * m_brightnessLevels + b;
                m_glyphUVs[static_cast<size_t>(uvIdx)] = UVRect{
                    static_cast<float>(cellX) / atlasW,
                    static_cast<float>(cellY) / atlasH,
                    static_cast<float>(m_glyphW) / atlasW,
                    static_cast<float>(m_glyphH) / atlasH
                };
            }

            for (int g = 0; g < msgGlyphCount; ++g) {
                const int gi = m_messageGlyphOffset + g;
                const int cellX = gi * m_glyphW;
                const int cellY = row * m_glyphH;
                rasterCell(cellX, cellY, CHARS_MESSAGE[static_cast<size_t>(g)], penColor);
                const int uvIdx = gi * m_brightnessLevels * m_colorVariants
                                  + cv * m_brightnessLevels + b;
                m_glyphUVs[static_cast<size_t>(uvIdx)] = UVRect{
                    static_cast<float>(cellX) / atlasW,
                    static_cast<float>(cellY) / atlasH,
                    static_cast<float>(m_glyphW) / atlasW,
                    static_cast<float>(m_glyphH) / atlasH
                };
            }
        }
    }

    // Distance → brightness-level lookup (mirrors UCR3 lines 230-236).
    m_brightnessMap.assign(BRIGHTNESS_MAP_SIZE, 0);
    for (int d = 0; d < BRIGHTNESS_MAP_SIZE; ++d) {
        const float brightness = std::pow(fadeRate, static_cast<float>(d));
        const int level = std::clamp(
            static_cast<int>((1.0f - brightness) * (m_brightnessLevels - 1) + 0.5f),
            0, m_brightnessLevels - 1);
        m_brightnessMap[static_cast<size_t>(d)] = level;
    }
}

void GlyphAtlas::buildMetricsOnly(Color color, std::string_view colorMode,
                                  int fontSize, std::string_view charset, float fadeRate,
                                  bool depthEnabled, int depthIntensity,
                                  int maxTextureSize, int glyphSpacingPct) {
    (void)depthIntensity;
    (void)maxTextureSize;  // unused: metrics-only path doesn't allocate pixels
    const float effectiveGridStep = std::clamp(glyphSpacingPct, 20, 100) / 100.0f;

    const std::u32string& chars = charsetString(charset);
    m_glyphCount = static_cast<int>(chars.size());

    FT_Face face = m_impl ? m_impl->faceFor(charset) : nullptr;

    int cellH = fontSize;
    if (face != nullptr) {
        if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(fontSize)) == 0) {
            const int ftHeight = static_cast<int>(face->size->metrics.height >> 6);
            cellH = std::max(ftHeight, fontSize);
        }
    }
    m_glyphH = cellH;
    m_glyphW = cellH;
    m_charStepW = std::max(1, static_cast<int>(fontSize * effectiveGridStep));
    m_charStepH = m_charStepW;
    m_messageStepW = std::max(1, static_cast<int>(fontSize * MESSAGE_STEP_RATIO));

    m_hasDepthVariants = false;
    m_depthVariantBase = 0;
    if (colorMode == "rainbow") {
        m_colorVariants = RAINBOW_HUES;
        m_brightnessLevels = RAINBOW_BRIGHTNESS;
    } else if (colorMode == "rainbow_gradient") {
        m_colorVariants = RAINBOW_PLUS_HUES;
        m_brightnessLevels = RAINBOW_PLUS_BRIGHTNESS;
    } else if (colorMode == "neon") {
        m_colorVariants = RAINBOW_PLUS_HUES;
        m_brightnessLevels = RAINBOW_PLUS_BRIGHTNESS;
    } else {
        m_brightnessLevels = SINGLE_BRIGHTNESS;
        m_colorVariants = 1;
        m_hasDepthVariants = depthEnabled;
    }
    (void)color;

    int msgGlyphCount = 0;
    if (charset != "ascii") {
        m_messageGlyphOffset = m_glyphCount;
        msgGlyphCount = static_cast<int>(CHARS_MESSAGE.size());
    } else {
        m_messageGlyphOffset = 0;
    }
    const int totalGlyphs = m_glyphCount + msgGlyphCount;

    const int rows = m_colorVariants * m_brightnessLevels;
    if (totalGlyphs <= 0 || m_glyphW <= 0 || m_glyphH <= 0 || rows <= 0
        || totalGlyphs > INT_MAX / m_glyphW || rows > INT_MAX / m_glyphH) {
        return;
    }

    const int atlasW = totalGlyphs * m_glyphW;
    const int atlasH = rows * m_glyphH;
    m_atlasW = atlasW;
    m_atlasH = atlasH;

    m_glyphUVs.assign(static_cast<size_t>(totalGlyphs * m_brightnessLevels * m_colorVariants),
                      UVRect{});
    for (int cv = 0; cv < m_colorVariants; ++cv) {
        for (int b = 0; b < m_brightnessLevels; ++b) {
            const int row = cv * m_brightnessLevels + b;
            for (int g = 0; g < totalGlyphs; ++g) {
                const int cellX = g * m_glyphW;
                const int cellY = row * m_glyphH;
                const int uvIdx = g * m_brightnessLevels * m_colorVariants
                                  + cv * m_brightnessLevels + b;
                m_glyphUVs[static_cast<size_t>(uvIdx)] = UVRect{
                    static_cast<float>(cellX) / atlasW,
                    static_cast<float>(cellY) / atlasH,
                    static_cast<float>(m_glyphW) / atlasW,
                    static_cast<float>(m_glyphH) / atlasH
                };
            }
        }
    }

    m_brightnessMap.assign(BRIGHTNESS_MAP_SIZE, 0);
    for (int d = 0; d < BRIGHTNESS_MAP_SIZE; ++d) {
        const float brightness = std::pow(fadeRate, static_cast<float>(d));
        const int level = std::clamp(
            static_cast<int>((1.0f - brightness) * (m_brightnessLevels - 1) + 0.5f),
            0, m_brightnessLevels - 1);
        m_brightnessMap[static_cast<size_t>(d)] = level;
    }

    // Cache-hit path: image is loaded externally from .atlas binary, not here.
    m_image = Image{};
}

void GlyphAtlas::remapUVs(int yPixelOffset, int combinedW, int combinedH) {
    if (combinedW <= 0 || combinedH <= 0 || m_atlasW <= 0 || m_atlasH <= 0) return;
    const float xScale = static_cast<float>(m_atlasW) / static_cast<float>(combinedW);
    const float yScale = static_cast<float>(m_atlasH) / static_cast<float>(combinedH);
    const float yOff   = static_cast<float>(yPixelOffset) / static_cast<float>(combinedH);
    for (auto& uv : m_glyphUVs) {
        uv = UVRect{
            uv.x * xScale,
            yOff + uv.y * yScale,
            uv.w * xScale,
            uv.h * yScale
        };
    }
}

AtlasView GlyphAtlas::view() const noexcept {
    AtlasView v;
    v.glyphW              = m_glyphW;
    v.glyphH              = m_glyphH;
    v.charStepW           = m_charStepW;
    v.charStepH           = m_charStepH;
    v.messageStepW        = m_messageStepW;
    v.glyphCount          = m_glyphCount;
    v.brightnessLevels    = m_brightnessLevels;
    v.colorVariants       = m_colorVariants;
    v.hasDepthVariants    = m_hasDepthVariants;
    v.depthVariantBase    = m_depthVariantBase;
    v.messageGlyphOffset  = m_messageGlyphOffset;
    v.atlasW              = m_atlasW;
    v.atlasH              = m_atlasH;
    v.brightnessMap       = m_brightnessMap.empty() ? nullptr : m_brightnessMap.data();
    v.brightnessMapSize   = static_cast<int>(m_brightnessMap.size());
    v.glyphUVs            = m_glyphUVs.empty() ? nullptr : m_glyphUVs.data();
    v.glyphUVsSize        = static_cast<int>(m_glyphUVs.size());
    return v;
}

Image GlyphAtlas::takeImage() noexcept {
    Image out = std::move(m_image);
    m_image = Image{};
    return out;
}

namespace {

// .atlas binary format helpers. Little-endian on disk (matches our targets:
// UCR3 ARM64 + RPi5 are both LE). Field-by-field I/O avoids the struct-padding
// portability hole that hits a packed-struct read.
constexpr char     kAtlasMagic[4] = {'M', 'R', 'A', 'T'};
constexpr uint32_t kAtlasVersion  = 1;
constexpr int      kHeaderBytes   = 64;
constexpr int      kReserved0Bytes = 3;
constexpr int      kReserved1Bytes = 12;

template <typename T>
void writePod(std::ostream& os, const T& v) {
    static_assert(std::is_trivially_copyable<T>::value, "writePod requires trivially copyable");
    os.write(reinterpret_cast<const char*>(&v), sizeof(T));
}

template <typename T>
bool readPod(std::istream& is, T& v) {
    static_assert(std::is_trivially_copyable<T>::value, "readPod requires trivially copyable");
    is.read(reinterpret_cast<char*>(&v), sizeof(T));
    return static_cast<bool>(is);
}

}  // namespace

bool GlyphAtlas::saveToFile(const std::string& path) const {
    if (m_image.empty() || m_atlasW <= 0 || m_atlasH <= 0) return false;
    const size_t expectedPixelBytes = static_cast<size_t>(m_atlasW)
                                      * static_cast<size_t>(m_atlasH) * 4;
    if (m_image.pixels.size() != expectedPixelBytes) return false;

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;

    f.write(kAtlasMagic, 4);
    writePod<uint32_t>(f, kAtlasVersion);
    writePod<uint32_t>(f, static_cast<uint32_t>(m_atlasW));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_atlasH));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_glyphCount));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_brightnessLevels));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_colorVariants));
    writePod<uint8_t>(f, static_cast<uint8_t>(m_hasDepthVariants ? 1 : 0));
    const uint8_t reserved0[kReserved0Bytes] = {0, 0, 0};
    f.write(reinterpret_cast<const char*>(reserved0), kReserved0Bytes);
    writePod<int32_t>(f, static_cast<int32_t>(m_depthVariantBase));
    writePod<int32_t>(f, static_cast<int32_t>(m_messageGlyphOffset));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_brightnessMap.size()));
    writePod<uint32_t>(f, static_cast<uint32_t>(m_glyphUVs.size()));
    writePod<uint32_t>(f, static_cast<uint32_t>(expectedPixelBytes));
    const uint8_t reserved1[kReserved1Bytes] = {0};
    f.write(reinterpret_cast<const char*>(reserved1), kReserved1Bytes);

    // Payload: brightnessMap (int32 LE) -> glyphUVs (4× float LE) -> pixels (BGRA).
    for (int level : m_brightnessMap) {
        writePod<int32_t>(f, static_cast<int32_t>(level));
    }
    for (const auto& uv : m_glyphUVs) {
        writePod<float>(f, uv.x);
        writePod<float>(f, uv.y);
        writePod<float>(f, uv.w);
        writePod<float>(f, uv.h);
    }
    f.write(reinterpret_cast<const char*>(m_image.pixels.data()),
            static_cast<std::streamsize>(m_image.pixels.size()));

    return static_cast<bool>(f);
}

bool GlyphAtlas::loadFromFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;

    char magic[4]{};
    f.read(magic, 4);
    if (!f || std::memcmp(magic, kAtlasMagic, 4) != 0) return false;

    uint32_t version = 0;
    if (!readPod(f, version) || version != kAtlasVersion) return false;

    uint32_t atlasW = 0;
    uint32_t atlasH = 0;
    uint32_t glyphCount = 0;
    uint32_t brightnessLevels = 0;
    uint32_t colorVariants = 0;
    uint8_t  hasDepthVariants = 0;
    uint8_t  reserved0[kReserved0Bytes] = {0, 0, 0};
    int32_t  depthVariantBase = 0;
    int32_t  messageGlyphOffset = 0;
    uint32_t brightnessMapSize = 0;
    uint32_t glyphUVsCount = 0;
    uint32_t pixelByteCount = 0;
    uint8_t  reserved1[kReserved1Bytes] = {0};

    if (!readPod(f, atlasW) || !readPod(f, atlasH)) return false;
    if (!readPod(f, glyphCount) || !readPod(f, brightnessLevels) || !readPod(f, colorVariants)) {
        return false;
    }
    if (!readPod(f, hasDepthVariants)) return false;
    f.read(reinterpret_cast<char*>(reserved0), kReserved0Bytes);
    if (!f) return false;
    if (!readPod(f, depthVariantBase) || !readPod(f, messageGlyphOffset)) return false;
    if (!readPod(f, brightnessMapSize) || !readPod(f, glyphUVsCount) || !readPod(f, pixelByteCount)) {
        return false;
    }
    f.read(reinterpret_cast<char*>(reserved1), kReserved1Bytes);
    if (!f) return false;

    // Internal-consistency check: pixel byte count must agree with atlas dims.
    if (static_cast<uint64_t>(pixelByteCount)
        != static_cast<uint64_t>(atlasW) * static_cast<uint64_t>(atlasH) * 4) {
        return false;
    }
    // Brightness map is fixed at 128 entries (BRIGHTNESS_MAP_SIZE).
    if (brightnessMapSize != static_cast<uint32_t>(BRIGHTNESS_MAP_SIZE)) return false;
    // UV table size must match flat-array layout: glyphCount-derived total × levels × variants.
    // We can't verify the exact glyphCount expansion here without re-deriving the charset,
    // but glyphUVsCount > 0 and divisible by (brightnessLevels * colorVariants) is a sanity check.
    if (glyphUVsCount == 0 || brightnessLevels == 0 || colorVariants == 0) return false;
    if (glyphUVsCount % (brightnessLevels * colorVariants) != 0) return false;

    // Read payload.
    std::vector<int> brightnessMap(brightnessMapSize, 0);
    for (uint32_t i = 0; i < brightnessMapSize; ++i) {
        int32_t v = 0;
        if (!readPod(f, v)) return false;
        brightnessMap[i] = static_cast<int>(v);
    }

    std::vector<UVRect> glyphUVs(glyphUVsCount, UVRect{});
    for (uint32_t i = 0; i < glyphUVsCount; ++i) {
        float ux = 0.0f;
        float uy = 0.0f;
        float uw = 0.0f;
        float uh = 0.0f;
        if (!readPod(f, ux) || !readPod(f, uy) || !readPod(f, uw) || !readPod(f, uh)) return false;
        glyphUVs[i] = UVRect{ux, uy, uw, uh};
    }

    std::vector<uint8_t> pixels(pixelByteCount, 0);
    f.read(reinterpret_cast<char*>(pixels.data()), pixelByteCount);
    if (!f) return false;

    // All reads succeeded. Commit to instance state.
    m_atlasW             = static_cast<int>(atlasW);
    m_atlasH             = static_cast<int>(atlasH);
    m_glyphCount         = static_cast<int>(glyphCount);
    m_brightnessLevels   = static_cast<int>(brightnessLevels);
    m_colorVariants      = static_cast<int>(colorVariants);
    m_hasDepthVariants   = (hasDepthVariants != 0);
    m_depthVariantBase   = static_cast<int>(depthVariantBase);
    m_messageGlyphOffset = static_cast<int>(messageGlyphOffset);
    m_brightnessMap      = std::move(brightnessMap);
    m_glyphUVs           = std::move(glyphUVs);
    m_image.width        = m_atlasW;
    m_image.height       = m_atlasH;
    m_image.pixels       = std::move(pixels);
    // Glyph cell + step dims aren't in the file — derive from atlas + glyphCount.
    // totalGlyphs (cols) = atlasW / glyphW; rows = atlasH / glyphH; rows = colorVariants*brightnessLevels.
    // glyphCount only counts the primary charset; total glyph columns also include msg block.
    const int rows = m_colorVariants * m_brightnessLevels;
    if (rows > 0 && m_atlasH % rows == 0) {
        m_glyphH = m_atlasH / rows;
        m_glyphW = m_glyphH;  // square cells (matches build())
    }
    // Step ratios are deterministic on fontSize, but we don't have fontSize on disk.
    // Reconstruct from glyph dims: glyphH was max(ftHeight, fontSize) so we can't
    // recover fontSize exactly — use glyphH as a proxy. Engine consumers don't
    // need pixel-perfect step values; they're advisory layout hints.
    constexpr float GRID_STEP_RATIO    = 0.85f;
    constexpr float MESSAGE_STEP_RATIO = 0.55f;
    m_charStepW    = std::max(1, static_cast<int>(m_glyphH * GRID_STEP_RATIO));
    m_charStepH    = m_charStepW;
    m_messageStepW = std::max(1, static_cast<int>(m_glyphH * MESSAGE_STEP_RATIO));

    return true;
}

}  // namespace matrixrain
