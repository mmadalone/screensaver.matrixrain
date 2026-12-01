// Copyright (c) 2026 madalone. Random bursts: the remote's tap effects, played by the add-on on a timer.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ports of the remote's tapRandomizeStatistical, tapRandomizeGuaranteedMinimum, tapMultiEffectInteraction and
// tapSpawn_throughTheItem (UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp), with the item's tap string
// replaced by BurstDirector, plus the scheduler's timing.

#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/BurstDirector.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <string>
#include <vector>

using matrixrain::BurstConfig;
using matrixrain::BurstDirector;
using matrixrain::BurstEffects;
using matrixrain::BurstScheduler;
using matrixrain::BurstTarget;
using matrixrain::GlyphAtlas;
using matrixrain::RainSimulation;
using matrixrain::TestAccess;

namespace {

struct Fixture {
    GlyphAtlas     atlas;
    RainSimulation sim;
    Fixture() {
        sim.setDensity(0.7f);
        sim.setTrailLength(25);
        atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 16, sim.charset(), 0.88f);
        sim.initStreams(480.0f, 800.0f, atlas.view());
        sim.setMessages(U"TEST");
    }
    BurstTarget target() { return BurstTarget{&sim, atlas.view(), 480.0f, 800.0f}; }
    // The remote's tap at (240, 400)
    int tapCol() const { return std::clamp(static_cast<int>(240.0f / (480.0f / sim.gridCols())), 0, sim.gridCols() - 1); }
    int tapRow() const { return std::clamp(static_cast<int>(400.0f / (800.0f / sim.gridRows())), 0, sim.gridRows() - 1); }
};

BurstEffects only(bool burst, bool flash, bool scramble, bool spawn, bool message) {
    BurstEffects e;
    e.burst = burst;
    e.flash = flash;
    e.scramble = scramble;
    e.spawn = spawn;
    e.message = message;
    e.squareBurst = false;
    e.ripple = false;
    e.wipe = false;
    return e;
}

}  // namespace

TEST_CASE(tapRandomizeStatistical) {
    // Randomize 50 % with burst + message: P(burst) = 50 % draw + 12.5 % guarantee, about 62.5 %.
    Fixture f;
    BurstConfig cfg;
    cfg.effects = only(true, false, false, false, true);
    cfg.randomize = true;
    cfg.chance = 50;
    auto& trails = TestAccess::trails(TestAccess::glitch(f.sim));
    int burstFired = 0;
    const int N = 200;
    for (int i = 0; i < N; ++i) {
        const std::size_t before = trails.size();
        BurstDirector::play(BurstDirector::choose(cfg, f.sim), f.tapCol(), f.tapRow(), f.target());
        if (trails.size() > before) ++burstFired;
        trails.clear();
    }
    CHECK_MSG(burstFired > 60 && burstFired < 180, std::to_string(burstFired) + " of 200");
}

TEST_CASE(tapRandomizeGuaranteedMinimum) {
    // Randomize 10 %: P(all three fail) = 72.9 %, so the guarantee plays most bursts; something always happens.
    Fixture f;
    BurstConfig cfg;
    cfg.effects = only(true, false, true, false, true);
    cfg.randomize = true;
    cfg.chance = 10;
    auto& trails = TestAccess::trails(TestAccess::glitch(f.sim));
    for (int i = 0; i < 100; ++i) {
        const std::size_t trailsBefore = trails.size();
        const std::size_t overlayBefore = f.sim.messageOverlay().size();
        const std::vector<int> gridSnap = f.sim.charGrid();
        const BurstEffects chosen = BurstDirector::choose(cfg, f.sim);
        CHECK(chosen.any());
        BurstDirector::play(chosen, f.tapCol(), f.tapRow(), f.target());
        const bool burst = trails.size() > trailsBefore;
        const bool overlay = f.sim.messageOverlay().size() > overlayBefore;
        const bool grid = f.sim.charGrid() != gridSnap;
        CHECK_MSG(burst || overlay || grid, "burst " + std::to_string(i) + ": nothing played");
        trails.clear();
    }
    // Nothing enabled: nothing plays
    BurstConfig none;
    none.effects = only(false, false, false, false, false);
    none.randomize = true;
    CHECK(!BurstDirector::choose(none, f.sim).any());
}

TEST_CASE(tapMultiEffectInteraction) {
    // All five classic effects at once: each produces its state change.
    Fixture f;
    f.sim.setMessages(U"ABCD");
    for (int t = 0; t < 30; ++t) f.sim.advanceSimulation(f.atlas.view());
    auto& trails = TestAccess::trails(TestAccess::glitch(f.sim));
    const std::size_t trailsBefore = trails.size();
    const std::size_t overlayBefore = f.sim.messageOverlay().size();
    const std::size_t streamsBefore = f.sim.streams().size();
    const std::vector<int> gridSnap = f.sim.charGrid();
    BurstConfig cfg;
    cfg.effects = only(true, true, true, true, true);
    BurstDirector::play(BurstDirector::choose(cfg, f.sim), f.tapCol(), f.tapRow(), f.target());

    CHECK_MSG(trails.size() > trailsBefore + 15, "burst added " + std::to_string(trails.size() - trailsBefore));
    CHECK(f.sim.messageOverlay().size() > overlayBefore);
    const int gridCols = f.sim.gridCols(), gridRows = f.sim.gridRows();
    const int scrambleR = std::max(2, std::max(3, std::min(gridCols, gridRows) / 6) / 2);
    int scrambled = 0;
    for (int c = f.tapCol() - scrambleR; c <= f.tapCol() + scrambleR; ++c) {
        if (c < 0 || c >= gridCols) continue;
        for (int r = f.tapRow() - scrambleR; r <= f.tapRow() + scrambleR; ++r) {
            if (r < 0 || r >= gridRows || r == f.tapRow()) continue;  // skip the message row
            const auto idx = static_cast<std::size_t>(c * gridRows + r);
            if (f.sim.charGrid()[idx] != gridSnap[idx]) ++scrambled;
        }
    }
    CHECK_MSG(scrambled > 0, "scramble changed nothing");
    // Stream spawn (dead in the port before step 3): streams of its own
    CHECK_MSG(f.sim.streams().size() > streamsBefore, "stream spawn started nothing");
}

