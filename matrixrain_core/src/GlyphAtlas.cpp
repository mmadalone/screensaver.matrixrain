// Copyright (c) 2026 madalone. FreeType-backed glyph atlas implementation.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/glyphatlas.cpp. The algorithms (color variants,
// brightness map, UV table, messageGlyphOffset) are line-for-line
// equivalent; the raster path is FreeType FT_Render_Glyph (FT_RENDER_MODE_NORMAL,
// 8-bit alpha) composited into a CPU-side ARGB premul buffer using the same
// BGRA byte order as QImage::Format_ARGB32_Premultiplied on little-endian.

#include "matrixrain/GlyphAtlas.h"

#include "matrixrain/Charsets.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <vector>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
constexpr int FIXED_PALETTE_BRIGHTNESS = 10;  // snow / candy / lights: 3-5 colours, so more fade steps fit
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
    std::unordered_map<std::string, uint64_t> fingerprints;  // alias -> FNV-1a 64 of the font file's bytes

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

    // Charset → its font alias. Katakana (also with snowflakes) goes to the "cjk" face, everything else (ascii,
    // binary, digits) to "mono". The first of preferred, "mono", "cjk" that is loaded, or "" when none is.
    std::string aliasFor(std::string_view charset) const {
        const char* preferred = (charset == "katakana" || charset == "cjk" || charset == "snow") ? "cjk" : "mono";
        for (const char* alias : {preferred, "mono", "cjk"})
            if (faces.count(alias) != 0) return alias;
        return std::string();
    }

    FT_Face faceByAlias(const std::string& alias) const {
        auto it = faces.find(alias);
        return (it != faces.end()) ? it->second : nullptr;
    }

    // The alias a character is drawn from: the charset's font (`main`) when it has the character, else the first
    // loaded font that has it ("symbols" for the snowflakes), else `main` (a blank cell).
    std::string aliasForChar(const std::string& main, char32_t cp) const {
        auto has = [&](const std::string& alias) {
            FT_Face f = faceByAlias(alias);
            return f != nullptr && FT_Get_Char_Index(f, static_cast<FT_ULong>(cp)) != 0;
        };
        if (has(main)) return main;
        for (const char* alias : {"symbols", "mono", "cjk"})
            if (alias != main && has(alias)) return alias;
        return main;
    }

    // Every alias a charset's atlas is drawn from (its characters, then the message letters), the charset's own
    // first. One alias for every charset whose font has all its characters.
    std::vector<std::string> aliasesUsed(std::string_view charset) const {
        const std::string main = aliasFor(charset);
        std::vector<std::string> out{main};
        for (const std::u32string* chars : {&charsetString(charset), &CHARS_MESSAGE})
            for (char32_t cp : *chars) {
                std::string alias = aliasForChar(main, cp);
                if (std::find(out.begin(), out.end(), alias) == out.end()) out.push_back(std::move(alias));
            }
        return out;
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

    m_impl->fingerprints.erase(aliasStr);

    FT_Face face = nullptr;
    if (FT_New_Face(m_impl->library, pathStr.c_str(), 0, &face) != 0 || face == nullptr) {
        return false;
    }
    m_impl->faces.emplace(aliasStr, face);

    // Fingerprint of the font file for the disk-cache key: a new font file (e.g. the 1.1.0 subset with all 46
    // katakana) must not reuse character images rasterised from the old one. FNV-1a 64 over the bytes; the bundled
    // font is ~25 KB, so this costs well under a millisecond.
    uint64_t h = 0xcbf29ce484222325ULL;
    std::ifstream in(pathStr, std::ios::binary);
    char buf[4096];
    while (in.read(buf, sizeof(buf)) || in.gcount() > 0) {
        const std::streamsize n = in.gcount();
        for (std::streamsize i = 0; i < n; ++i) {
            h ^= static_cast<uint64_t>(static_cast<unsigned char>(buf[i]));
            h *= 0x100000001b3ULL;
        }
        if (!in) break;
    }
    m_impl->fingerprints[aliasStr] = h;
    return true;
}

uint64_t GlyphAtlas::fontFingerprint(std::string_view charset) const {
    if (!m_impl) return 0;
    auto fp = [this](const std::string& alias) -> uint64_t {
        auto it = m_impl->fingerprints.find(alias);
        return (it != m_impl->fingerprints.end()) ? it->second : 0;
    };
    // Every font the atlas is drawn from (the snowflakes: katakana + symbols). One font: its own fingerprint, so the
    // cache files of charsets drawn from one font keep their keys.
    const std::vector<std::string> aliases = m_impl->aliasesUsed(charset);
    uint64_t h = fp(aliases.front());
    for (std::size_t i = 1; i < aliases.size(); ++i) h = (h ^ fp(aliases[i])) * 0x100000001b3ULL;
    return h;
}

