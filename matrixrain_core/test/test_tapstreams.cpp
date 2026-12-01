// Copyright (c) 2026 madalone. "Stream spawn": a tap (on Kodi: a Random burst) starts streams of its own.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Port of the remote's v1.6.6 tapSpawn_* tests (UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp). The
// item fixture (480x850, font 16, density 0.7, trail 25) becomes a RainSimulation on a font-free metrics atlas
// with the same grid (36 x 65). tapSpawn_throughTheItem is covered by the burst director tests (step 8) and
// tapSpawn_framesHoldWithTapStreamsInFlight by the layer tests (step 7). Also here: messageTiming_followsTheTimer
// (remote v1.6.6), which checks step 1's shared tick.

#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using matrixrain::AtlasView;
using matrixrain::GlyphAtlas;
using matrixrain::RainSimulation;
using matrixrain::StreamState;
using matrixrain::TestAccess;

namespace {

struct Fixture {
    GlyphAtlas     atlas;
    RainSimulation sim;
    AtlasView      av{};

    explicit Fixture(const char* dir = "down", float density = 0.7f) {
        sim.setDensity(density);
        sim.setTrailLength(25);
        sim.setDirection(dir);
        atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 16, sim.charset(), 0.88f);
        av = atlas.view();
        sim.initStreams(480.0f, 850.0f, av);
    }
    std::vector<StreamState>& streams() { return TestAccess::streams(sim); }
    int tapCount(int rain) const { return static_cast<int>(sim.streams().size()) - rain; }
};

bool sameF(float a, float b) { return std::fabs(a - b) < 1e-5f; }

}  // namespace

TEST_CASE(tapSpawn_startsStreamsAtTheTap) {
    Fixture f;
    for (int round = 0; round < 40; ++round) {
        TestAccess::rng(f.sim).seed(1000u + static_cast<unsigned>(round));
        f.sim.initStreams(480.0f, 850.0f, f.av);
        for (int t = 0; t < round; ++t) f.sim.advanceSimulation(f.av);
        const int rain = static_cast<int>(f.sim.streams().size());
        const int col = f.sim.gridCols() / 2, row = f.sim.gridRows() / 2;
        f.sim.tapSpawn(col, row, f.av.colorVariants);
        const int added = f.tapCount(rain);
        // "Spawn count" 6: 6 - 6/4 = 5, plus 0..3. "Spawn length" 10: 5..14 cells.
        CHECK_MSG(added >= 5 && added <= 8, "round " + std::to_string(round) + ": " + std::to_string(added));
        for (int i = rain; i < static_cast<int>(f.sim.streams().size()); ++i) {
            const StreamState& s = f.sim.streams()[static_cast<std::size_t>(i)];
            const bool unitStep = std::fabs(s.dxF) <= 1.0f && std::fabs(s.dyF) <= 1.0f && (s.dx != 0 || s.dy != 0) &&
                                  sameF(s.dxF, static_cast<float>(s.dx)) && sameF(s.dyF, static_cast<float>(s.dy));
            CHECK_MSG(s.active && s.tapStream && s.headCol == col && s.headRow == row && s.trailLength >= 5 &&
                          s.trailLength <= 14 && unitStep,
                      "round " + std::to_string(round) + " stream " + std::to_string(i));
        }
    }
}

// a tap leaves the rain's own streams as they are
TEST_CASE(tapSpawn_leavesTheRainAlone) {
    Fixture f;
    for (int t = 0; t < 40; ++t) f.sim.advanceSimulation(f.av);
    const int rain = static_cast<int>(f.sim.streams().size());
    auto key = [](const StreamState& s) {
        return std::to_string(s.active) + " " + std::to_string(s.headCol) + "," + std::to_string(s.headRow) + " " +
               std::to_string(s.trailLength) + " " + std::to_string(s.pauseTicks);
    };
    std::vector<std::string> before;
    for (const auto& s : f.sim.streams()) before.push_back(key(s));
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    int changed = 0;
    for (int i = 0; i < rain; ++i)
        if (before[static_cast<std::size_t>(i)] != key(f.sim.streams()[static_cast<std::size_t>(i)])) ++changed;
    CHECK(f.tapCount(rain) > 0);
    CHECK_EQ(changed, 0);
}

