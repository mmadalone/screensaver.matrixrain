// Copyright (c) 2026 madalone. Screen wipe edge to edge, its Wipe speed, and glitch trails sparing messages.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Port of the remote's wipe tests (UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp; commits 0c5e354,
// 7c005e6, 84bde8b): tapWipeCrossesScreen, tapWipeKeepsFullHeightWhenNearlyFull, chaosWipeCrossesScreen,
// wipeSkipsMessageCells, wipeDefaultSpeedMovesWithSharedClock, wipeSpeedCrossesScreen,
// wipeLightsItsEdgeColumnAtFullSpeed, wipeSkipsMessageCellsAtFullSpeed, wipeSpeedChangeKeepsStreaksInFlight,
// wipeSpeedWithoutWipeKeepsRandomSequence, chaosWipeUsesChaosWipeSpeed, and wipeSpeedPlumbing at the simulation and
// pipeline level (the item's signals do not exist on Kodi).

#include "LayerSimSetup.h"
#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/GlitchEngine.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

using matrixrain::GlitchEngine;
using matrixrain::GlitchTrail;
using matrixrain::GlyphAtlas;
using matrixrain::RainSimulation;
using matrixrain::TestAccess;
using mrtest::setupLayerSim;

namespace {

int ceilDivInt(int a, int b) { return (a + b - 1) / b; }

std::vector<GlitchTrail>& trailsOf(RainSimulation& sim) { return TestAccess::trails(TestAccess::glitch(sim)); }
int& clockOf(RainSimulation& sim) { return TestAccess::dirTrailTickCounter(TestAccess::glitch(sim)); }
void advanceTrailsOnly(RainSimulation& sim, const GlyphAtlas& atlas) {
    TestAccess::advanceTrailsOnly(sim, atlas.view().glyphCount);
}

// The wipe streak of row `row`, looked up again every tick: swap-removes reorder the trail list
const GlitchTrail* wipeStreakOfRow(const std::vector<GlitchTrail>& trails, int row) {
    for (const GlitchTrail& gt : trails)
        if (gt.row == row && gt.pace > 0) return &gt;
    return nullptr;
}

void chaosWipeOnly(RainSimulation& sim) {
    sim.setGlitch(true);
    sim.setGlitchChaos(true);
    sim.setGlitchChaosSurge(false);
    sim.setGlitchChaosScramble(false);
    sim.setGlitchChaosFreeze(false);
    sim.setGlitchChaosSquareBurst(false);
    sim.setGlitchChaosRipple(false);
    sim.setGlitchChaosScatter(false);
    sim.setGlitchChaosWipe(true);
}

}  // namespace

