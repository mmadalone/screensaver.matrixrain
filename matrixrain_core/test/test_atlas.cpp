// Copyright (c) 2026 madalone. Glyph atlas metrics and the on-disk character-image cache.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The remote's metricsMatchBuild / metricsMatchBuildRainbow / cacheKeyDiffers (UC-Remote-UI-v1.6.6-wip/test/
// matrixrain/test_matrixrain.cpp), plus the port's own cache: a disk-cache hit has exactly the metrics of a fresh
// build (up to 1.0.0 it lost Glyph spacing), the GPU texture-size clamp keeps glyphs inside their cells, the key
// changes with the font file, each atlas keeps its own key, and pruning bounds the cache. Uses the bundled font
// (MATRIXRAIN_TEST_FONT): the cache bug only shows where the font's line height differs from the font size.

#include "TestHarness.h"

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using matrixrain::AtlasBuilder;
using matrixrain::AtlasInputs;
using matrixrain::GlyphAtlas;

namespace fs = std::filesystem;

namespace {

const char* kFont = MATRIXRAIN_TEST_FONT;
const char* kSymbolsFont = MATRIXRAIN_TEST_SYMBOLS_FONT;  // the Snowfall theme's snowflakes

AtlasInputs tvInputs(const char* mode = "green", int font = 28, int spacing = 64) {
    AtlasInputs in;
    in.color = matrixrain::Color{0x00, 0xFF, 0x41};
    in.colorMode = mode;
    in.fontSize = font;
    in.charset = "katakana";
    in.fadeRate = 0.85f;
    in.depthEnabled = true;
    in.maxTextureSize = 4096;
    in.glyphSpacingPct = spacing;
    return in;
}

bool loadFonts(GlyphAtlas& a) { return a.loadFont("cjk", kFont) && a.loadFont("mono", kFont); }
bool loadAllFonts(GlyphAtlas& a) { return loadFonts(a) && a.loadFont("symbols", kSymbolsFont); }

// A fresh, empty directory for one test under the build tree.
std::string freshDir(const char* name) {
    std::error_code ec;
    const fs::path p = fs::path(MATRIXRAIN_TEST_TMPDIR) / name;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p.string();
}

bool sameMetrics(const GlyphAtlas& a, const GlyphAtlas& b, std::string& why) {
    const auto va = a.view(), vb = b.view();
    auto diff = [&why](const char* what, int x, int y) {
        if (x == y) return false;
        why = std::string(what) + " " + std::to_string(x) + " vs " + std::to_string(y);
        return true;
    };
    if (diff("atlasW", va.atlasW, vb.atlasW) || diff("atlasH", va.atlasH, vb.atlasH) ||
        diff("glyphW", va.glyphW, vb.glyphW) || diff("glyphH", va.glyphH, vb.glyphH) ||
        diff("charStepW", va.charStepW, vb.charStepW) || diff("charStepH", va.charStepH, vb.charStepH) ||
        diff("messageStepW", va.messageStepW, vb.messageStepW) || diff("glyphCount", va.glyphCount, vb.glyphCount) ||
        diff("levels", va.brightnessLevels, vb.brightnessLevels) ||
        diff("variants", va.colorVariants, vb.colorVariants) ||
        diff("msgOffset", va.messageGlyphOffset, vb.messageGlyphOffset) ||
        diff("depthBase", va.depthVariantBase, vb.depthVariantBase) ||
        diff("rasterFont", a.rasterFontSize(), b.rasterFontSize())) {
        return false;
    }
    if (a.glyphUVs().size() != b.glyphUVs().size()) { why = "UV count"; return false; }
    for (std::size_t i = 0; i < a.glyphUVs().size(); ++i) {
        const auto& p = a.glyphUVs()[i];
        const auto& q = b.glyphUVs()[i];
        if (p.x != q.x || p.y != q.y || p.w != q.w || p.h != q.h) { why = "UV " + std::to_string(i); return false; }
    }
    if (a.brightnessMap() != b.brightnessMap()) { why = "brightness map"; return false; }
    return true;
}

}  // namespace

