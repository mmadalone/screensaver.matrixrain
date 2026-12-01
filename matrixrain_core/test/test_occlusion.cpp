// Copyright (c) 2026 madalone. Rain layers: nearer layers hide the farther layers' characters behind them.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// From the remote (UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp, commit 641f5c6):
// occlusionLevelThreshold, occlusionMappingMatchesBruteForce, glyphAtlasInkSize, layerOcclusionEmitWithinCount,
// layerOcclusionCappedFrameHidesNothing, layerOcclusionOverlaysOnTop and tapSpawn_framesHoldWithTapStreamsInFlight.
// The remote's hand-built scene tests (HidesFartherUnderLitNearer, FarBandTrailHiddenWhereDrawn,
// OnlyTheCellWinnerOccludes, ThresholdUsesFadeLevel, OverridesLightOccluders, OverlaysNeverHide,
// HiddenMidDoesNotOcclude, HalfWidthGlyphs) are covered by one property test on live frames:
// layerOcclusionFrameIsOffFrameMinusHidden checks every frame against an independent recomputation of the rule.
// The pipeline runs without a font (cell = font size), on the remote's 480x850 screen.

#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerOcclusion.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"
#include "matrixrain/SimContext.h"
#include "matrixrain/SingleLayerRenderer.h"
#include "matrixrain/Vertex.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <vector>

using matrixrain::AtlasInputs;
using matrixrain::GlyphAtlas;
using matrixrain::LayerOcclusion;
using matrixrain::LayerPipeline;
using matrixrain::MatrixRainVertex;
using matrixrain::RainSimulation;
using matrixrain::StreamState;
using matrixrain::TestAccess;
using matrixrain::MAX_EMIT_VERTICES;

namespace {

constexpr float kW = 480.0f, kH = 850.0f;

AtlasInputs pipelineInputs(const char* charset, int font, bool colorLayers) {
    AtlasInputs in;
    in.color = matrixrain::Color{0x00, 0xFF, 0x41};
    in.colorMode = "green";
    in.fontSize = font;
    in.charset = charset;
    in.fadeRate = 0.88f;
    in.depthEnabled = colorLayers;
    in.depthIntensity = 50;
    return in;
}

// The primary simulation whose settings syncLayerConfig forwards: down, speed 1, head glow on, no effects.
void setupPrimary(RainSimulation& primary, const AtlasInputs& in, float density, int trail) {
    primary.setDirection("down");
    primary.setCharset(in.charset);
    primary.setDensity(density);
    primary.setTrailLength(trail);
    primary.setGlow(true);
    primary.setDepthEnabled(in.depthEnabled);
    primary.setGlitch(false);
    primary.setGlitchChaos(false);
    primary.setMessagesEnabled(false);
    primary.setSubliminal(false);
}

// Built and initialised the way the add-on does it (build, syncLayerConfig, initAllLayers), RNGs seeded.
void setupPipeline(LayerPipeline& pipe, const RainSimulation& primary, const AtlasInputs& in, unsigned seed = 42) {
    pipe.setEnabled(true);
    matrixrain::BuildTimings t;
    pipe.build(in, t);
    pipe.syncLayerConfig(primary, 50);
    for (int i = 0; i < LayerPipeline::LAYER_COUNT; ++i) TestAccess::rng(TestAccess::layerSim(pipe, i)).seed(seed + i);
    pipe.initAllLayers(kW, kH);
}

// One frame the way the add-on draws it: count (capped like Render() caps it), buffers of exactly that size,
// renderAll.
struct LayerFrame {
    int rawCounted{0};
    int counted{0};
    int vi{0};
    int ii{0};
    std::vector<MatrixRainVertex> verts;
    std::vector<uint16_t> indices;
};

LayerFrame renderLayerFrame(LayerPipeline& pipe, const AtlasInputs& in, int glowFade = 50) {
    LayerFrame f;
    std::vector<int> sortScratch;
    std::vector<uint32_t> colorScratch;
    f.rawCounted = pipe.countVisibleQuads(glowFade, sortScratch);
    f.counted = std::min(f.rawCounted, MAX_EMIT_VERTICES / 4);
    f.verts.resize(static_cast<size_t>(f.counted) * 4);
    f.indices.resize(static_cast<size_t>(f.counted) * 6);
    if (f.counted > 0) {
        const uint32_t base = in.depthEnabled ? matrixrain::packColor(matrixrain::resolveColor(in.colorMode, in.color))
                                              : 0xFFFFFFFFu;
        pipe.renderAll(f.verts.data(), f.indices.data(), f.vi, f.ii, kW, kH, base, sortScratch, colorScratch,
                       glowFade, in.color, in.colorMode);
    }
    return f;
}

// The same scene with occlusion off (theta 2), then on (the default theta).
void renderOffOn(LayerPipeline& pipe, const AtlasInputs& in, LayerFrame& off, LayerFrame& on) {
    pipe.setOccluderMinBrightness(2.0f);
    TestAccess::configureOcclusion(pipe, kW, kH);
    off = renderLayerFrame(pipe, in);
    pipe.setOccluderMinBrightness(matrixrain::OCCLUDER_MIN_TRAIL_BRIGHTNESS);
    TestAccess::configureOcclusion(pipe, kW, kH);
    on = renderLayerFrame(pipe, in);
}

// A down trail placed by hand: head at (col, headRow), len cells up to row headRow - len + 1.
void placeTrail(StreamState& s, int col, int headRow, int len, float depthFactor) {
    s.active = true;
    s.pauseTicks = 0;
    s.stutterFrames = 0;
    s.flashFrames = 0;
    s.dx = 0;
    s.dy = 1;
    s.dxF = 0.0f;
    s.dyF = 1.0f;
    s.trailLength = len;
    s.depthFactor = depthFactor;
    s.colorVariant = 0;
    s.histHead = 0;
    s.histCount = 0;
    for (int r = headRow - len + 1; r <= headRow; ++r) {
        s.headCol = col;
        s.headRow = r;
        s.pushHistory();
    }
    s.headColF = static_cast<float>(col);
    s.headRowF = static_cast<float>(headRow);
}

// An empty stage: every stream inactive, no residual glow, no overrides or overlays, glyph 3 everywhere.
void clearScene(LayerPipeline& pipe) {
    for (int i = 0; i < 3; ++i) {
        RainSimulation& sim = TestAccess::layerSim(pipe, i);
        for (StreamState& s : TestAccess::streams(sim)) {
            s.active = false;
            s.pauseTicks = 1000000;
        }
        auto& age = TestAccess::cellAge(sim);
        std::fill(age.begin(), age.end(), 9999);
        auto& gb = TestAccess::glitchBright(TestAccess::glitch(sim));
        std::fill(gb.begin(), gb.end(), -1);
        TestAccess::trails(TestAccess::glitch(sim)).clear();
        auto& mb = TestAccess::messageBright(TestAccess::message(sim));
        std::fill(mb.begin(), mb.end(), 0);
        TestAccess::messageOverlay(TestAccess::message(sim)).clear();
        auto& grid = TestAccess::charGrid(sim);
        std::fill(grid.begin(), grid.end(), 3);
    }
}

}  // namespace

