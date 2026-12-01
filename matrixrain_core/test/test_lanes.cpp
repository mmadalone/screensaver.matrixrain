// Copyright (c) 2026 madalone. Lane model: rain reaches every column (down/up) and every row (left/right).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Port of the remote's lane tests (UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp, "Lane model",
// commit 98a8597): spreadLaneCoverage, sparseRespawnWalksEveryLane, denseLanesStayFixed,
// respawnPutsStrayStreamBackOnGrid, spreadWalkRestartsOnInit, goldenRatioRowSpawn. Same set-ups and the same
// assertions; QTest data rows become loops, and the atlas is GlyphAtlas::buildMetricsOnly without a font (cell =
// font size, grid step = font size x 0.85 as on the remote).

#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

using matrixrain::GlyphAtlas;
using matrixrain::RainSimulation;
using matrixrain::StreamState;
using matrixrain::TestAccess;

namespace {

constexpr double kGolden = 0.618033988749895;

// One Rain-layers layer (0 far, 1 mid, 2 near) set up the way LayerPipeline does it, primary sim at its defaults
// (speed 1.0, trail 25). Seeded, then initStreams(480, height). Mirrors the remote's setupLayerSim.
void setupLayerSim(RainSimulation& sim, GlyphAtlas& atlas, int layerIdx, int font, float density,
                   const char* dir, int height = 800, const char* colorMode = "green", unsigned seed = 42) {
    static constexpr float fontScales[]    = {matrixrain::LAYER_FAR_FONT_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_FONT_SCALE};
    static constexpr float speedScales[]   = {matrixrain::LAYER_FAR_SPEED_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_SPEED_SCALE};
    static constexpr float densityScales[] = {matrixrain::LAYER_FAR_DENSITY_SCALE, 1.0f,
                                              matrixrain::LAYER_NEAR_DENSITY_SCALE};
    static constexpr int   trailPcts[]     = {matrixrain::LAYER_FAR_TRAIL_PCT, 100, matrixrain::LAYER_NEAR_TRAIL_PCT};
    sim.setSpeed(1.0f * speedScales[layerIdx]);
    sim.setDensity(density * densityScales[layerIdx]);
    sim.setTrailLength(25 * trailPcts[layerIdx] / 100);
    sim.setDirection(dir);
    if (layerIdx != 1) {
        sim.setGlitch(false);
        sim.setGlitchChaos(false);
        sim.setMessagesEnabled(false);
        sim.setSubliminal(false);
    }
    const int layerFont = std::max(8, static_cast<int>(std::lround(font * fontScales[layerIdx])));
    atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, colorMode, layerFont, sim.charset(), 0.88f);
    TestAccess::rng(sim).seed(seed);
    sim.initStreams(480.0f, static_cast<float>(height), atlas.view());
}

int laneOf(const RainSimulation& sim, const StreamState& s) { return (sim.dy() != 0) ? s.headCol : s.headRow; }
int laneCount(const RainSimulation& sim) { return (sim.dy() != 0) ? sim.gridCols() : sim.gridRows(); }

int longestFalseRun(const std::vector<bool>& flags) {
    int best = 0, run = 0;
    for (bool f : flags) {
        run = f ? 0 : run + 1;
        best = std::max(best, run);
    }
    return best;
}

std::string setupText(const char* dir, int layer, int font, float density) {
    return std::string(dir) + " layer " + std::to_string(layer) + " font " + std::to_string(font) + " density " +
           std::to_string(density);
}

}  // namespace