TEST_CASE(tapWipeCrossesScreen) {
    // Every row gets a streak (about a quarter skipped), each starts on the edge cell of the tapped side, sweeps away
    // from it and is gone only after its tail has reached the far edge.
    for (int font : {30, 16}) {
        for (bool tapLeft : {true, false}) {
            RainSimulation sim;
            GlyphAtlas atlas;
            setupLayerSim(sim, atlas, 1, font, 0.7f, "down", 850);
            const int cols = sim.gridCols(), rows = sim.gridRows();
            auto& trails = trailsOf(sim);
            trails.clear();
            clockOf(sim) = 0;
            const int dir = tapLeft ? 1 : -1;
            sim.tapWipe(tapLeft ? 2 : cols - 3, rows / 2, atlas.view().colorVariants);

            std::vector<int> spawnedRows;
            std::map<int, int> lengthOfRow, farthest;
            std::set<int> colours;
            int wrongStart = 0, maxLife = 0;
            for (const GlitchTrail& gt : trails) {
                if (gt.dx != dir || gt.dy != 0 || gt.col != (tapLeft ? 0 : cols - 1)) ++wrongStart;
                spawnedRows.push_back(gt.row);
                lengthOfRow[gt.row] = gt.length;
                farthest[gt.row] = gt.col;
                colours.insert(gt.colorVariant);
                maxLife = std::max(maxLife, gt.framesLeft);
            }
            std::sort(spawnedRows.begin(), spawnedRows.end());
            const bool unique = std::adjacent_find(spawnedRows.begin(), spawnedRows.end()) == spawnedRows.end();
            int maxGap = 0;
            for (std::size_t i = 1; i < spawnedRows.size(); ++i)
                maxGap = std::max(maxGap, spawnedRows[i] - spawnedRows[i - 1]);
            const bool fullHeight = static_cast<int>(spawnedRows.size()) >= rows / 2 && !spawnedRows.empty() &&
                                    spawnedRows.front() <= 3 && spawnedRows.back() >= rows - 4 && maxGap <= 6;

            int ticks = 0;
            while (!trails.empty() && ticks <= maxLife + 2) {
                advanceTrailsOnly(sim, atlas);
                ++ticks;
                for (const GlitchTrail& gt : trails)
                    farthest[gt.row] = tapLeft ? std::max(farthest[gt.row], gt.col) : std::min(farthest[gt.row], gt.col);
            }
            int notAcross = 0;
            for (const auto& [row, far] : farthest) {
                const int tail = far - dir * (lengthOfRow[row] - 1);
                if (tapLeft ? tail < cols - 1 : tail > 0) ++notAcross;
            }
            const std::string where = "font " + std::to_string(font) + (tapLeft ? " left" : " right");
            CHECK_MSG(wrongStart == 0, where + ": streaks off the start edge or direction");
            CHECK_MSG(unique && fullHeight, where + ": not full height, gap " + std::to_string(maxGap));
            CHECK_MSG(colours.size() == 1, where + ": a tap wipe has one colour");
            CHECK_MSG(notAcross == 0, where + ": " + std::to_string(notAcross) + " streaks did not cross");
            CHECK_MSG(trails.empty(), where + ": streaks left after their life");
        }
    }
}

TEST_CASE(tapWipeKeepsFullHeightWhenNearlyFull) {
    // With little room left in the shared 300-trail list the wipe keeps an evenly spaced subset of its rows, so it
    // still spans the whole height; with no room, nothing.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
    const int rows = sim.gridRows();
    auto& trails = trailsOf(sim);
    auto fill = [&trails](int n) {
        trails.clear();
        const GlitchTrail parked{-50, 0, 0, 1, 1, 1000, 0};  // off the grid, never drawn
        for (int i = 0; i < n; ++i) trails.push_back(parked);
    };
    fill(290);
    sim.tapWipe(2, rows / 2, atlas.view().colorVariants);
    std::vector<int> added;
    for (std::size_t i = 290; i < trails.size(); ++i) added.push_back(trails[i].row);
    std::sort(added.begin(), added.end());
    const bool spans = !added.empty() && added.front() <= rows / 6 && added.back() >= rows - 1 - rows / 6;
    fill(300);
    sim.tapWipe(2, rows / 2, atlas.view().colorVariants);
    CHECK_EQ(added.size(), 10u);
    CHECK(spans);
    CHECK_EQ(trails.size(), 300u);
}

TEST_CASE(chaosWipeCrossesScreen) {
    // The Chaos "Screen wipe": the same full-height sweep, from a random edge, with a random colour per streak.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850, "rainbow");
    chaosWipeOnly(sim);
    const auto av = atlas.view();
    const int cols = sim.gridCols(), rows = sim.gridRows();
    int empty = 0, wrong = 0, fromLeft = 0, fromRight = 0, mixedColours = 0, fewestRows = rows;
    for (int e = 0; e < 12; ++e) {
        auto& trails = trailsOf(sim);
        trails.clear();
        TestAccess::triggerChaosEvent(sim, av.glyphCount, av.colorVariants);
        if (trails.empty()) {
            ++empty;
            continue;
        }
        const int dir = trails.front().dx;
        std::set<int> colours, rowsSeen;
        for (const GlitchTrail& gt : trails) {
            if (gt.dx != dir || gt.dy != 0 || gt.col != (dir > 0 ? 0 : cols - 1)) ++wrong;
            colours.insert(gt.colorVariant);
            rowsSeen.insert(gt.row);
        }
        ++(dir > 0 ? fromLeft : fromRight);
        if (colours.size() > 1) ++mixedColours;
        fewestRows = std::min(fewestRows, static_cast<int>(rowsSeen.size()));
    }
    CHECK_EQ(empty, 0);
    CHECK_EQ(wrong, 0);
    CHECK(fromLeft > 0 && fromRight > 0);
    CHECK_EQ(mixedColours, 12);
    CHECK(fewestRows >= rows / 2);
}