TEST_CASE(occlusionLevelThreshold) {
    struct Row { float theta; int levels; int expected; };
    const Row rows[] = {
        {0.0f, 16, 15}, {0.3f, 16, 10}, {0.3f, 8, 4}, {0.3f, 6, 3}, {1.0f, 16, 0}, {2.0f, 16, -1},
        {-1.0f, 16, 15}, {0.6f, 16, 6},  // 1 - 0.6f is 0.39999998 in float: still level 6
        {0.3f, 0, -1}, {std::numeric_limits<float>::quiet_NaN(), 16, -1},
    };
    for (const Row& r : rows)
        CHECK_MSG(LayerOcclusion::levelThreshold(r.theta, r.levels) == r.expected,
                  std::to_string(r.theta) + "," + std::to_string(r.levels));
    // The remote owner's theta keeps about the first 10 cells of a trail lit at the default fade (0.88, 16 levels)
    GlyphAtlas atlas;
    atlas.buildMetricsOnly(matrixrain::Color{0, 0xFF, 0x41}, "green", 16, "ascii", 0.88f);
    const int maxLevel = LayerOcclusion::levelThreshold(matrixrain::OCCLUDER_MIN_TRAIL_BRIGHTNESS,
                                                        atlas.brightnessLevels());
    int litCells = 0;
    while (litCells < static_cast<int>(atlas.brightnessMap().size()) &&
           atlas.brightnessMap()[static_cast<size_t>(litCells)] <= maxLevel)
        ++litCells;
    CHECK(std::fabs(matrixrain::OCCLUDER_MIN_TRAIL_BRIGHTNESS - 0.30f) < 1e-6f);
    CHECK_EQ(litCells, 10);
}

TEST_CASE(occlusionMappingMatchesBruteForce) {
    // isHidden only looks at the cells around the point: a scan of every marked nearer cell must agree, on grids
    // whose ink is smaller than, about, and larger than the cell pitch, with both width classes and shifted marks.
    const float inkScales[] = {0.3f, 1.0f, 2.6f, 3.6f};
    const int classPolicy[4][3] = {{0, 0, 1}, {0, 1, 0}, {0, 2, 0}, {0, 0, 2}};  // 0 both, 1 half, 2 full
    const float halfRatio = 0.55f / 0.85f;
    const int cols[3] = {60, 36, 26};
    const int rows[3] = {106, 65, 47};
    const int glyph[3] = {12, 19, 26};
    struct Mark { int c, r; bool shifted, halfWidth; };
    int mismatches = 0, boxMismatches = 0, hiddenPoints = 0, visiblePoints = 0, edgeSkips = 0, compared = 0;
    int marksOfClass[2] = {0, 0};
    for (int si = 0; si < 4; ++si) {
        const float inkScale = inkScales[si];
        LayerOcclusion occ;
        LayerOcclusion::Facts facts;
        for (int i = 0; i < 3; ++i) {
            const float fullW = kW / static_cast<float>(cols[i]) * inkScale;
            facts[static_cast<size_t>(i)] = {cols[i], rows[i], glyph[i], glyph[i], {fullW, fullW * halfRatio},
                                             kH / static_cast<float>(rows[i]) * inkScale, 16};
        }
        occ.configure(kW, kH, facts, 0.3f);
        occ.beginFrame();
        std::mt19937 rng(7);
        std::vector<Mark> marks[3];
        for (int n = 1; n < 3; ++n) {
            for (int c = 0; c < cols[n]; ++c) {
                for (int r = 0; r < rows[n]; ++r) {
                    if (rng() % 4 != 0) continue;
                    const bool shifted = (rng() % 3 == 0);
                    const int policy = classPolicy[si][n];
                    const bool halfWidth = (policy == 1) || (policy == 0 && rng() % 2 == 0);
                    occ.markOccluder(n, c, r, shifted, halfWidth);
                    marks[n].push_back({c, r, shifted, halfWidth});
                    ++marksOfClass[halfWidth ? 1 : 0];
                }
            }
        }
        for (int layer = 0; layer < 2; ++layer) {
            std::vector<std::pair<float, float>> points;
            std::uniform_real_distribution<float> randX(-30.0f, 510.0f), randY(-30.0f, 880.0f);
            for (int k = 0; k < 1500; ++k) points.emplace_back(randX(rng), randY(rng));
            const float colSp = kW / static_cast<float>(cols[layer]);
            const float rowSp = kH / static_cast<float>(rows[layer]);
            for (int c = 0; c < cols[layer]; ++c) {
                for (int r = 0; r < rows[layer]; r += 2) {
                    for (int s = 0; s < 2; ++s) {
                        float x = static_cast<float>(c) * colSp;
                        if (s == 1) x += colSp * matrixrain::LAYER_FAR_BAND_SHIFT;
                        points.emplace_back(x + static_cast<float>(glyph[layer]) * 0.5f,
                                            static_cast<float>(r) * rowSp + static_cast<float>(glyph[layer]) * 0.5f);
                    }
                }
            }
            for (const auto& [x, y] : points) {
                bool brute = false;
                for (int n = layer + 1; n < 3; ++n) {
                    const float nColSp = kW / static_cast<float>(cols[n]);
                    const float nRowSp = kH / static_cast<float>(rows[n]);
                    for (const Mark& m : marks[n]) {
                        const bool contained = TestAccess::inkContains(occ, n, m.c, m.r, m.shifted, m.halfWidth, x, y);
                        brute = brute || contained;
                        const float boxX = static_cast<float>(m.c) * nColSp +
                                           (m.shifted ? nColSp * matrixrain::LAYER_FAR_BAND_SHIFT : 0.0f) +
                                           static_cast<float>(glyph[n]) * 0.5f;
                        const float boxY = static_cast<float>(m.r) * nRowSp + static_cast<float>(glyph[n]) * 0.5f;
                        const float edge =
                            std::min(facts[static_cast<size_t>(n)].inkW[m.halfWidth ? 1 : 0] * 0.5f - std::fabs(x - boxX),
                                     facts[static_cast<size_t>(n)].inkH * 0.5f - std::fabs(y - boxY));
                        if (std::fabs(edge) < 1e-3f) ++edgeSkips;
                        else if ((edge > 0.0f) != contained) ++boxMismatches;
                    }
                }
                const bool fast = occ.isHidden(layer, x, y);
                ++compared;
                (fast ? hiddenPoints : visiblePoints)++;
                if (fast != brute) ++mismatches;
            }
        }
    }
    CHECK_EQ(mismatches, 0);
    CHECK_EQ(boxMismatches, 0);
    CHECK(hiddenPoints > 0 && visiblePoints > 0 && marksOfClass[0] > 0 && marksOfClass[1] > 0);
    CHECK(edgeSkips < compared / 100);
}