TEST_CASE(spreadLaneCoverage) {
    static const char* const dirs[] = {"down", "up", "left", "right"};
    struct Row { int font; int layer; int slider; const char* dir; int height; };
    std::vector<Row> rows;
    for (int font : {16, 30})
        for (int layer = 0; layer < 3; ++layer)
            for (int slider : {20, 70, 210})
                for (const char* dir : dirs) rows.push_back({font, layer, slider, dir, 800});
    rows.push_back({30, 2, 210, "down", 850});  // the remote owner's case: near layer, 13 streams for 14 columns

    for (const Row& row : rows) {
        RainSimulation sim;
        GlyphAtlas atlas;
        setupLayerSim(sim, atlas, row.layer, row.font, row.slider / 100.0f, row.dir, row.height);
        const auto av = atlas.view();
        const int cols = sim.gridCols(), rowsN = sim.gridRows();
        const int S = laneCount(sim);
        const auto& streams = sim.streams();
        const int N = static_cast<int>(streams.size());
        const std::string where = setupText(row.dir, row.layer, row.font, row.slider / 100.0f) + " N=" +
                                  std::to_string(N) + " S=" + std::to_string(S);

        // (a) every lane stays inside [0, S): at init and after every tick
        int outOfRange = 0;
        auto checkLaneRange = [&]() {
            for (const auto& s : streams) {
                const int lane = laneOf(sim, s);
                if (lane < 0 || lane >= S) ++outOfRange;
            }
        };
        checkLaneRange();

        // (b) start-up spread: no long run of lanes without a stream (none at all when N >= S)
        std::vector<bool> ownedAtInit(static_cast<std::size_t>(S), false);
        for (const auto& s : streams) {
            const int l = laneOf(sim, s);
            if (l >= 0 && l < S) ownedAtInit[static_cast<std::size_t>(l)] = true;
        }
        const int longestDryAtInit = longestFalseRun(ownedAtInit);
        const int allowedDryAtInit = (N < S) ? 3 * ((S + N - 1) / N) : 0;

        // (c) every lane gets an active stream with its head on the grid within 5000 ticks
        std::vector<bool> rained(static_cast<std::size_t>(S), false);
        int dryCount = S;
        auto markRain = [&]() {
            for (const auto& st : streams) {
                if (!st.active || st.headCol < 0 || st.headCol >= cols || st.headRow < 0 || st.headRow >= rowsN)
                    continue;
                const int lane = laneOf(sim, st);
                if (!rained[static_cast<std::size_t>(lane)]) {
                    rained[static_cast<std::size_t>(lane)] = true;
                    --dryCount;
                }
            }
        };
        markRain();
        int ticks = 0;
        while (dryCount > 0 && ticks < 5000) {
            sim.advanceSimulation(av);
            ++ticks;
            checkLaneRange();
            markRain();
        }

        CHECK_MSG(outOfRange == 0, where + ": " + std::to_string(outOfRange) + " lane value(s) off the grid");
        CHECK_MSG(longestDryAtInit <= allowedDryAtInit,
                  where + ": start-up run of " + std::to_string(longestDryAtInit) + " lanes without a stream");
        CHECK_MSG(dryCount == 0, where + ": " + std::to_string(dryCount) + " lane(s) never rained in 5000 ticks");
    }
}