TEST_CASE(wipeSkipsMessageCells) {
    // A streak scrambles the glyphs it crosses, but not a message or a subliminal cell.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
    const int cols = sim.gridCols(), rows = sim.gridRows();
    auto& trails = trailsOf(sim);
    trails.clear();
    clockOf(sim) = 0;
    const int row = rows / 2;
    trails.push_back(GlitchTrail{0, row, 1, 0, 4, (cols + 4) * 2 + 2, 0});
    const int msgIdx = (cols / 3) * rows + row, subIdx = (2 * cols / 3) * rows + row;
    auto& msg = TestAccess::message(sim);
    TestAccess::messageBright(msg)[static_cast<std::size_t>(msgIdx)] = 5;
    TestAccess::subliminalSet(msg).insert(subIdx);
    auto& grid = TestAccess::charGrid(sim);
    grid[static_cast<std::size_t>(msgIdx)] = 7;
    grid[static_cast<std::size_t>(subIdx)] = 9;
    const std::vector<int> before = grid;
    for (int t = 0; t < 200 && !trails.empty(); ++t) advanceTrailsOnly(sim, atlas);
    int changed = 0;
    for (int c = 0; c < cols; ++c) {
        const int idx = c * rows + row;
        if (idx != msgIdx && idx != subIdx && grid[static_cast<std::size_t>(idx)] != before[static_cast<std::size_t>(idx)])
            ++changed;
    }
    CHECK_EQ(grid[static_cast<std::size_t>(msgIdx)], 7);
    CHECK_EQ(grid[static_cast<std::size_t>(subIdx)], 9);
    CHECK(changed > cols / 2);
    CHECK(trails.empty());
}

TEST_CASE(wipeDefaultSpeedMovesWithSharedClock) {
    // At 100 % and the default Trail speed (50) a wipe streak moves on the same ticks as a shared-clock trail,
    // whatever the clock's phase at the tap, and lives (cols + length) * 2 + 2 ticks.
    for (int phase : {0, 1}) {
        RainSimulation sim;
        GlyphAtlas atlas;
        setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
        const int cols = sim.gridCols();
        auto& trails = trailsOf(sim);
        trails.clear();
        clockOf(sim) = phase;
        CHECK_EQ(sim.tapWipeSpeed(), GlitchEngine::WIPE_SPEED_DEFAULT);
        CHECK_EQ(TestAccess::glitch(sim).glitchDirSpeed(), 50);
        sim.tapWipe(2, sim.gridRows() / 2, atlas.view().colorVariants);
        CHECK(!trails.empty());
        const int row = trails.front().row, length = trails.front().length, life = trails.front().framesLeft;
        // A shared-clock trail from the same column, off the grid: it scrambles nothing and draws no random numbers
        trails.push_back(GlitchTrail{0, -100, 1, 0, 3, 100000, 0});
        int ticks = 0, offClock = 0;
        while (const GlitchTrail* w = wipeStreakOfRow(trails, row)) {
            int refCol = -1000;
            for (const GlitchTrail& gt : trails)
                if (gt.row == -100) refCol = gt.col;
            if (refCol != w->col) ++offClock;
            if (ticks > life + 2) break;
            advanceTrailsOnly(sim, atlas);
            ++ticks;
        }
        CHECK_MSG(life == (cols + length) * 2 + 2 && offClock == 0 && ticks == life,
                  "phase " + std::to_string(phase) + ": life " + std::to_string(life) + ", alive " +
                      std::to_string(ticks) + ", off clock " + std::to_string(offClock));
    }
}