TEST_CASE(glyphAtlasInkSize) {
    // Ink boxes: full width 0.85 x 0.85 em, half width 0.55 x 0.85 em. Width class per glyph: half for every ascii,
    // binary and digits glyph, katakana's ten digits and the 37 appended message glyphs; full for kana. The blank
    // glyph is the appended message space (index 36 of them), none for ascii.
    struct Row { const char* charset; int mainGlyphs; int firstHalf; };
    const Row rows[] = {{"katakana", 56, 46}, {"nonexistent", 56, 46}, {"ascii", 36, 0}, {"binary", 2, 0},
                        {"digits", 10, 0}};
    for (const Row& row : rows) {
        const bool ascii = std::string(row.charset) == "ascii";
        const int total = row.mainGlyphs + (ascii ? 0 : 37);
        for (int font : {10, 16, 22, 30}) {
            GlyphAtlas a;
            a.buildMetricsOnly(matrixrain::Color{0, 0xFF, 0}, "green", font, row.charset, 0.88f);
            const auto full = a.inkSize(false), half = a.inkSize(true);
            const std::string where = std::string(row.charset) + " font " + std::to_string(font);
            CHECK_MSG(std::fabs(full.w - font * 0.85f) < 1e-4f && std::fabs(half.w - font * 0.55f) < 1e-4f &&
                          std::fabs(full.h - font * 0.85f) < 1e-4f && std::fabs(half.h - font * 0.85f) < 1e-4f,
                      where + ": ink sizes");
            for (int g = -1; g <= total; ++g) {
                const bool want = g >= row.firstHalf && g < total;
                CHECK_MSG(a.isHalfWidth(g) == want, where + ": width class of glyph " + std::to_string(g));
            }
            const int wantBlank = ascii ? -1 : a.messageGlyphOffset() + 36;
            CHECK_MSG(a.blankGlyph() == wantBlank, where + ": blank glyph");
        }
    }
    // The blank glyph really has no ink and a digit has some (the bundled font)
    GlyphAtlas digits;
    CHECK(digits.loadFont("cjk", MATRIXRAIN_TEST_FONT) && digits.loadFont("mono", MATRIXRAIN_TEST_FONT));
    digits.build(matrixrain::Color{0, 0xFF, 0}, "green", 16, "digits", 0.88f);
    auto inkPixels = [&digits](int glyphIdx) {
        const auto& img = digits.image();
        int n = 0;
        for (int y = 0; y < digits.glyphH(); ++y)
            for (int x = glyphIdx * digits.glyphW(); x < (glyphIdx + 1) * digits.glyphW(); ++x)
                if (img.pixels[(static_cast<size_t>(y) * static_cast<size_t>(img.width) + static_cast<size_t>(x)) * 4 + 3] > 0) ++n;
        return n;
    };
    CHECK(digits.blankGlyph() >= 0);
    CHECK_EQ(inkPixels(digits.blankGlyph()), 0);
    CHECK(inkPixels(0) > 0);
    // Port: the ink is of the size the glyphs are rasterised at and never larger than the cell
    GlyphAtlas clamped;
    CHECK(clamped.loadFont("cjk", MATRIXRAIN_TEST_FONT));
    clamped.buildMetricsOnly(matrixrain::Color{0xFF, 0xFF, 0xFF}, "neon", 60, "katakana", 0.9f, false, 50, 4096, 64);
    CHECK(clamped.rasterFontSize() < 60);
    CHECK(std::fabs(clamped.inkSize(false).w - std::min(clamped.rasterFontSize() * 0.85f,
                                                         static_cast<float>(clamped.glyphW()))) < 1e-4f);
    CHECK(clamped.inkSize(false).w <= static_cast<float>(clamped.glyphW()));
}