TEST_CASE(sparseRespawnWalksEveryLane) {
    // Mid layer, font 16, left rain at density 0.5: 30 streams for 61 row lanes, rainbow colours. S forced respawns
    // must first fill exactly the lanes left dry at init, cover every lane once, give each lane the hue the old
    // one-stream-per-lane layout gave it, and not depend on the RNG seed.
    std::vector<int> laneSeq[2], hueSeq[2];
    const unsigned seeds[2] = {1u, 2u};
    for (int run = 0; run < 2; ++run) {
        RainSimulation sim;
        GlyphAtlas atlas;
        setupLayerSim(sim, atlas, 1, 16, 0.5f, "left", 800, "rainbow", seeds[run]);
        const int S = laneCount(sim);
        auto& streams = TestAccess::streams(sim);
        const int N = static_cast<int>(streams.size());
        const int CV = atlas.view().colorVariants;
        CHECK_MSG(S == 61 && N == 30 && CV > 1, "precondition S=61 N=30 CV>1, got S=" + std::to_string(S) +
                                                    " N=" + std::to_string(N) + " CV=" + std::to_string(CV));

        std::vector<bool> ownedAtInit(static_cast<std::size_t>(S), false);
        for (const auto& s : streams) {
            const int l = laneOf(sim, s);
            if (l >= 0 && l < S) ownedAtInit[static_cast<std::size_t>(l)] = true;
        }
        for (int k = 0; k < S; ++k) {
            StreamState& s = streams[static_cast<std::size_t>(k % N)];
            sim.spawnStream(s, false);
            laneSeq[run].push_back(laneOf(sim, s));
            hueSeq[run].push_back(s.colorVariant);
        }

        // the first S-N respawns each land on a different lane that was dry at init
        std::vector<bool> filled(static_cast<std::size_t>(S), false);
        for (int k = 0; k < S - N; ++k) {
            const int l = laneSeq[run][static_cast<std::size_t>(k)];
            CHECK_MSG(l >= 0 && l < S && !ownedAtInit[static_cast<std::size_t>(l)] &&
                          !filled[static_cast<std::size_t>(l)],
                      "respawn " + std::to_string(k) + " hit lane " + std::to_string(l) + ", not a dry one");
            filled[static_cast<std::size_t>(l)] = true;
        }
        // S respawns are a permutation of [0, S)
        std::vector<int> hits(static_cast<std::size_t>(S), 0);
        for (int l : laneSeq[run]) {
            CHECK(l >= 0 && l < S);
            ++hits[static_cast<std::size_t>(l)];
        }
        CHECK(std::count(hits.begin(), hits.end(), 1) == S);
        // hue per lane = the old layout's
        for (int k = 0; k < S; ++k) {
            const int lane = laneSeq[run][static_cast<std::size_t>(k)];
            const int expected = static_cast<int>(lane * kGolden * CV) % CV;
            CHECK_MSG(hueSeq[run][static_cast<std::size_t>(k)] == expected,
                      "respawn " + std::to_string(k) + " lane " + std::to_string(lane) + " wrong hue");
        }
    }
    CHECK_MSG(laneSeq[0] == laneSeq[1] && hueSeq[0] == hueSeq[1], "respawn lanes depend on the RNG seed");
}

TEST_CASE(denseLanesStayFixed) {
    // At least one stream per lane: every stream keeps its lane and hue for good, the extra streams are spread
    // over the lanes instead of crowding the left/top, and the hue per (lane, rank) is the old layout's.
    struct Row { int layer; int font; int slider; const char* dir; };
    const Row rowsList[] = {{1, 16, 70, "down"}, {1, 16, 120, "left"}, {0, 16, 210, "down"}};
    for (const Row& row : rowsList) {
        RainSimulation sim;
        GlyphAtlas atlas;
        setupLayerSim(sim, atlas, row.layer, row.font, row.slider / 100.0f, row.dir, 800, "rainbow");
        const auto av = atlas.view();
        const int S = laneCount(sim);
        const auto& streams = sim.streams();
        const int N = static_cast<int>(streams.size());
        const int CV = av.colorVariants;
        const std::string where = setupText(row.dir, row.layer, row.font, row.slider / 100.0f);
        CHECK_MSG(N >= S && N % S != 0 && CV > 1, where + ": precondition dense with a remainder");

        std::vector<int> lane0(static_cast<std::size_t>(N)), hue0(static_cast<std::size_t>(N));
        std::vector<int> owners(static_cast<std::size_t>(S), 0);
        for (int i = 0; i < N; ++i) {
            const auto ui = static_cast<std::size_t>(i);
            lane0[ui] = laneOf(sim, streams[ui]);
            hue0[ui] = streams[ui].colorVariant;
            CHECK_MSG(lane0[ui] >= 0 && lane0[ui] < S, where + ": stream off grid");
            ++owners[static_cast<std::size_t>(lane0[ui])];
        }
        const int fewest = N / S, most = (N + S - 1) / S;
        std::vector<bool> extraOwner(static_cast<std::size_t>(S), false);
        for (int l = 0; l < S; ++l) {
            const int o = owners[static_cast<std::size_t>(l)];
            CHECK_MSG(o == fewest || o == most, where + ": lane " + std::to_string(l) + " has " + std::to_string(o));
            extraOwner[static_cast<std::size_t>(l)] = (o == most);
        }
        CHECK_MSG(longestFalseRun(extraOwner) <= 3 * ((S + N % S - 1) / (N % S)), where + ": extras crowd together");

        for (int i = 0; i < N; ++i) {
            const auto ui = static_cast<std::size_t>(i);
            const int expected = static_cast<int>((lane0[ui] + (i / S) * S) * kGolden * CV) % CV;
            CHECK_MSG(hue0[ui] == expected, where + ": stream " + std::to_string(i) + " without the old hue");
        }

        std::vector<bool> prevActive(static_cast<std::size_t>(N)), respawned(static_cast<std::size_t>(N), false);
        for (int i = 0; i < N; ++i) prevActive[static_cast<std::size_t>(i)] = streams[static_cast<std::size_t>(i)].active;
        int changes = 0;
        for (int t = 1; t <= 3000; ++t) {
            sim.advanceSimulation(av);
            for (int i = 0; i < N; ++i) {
                const auto ui = static_cast<std::size_t>(i);
                const StreamState& s = streams[ui];
                if (s.active && !prevActive[ui]) respawned[ui] = true;
                prevActive[ui] = s.active;
                if (laneOf(sim, s) != lane0[ui] || s.colorVariant != hue0[ui]) ++changes;
            }
        }
        CHECK_MSG(changes == 0, where + ": " + std::to_string(changes) + " lane/hue change(s) in 3000 ticks");
        CHECK_MSG(std::count(respawned.begin(), respawned.end(), false) == 0,
                  where + ": a stream never respawned in 3000 ticks");
    }
}