// Everything but the pixels: cell and step sizes, colour variants and brightness levels, the GPU texture-size
// clamp, atlas dimensions, the UV table and the brightness map. build() rasters on top of it; buildMetricsOnly()
// and the disk-cache hit (AtlasBuilder) use it alone, so a cache hit has exactly the metrics of a fresh build
// (up to 1.0.0 the cache-hit path guessed the grid step from the cell height and ignored Glyph spacing).
bool GlyphAtlas::layout(Color color, std::string_view colorMode, int fontSize, std::string_view charset,
                        float fadeRate, bool depthEnabled, int maxTextureSize, int glyphSpacingPct,
                        std::vector<Color>* colorsOut) {
    m_builtKey.clear();
    m_image = Image{};
    m_atlasW = 0;
    m_atlasH = 0;
    m_glyphUVs.clear();
    m_brightnessMap.clear();

    const float effectiveGridStep = static_cast<float>(std::clamp(glyphSpacingPct, 20, 100)) / 100.0f;

    const std::u32string& chars = charsetString(charset);
    m_glyphCount = static_cast<int>(chars.size());

    // The cell is a line of the charset's font tall (at least the font size). Only that font's: a character from
    // another font (the snowflakes, whose line is 1.70 em against the katakana's 1.45) is centred in the cell by its
    // ink, which is well inside it; sizing by the taller line made the snow atlas exceed the GPU limit and drew its
    // characters at 24 px for a 28 px font.
    int cellH = fontSize;
    {
        FT_Face f = m_impl ? m_impl->faceByAlias(m_impl->aliasFor(charset)) : nullptr;
        if (f != nullptr && FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(fontSize)) == 0) {
            // FT_Size_Metrics::height is 26.6 fixed point (>> 6 = pixels).
            const int ftHeight = static_cast<int>(f->size->metrics.height >> 6);
            cellH = std::max(cellH, ftHeight);
        }
    }
    m_glyphH = cellH;
    m_glyphW = cellH;  // square cells (mirrors UCR3 line 97)
    m_rasterFontSize = fontSize;

    m_charStepW = std::max(1, static_cast<int>(static_cast<float>(fontSize) * effectiveGridStep));
    m_charStepH = m_charStepW;
    m_messageStepW = std::max(1, static_cast<int>(static_cast<float>(fontSize) * MESSAGE_STEP_RATIO));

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
    } else if (const FixedPalette palette = fixedPalette(colorMode); palette.count > 0) {
        m_colorVariants = palette.count;
        m_brightnessLevels = FIXED_PALETTE_BRIGHTNESS;
        colors.assign(palette.colors, palette.colors + palette.count);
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
        return false;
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
        // If atlas is still too tall or too wide, shrink square glyph cells. The glyphs are rasterised at the same
        // fraction of the font size (m_rasterFontSize), so they stay inside the smaller cells (up to 1.0.0 they were
        // drawn at the full size and spilled into the neighbouring cells).
        int needH = m_colorVariants * m_brightnessLevels * m_glyphH;
        int needW = totalGlyphs * m_glyphW;
        if (needH > maxTextureSize || needW > maxTextureSize) {
            const int rows = std::max(1, m_colorVariants * m_brightnessLevels);
            const int maxByH = std::max(1, maxTextureSize / rows);
            const int maxByW = std::max(1, maxTextureSize / std::max(1, totalGlyphs));
            const int newCell = std::max(8, std::min({m_glyphH, maxByH, maxByW}));
            m_rasterFontSize = std::max(1, fontSize * newCell / m_glyphH);
            m_glyphH = newCell;
            m_glyphW = newCell;
        }
    }

    const int rows = m_colorVariants * m_brightnessLevels;
    if (rows <= 0 || totalGlyphs > INT_MAX / m_glyphW || rows > INT_MAX / m_glyphH) {
        return false;
    }

    setInkMetrics(chars, msgGlyphCount);

    m_atlasW = totalGlyphs * m_glyphW;
    m_atlasH = rows * m_glyphH;

    // UV table, laid out as `[g][cv][b]` flat array (mirrors UCR3 line 208); message glyphs follow the charset's.
    m_glyphUVs.assign(static_cast<size_t>(totalGlyphs * m_brightnessLevels * m_colorVariants), UVRect{});
    for (int cv = 0; cv < m_colorVariants; ++cv) {
        for (int b = 0; b < m_brightnessLevels; ++b) {
            const int row = cv * m_brightnessLevels + b;
            for (int g = 0; g < totalGlyphs; ++g) {
                const int uvIdx = g * m_brightnessLevels * m_colorVariants + cv * m_brightnessLevels + b;
                m_glyphUVs[static_cast<size_t>(uvIdx)] = UVRect{
                    static_cast<float>(g * m_glyphW) / static_cast<float>(m_atlasW),
                    static_cast<float>(row * m_glyphH) / static_cast<float>(m_atlasH),
                    static_cast<float>(m_glyphW) / static_cast<float>(m_atlasW),
                    static_cast<float>(m_glyphH) / static_cast<float>(m_atlasH)
                };
            }
        }
    }

    // Distance → brightness-level lookup (mirrors UCR3 lines 230-236).
    m_brightnessMap.assign(BRIGHTNESS_MAP_SIZE, 0);
    for (int d = 0; d < BRIGHTNESS_MAP_SIZE; ++d) {
        const float brightness = std::pow(fadeRate, static_cast<float>(d));
        const int level = std::clamp(
            static_cast<int>((1.0f - brightness) * static_cast<float>(m_brightnessLevels - 1) + 0.5f),
            0, m_brightnessLevels - 1);
        m_brightnessMap[static_cast<size_t>(d)] = level;
    }

    if (colorsOut != nullptr) *colorsOut = std::move(colors);
    return true;
}