TEST_CASE(layerOcclusionEmitWithinCount) {
    // Hiding only drops counted quads, so emitted <= counted in every frame (buffers of exactly the counted size),
    // the near layer is never hidden, and the total is the sum of per-layer counts (SingleLayerRenderer counts one
    // simulation the same way; residual glow only on mid).
    struct Row { const char* charset; int font; float density; int trail; bool colorLayers; int effects; };
    // effects: 0 none, 1 glitch, 2 glitch + chaos + messages + subliminal, 3 chaos wipes + tap wipes,
    // 4 the same at 600 %, 5 at 50 %
    const Row rowsList[] = {
        {"ascii", 16, 0.7f, 83, false, 1},     {"ascii", 30, 2.1f, 180, false, 0},
        {"ascii", 30, 2.1f, 180, true, 0},     {"ascii", 16, 1.5f, 83, false, 2},
        {"digits", 16, 1.5f, 120, true, 2},    {"katakana", 30, 2.1f, 180, false, 3},
        {"katakana", 30, 2.1f, 180, false, 4}, {"ascii", 16, 0.7f, 83, false, 5},
    };
    for (const Row& row : rowsList) {
        const AtlasInputs in = pipelineInputs(row.charset, row.font, row.colorLayers);
        RainSimulation primary;
        setupPrimary(primary, in, row.density, row.trail);
        if (row.effects >= 1) primary.setGlitch(true);
        if (row.effects >= 3) {
            primary.setGlitchChaos(true);
            primary.setGlitchChaosFrequency(100);
            primary.setGlitchChaosSurge(false);
            primary.setGlitchChaosScramble(false);
            primary.setGlitchChaosFreeze(false);
            primary.setGlitchChaosSquareBurst(false);
            primary.setGlitchChaosRipple(false);
            primary.setGlitchChaosWipe(true);
            if (row.effects >= 4) {
                primary.setGlitchChaosWipeSpeed(row.effects == 4 ? 600 : 50);
                primary.setTapWipeSpeed(row.effects == 4 ? 600 : 50);
            }
        }
        if (row.effects == 2) {
            primary.setGlitchChaos(true);
            primary.setGlitchChaosFrequency(100);
            primary.setMessagesEnabled(true);
            primary.setMessages(U"WAKE UP NEO,FOLLOW THE WHITE RABBIT,KNOCK KNOCK");
            primary.setMessageInterval(1);
            primary.setSubliminal(true);
            primary.setSubliminalInterval(1);
            primary.setSubliminalFlash(true);
        }
        LayerPipeline pipe;
        setupPipeline(pipe, primary, in);

        int frames = 0, overruns = 0, drawn = 0, hidden = 0, nearHidden = 0, countMismatches = 0;
        matrixrain::SingleLayerRenderer perLayer;
        std::vector<uint8_t> perLayerDrawn;
        std::vector<int> perLayerOrder;
        for (int t = 1; t <= 300; ++t) {
            pipe.syncLayerConfig(primary, 50);
            pipe.advanceTick();
            if (row.effects >= 3 && t % 20 == 0) {  // a tap wipe from alternating sides on top of the chaos wipes
                RainSimulation& mid = pipe.midSim();
                mid.tapWipe((t / 20) % 2 ? 1 : mid.gridCols() - 2, mid.gridRows() / 2, pipe.midAtlas().colorVariants());
            }
            if (t % 10 != 0) continue;
            const LayerFrame f = renderLayerFrame(pipe, in);
            ++frames;
            if (f.vi > 4 * f.counted || f.ii > 6 * f.counted || f.ii != f.vi / 4 * 6) ++overruns;
            int layerSum = 0;
            for (int i = 0; i < LayerPipeline::LAYER_COUNT; ++i)
                layerSum += perLayer.countVisibleQuads(TestAccess::layerSim(pipe, i),
                                                       TestAccess::layerAtlas(pipe, i).view(), perLayerDrawn,
                                                       perLayerOrder, TestAccess::isInteractive(pipe, i) ? 50 : 0);
            if (f.rawCounted != layerSum) ++countMismatches;
            const auto& st = pipe.lastFrameOcclusion();
            for (int i = 0; i < 3; ++i) {
                drawn += st.drawn[i];
                hidden += st.hidden[i];
            }
            nearHidden += st.hidden[2];
        }
        const std::string where = std::string(row.charset) + " font " + std::to_string(row.font) + " effects " +
                                  std::to_string(row.effects) + (row.colorLayers ? " color layers" : "");
        CHECK_MSG(overruns == 0, where + ": emitted more than counted");
        CHECK_MSG(countMismatches == 0, where + ": total is not the per-layer sum");
        CHECK_MSG(drawn > 0 && hidden > 0, where + ": vacuous, " + std::to_string(hidden) + " hidden");
        CHECK_MSG(nearHidden == 0, where + ": near characters hidden");
    }
}

// Quads keyed by (width = the layer's glyph size, position in 1/64 px). Each layer has its own glyph size here.
using QuadKey = std::tuple<int, int, int>;
QuadKey quadKey(const MatrixRainVertex& v0, const MatrixRainVertex& v1) {
    return std::make_tuple(static_cast<int>(std::lround(v1.x - v0.x)), static_cast<int>(std::lround(v0.x * 64.0f)),
                           static_cast<int>(std::lround(v0.y * 64.0f)));
}
// off-frame minus on-frame, as a multiset (a negative count: the on-frame has a quad the off-frame lacks)
std::map<QuadKey, int> droppedQuads(const LayerFrame& off, const LayerFrame& on) {
    std::map<QuadKey, int> diff;
    for (int q = 0; q + 3 < off.vi; q += 4) ++diff[quadKey(off.verts[static_cast<size_t>(q)], off.verts[static_cast<size_t>(q) + 1])];
    for (int q = 0; q + 3 < on.vi; q += 4) --diff[quadKey(on.verts[static_cast<size_t>(q)], on.verts[static_cast<size_t>(q) + 1])];
    return diff;
}