TEST_CASE(respawnPutsStrayStreamBackOnGrid) {
    // A stream whose lane is off the grid (a tap spawn, gravity turned off without a restart, or the port's
    // Direction change turning running streams) gets an in-grid lane at its next respawn; with >= 1 stream per lane
    // it goes back to its own lane.
    static const char* const dirs[] = {"down", "up", "left", "right"};
    for (const char* dir : dirs) {
        for (float density : {0.3f, 1.5f}) {
            for (bool strayHigh : {false, true}) {
                RainSimulation sim;
                GlyphAtlas atlas;
                setupLayerSim(sim, atlas, 1, 16, density, dir);
                const bool vertical = (sim.dy() != 0);
                const int S = laneCount(sim);
                auto& streams = TestAccess::streams(sim);
                const bool dense = static_cast<int>(streams.size()) >= S;
                StreamState& s = streams[1];
                const int initLane = laneOf(sim, s);
                const int stray = strayHigh ? S + 2 : -3;
                if (vertical) {
                    s.headCol = stray;
                    s.headColF = static_cast<float>(stray);
                } else {
                    s.headRow = stray;
                    s.headRowF = static_cast<float>(stray);
                }
                s.active = false;
                sim.spawnStream(s, false);

                const std::string where = setupText(dir, 1, 16, density) + (strayHigh ? " S+2" : " -3");
                const int lane = laneOf(sim, s);
                CHECK_MSG(lane >= 0 && lane < S, where + ": lane " + std::to_string(lane) + " after respawn");
                CHECK(s.headColF == static_cast<float>(s.headCol));
                CHECK(s.headRowF == static_cast<float>(s.headRow));
                CHECK_MSG(!sim.isStreamOffScreen(s), where + ": respawned stream off screen");
                if (dense) CHECK_EQ(lane, initLane);
            }
        }
    }
}