// Remote metricsMatchBuild: buildMetricsOnly gives the same layout as build (here with the real font, so the cell
// is the font's line height, not the font size).
TEST_CASE(metricsMatchBuild) {
    GlyphAtlas full, metrics;
    CHECK(loadFonts(full) && loadFonts(metrics));
    full.build(matrixrain::Color{0, 0xFF, 0}, "green", 16, "katakana", 0.85f, true, 50);
    metrics.buildMetricsOnly(matrixrain::Color{0, 0xFF, 0}, "green", 16, "katakana", 0.85f, true, 50);
    std::string why;
    CHECK_MSG(sameMetrics(full, metrics, why), why);
    CHECK(full.glyphH() > 16);  // the font's line height: the case where a guessed step went wrong
}

// Remote metricsMatchBuildRainbow, and the same under the 4096 texture clamp (port-only): the clamp is part of the
// shared layout, so metrics-only and build agree there too.
TEST_CASE(metricsMatchBuildRainbowAndClamp) {
    struct Row { const char* mode; int font; const char* charset; int maxTex; };
    const Row rows[] = {{"rainbow", 20, "binary", 0}, {"neon", 28, "katakana", 4096}, {"neon", 60, "katakana", 4096}};
    for (const Row& r : rows) {
        GlyphAtlas full, metrics;
        CHECK(loadFonts(full) && loadFonts(metrics));
        full.build(matrixrain::Color{0xFF, 0xFF, 0xFF}, r.mode, r.font, r.charset, 0.90f, false, 50, r.maxTex, 64);
        metrics.buildMetricsOnly(matrixrain::Color{0xFF, 0xFF, 0xFF}, r.mode, r.font, r.charset, 0.90f, false, 50,
                                 r.maxTex, 64);
        std::string why;
        CHECK_MSG(sameMetrics(full, metrics, why), std::string(r.mode) + " " + std::to_string(r.font) + ": " + why);
        if (r.maxTex > 0) CHECK(full.atlasW() <= r.maxTex && full.atlasH() <= r.maxTex);
    }
}

// The bug this step fixes: from the second start on, the grid ignored Glyph spacing. A disk-cache hit must have
// exactly the metrics (and pixels) of the fresh build that wrote the file.
TEST_CASE(diskCacheHitMatchesFreshBuild) {
    const std::string dir = freshDir("cachehit");
    for (const char* mode : {"green", "rainbow"}) {
        for (int spacing : {64, 85, 40}) {
            const AtlasInputs in = tvInputs(mode, 28, spacing);
            GlyphAtlas first, second;
            CHECK(loadFonts(first) && loadFonts(second));
            const auto r1 = AtlasBuilder::buildSingle(first, in, dir);
            const auto r2 = AtlasBuilder::buildSingle(second, in, dir);
            const std::string where = std::string(mode) + " spacing " + std::to_string(spacing);
            CHECK_MSG(!r1.cacheHit && r2.cacheHit, where + ": expected a miss then a disk hit");
            std::string why;
            CHECK_MSG(sameMetrics(first, second, why), where + ": " + why);
            CHECK_EQ(second.charStepW(), static_cast<int>(28 * spacing / 100.0f));
            CHECK_MSG(first.image().pixels == second.image().pixels, where + ": pixels differ");
        }
    }
}

// A cache file whose layout does not match (here: written for a larger texture limit) is not used.
TEST_CASE(diskCacheRejectsMismatchedLayout) {
    const std::string dir = freshDir("mismatch");
    AtlasInputs big = tvInputs("neon", 60, 64);
    big.maxTextureSize = 16384;
    GlyphAtlas writer;
    CHECK(loadFonts(writer));
    AtlasBuilder::buildSingle(writer, big, dir);
    AtlasInputs clamped = big;
    clamped.maxTextureSize = 4096;  // same key (the limit is not part of it), another layout
    GlyphAtlas reader;
    CHECK(loadFonts(reader));
    const auto r = AtlasBuilder::buildSingle(reader, clamped, dir);
    CHECK(!r.cacheHit);
    CHECK(reader.atlasW() <= 4096 && reader.atlasH() <= 4096);
}