// The rule recomputed from the simulations, independently of LayerOcclusion and LayerPipeline (glitches and Color
// layers off, head glow on, no invert: a trail cell's fade level is brightnessMap[step]). Occluders: near and mid
// trail characters with a real glyph and fade level <= the threshold that won their cell; a mid one only if no near
// occluder covers it. Hidden: far and mid quads (trails and mid residual glow) whose ink centre lies in the ink box of
// an occluder of a strictly nearer layer. The on-frame must be exactly the off-frame minus those.
TEST_CASE(layerOcclusionFrameIsOffFrameMinusHidden) {
    for (const char* charset : {"katakana", "digits"}) {
        const AtlasInputs in = pipelineInputs(charset, 16, false);
        RainSimulation primary;
        setupPrimary(primary, in, 1.5f, 83);
        LayerPipeline pipe;
        setupPipeline(pipe, primary, in, 11);
        struct Box { float cx, cy, hw, hh; };
        int frames = 0, hiddenTotal = 0, mismatches = 0, ties = 0;
        for (int t = 1; t <= 120; ++t) {
            pipe.syncLayerConfig(primary, 50);
            pipe.advanceTick();
            if (t % 15 != 0) continue;
            LayerFrame off, on;
            renderOffOn(pipe, in, off, on);
            ++frames;

            // Occluder boxes per layer (1 mid, 2 near), near first
            std::vector<Box> boxes[3];
            auto covered = [&](int layer, float x, float y, bool& tie) {
                for (int n = layer + 1; n < 3; ++n)
                    for (const Box& b : boxes[n]) {
                        const float m = std::min(b.hw - std::fabs(x - b.cx), b.hh - std::fabs(y - b.cy));
                        if (std::fabs(m) < 1e-3f) tie = true;
                        if (m >= 0.0f) return true;
                    }
                return false;
            };
            for (int layer = 2; layer >= 1; --layer) {
                const RainSimulation& sim = pipe.layerSim(layer);
                const GlyphAtlas& la = TestAccess::layerAtlas(pipe, layer);
                const int maxLevel = LayerOcclusion::levelThreshold(matrixrain::OCCLUDER_MIN_TRAIL_BRIGHTNESS,
                                                                    la.brightnessLevels());
                const int cols = sim.gridCols(), rows = sim.gridRows();
                const float colSp = kW / static_cast<float>(cols), rowSp = kH / static_cast<float>(rows);
                std::vector<uint8_t> claimed(static_cast<size_t>(cols * rows), 0);
                for (const StreamState& s : sim.streams()) {
                    if (!s.active) continue;
                    for (int step = 0; step < s.trailLength; ++step) {
                        int c = 0, r = 0;
                        s.trailPos(step, c, r);
                        if (c < 0 || c >= cols || r < 0 || r >= rows) continue;
                        const size_t idx = static_cast<size_t>(c * rows + r);
                        if (claimed[idx]) continue;  // the first stream to reach a cell wins it
                        claimed[idx] = 1;
                        const int glyph = sim.charGrid()[idx];
                        if (glyph < 0 || glyph == la.blankGlyph()) continue;
                        const int level = (step == 0) ? 0 : la.brightnessMap()[static_cast<size_t>(std::min(step, 127))];
                        if (level > maxLevel) continue;
                        const float x = static_cast<float>(c) * colSp + static_cast<float>(la.glyphW()) * 0.5f;
                        const float y = static_cast<float>(r) * rowSp + static_cast<float>(la.glyphH()) * 0.5f;
                        bool tie = false;
                        if (layer == 1 && covered(1, x, y, tie)) continue;  // a hidden mid character occludes nothing
                        const auto ink = la.inkSize(la.isHalfWidth(glyph));
                        boxes[layer].push_back({x, y, ink.w * 0.5f, ink.h * 0.5f});
                    }
                }
            }

            // Expected drops: off-frame far/mid quads under a box
            std::map<QuadKey, int> expected;
            for (int q = 0; q + 3 < off.vi; q += 4) {
                const auto& v0 = off.verts[static_cast<size_t>(q)];
                const QuadKey k = quadKey(v0, off.verts[static_cast<size_t>(q) + 1]);
                const int w = std::get<0>(k);
                int layer = -1;
                for (int i = 0; i < 2; ++i)
                    if (w == TestAccess::layerAtlas(pipe, i).glyphW()) layer = i;
                if (layer < 0) continue;
                const float x = v0.x + static_cast<float>(w) * 0.5f;
                const float y = v0.y + static_cast<float>(TestAccess::layerAtlas(pipe, layer).glyphH()) * 0.5f;
                bool tie = false;
                if (covered(layer, x, y, tie)) ++expected[k];
                if (tie) ++ties;
            }
            const auto dropped = droppedQuads(off, on);
            for (const auto& [k, n] : dropped) {
                if (n < 0) ++mismatches;
                const auto it = expected.find(k);
                if ((it == expected.end() ? 0 : it->second) != n) ++mismatches;
                hiddenTotal += std::max(0, n);
            }
            for (const auto& [k, n] : expected) {
                const auto it = dropped.find(k);
                if (it == dropped.end() || it->second != n) ++mismatches;
            }
        }
        CHECK_MSG(frames == 8 && hiddenTotal > 0, std::string(charset) + ": vacuous");
        CHECK_MSG(mismatches == 0 || ties > 0, std::string(charset) + ": " + std::to_string(mismatches) +
                                                   " quads differ from the recomputed rule");
    }
}