void GlyphAtlas::setInkMetrics(const std::u32string& chars, int msgGlyphCount) {
    // No measured ink box (the remote found ARM font metrics unreliable), so the ink uses the spacing ratios: full
    // width (kana) and half width (ASCII: Latin letters and digits), both GRID_STEP_RATIO tall. Port: of the size the
    // glyphs are rasterised at (smaller than the font size when the texture clamp shrank the cells), and clamped to
    // the cell. Glyph spacing does not change the ink, only where the cells sit.
    const float em = static_cast<float>(m_rasterFontSize);
    const float cellW = static_cast<float>(m_glyphW), cellH = static_cast<float>(m_glyphH);
    m_inkSizeFull = InkSize{std::min(em * GRID_STEP_RATIO, cellW), std::min(em * GRID_STEP_RATIO, cellH)};
    m_inkSizeHalf = InkSize{std::min(em * MESSAGE_STEP_RATIO, cellW), std::min(em * GRID_STEP_RATIO, cellH)};
    // Width class per glyph, by its character (East Asian Width: ASCII is narrow, kana are wide): every glyph of the
    // ascii, binary and digits charsets and katakana's ten digits are half width, and so are the appended message
    // glyphs (CHARS_MESSAGE is all ASCII).
    m_halfWidth.assign(chars.size() + static_cast<std::size_t>(msgGlyphCount), 0);
    for (std::size_t g = 0; g < chars.size(); ++g) m_halfWidth[g] = (chars[g] < 0x80) ? 1 : 0;
    for (std::size_t g = chars.size(); g < m_halfWidth.size(); ++g) m_halfWidth[g] = 1;
    // The inkless glyph: a space in the main charset (none today), else the appended message space, which
    // MessageEngine writes into charGrid for a ' ' in a message.
    const auto sp = chars.find(U' ');
    m_blankGlyph = (sp != std::u32string::npos) ? static_cast<int>(sp) : -1;
    if (m_blankGlyph < 0 && msgGlyphCount > 0) {
        const auto msp = CHARS_MESSAGE.find(U' ');
        if (msp != std::u32string::npos) m_blankGlyph = m_messageGlyphOffset + static_cast<int>(msp);
    }
}