// Remote tapSpawn_throughTheItem: with Rain layers on a burst plays on the mid layer only.
TEST_CASE(burstsPlayOnTheMidLayer) {
    RainSimulation primary;
    primary.setDensity(0.7f);
    matrixrain::LayerPipeline pipe;
    pipe.setEnabled(true);
    matrixrain::AtlasInputs in;
    in.colorMode = "green";
    in.fontSize = 16;
    in.charset = "katakana";
    matrixrain::BuildTimings t;
    pipe.build(in, t);
    pipe.syncLayerConfig(primary, 30);
    pipe.initAllLayers(480.0f, 850.0f);
    std::size_t before[3];
    for (int i = 0; i < 3; ++i) before[i] = pipe.layerSim(i).streams().size();
    const std::size_t primaryBefore = primary.streams().size();
    BurstConfig cfg;
    cfg.effects = only(false, false, false, true, false);  // Stream spawn alone
    BurstTarget target{&pipe.midSim(), pipe.midAtlas().view(), 480.0f, 850.0f};
    BurstDirector::play(BurstDirector::choose(cfg, primary), pipe.midSim().gridCols() / 2,
                        pipe.midSim().gridRows() / 2, target);
    const std::size_t addedMid = pipe.layerSim(1).streams().size() - before[1];
    CHECK(addedMid >= 5 && addedMid <= 8);
    CHECK_EQ(pipe.layerSim(0).streams().size(), before[0]);
    CHECK_EQ(pipe.layerSim(2).streams().size(), before[2]);
    CHECK_EQ(primary.streams().size(), primaryBefore);
}

// The cell is clamped to the grid: a burst at an out-of-range cell plays at the nearest edge cell.
TEST_CASE(burstCellClamped) {
    Fixture f;
    BurstConfig cfg;
    cfg.effects = only(false, false, false, true, false);
    const std::size_t before = f.sim.streams().size();
    BurstDirector::play(BurstDirector::choose(cfg, f.sim), 9999, -5, f.target());
    CHECK(f.sim.streams().size() > before);
    for (std::size_t i = before; i < f.sim.streams().size(); ++i) {
        CHECK_EQ(f.sim.streams()[i].headCol, f.sim.gridCols() - 1);
        CHECK_EQ(f.sim.streams()[i].headRow, 0);
    }
}

// The scheduler: an interval in ms of rain time, +-1/8 jitter, restarted by a new interval.
TEST_CASE(burstSchedulerTiming) {
    BurstScheduler s;
    s.seed(1);
    s.setIntervalMs(20000);
    int lo = 1 << 30, hi = 0;
    for (int burst = 0; burst < 200; ++burst) {
        int elapsed = 0;
        while (!s.advance(50)) elapsed += 50;
        elapsed += 50;
        lo = std::min(lo, elapsed);
        hi = std::max(hi, elapsed);
    }
    CHECK_MSG(lo >= 20000 - 2500 && hi <= 20000 + 2500 + 50, std::to_string(lo) + ".." + std::to_string(hi));
    CHECK(hi - lo > 2000);  // the jitter is there
    // a slower rain tick takes as long in time, fewer ticks
    s.setIntervalMs(6000);
    int ticks = 0;
    while (!s.advance(300)) ++ticks;
    CHECK(ticks + 1 >= 6000 * 7 / 8 / 300 && ticks + 1 <= 6000 * 9 / 8 / 300 + 1);
    // clamps
    s.setIntervalMs(10);
    CHECK_EQ(s.intervalMs(), 1000);
    s.setIntervalMs(99999999);
    CHECK_EQ(s.intervalMs(), 600000);
}

TEST_CASE(burstSchedulerPicksInsideTheMargin) {
    BurstScheduler s;
    s.seed(3);
    for (int i = 0; i < 2000; ++i) {
        int c = -1, r = -1;
        s.pickCell(112, 63, c, r);
        CHECK(c >= 112 / 6 && c <= 111 - 112 / 6);
        CHECK(r >= 63 / 6 && r <= 62 - 63 / 6);
    }
    int c = -1, r = -1;
    s.pickCell(1, 2, c, r);
    CHECK(c == 0 && r == 1);
}

// The rain's random sequence is untouched by the scheduler: two simulations seeded alike stay identical while one of
// them only has bursts scheduled (none played).
TEST_CASE(schedulerDoesNotDisturbTheRain) {
    Fixture a, b;
    TestAccess::rng(a.sim).seed(9);
    TestAccess::rng(b.sim).seed(9);
    a.sim.initStreams(480.0f, 800.0f, a.atlas.view());
    b.sim.initStreams(480.0f, 800.0f, b.atlas.view());
    BurstScheduler s;
    s.setIntervalMs(1000);
    for (int t = 0; t < 200; ++t) {
        int c = 0, r = 0;
        if (s.advance(50)) s.pickCell(a.sim.gridCols(), a.sim.gridRows(), c, r);
        a.sim.advanceSimulation(a.atlas.view());
        b.sim.advanceSimulation(b.atlas.view());
    }
    CHECK(a.sim.charGrid() == b.sim.charGrid());
}