// With Color layers (shifted far band, depth bands, brightness floor) and glitches on: the dropped quads are exactly
// the far and mid trail and glow quads the frame's occluder masks cover (the masks rebuilt by a second count of the
// same state), never a near quad.
TEST_CASE(layerOcclusionDropsExactlyWhatTheMasksCover) {
    for (const char* charset : {"katakana", "digits"}) {
        const AtlasInputs in = pipelineInputs(charset, 16, true);
        RainSimulation primary;
        setupPrimary(primary, in, 1.5f, 83);
        primary.setGlitch(true);
        LayerPipeline pipe;
        setupPipeline(pipe, primary, in, 13);
        int frames = 0, hiddenTotal = 0, mismatches = 0, nearDropped = 0;
        for (int t = 1; t <= 120; ++t) {
            pipe.syncLayerConfig(primary, 50);
            pipe.advanceTick();
            if (t % 15 != 0) continue;
            LayerFrame off, on;
            renderOffOn(pipe, in, off, on);
            ++frames;
            std::vector<int> scratch;
            pipe.countVisibleQuads(50, scratch);  // reopens the frame with the same masks
            std::map<QuadKey, int> expected;
            const int nearW = TestAccess::layerAtlas(pipe, 2).glyphW();
            // Draw order: far trails, mid trails, mid glow, near trails, then the mid overlays (glitch trails, never
            // hidden). Mid-sized quads after the first near quad are overlays.
            int firstNear = off.vi;
            for (int q = 0; q + 3 < off.vi; q += 4)
                if (std::get<0>(quadKey(off.verts[static_cast<size_t>(q)], off.verts[static_cast<size_t>(q) + 1])) ==
                    nearW) {
                    firstNear = q;
                    break;
                }
            int overlayQuads = 0;
            for (int q = 0; q + 3 < off.vi; q += 4) {
                const auto& v0 = off.verts[static_cast<size_t>(q)];
                const QuadKey k = quadKey(v0, off.verts[static_cast<size_t>(q) + 1]);
                const int w = std::get<0>(k);
                if (w == nearW) continue;
                const int layer = (w == TestAccess::layerAtlas(pipe, 0).glyphW()) ? 0 : 1;
                if (layer == 1 && q > firstNear) {
                    ++overlayQuads;
                    continue;
                }
                const float x = v0.x + static_cast<float>(w) * 0.5f;
                const float y = v0.y + static_cast<float>(TestAccess::layerAtlas(pipe, layer).glyphH()) * 0.5f;
                if (pipe.occlusion().isHidden(layer, x, y)) ++expected[k];
            }
            const auto dropped = droppedQuads(off, on);
            for (const auto& [k, n] : dropped) {
                if (std::get<0>(k) == nearW && n != 0) nearDropped += n;
                const auto it = expected.find(k);
                if (n != (it == expected.end() ? 0 : it->second)) ++mismatches;
                hiddenTotal += std::max(0, n);
            }
            for (const auto& [k, n] : expected) {
                const auto it = dropped.find(k);
                if (it == dropped.end() || it->second != n) ++mismatches;
            }
            std::vector<MatrixRainVertex> v(static_cast<size_t>(MAX_EMIT_VERTICES));
            std::vector<uint16_t> ix(static_cast<size_t>(MAX_EMIT_VERTICES / 4) * 6);
            int vi = 0, ii = 0;
            std::vector<uint32_t> colors;
            pipe.renderAll(v.data(), ix.data(), vi, ii, kW, kH, 0xFFFFFFFFu, scratch, colors, 50, in.color,
                           in.colorMode);  // closes the reopened frame
        }
        CHECK_MSG(frames == 8 && hiddenTotal > 0, std::string(charset) + ": vacuous");
        CHECK_MSG(mismatches == 0, std::string(charset) + ": " + std::to_string(mismatches) + " quads differ");
        CHECK_EQ(nearDropped, 0);
    }
}

// Occlusion switched off (theta above 1): byte-identical to the frame without any occlusion step, and nothing hidden.
TEST_CASE(layerOcclusionOffIsTheOldFrame) {
    const AtlasInputs in = pipelineInputs("katakana", 16, true);
    RainSimulation primary;
    setupPrimary(primary, in, 1.5f, 83);
    LayerPipeline a, b;
    setupPipeline(a, primary, in, 5);
    setupPipeline(b, primary, in, 5);
    a.setOccluderMinBrightness(2.0f);
    TestAccess::configureOcclusion(a, kW, kH);
    b.setOccluderMinBrightness(5.0f);
    TestAccess::configureOcclusion(b, kW, kH);
    for (int t = 0; t < 60; ++t) {
        a.syncLayerConfig(primary, 50);
        a.advanceTick();
        b.syncLayerConfig(primary, 50);
        b.advanceTick();
    }
    const LayerFrame fa = renderLayerFrame(a, in), fb = renderLayerFrame(b, in);
    CHECK(fa.vi > 0 && fa.vi == fb.vi);
    CHECK(std::memcmp(fa.verts.data(), fb.verts.data(), static_cast<size_t>(fa.vi) * sizeof(MatrixRainVertex)) == 0);
    CHECK(!a.occlusion().active());
}