TEST_CASE(wipeSpeedCrossesScreen) {
    // At every Wipe speed a streak keeps its pace, moves at most ceil(speed / 200) cells per tick, enters every cell
    // of its row one at a time, lives ceil((cols + length) * 200 / speed) + ceil(200 / speed) ticks and is gone only
    // after its tail has passed the far edge.
    struct Row { int speed; bool tapLeft; };
    const Row rowsList[] = {{50, true}, {100, false}, {300, true}, {600, true}, {600, false}};
    for (const Row& r : rowsList) {
        RainSimulation sim;
        GlyphAtlas atlas;
        setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
        const int cols = sim.gridCols(), rows = sim.gridRows();
        auto& trails = trailsOf(sim);
        trails.clear();
        clockOf(sim) = 0;
        sim.setTapWipeSpeed(r.speed);
        CHECK_EQ(sim.tapWipeSpeed(), r.speed);
        const int dir = r.tapLeft ? 1 : -1, startCol = r.tapLeft ? 0 : cols - 1;
        sim.tapWipe(r.tapLeft ? 2 : cols - 3, rows / 2, atlas.view().colorVariants);
        constexpr int kUnwritten = -7;  // no glyph index is negative
        auto& grid = TestAccess::charGrid(sim);
        std::fill(grid.begin(), grid.end(), kUnwritten);
        std::map<int, int> lastCol, lengthOfRow, farthest;
        int wrongPace = 0, wrongLife = 0, maxLife = 0;
        for (const GlitchTrail& gt : trails) {
            const int behind = std::max(0, r.speed / 200 - (gt.length - 1));
            if (gt.pace != r.speed || gt.col != startCol - dir * behind) ++wrongPace;
            if (gt.framesLeft != ceilDivInt((cols + gt.length + behind) * 200, r.speed) + ceilDivInt(200, r.speed))
                ++wrongLife;
            lastCol[gt.row] = gt.col;
            lengthOfRow[gt.row] = gt.length;
            farthest[gt.row] = gt.col;
            maxLife = std::max(maxLife, gt.framesLeft);
        }
        int ticks = 0, maxStep = 0, backwards = 0;
        while (!trails.empty() && ticks <= maxLife + 2) {
            advanceTrailsOnly(sim, atlas);
            ++ticks;
            for (const GlitchTrail& gt : trails) {
                const int step = (gt.col - lastCol[gt.row]) * dir;
                if (step < 0) ++backwards;
                maxStep = std::max(maxStep, step);
                lastCol[gt.row] = gt.col;
                farthest[gt.row] = r.tapLeft ? std::max(farthest[gt.row], gt.col) : std::min(farthest[gt.row], gt.col);
            }
        }
        int notAcross = 0, unwritten = 0;
        for (const auto& [row, far] : farthest) {
            const int tail = far - dir * (lengthOfRow[row] - 1);
            if (r.tapLeft ? tail < cols - 1 : tail > 0) ++notAcross;
            for (int c = 0; c < cols; ++c)  // the head starts on the edge cell, so that one is never entered
                if (c != startCol && grid[static_cast<std::size_t>(c * rows + row)] == kUnwritten) ++unwritten;
        }
        const int expectedStep = std::max(1, ceilDivInt(r.speed, 200));
        const std::string where = std::to_string(r.speed) + "%" + (r.tapLeft ? " left" : " right");
        CHECK_MSG(!farthest.empty() && wrongPace == 0 && wrongLife == 0, where + ": pace/start/life");
        CHECK_MSG(backwards == 0 && maxStep == expectedStep && maxStep <= 3,
                  where + ": max step " + std::to_string(maxStep));
        CHECK_MSG(notAcross == 0 && unwritten == 0 && trails.empty(),
                  where + ": not across " + std::to_string(notAcross) + ", unwritten " + std::to_string(unwritten));
    }
}