// When the texture clamp shrinks the cells, the glyphs are rasterised smaller too and stay inside their cells: the
// outermost pixel columns of every cell carry no ink. (Up to 1.0.0 full-size glyphs spilled over.)
TEST_CASE(textureClampKeepsGlyphsInsideCells) {
    GlyphAtlas a;
    CHECK(loadFonts(a));
    a.build(matrixrain::Color{0xFF, 0xFF, 0xFF}, "neon", 60, "katakana", 0.90f, false, 50, 4096, 64);
    CHECK(a.atlasW() <= 4096 && a.atlasH() <= 4096);
    CHECK_MSG(a.rasterFontSize() < 60, "precondition: the clamp shrank the cells");
    const auto& img = a.image();
    const int cells = a.atlasW() / a.glyphW();
    int inkOnBorder = 0, inkTotal = 0;
    for (int y = 0; y < a.glyphH(); ++y) {  // the first brightness row (full brightness) of the first hue
        for (int c = 0; c < cells; ++c) {
            for (int x = 0; x < a.glyphW(); ++x) {
                const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) +
                                         static_cast<std::size_t>(c * a.glyphW() + x)) * 4 + 3;
                if (img.pixels[idx] == 0) continue;
                ++inkTotal;
                if (x == 0 || x == a.glyphW() - 1) ++inkOnBorder;
            }
        }
    }
    CHECK(inkTotal > 0);
    CHECK_EQ(inkOnBorder, 0);
}

// Remote cacheKeyDiffers, extended: same inputs give the same key; colour mode, Glyph spacing and the font file
// each change it.
TEST_CASE(cacheKeyDiffers) {
    const AtlasInputs a = tvInputs();
    AtlasInputs b = a;
    CHECK(AtlasBuilder::cacheKey(a, 1) == AtlasBuilder::cacheKey(b, 1));
    b.colorMode = "rainbow";
    CHECK(AtlasBuilder::cacheKey(a, 1) != AtlasBuilder::cacheKey(b, 1));
    b = a;
    b.glyphSpacingPct = 65;
    CHECK(AtlasBuilder::cacheKey(a, 1) != AtlasBuilder::cacheKey(b, 1));
    CHECK(AtlasBuilder::cacheKey(a, 1) != AtlasBuilder::cacheKey(a, 2));  // another font file
    b = a;
    b.maxTextureSize = 8192;  // a GPU property, not content: same key
    CHECK(AtlasBuilder::cacheKey(a, 1) == AtlasBuilder::cacheKey(b, 1));

    GlyphAtlas withFont;
    CHECK(loadFonts(withFont));
    CHECK(withFont.fontFingerprint("katakana") != 0);
    GlyphAtlas noFont;
    CHECK_EQ(noFont.fontFingerprint("katakana"), uint64_t{0});

    // The snow charset is drawn from two fonts (the kana's and the snowflakes' "symbols"): the key covers both, so a
    // new symbols font file gets new character images; charsets drawn from one font keep that font's fingerprint.
    GlyphAtlas withSymbols;
    CHECK(loadAllFonts(withSymbols));
    CHECK(withSymbols.fontFingerprint("snow") != 0);
    CHECK(withSymbols.fontFingerprint("snow") != withSymbols.fontFingerprint("ascii"));
    CHECK(withSymbols.fontFingerprint("snow") != withFont.fontFingerprint("snow"));  // withFont has no symbols font
    CHECK_EQ(withSymbols.fontFingerprint("katakana"), withFont.fontFingerprint("katakana"));
}

// The in-memory hit is per atlas: an atlas built for key A is rebuilt when asked for key B, even right after
// another atlas was built for B. (Up to 1.0.0 one process-wide slot could make A stand for B's content.)
TEST_CASE(memoryHitIsPerAtlas) {
    const AtlasInputs inA = tvInputs("green", 20, 64);
    const AtlasInputs inB = tvInputs("rainbow", 20, 64);
    GlyphAtlas a, b;
    CHECK(loadFonts(a) && loadFonts(b));
    AtlasBuilder::buildSingle(a, inA);
    AtlasBuilder::buildSingle(b, inB);
    const auto r = AtlasBuilder::buildSingle(a, inB);
    CHECK(!r.cacheHit);
    CHECK_EQ(a.colorVariants(), b.colorVariants());
    const auto again = AtlasBuilder::buildSingle(a, inB);
    CHECK(again.cacheHit);
}