// tap streams move away from the tap in the direction the tap gave them, also while the rain rotates
TEST_CASE(tapSpawn_streamsKeepTheirDirection) {
    for (bool gravity : {false, true}) {
        Fixture f;
        if (gravity) {
            f.sim.setGravityMode(true);
            f.sim.setGravityDirection(1.0f, 0.0f);
            f.sim.setGravityLerpRate(0.75f);
        }
        const int rain = static_cast<int>(f.sim.streams().size());
        const int col = f.sim.gridCols() / 2, row = f.sim.gridRows() / 2;
        f.sim.tapSpawn(col, row, f.av.colorVariants);
        const int added = f.tapCount(rain);
        CHECK_MSG(added > 0, "the tap started no stream");
        std::vector<std::pair<float, float>> start;
        for (int i = rain; i < static_cast<int>(f.sim.streams().size()); ++i)
            start.emplace_back(f.sim.streams()[static_cast<std::size_t>(i)].dxF,
                               f.sim.streams()[static_cast<std::size_t>(i)].dyF);
        for (int t = 1; t <= 6; ++t) {
            f.sim.advanceSimulation(f.av);
            CHECK_MSG(f.tapCount(rain) == added, "tick " + std::to_string(t) + ": a tap stream left early");
            for (int i = 0; i < added; ++i) {
                const StreamState& s = f.sim.streams()[static_cast<std::size_t>(rain + i)];
                CHECK_MSG(sameF(s.dxF, start[static_cast<std::size_t>(i)].first) &&
                              sameF(s.dyF, start[static_cast<std::size_t>(i)].second),
                          std::string(gravity ? "gravity" : "plain") + " tick " + std::to_string(t) + " bent");
                // a stutter glitch may hold a stream for a few ticks: it is never ahead of one cell per tick
                const int moved = std::max(std::abs(s.headCol - col), std::abs(s.headRow - row));
                CHECK(moved <= t);
            }
        }
        // leaving gravity mode snaps the rain to its direction, not the tap streams
        if (gravity) {
            f.sim.setGravityMode(false);
            for (int i = 0; i < added; ++i) {
                const StreamState& s = f.sim.streams()[static_cast<std::size_t>(rain + i)];
                CHECK(sameF(s.dxF, start[static_cast<std::size_t>(i)].first) &&
                      sameF(s.dyF, start[static_cast<std::size_t>(i)].second));
            }
        }
    }
}

// Port-only check: the port's Direction change turns running streams; it leaves tap streams alone.
TEST_CASE(tapSpawn_directionChangeLeavesTapStreams) {
    Fixture f;
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    std::vector<std::pair<float, float>> start;
    for (int i = rain; i < static_cast<int>(f.sim.streams().size()); ++i)
        start.emplace_back(f.sim.streams()[static_cast<std::size_t>(i)].dxF,
                           f.sim.streams()[static_cast<std::size_t>(i)].dyF);
    CHECK(f.sim.setDirection("up"));
    for (std::size_t i = 0; i < start.size(); ++i) {
        const StreamState& s = f.sim.streams()[static_cast<std::size_t>(rain) + i];
        CHECK(sameF(s.dxF, start[i].first) && sameF(s.dyF, start[i].second));
    }
    CHECK(sameF(f.sim.streams()[0].dyF, -1.0f));  // the rain itself turned
}

// tap streams leave the list when they have left the screen, are not started again, and the rain's streams keep
// their number throughout
TEST_CASE(tapSpawn_streamsLeaveAndDoNotComeBack) {
    Fixture f;
    f.sim.setGlitch(false);  // no stutter: a stream then takes at most the grid's longer side plus its length
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    const int added = f.tapCount(rain);
    const int limit = std::max(f.sim.gridCols(), f.sim.gridRows()) + 20;
    int goneAfter = -1, most = added;
    for (int t = 1; t <= limit + 60; ++t) {
        f.sim.advanceSimulation(f.av);
        const int now = f.tapCount(rain);
        most = std::max(most, now);
        if (now == 0 && goneAfter < 0) goneAfter = t;
        if (now != 0 && goneAfter >= 0) goneAfter = -2;  // one came back
    }
    CHECK(added > 0);
    CHECK_EQ(most, added);
    CHECK(goneAfter > 0 && goneAfter <= limit);
    CHECK_EQ(static_cast<int>(f.sim.streams().size()), rain);
}