TEST_CASE(wipeLightsItsEdgeColumnAtFullSpeed) {
    // At 500-600 % a 3-cell streak can move 3 cells on its first tick: starting on the edge cell it would never draw
    // that cell, so it starts behind the edge. Every streak draws its edge cell at least once.
    for (int speed : {500, 575, 600}) {
        for (int phase : {0, 1}) {
            for (bool tapLeft : {true, false}) {
                RainSimulation sim;
                GlyphAtlas atlas;
                setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
                const int cols = sim.gridCols(), rows = sim.gridRows();
                auto& trails = trailsOf(sim);
                trails.clear();
                clockOf(sim) = phase;
                sim.setTapWipeSpeed(speed);
                const int edge = tapLeft ? 0 : cols - 1;
                sim.tapWipe(tapLeft ? 2 : cols - 3, rows / 2, atlas.view().colorVariants);
                std::set<int> streakRows, edgeDrawn;
                for (const GlitchTrail& gt : trails) streakRows.insert(gt.row);
                for (int t = 0; t < 200 && !trails.empty(); ++t) {
                    advanceTrailsOnly(sim, atlas);
                    for (const GlitchTrail& gt : trails)
                        for (int k = 0; k < gt.length; ++k)
                            if (gt.col - k * gt.dx == edge) edgeDrawn.insert(gt.row);
                }
                CHECK_MSG(!streakRows.empty() && edgeDrawn == streakRows && trails.empty(),
                          std::to_string(speed) + "% clock " + std::to_string(phase) + (tapLeft ? " left" : " right") +
                              ": " + std::to_string(edgeDrawn.size()) + " of " + std::to_string(streakRows.size()));
            }
        }
    }
}

TEST_CASE(wipeSkipsMessageCellsAtFullSpeed) {
    // At 600 % (3 cells per tick) a streak still steps one cell at a time, so it skips every message and subliminal
    // cell it crosses, also the ones in the middle of a tick's move, and scrambles the others.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
    const int cols = sim.gridCols(), rows = sim.gridRows();
    CHECK(cols >= 12);
    auto& trails = trailsOf(sim);
    trails.clear();
    const int row = rows / 2, pace = GlitchEngine::WIPE_SPEED_MAX;
    trails.push_back(GlitchTrail{0, row, 1, 0, 4, ceilDivInt((cols + 4) * 200, pace) + 1, 0, pace, 0});
    auto& grid = TestAccess::charGrid(sim);
    auto& msg = TestAccess::message(sim);
    std::vector<int> guarded;
    for (int c : {4, 5, cols / 2 + 1}) {  // columns 4 and 5 are crossed mid-move
        const int idx = c * rows + row;
        TestAccess::messageBright(msg)[static_cast<std::size_t>(idx)] = 5;
        grid[static_cast<std::size_t>(idx)] = 7;
        guarded.push_back(idx);
    }
    const int subIdx = (cols - 2) * rows + row;
    TestAccess::subliminalSet(msg).insert(subIdx);
    grid[static_cast<std::size_t>(subIdx)] = 9;
    const std::vector<int> before = grid;
    for (int t = 0; t < 200 && !trails.empty(); ++t) advanceTrailsOnly(sim, atlas);
    int guardedChanged = 0, changed = 0;
    for (int idx : guarded)
        if (grid[static_cast<std::size_t>(idx)] != 7) ++guardedChanged;
    for (int c = 1; c < cols; ++c) {
        const int idx = c * rows + row;
        if (std::find(guarded.begin(), guarded.end(), idx) == guarded.end() && idx != subIdx &&
            grid[static_cast<std::size_t>(idx)] != before[static_cast<std::size_t>(idx)])
            ++changed;
    }
    CHECK_EQ(guardedChanged, 0);
    CHECK_EQ(grid[static_cast<std::size_t>(subIdx)], 9);
    CHECK(changed > cols / 2);
    CHECK(trails.empty());
}