// Pruning: old-format files and stray temporary files go, then the least recently used until the cap; other
// files are left alone.
TEST_CASE(pruneCacheDir) {
    const std::string dir = freshDir("prune");
    {
        std::ofstream(dir + "/oldformat.atlas", std::ios::binary) << "MRAT\x01\0\0\0junk";
        std::ofstream(dir + "/half.atlas.tmp", std::ios::binary) << "partial";
        std::ofstream(dir + "/notes.txt") << "not ours";
    }
    // three current files, oldest first
    std::vector<std::string> keys;
    const char* modes[] = {"green", "blue", "red"};
    uint64_t oneFile = 0;
    for (int i = 0; i < 3; ++i) {
        GlyphAtlas a;
        CHECK(loadFonts(a));
        AtlasBuilder::buildSingle(a, tvInputs(modes[i], 16, 64), dir);
        keys.push_back(AtlasBuilder::cacheKey(tvInputs(modes[i], 16, 64), a.fontFingerprint("katakana")));
        const fs::path p = fs::path(dir) / (keys.back() + ".atlas");
        CHECK(fs::exists(p));
        oneFile = fs::file_size(p);
        fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(3 - i));
    }
    // room for two: the oldest goes
    const auto res = AtlasBuilder::pruneCacheDir(dir, oneFile * 2);
    CHECK(!fs::exists(fs::path(dir) / "oldformat.atlas"));
    CHECK(!fs::exists(fs::path(dir) / "half.atlas.tmp"));
    CHECK(fs::exists(fs::path(dir) / "notes.txt"));
    CHECK(!fs::exists(fs::path(dir) / (keys[0] + ".atlas")));
    CHECK(fs::exists(fs::path(dir) / (keys[1] + ".atlas")));
    CHECK(fs::exists(fs::path(dir) / (keys[2] + ".atlas")));
    CHECK_EQ(res.removedFiles, 3);
    CHECK_EQ(res.keptBytes, oneFile * 2);

    // a cache hit makes a file the most recent
    GlyphAtlas a;
    CHECK(loadFonts(a));
    CHECK(AtlasBuilder::buildSingle(a, tvInputs("blue", 16, 64), dir).cacheHit);
    AtlasBuilder::pruneCacheDir(dir, oneFile);
    CHECK(fs::exists(fs::path(dir) / (keys[1] + ".atlas")));
    CHECK(!fs::exists(fs::path(dir) / (keys[2] + ".atlas")));
}

// The bundled font draws every character of every set: the 46 katakana (1.0.0's subset lacked ヲ and ン, drawn
// blank), the digits, A-Z and the message letters. Each glyph's cell has ink, except the message space.
// Every cell has ink: the rain's characters and, after them, the message letters A-Z 0-9 (for "snow" the kana and
// letters from the katakana font, the flakes from the symbols font).
TEST_CASE(bundledFontHasEveryGlyph) {
    for (const char* charset : {"katakana", "ascii", "binary", "digits", "snow"}) {
        GlyphAtlas a;
        CHECK(loadAllFonts(a));
        a.build(matrixrain::Color{0, 0xFF, 0}, "green", 24, charset, 0.88f);
        const auto& img = a.image();
        const int total = a.atlasW() / a.glyphW();
        std::string blank;
        for (int g = 0; g < total; ++g) {
            if (g == a.blankGlyph()) continue;
            int ink = 0;
            for (int y = 0; y < a.glyphH(); ++y)
                for (int x = g * a.glyphW(); x < (g + 1) * a.glyphW(); ++x)
                    if (img.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) +
                                    static_cast<std::size_t>(x)) * 4 + 3] > 0)
                        ++ink;
            if (ink == 0) blank += " " + std::to_string(g);
        }
        CHECK_MSG(blank.empty(), std::string(charset) + ": glyphs without ink:" + blank);
    }
}