TEST_CASE(spreadWalkRestartsOnInit) {
    // The sparse lane walk restarts on every initStreams, so the same seed gives the same respawn lanes.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 2, 30, 2.1f, "down");  // the remote owner's near layer: 12 streams for 14 columns
    const auto av = atlas.view();
    const int S = laneCount(sim);
    CHECK_MSG(static_cast<int>(sim.streams().size()) < S, "precondition: sparse");

    auto respawnLanes = [&sim, &av]() {
        const auto& streams = sim.streams();
        const std::size_t count = streams.size();
        std::vector<bool> wasActive(count);
        for (std::size_t i = 0; i < count; ++i) wasActive[i] = streams[i].active;
        std::vector<int> lanes;
        for (int t = 0; t < 600; ++t) {
            sim.advanceSimulation(av);
            for (std::size_t i = 0; i < count; ++i) {
                if (streams[i].active && !wasActive[i]) lanes.push_back(laneOf(sim, streams[i]));
                wasActive[i] = streams[i].active;
            }
        }
        return lanes;
    };
    const std::vector<int> first = respawnLanes();
    TestAccess::rng(sim).seed(42);
    sim.initStreams(480.0f, 800.0f, av);
    const std::vector<int> second = respawnLanes();

    CHECK_MSG(static_cast<int>(first.size()) > S / 2, "too few respawns in 600 ticks");
    CHECK_MSG(first == second, "respawn lanes differ after re-init");
}

TEST_CASE(goldenRatioRowSpawn) {
    // Gravity respawn distributes positions with no duplicate (col, row) pairs: the coprime golden step covers the
    // full 2-D grid.
    RainSimulation sim;
    GlyphAtlas atlas;
    atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 16, "katakana", 0.88f);
    sim.setDensity(0.385f);
    sim.initStreams(480.0f, 800.0f, atlas.view());
    sim.setGravityMode(true);
    sim.setGravityDirection(1.0f, 0.0f);  // horizontal right

    TestAccess::gravitySpawnRow(sim) = 0;
    std::set<std::pair<int, int>> cells;
    auto& streams = TestAccess::streams(sim);
    for (auto& s : streams) {
        sim.spawnStream(s, false);
        cells.insert({s.headCol, s.headRow});
    }
    CHECK_EQ(cells.size(), streams.size());
}

// Kodi-only check: the port's 1080p television grid at the owner's settings (font 28, Glyph spacing 64 %,
// density 100 %) with Rain layers on. Every column of the far and near layers rains over time (before the lane
// walk about two thirds of the far and three quarters of the near layer's columns stayed dry).
TEST_CASE(kodiTelevisionLayersEveryColumnRains) {
    for (int layer : {0, 2}) {
        RainSimulation sim;
        GlyphAtlas atlas;
        static constexpr float fontScales[] = {matrixrain::LAYER_FAR_FONT_SCALE, 1.0f,
                                               matrixrain::LAYER_NEAR_FONT_SCALE};
        static constexpr float densityScales[] = {matrixrain::LAYER_FAR_DENSITY_SCALE, 1.0f,
                                                  matrixrain::LAYER_NEAR_DENSITY_SCALE};
        const int layerFont = std::max(8, static_cast<int>(std::lround(28 * fontScales[layer])));
        atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", layerFont, "katakana", 0.85f, false, 50,
                               0, 64);
        sim.setDensity(1.0f * densityScales[layer]);
        TestAccess::rng(sim).seed(7);
        sim.initStreams(1920.0f, 1080.0f, atlas.view());
        const auto av = atlas.view();
        const int cols = sim.gridCols(), rows = sim.gridRows();
        CHECK(static_cast<int>(sim.streams().size()) < cols);  // sparse: the case the fix is for
        std::vector<bool> rained(static_cast<std::size_t>(cols), false);
        int dry = cols;
        for (int t = 0; t < 20000 && dry > 0; ++t) {
            sim.advanceSimulation(av);
            for (const auto& s : sim.streams()) {
                if (!s.active || s.headCol < 0 || s.headCol >= cols || s.headRow < 0 || s.headRow >= rows) continue;
                if (!rained[static_cast<std::size_t>(s.headCol)]) {
                    rained[static_cast<std::size_t>(s.headCol)] = true;
                    --dry;
                }
            }
        }
        CHECK_MSG(dry == 0, "layer " + std::to_string(layer) + ": " + std::to_string(dry) + " of " +
                                std::to_string(cols) + " columns never rained");
    }
}