TEST_CASE(wipeSpeedChangeKeepsStreaksInFlight) {
    // A new Wipe speed applies from the next wipe: the streaks already crossing keep the pace they spawned with.
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
    auto& trails = trailsOf(sim);
    trails.clear();
    sim.tapWipe(2, sim.gridRows() / 2, atlas.view().colorVariants);  // at the default 100 %
    const int firstWipe = static_cast<int>(trails.size());
    for (int t = 0; t < 5; ++t) advanceTrailsOnly(sim, atlas);
    const bool changedSetting = sim.setTapWipeSpeed(600);
    sim.tapWipe(sim.gridCols() - 3, sim.gridRows() / 2, atlas.view().colorVariants);
    int atDefault = 0, atNew = 0, other = 0;
    for (const GlitchTrail& gt : trails) {
        if (gt.pace == GlitchEngine::WIPE_SPEED_DEFAULT) ++atDefault;
        else if (gt.pace == 600) ++atNew;
        else ++other;
    }
    CHECK(changedSetting);
    CHECK(firstWipe > 0);
    CHECK_EQ(atDefault, firstWipe);
    CHECK(atNew > 0);
    CHECK_EQ(other, 0);
}

TEST_CASE(wipeSpeedWithoutWipeKeepsRandomSequence) {
    // The Wipe speed settings change nothing while no wipe is in flight: two simulations seeded alike, with
    // direction glitches, one at 50 % and one at 600 %, stay identical (glyphs and trails) over 300 ticks.
    RainSimulation a, b;
    GlyphAtlas atlasA, atlasB;
    setupLayerSim(a, atlasA, 1, 16, 1.0f, "down", 850);
    setupLayerSim(b, atlasB, 1, 16, 1.0f, "down", 850);
    for (RainSimulation* s : {&a, &b}) {
        s->setGlitch(true);
        s->setGlitchDirection(true);
        s->setGlitchDirRate(100);
        s->setGlitchChaos(false);
    }
    a.setTapWipeSpeed(50);
    a.setGlitchChaosWipeSpeed(50);
    b.setTapWipeSpeed(600);
    b.setGlitchChaosWipeSpeed(600);
    std::size_t mostTrails = 0;
    for (int t = 0; t < 300; ++t) {
        a.advanceSimulation(atlasA.view());
        b.advanceSimulation(atlasB.view());
        mostTrails = std::max(mostTrails, trailsOf(a).size());
    }
    const auto& ta = trailsOf(a);
    const auto& tb = trailsOf(b);
    bool sameTrails = ta.size() == tb.size();
    for (std::size_t i = 0; sameTrails && i < ta.size(); ++i) {
        sameTrails = ta[i].col == tb[i].col && ta[i].row == tb[i].row && ta[i].dx == tb[i].dx &&
                     ta[i].dy == tb[i].dy && ta[i].length == tb[i].length && ta[i].framesLeft == tb[i].framesLeft &&
                     ta[i].colorVariant == tb[i].colorVariant && ta[i].pace == 0 && tb[i].pace == 0;
    }
    CHECK(mostTrails > 0);
    CHECK(TestAccess::charGrid(a) == TestAccess::charGrid(b));
    CHECK(sameTrails);
}

TEST_CASE(chaosWipeUsesChaosWipeSpeed) {
    // A Chaos "Screen wipe" moves at the Chaos Wipe speed, not the tap one
    RainSimulation sim;
    GlyphAtlas atlas;
    setupLayerSim(sim, atlas, 1, 30, 0.7f, "down", 850);
    chaosWipeOnly(sim);
    sim.setGlitchChaosWipeSpeed(450);
    sim.setTapWipeSpeed(150);
    auto& trails = trailsOf(sim);
    trails.clear();
    TestAccess::triggerChaosEvent(sim, atlas.view().glyphCount, atlas.view().colorVariants);
    int wrongPace = 0;
    for (const GlitchTrail& gt : trails)
        if (gt.pace != 450) ++wrongPace;
    CHECK(!trails.empty());
    CHECK_EQ(wrongPace, 0);
}