TEST_CASE(layerOcclusionCappedFrameHidesNothing) {
    // Over the 16,383-quad cap emitQuad drops the frame's last quads (near trails first), occluders included, so a
    // frame over the cap hides nothing: it is the occlusion-off frame. Font 10: one full-height trail per column fills
    // every cell of every layer. Control: without the far layer the frame fits, and lit near characters hide mid ones.
    const AtlasInputs in = pipelineInputs("ascii", 10, false);
    RainSimulation primary;
    setupPrimary(primary, in, 5.0f, 180);
    LayerPipeline pipe;
    setupPipeline(pipe, primary, in);
    clearScene(pipe);
    int cells = 0;
    bool enoughStreams = true;
    for (int i = 0; i < 3; ++i) {
        RainSimulation& sim = TestAccess::layerSim(pipe, i);
        auto& streams = TestAccess::streams(sim);
        const int cols = sim.gridCols(), rows = sim.gridRows();
        enoughStreams = enoughStreams && static_cast<int>(streams.size()) >= cols;
        for (int c = 0; c < cols && c < static_cast<int>(streams.size()); ++c)
            placeTrail(streams[static_cast<size_t>(c)], c, rows - 1, rows, 1.0f);
        cells += cols * rows;
    }
    LayerFrame off, on;
    renderOffOn(pipe, in, off, on);
    int onDrawn = 0, onHidden = 0;
    for (int i = 0; i < 3; ++i) {
        onDrawn += pipe.lastFrameOcclusion().drawn[i];
        onHidden += pipe.lastFrameOcclusion().hidden[i];
    }
    const bool sameAsOff =
        on.vi == off.vi && on.ii == off.ii &&
        std::memcmp(on.verts.data(), off.verts.data(), static_cast<size_t>(on.vi) * sizeof(MatrixRainVertex)) == 0;
    for (StreamState& s : TestAccess::streams(TestAccess::layerSim(pipe, 0))) s.active = false;
    const LayerFrame fits = renderLayerFrame(pipe, in);
    const int fitsHidden = pipe.lastFrameOcclusion().hidden[1];

    CHECK(enoughStreams && off.rawCounted == cells && on.rawCounted == cells && cells > MAX_EMIT_VERTICES / 4);
    CHECK(on.counted == MAX_EMIT_VERTICES / 4 && on.vi <= 4 * on.counted && on.ii <= 6 * on.counted);
    CHECK_EQ(onHidden, 0);
    CHECK(sameAsOff);
    CHECK_EQ(onDrawn, on.vi / 4);
    CHECK(fits.rawCounted <= MAX_EMIT_VERTICES / 4 && fitsHidden > 0);
}

TEST_CASE(layerOcclusionOverlaysOnTop) {
    // Overlays (glitch trails, tap bursts and ripples, message flash, message and tap overlays) are drawn after the
    // near layer and never hidden: put on lit near characters, they are the frame's last quads, byte for byte what an
    // overlay-only render emits.
    const AtlasInputs in = pipelineInputs("ascii", 16, false);
    RainSimulation primary;
    setupPrimary(primary, in, 2.0f, 83);
    primary.setGlitch(true);
    primary.setMessagesEnabled(true);
    primary.setMessages(U"WAKE UP NEO,THE MATRIX HAS YOU");
    primary.setMessageInterval(1);
    LayerPipeline pipe;
    setupPipeline(pipe, primary, in);
    for (int t = 0; t < 60; ++t) {
        pipe.syncLayerConfig(primary, 50);
        pipe.advanceTick();
    }
    RainSimulation& midSim = pipe.midSim();
    const GlyphAtlas& midAtlas = pipe.midAtlas();
    const RainSimulation& nearSim = pipe.layerSim(2);
    const GlyphAtlas& nearAtlas = TestAccess::layerAtlas(pipe, 2);
    const float nColSp = kW / static_cast<float>(nearSim.gridCols()), nRowSp = kH / static_cast<float>(nearSim.gridRows());
    const float mColSp = kW / static_cast<float>(midSim.gridCols()), mRowSp = kH / static_cast<float>(midSim.gridRows());
    int taps = 0;
    for (const StreamState& s : nearSim.streams()) {  // tap on lit near heads
        if (!s.active || s.headCol < 0 || s.headCol >= nearSim.gridCols() || s.headRow < 0 ||
            s.headRow >= nearSim.gridRows())
            continue;
        const float x = static_cast<float>(s.headCol) * nColSp + static_cast<float>(nearAtlas.glyphW()) * 0.5f;
        const float y = static_cast<float>(s.headRow) * nRowSp + static_cast<float>(nearAtlas.glyphH()) * 0.5f;
        const int mc = std::clamp(static_cast<int>(std::lround((x - midAtlas.glyphW() * 0.5f) / mColSp)), 0,
                                  midSim.gridCols() - 1);
        const int mr = std::clamp(static_cast<int>(std::lround((y - midAtlas.glyphH() * 0.5f) / mRowSp)), 0,
                                  midSim.gridRows() - 1);
        const int cv = midAtlas.colorVariants();
        midSim.tapBurst(mc, mr, cv);
        midSim.tapSquareBurst(mc, mr, cv);
        midSim.tapRipple(mc, mr, cv);
        midSim.tapWipe(mc, mr, cv);
        midSim.tapMessage(mc, mr, cv, mColSp, mRowSp, midAtlas.messageStepW(), midAtlas.messageGlyphOffset(),
                          midAtlas.glyphW(), kW, midSim.charset());
        TestAccess::messageBright(TestAccess::message(midSim))[static_cast<size_t>(mc * midSim.gridRows() + mr)] = 7;
        TestAccess::trails(TestAccess::glitch(midSim)).push_back(matrixrain::GlitchTrail{mc, mr, 0, 1, 3, 10, 0});
        if (++taps == 4) break;
    }
    CHECK_MSG(taps > 0, "no active near stream head on the grid after 60 ticks");

    std::vector<MatrixRainVertex> overlayVerts(static_cast<size_t>(MAX_EMIT_VERTICES));
    std::vector<uint16_t> overlayIdx(static_cast<size_t>(MAX_EMIT_VERTICES / 4) * 6);
    int ovi = 0, oii = 0;
    TestAccess::renderMidOverlays(pipe, overlayVerts.data(), overlayIdx.data(), ovi, oii, kW, kH, 0xFFFFFFFFu);

    std::vector<int> sortScratch;
    std::vector<uint32_t> colorScratch;
    const int counted = pipe.countVisibleQuads(50, sortScratch);
    CHECK(counted > 0 && counted < MAX_EMIT_VERTICES / 4);
    int overUnderLit = 0;
    for (int q = 0; q + 3 < ovi; q += 4)
        if (pipe.occlusion().isHidden(1, overlayVerts[static_cast<size_t>(q)].x + midAtlas.glyphW() * 0.5f,
                                      overlayVerts[static_cast<size_t>(q)].y + midAtlas.glyphH() * 0.5f))
            ++overUnderLit;
    std::vector<MatrixRainVertex> verts(static_cast<size_t>(counted) * 4);
    std::vector<uint16_t> indices(static_cast<size_t>(counted) * 6);
    int vi = 0, ii = 0;
    pipe.renderAll(verts.data(), indices.data(), vi, ii, kW, kH, 0xFFFFFFFFu, sortScratch, colorScratch, 50, in.color,
                   in.colorMode);
    const int hidden = pipe.lastFrameOcclusion().hidden[0] + pipe.lastFrameOcclusion().hidden[1];
    const bool tailMatches = ovi > 0 && vi >= ovi &&
                             std::memcmp(verts.data() + (vi - ovi), overlayVerts.data(),
                                         static_cast<size_t>(ovi) * sizeof(MatrixRainVertex)) == 0;
    CHECK(vi <= 4 * counted && ii <= 6 * counted);
    CHECK_MSG(ovi > 0 && overUnderLit > 0 && hidden > 0, "vacuous");
    CHECK_MSG(tailMatches, "the frame's last quads are not the overlays");
}