void GlyphAtlas::build(Color color, std::string_view colorMode,
                       int fontSize, std::string_view charset, float fadeRate,
                       bool depthEnabled, int depthIntensity,
                       int maxTextureSize, int glyphSpacingPct) {
    (void)depthIntensity;
    std::vector<Color> colors;
    if (!layout(color, colorMode, fontSize, charset, fadeRate, depthEnabled, maxTextureSize, glyphSpacingPct,
                &colors)) {
        return;
    }

    const std::u32string& chars = charsetString(charset);
    const int msgGlyphCount = (charset != "ascii") ? static_cast<int>(CHARS_MESSAGE.size()) : 0;
    const int atlasW = m_atlasW;
    const int atlasH = m_atlasH;

    // Each character's face: the charset's font, or the one that has the character (the snowflakes)
    const std::string mainAlias = m_impl ? m_impl->aliasFor(charset) : std::string();
    auto faceOf = [&](char32_t cp) -> FT_Face {
        return m_impl ? m_impl->faceByAlias(m_impl->aliasForChar(mainAlias, cp)) : nullptr;
    };
    std::vector<FT_Face> usedFaces;
    if (m_impl)
        for (const std::string& alias : m_impl->aliasesUsed(charset))
            if (FT_Face f = m_impl->faceByAlias(alias)) usedFaces.push_back(f);
    for (FT_Face f : usedFaces) {
        // at the raster size: smaller than the font size when the texture-size clamp shrank the cells
        FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(m_rasterFontSize));
    }

    // Allocate transparent canvas. Format = ARGB premul, BGRA byte order in
    // little-endian memory — same layout QImage::Format_ARGB32_Premultiplied
    // produces on UCR3 ARM64 / RPi5 (both LE).
    m_image.width = atlasW;
    m_image.height = atlasH;
    m_image.pixels.assign(static_cast<size_t>(atlasW) * static_cast<size_t>(atlasH) * 4, 0);

    // Composite a single FreeType-rendered glyph (8-bit alpha) into the atlas
    // cell at (cellX, cellY). Visually centers the rendered bbox within the
    // square cell — mimics UCR3's `p.drawText(rect, AlignCenter, char)`.
    auto rasterCell = [&](FT_Face cellFace, int cellX, int cellY, char32_t cp, Color penColor) {
        if (cellFace == nullptr) return;
        if (FT_Load_Char(cellFace, static_cast<FT_ULong>(cp), FT_LOAD_DEFAULT) != 0) return;
        if (FT_Render_Glyph(cellFace->glyph, FT_RENDER_MODE_NORMAL) != 0) return;

        const FT_Bitmap& bm = cellFace->glyph->bitmap;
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

    // Outer loops: color variant × brightness level. Inner: every glyph cell (the UVs were set by layout()).
    for (int cv = 0; cv < m_colorVariants; ++cv) {
        const Color base = colors[static_cast<size_t>(cv)];
        for (int b = 0; b < m_brightnessLevels; ++b) {
            const float br = std::pow(fadeRate, static_cast<float>(b));
            const Color penColor{
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.r * br), 0, 255)),
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.g * br), 0, 255)),
                static_cast<uint8_t>(std::clamp(static_cast<int>(base.b * br), 0, 255)),
                255
            };
            const int cellY = (cv * m_brightnessLevels + b) * m_glyphH;
            for (int g = 0; g < m_glyphCount; ++g) {
                const char32_t cp = chars[static_cast<size_t>(g)];
                rasterCell(faceOf(cp), g * m_glyphW, cellY, cp, penColor);
            }
            for (int g = 0; g < msgGlyphCount; ++g) {
                const char32_t cp = CHARS_MESSAGE[static_cast<size_t>(g)];
                rasterCell(faceOf(cp), (m_messageGlyphOffset + g) * m_glyphW, cellY, cp, penColor);
            }
        }
    }

    for (FT_Face f : usedFaces) FT_Set_Pixel_Sizes(f, 0, static_cast<FT_UInt>(fontSize));  // back to the font size
}

void GlyphAtlas::buildMetricsOnly(Color color, std::string_view colorMode,
                                  int fontSize, std::string_view charset, float fadeRate,
                                  bool depthEnabled, int depthIntensity,
                                  int maxTextureSize, int glyphSpacingPct) {
    (void)depthIntensity;
    // The same layout as build(), texture-size clamp included; the image stays empty (a disk-cache hit loads it).
    layout(color, colorMode, fontSize, charset, fadeRate, depthEnabled, maxTextureSize, glyphSpacingPct, nullptr);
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
//
// Version 2 (1.1.0): the file holds the header and the pixels only. The metrics, UV table and brightness map are
// computed by layout() from the same inputs as a fresh build, and the header must match them exactly, or the file
// is not used. Version 1 files (1.0.0) also stored the UVs and the brightness map, but not the cell step or the font
// size, so a cache hit lost Glyph spacing.
constexpr char     kAtlasMagic[4] = {'M', 'R', 'A', 'T'};
constexpr uint32_t kAtlasVersion  = 2;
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

struct AtlasFileHeader {
    uint32_t atlasW{0};
    uint32_t atlasH{0};
    uint32_t glyphCount{0};
    uint32_t brightnessLevels{0};
    uint32_t colorVariants{0};
    uint8_t  hasDepthVariants{0};
    int32_t  depthVariantBase{0};
    int32_t  messageGlyphOffset{0};
    uint32_t glyphW{0};
    uint32_t glyphH{0};
    uint32_t pixelBytes{0};
};

bool readHeader(std::istream& f, AtlasFileHeader& h) {
    char magic[4]{};
    f.read(magic, 4);
    if (!f || std::memcmp(magic, kAtlasMagic, 4) != 0) return false;
    uint32_t version = 0;
    if (!readPod(f, version) || version != kAtlasVersion) return false;
    uint8_t reserved0[kReserved0Bytes] = {0, 0, 0};
    uint8_t reserved1[kReserved1Bytes] = {0};
    if (!readPod(f, h.atlasW) || !readPod(f, h.atlasH) || !readPod(f, h.glyphCount) ||
        !readPod(f, h.brightnessLevels) || !readPod(f, h.colorVariants) || !readPod(f, h.hasDepthVariants)) {
        return false;
    }
    f.read(reinterpret_cast<char*>(reserved0), kReserved0Bytes);
    if (!f) return false;
    if (!readPod(f, h.depthVariantBase) || !readPod(f, h.messageGlyphOffset) || !readPod(f, h.glyphW) ||
        !readPod(f, h.glyphH) || !readPod(f, h.pixelBytes)) {
        return false;
    }
    f.read(reinterpret_cast<char*>(reserved1), kReserved1Bytes);
    return static_cast<bool>(f);
}

}  // namespace