TEST_CASE(wipeSpeedPlumbing) {
    // The settings clamp to 50-600 %, and syncLayerConfig forwards both to the mid layer, where the wipes run with
    // Rain layers on; a layered tap wipe there uses mid's value.
    RainSimulation s;
    s.setTapWipeSpeed(10);
    CHECK_EQ(s.tapWipeSpeed(), 50);
    s.setTapWipeSpeed(9999);
    CHECK_EQ(s.tapWipeSpeed(), 600);
    s.setGlitchChaosWipeSpeed(0);
    CHECK_EQ(s.glitchChaosWipeSpeed(), 50);
    s.setGlitchChaosWipeSpeed(700);
    CHECK_EQ(s.glitchChaosWipeSpeed(), 600);

    RainSimulation primary;
    primary.setTapWipeSpeed(350);
    primary.setGlitchChaosWipeSpeed(150);
    matrixrain::LayerPipeline pipe;
    pipe.setEnabled(true);
    matrixrain::AtlasInputs in;
    in.color = matrixrain::Color{0x00, 0xFF, 0x41};
    in.colorMode = "green";
    in.fontSize = 16;
    in.charset = "ascii";
    in.fadeRate = 0.88f;
    matrixrain::BuildTimings t;
    pipe.build(in, t);
    pipe.syncLayerConfig(primary, 30);
    pipe.initAllLayers(480.0f, 850.0f);
    RainSimulation& mid = pipe.midSim();
    CHECK_EQ(mid.tapWipeSpeed(), 350);
    CHECK_EQ(mid.glitchChaosWipeSpeed(), 150);
    trailsOf(mid).clear();
    mid.tapWipe(1, mid.gridRows() / 2, 1);
    int wrongPace = 0;
    for (const GlitchTrail& gt : trailsOf(mid))
        if (gt.pace != 350) ++wrongPace;
    CHECK(!trailsOf(mid).empty());
    CHECK_EQ(wrongPace, 0);
}

// The Kodi box's grid (1920x1080, font 28, Glyph spacing 64 %): a chaos wipe covers the whole height and crosses
// the whole width. Up to 1.0.0 it covered at most the middle 40 of the 60 rows and each streak died after 4-6 cells.
TEST_CASE(kodiTelevisionChaosWipeCoversTheScreen) {
    GlyphAtlas atlas;
    RainSimulation sim;
    atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 28, "katakana", 0.85f, false, 50, 0, 64);
    TestAccess::rng(sim).seed(3);
    sim.initStreams(1920.0f, 1080.0f, atlas.view());
    chaosWipeOnly(sim);
    const int cols = sim.gridCols(), rows = sim.gridRows();
    auto& trails = trailsOf(sim);
    trails.clear();
    TestAccess::triggerChaosEvent(sim, atlas.view().glyphCount, atlas.view().colorVariants);
    CHECK(!trails.empty());
    int top = rows, bottom = -1;
    for (const auto& gt : trails) {
        top = std::min(top, gt.row);
        bottom = std::max(bottom, gt.row);
    }
    CHECK_MSG(top <= 3 && bottom >= rows - 4, "rows " + std::to_string(top) + ".." + std::to_string(bottom) +
                                                  " of " + std::to_string(rows));
    const int dir = trails.front().dx;
    std::map<int, int> farthest;
    for (const auto& gt : trails) farthest[gt.row] = gt.col;
    for (int tick = 0; tick < 2000 && !trails.empty(); ++tick) {
        advanceTrailsOnly(sim, atlas);
        for (const auto& gt : trails)
            farthest[gt.row] = dir > 0 ? std::max(farthest[gt.row], gt.col) : std::min(farthest[gt.row], gt.col);
    }
    for (const auto& [row, far] : farthest)
        CHECK_MSG(dir > 0 ? far >= cols - 1 : far <= 0, "row " + std::to_string(row) + " stopped at " +
                                                            std::to_string(far) + " of " + std::to_string(cols));
}