// The black-screen bug (1.1.0 and before): with Rain layers on, the three layer atlases were stacked into one texture
// up to 4092 x 10848 in the multi-hue modes. Each layer is now its own texture: every layer image must fit the GPU
// limit on its own, in every multi-hue mode, at small to large font sizes, with and without Color layers.
TEST_CASE(multiHueLayerImagesFitTheGpu) {
    for (const char* mode : {"rainbow", "rainbow_gradient", "neon", "green", "snow", "candy", "lights"}) {
        for (int font : {16, 28, 40, 64}) {
            for (bool depth : {false, true}) {
                matrixrain::LayerPipeline pipe;
                pipe.setEnabled(true);
                CHECK(pipe.loadFont("cjk", kFont) && pipe.loadFont("mono", kFont) &&
                      pipe.loadFont("symbols", kSymbolsFont));
                AtlasInputs in = tvInputs(mode, font, 100);
                in.depthEnabled = depth;
                if (std::string(mode) == "snow") in.charset = "snow";
                matrixrain::BuildTimings t;
                pipe.build(in, t);
                for (int i = 0; i < matrixrain::LayerPipeline::LAYER_COUNT; ++i) {
                    const auto& img = pipe.layerImage(i);
                    CHECK_MSG(!img.empty() && img.width <= 4096 && img.height <= 4096,
                              std::string(mode) + " font " + std::to_string(font) + " layer " + std::to_string(i) +
                                  ": " + std::to_string(img.width) + "x" + std::to_string(img.height));
                }
            }
        }
    }
}

// The Christmas palettes: one colour variant per palette colour, drawn in that colour (the brightest level of each).
TEST_CASE(fixedPalettesDrawTheirColours) {
    for (const char* mode : {"snow", "candy", "lights"}) {
        const matrixrain::FixedPalette palette = matrixrain::fixedPalette(mode);
        CHECK(palette.count >= 3);
        CHECK(matrixrain::isMultiHueMode(mode));
        GlyphAtlas a;
        CHECK(loadAllFonts(a));
        a.build(matrixrain::Color{0, 0xFF, 0}, mode, 24, "katakana", 0.88f);
        CHECK_EQ(a.colorVariants(), palette.count);
        CHECK(a.brightnessLevels() >= 2);
        const auto& img = a.image();
        for (int cv = 0; cv < palette.count; ++cv) {
            // the most opaque pixel of glyph 0 at level 0 of variant cv has the palette colour (premultiplied)
            const int y0 = cv * a.brightnessLevels() * a.glyphH();
            int bestA = 0, r = 0, g = 0, b = 0;
            for (int y = y0; y < y0 + a.glyphH(); ++y)
                for (int x = 0; x < a.glyphW(); ++x) {
                    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) +
                                           static_cast<std::size_t>(x)) * 4;
                    if (img.pixels[i + 3] > bestA) {
                        bestA = img.pixels[i + 3];
                        b = img.pixels[i]; g = img.pixels[i + 1]; r = img.pixels[i + 2];
                    }
                }
            const matrixrain::Color want = palette.colors[cv];
            CHECK_MSG(bestA == 255 && r == want.r && g == want.g && b == want.b,
                      std::string(mode) + " variant " + std::to_string(cv) + ": " + std::to_string(r) + "," +
                          std::to_string(g) + "," + std::to_string(b) + " alpha " + std::to_string(bestA));
        }
    }
    CHECK_EQ(matrixrain::fixedPalette("green").count, 0);
    CHECK(!matrixrain::isMultiHueMode("custom"));
    CHECK(matrixrain::isMultiHueMode("neon"));
}

// The snow charset keeps the font size: its cells are sized by the katakana font (as plain katakana's), not by the
// taller snowflake font, so at font 28 nothing is clamped (1.2.0's first build drew it at 24 px)
TEST_CASE(snowCharsetKeepsTheFontSize) {
    for (int font : {18, 28}) {
        GlyphAtlas kana, snow;
        CHECK(loadAllFonts(kana) && loadAllFonts(snow));
        AtlasInputs in = tvInputs("snow", font, 100);
        AtlasBuilder::buildSingle(kana, in);
        in.charset = "snow";
        AtlasBuilder::buildSingle(snow, in);
        CHECK_EQ(snow.glyphH(), kana.glyphH());
        CHECK_EQ(snow.rasterFontSize(), font);
        CHECK(snow.atlasW() <= 4096 && snow.atlasH() <= 4096);
    }
    // the key names the content: the same names with other characters or colours are other keys
    AtlasInputs a = tvInputs("snow"), b = a;
    b.charset = "snow";
    CHECK(AtlasBuilder::cacheKey(a, 1) != AtlasBuilder::cacheKey(b, 1));
}