// a tap stream that never leaves the screen (here: one that stands still) is taken out when its life is over
TEST_CASE(tapSpawn_aStreamThatNeverLeavesIsTakenOut) {
    Fixture f;
    f.sim.setGlitch(false);
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    const int added = f.tapCount(rain);
    int longest = 0;
    for (int i = rain; i < static_cast<int>(f.streams().size()); ++i) {
        f.streams()[static_cast<std::size_t>(i)].dxF = 0.0f;
        f.streams()[static_cast<std::size_t>(i)].dyF = 0.0f;
        longest = std::max(longest, f.streams()[static_cast<std::size_t>(i)].trailLength);
    }
    const int life = f.sim.gridCols() + f.sim.gridRows() + longest;
    int goneAfter = -1;
    for (int t = 1; t <= life + 10 && goneAfter < 0; ++t) {
        f.sim.advanceSimulation(f.av);
        if (f.tapCount(rain) == 0) goneAfter = t;
    }
    CHECK(added > 0);
    CHECK(goneAfter > 0 && goneAfter <= life);
}

// A tap stream's life counts the ticks it moves; frozen ticks (stutter, chaos Freeze) do not use it up.
TEST_CASE(tapSpawn_frozenTicksDoNotUseUpTheLife) {
    Fixture f;
    f.sim.setGlitch(false);  // the only freeze is the one set below
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, 0, f.av.colorVariants);
    const int added = f.tapCount(rain);
    CHECK_MSG(added > 0, "the tap started no stream");
    const int frozenFor = f.sim.gridCols() + 20;
    for (int i = rain; i < static_cast<int>(f.streams().size()); ++i) {
        StreamState& s = f.streams()[static_cast<std::size_t>(i)];
        s.dx = 0;
        s.dy = 1;
        s.dxF = 0.0f;
        s.dyF = 1.0f;
        s.stutterFrames = frozenFor;
    }
    const int limit = frozenFor + f.sim.gridRows() + 40;
    int headRowAtTheFirstEnd = -1, movedBy = -1, goneAfter = -1;
    for (int t = 1; t <= limit && goneAfter < 0; ++t) {
        const int headRow = f.sim.streams()[static_cast<std::size_t>(rain)].headRow;
        f.sim.advanceSimulation(f.av);
        if (t == frozenFor + 1 && f.tapCount(rain) == added)
            movedBy = f.sim.streams()[static_cast<std::size_t>(rain)].headRow;
        if (headRowAtTheFirstEnd < 0 && f.tapCount(rain) < added) headRowAtTheFirstEnd = headRow;
        if (f.tapCount(rain) == 0) goneAfter = t;
    }
    CHECK_EQ(movedBy, 1);
    CHECK(headRowAtTheFirstEnd >= f.sim.gridRows() - 1);
    CHECK(goneAfter > frozenFor);
}

// at most 15 tap streams at a time, however fast the taps come
TEST_CASE(tapSpawn_atMost15AtATime) {
    Fixture f;
    f.sim.setTapSpawnCount(12);
    const int rain = static_cast<int>(f.sim.streams().size());
    int most = 0;
    for (int tap = 0; tap < 30; ++tap) {
        f.sim.tapSpawn(3 + tap, 5 + tap, f.av.colorVariants);
        most = std::max(most, f.tapCount(rain));
        if (tap % 4 == 3) f.sim.advanceSimulation(f.av);
    }
    CHECK_EQ(most, 15);
}

// setting the streams up again (a new size, a setting that restarts the rain, the wake) ends the tap streams
TEST_CASE(tapSpawn_endsWhenTheStreamsAreSetUpAgain) {
    Fixture f;
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    const int added = f.tapCount(rain);
    f.sim.initStreams(480.0f, 850.0f, f.av);
    const int afterInit = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    const int addedAgain = f.tapCount(rain);
    f.sim.resetAfterScreenOff(f.av);
    CHECK(added > 0);
    CHECK_EQ(afterInit, rain);
    CHECK(addedAgain > 0);
    CHECK_EQ(static_cast<int>(f.sim.streams().size()), rain);
}