// Remote tapSpawn_framesHoldWithTapStreamsInFlight: frames with tap streams in flight, Rain layers on, never write
// more quads than counted, and the tap streams are in the frames.
TEST_CASE(tapSpawn_framesHoldWithTapStreamsInFlight) {
    const AtlasInputs in = pipelineInputs("ascii", 16, false);
    RainSimulation primary;
    setupPrimary(primary, in, 0.7f, 25);
    LayerPipeline pipe;
    setupPipeline(pipe, primary, in);
    RainSimulation& mid = pipe.midSim();
    mid.setTapSpawnCount(12);
    primary.setTapSpawnCount(12);
    const int rain = static_cast<int>(mid.streams().size());
    int frames = 0, overruns = 0, framesWithTapStreams = 0, most = 0;
    for (int t = 1; t <= 240; ++t) {
        pipe.syncLayerConfig(primary, 50);
        if (t % 7 == 0) mid.tapSpawn((t * 5) % mid.gridCols(), (t * 3) % mid.gridRows(), 1);
        pipe.advanceTick();
        if (t == 120) primary.setGravityMode(true);  // and through gravity mode
        if (t % 4 != 0) continue;
        const LayerFrame f = renderLayerFrame(pipe, in);
        ++frames;
        const int tapStreams = static_cast<int>(mid.streams().size()) - rain;
        most = std::max(most, tapStreams);
        if (tapStreams > 0) ++framesWithTapStreams;
        if (f.vi > 4 * f.counted || f.ii > 6 * f.counted || f.ii != f.vi / 4 * 6) ++overruns;
    }
    CHECK_EQ(overruns, 0);
    CHECK_EQ(frames, 60);
    CHECK(framesWithTapStreams > 40);
    CHECK(most <= 15);
}

// One texture per layer (1.1.1): renderAll reports index ranges in draw order (far, mid, near, mid overlays), each
// covering only its layer's quads, together every emitted index once; UVs stay in each layer's own atlas.
TEST_CASE(layerDrawRangesCoverTheFrame) {
    const AtlasInputs in = pipelineInputs("katakana", 16, true);
    RainSimulation primary;
    setupPrimary(primary, in, 1.5f, 83);
    primary.setGlitch(true);
    primary.setGlitchDirection(true);
    primary.setGlitchDirRate(100);
    primary.setMessagesEnabled(true);
    primary.setMessages(U"WAKE UP NEO");
    primary.setMessageInterval(1);
    LayerPipeline pipe;
    setupPipeline(pipe, primary, in);
    int framesWithOverlays = 0;
    for (int t = 1; t <= 200; ++t) {
        pipe.syncLayerConfig(primary, 50);
        pipe.advanceTick();
        if (t % 20 != 0) continue;
        const LayerFrame f = renderLayerFrame(pipe, in);
        const auto& ranges = pipe.lastFrameRanges();
        CHECK(!ranges.empty());
        int next = 0, lastOrder = -1;
        for (std::size_t k = 0; k < ranges.size(); ++k) {
            const auto& r = ranges[k];
            CHECK_EQ(r.firstIndex, next);
            CHECK(r.indexCount > 0 && r.indexCount % 6 == 0);
            // draw order: far(0), mid(1), near(2), mid overlays(1 again)
            const int order = (k > 0 && r.layer == 1 && ranges[k - 1].layer == 2) ? 3 : r.layer;
            CHECK(order > lastOrder);
            lastOrder = order;
            if (order == 3) ++framesWithOverlays;
            const GlyphAtlas& la = TestAccess::layerAtlas(pipe, r.layer);
            for (int i = r.firstIndex; i < r.firstIndex + r.indexCount; i += 6) {
                const auto& v0 = f.verts[f.indices[static_cast<size_t>(i)]];
                const auto& v2 = f.verts[f.indices[static_cast<size_t>(i) + 2]];
                CHECK_EQ(static_cast<int>(std::lround(v2.x - v0.x)), la.glyphW());  // the quad is this layer's
                CHECK(v0.tx >= 0.0f && v0.ty >= 0.0f && v2.tx <= 1.0f + 1e-6f && v2.ty <= 1.0f + 1e-6f);
            }
            next += r.indexCount;
        }
        CHECK_EQ(next, f.ii);
    }
    CHECK_MSG(framesWithOverlays > 0, "no frame with mid overlays: the overlay range went untested");
}