bool GlyphAtlas::isCurrentCacheFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    AtlasFileHeader h;
    return readHeader(f, h);
}

bool GlyphAtlas::saveToFile(const std::string& path) const {
    if (m_image.empty() || m_atlasW <= 0 || m_atlasH <= 0) return false;
    const size_t expectedPixelBytes = static_cast<size_t>(m_atlasW)
                                      * static_cast<size_t>(m_atlasH) * 4;
    if (m_image.pixels.size() != expectedPixelBytes) return false;

    // Written to a temporary name and renamed, so a reader never sees a half-written file.
    const std::string tmpPath = path + ".tmp";
    {
        std::ofstream f(tmpPath, std::ios::binary | std::ios::trunc);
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
        writePod<uint32_t>(f, static_cast<uint32_t>(m_glyphW));
        writePod<uint32_t>(f, static_cast<uint32_t>(m_glyphH));
        writePod<uint32_t>(f, static_cast<uint32_t>(expectedPixelBytes));
        const uint8_t reserved1[kReserved1Bytes] = {0};
        f.write(reinterpret_cast<const char*>(reserved1), kReserved1Bytes);
        f.write(reinterpret_cast<const char*>(m_image.pixels.data()),
                static_cast<std::streamsize>(m_image.pixels.size()));
        if (!f) {
            f.close();
            std::remove(tmpPath.c_str());
            return false;
        }
    }
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
        std::remove(tmpPath.c_str());
        return false;
    }
    return true;
}

bool GlyphAtlas::loadFromFile(const std::string& path) {
    // Precondition: the metrics are laid out for the same inputs (buildMetricsOnly).
    if (m_atlasW <= 0 || m_atlasH <= 0 || m_glyphCount <= 0) return false;

    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    AtlasFileHeader h;
    if (!readHeader(f, h)) return false;

    // The file must describe exactly the layout just computed (it is keyed by the same inputs; this also rejects a
    // file built for another GPU texture limit or a damaged one).
    const uint64_t expectedPixelBytes = static_cast<uint64_t>(m_atlasW) * static_cast<uint64_t>(m_atlasH) * 4;
    if (h.atlasW != static_cast<uint32_t>(m_atlasW) || h.atlasH != static_cast<uint32_t>(m_atlasH) ||
        h.glyphCount != static_cast<uint32_t>(m_glyphCount) ||
        h.brightnessLevels != static_cast<uint32_t>(m_brightnessLevels) ||
        h.colorVariants != static_cast<uint32_t>(m_colorVariants) ||
        (h.hasDepthVariants != 0) != m_hasDepthVariants || h.depthVariantBase != m_depthVariantBase ||
        h.messageGlyphOffset != m_messageGlyphOffset || h.glyphW != static_cast<uint32_t>(m_glyphW) ||
        h.glyphH != static_cast<uint32_t>(m_glyphH) || static_cast<uint64_t>(h.pixelBytes) != expectedPixelBytes) {
        return false;
    }

    std::vector<uint8_t> pixels(static_cast<size_t>(expectedPixelBytes), 0);
    f.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!f) return false;

    m_image.width  = m_atlasW;
    m_image.height = m_atlasH;
    m_image.pixels = std::move(pixels);
    return true;
}

}  // namespace matrixrain