// A set-up that makes the rain larger must not keep tap streams among the rain's own
TEST_CASE(tapSpawn_noTapStreamAmongTheRainAfterAGrowingSetUp) {
    Fixture f("down", 0.5f);
    f.sim.setTapSpawnCount(12);
    const int rain = static_cast<int>(f.sim.streams().size());
    f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, f.av.colorVariants);
    const int added = f.tapCount(rain);
    f.sim.setDensity(1.0f);
    f.sim.initStreams(480.0f, 850.0f, f.av);
    int tapAmongRain = 0, inactive = 0;
    for (const auto& s : f.sim.streams()) {
        if (s.tapStream) ++tapAmongRain;
        if (!s.active) ++inactive;
    }
    CHECK(added > 0);
    CHECK(static_cast<int>(f.sim.streams().size()) >= rain + added);
    CHECK_EQ(tapAmongRain, 0);
    CHECK_EQ(inactive, 0);
}

// tap streams take no lane from the rain: with fewer streams than lanes the rain still walks every lane
TEST_CASE(tapSpawn_doesNotChangeTheLaneRule) {
    Fixture f("left", 0.8f);  // rain to the left: a lane is a row, and there are more rows than streams
    f.sim.setGlitch(false);
    f.sim.setTapSpawnCount(12);
    const int lanes = f.sim.gridRows();
    const int rain = static_cast<int>(f.sim.streams().size());
    CHECK_MSG(rain < lanes && rain + 15 >= lanes, std::to_string(rain) + " streams, " + std::to_string(lanes));
    std::vector<bool> rained(static_cast<std::size_t>(lanes), false);
    int ticksOverTheLaneCount = 0;
    for (int t = 0; t < 4000; ++t) {
        f.sim.tapSpawn(f.sim.gridCols() / 2, f.sim.gridRows() / 2, 1);
        if (static_cast<int>(f.sim.streams().size()) >= lanes) ++ticksOverTheLaneCount;
        f.sim.advanceSimulation(f.av);
        for (int i = 0; i < rain; ++i) {
            const StreamState& s = f.sim.streams()[static_cast<std::size_t>(i)];
            if (s.active && s.headCol >= 0 && s.headCol < f.sim.gridCols() && s.headRow >= 0 && s.headRow < lanes)
                rained[static_cast<std::size_t>(s.headRow)] = true;
        }
    }
    CHECK_EQ(static_cast<int>(std::count(rained.begin(), rained.end(), false)), 0);
    CHECK(ticksOverTheLaneCount >= 3998);
}

// Remote v1.6.6 messageTiming_followsTheTimer: the first message comes with the tick that completes the interval,
// at every speed, timed with the shared rainTickIntervalMs (up to 1.0.0 the simulation capped it at 150 ms).
TEST_CASE(messageTiming_followsTheTimer) {
    for (float speed : {0.2f, 0.25f, 0.3f, 0.5f, 1.0f, 2.0f}) {
        Fixture f;
        f.sim.setSpeed(speed);
        f.sim.setMessages(U"HELLO");
        f.sim.setMessagesEnabled(true);
        f.sim.setMessageInterval(5);  // seconds
        const int tickMs = matrixrain::rainTickIntervalMs(speed);
        int ticks = 0;
        auto noMessage = [&f]() {
            const auto& bright = f.sim.messageBright();
            return f.sim.messageOverlay().empty() &&
                   std::all_of(bright.cbegin(), bright.cend(), [](int b) { return b == 0; });
        };
        while (ticks < 1000 && noMessage()) {
            f.sim.advanceSimulation(f.av);
            ++ticks;
        }
        CHECK_MSG(std::abs(ticks * tickMs - 5000) <= tickMs,
                  "speed " + std::to_string(speed) + ": first message after " + std::to_string(ticks * tickMs) +
                      " ms, set to 5000");
    }
}
