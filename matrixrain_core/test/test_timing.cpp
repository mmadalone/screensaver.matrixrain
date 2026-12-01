// Copyright (c) 2026 madalone. The rain's tick interval and the Trail bend mapping (remote v1.6.6 helpers).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHarness.h"

#include "matrixrain/RainSimulation.h"

#include <cmath>

using matrixrain::gravityLerpRateForBend;
using matrixrain::rainTickIntervalMs;

// Port of the remote's timerInterval / timerInterval_data (test_matrixrain.cpp:669-690, v1.6.6).
TEST_CASE(timerInterval) {
    CHECK_EQ(rainTickIntervalMs(0.1f), 300);   // min speed
    CHECK_EQ(rainTickIntervalMs(1.0f), 50);    // default speed
    CHECK_EQ(rainTickIntervalMs(2.0f), 25);    // max speed
    CHECK_EQ(rainTickIntervalMs(4.0f), 25);    // faster than the fastest tick
    CHECK_EQ(rainTickIntervalMs(0.5f), 100);
    CHECK_EQ(rainTickIntervalMs(0.33f), 151);
    CHECK_EQ(rainTickIntervalMs(0.2f), 250);   // the remote slider's lowest
}

// Kodi's Animation speed slider starts at 0; the simulation keeps the speed at 0.1 or more, so slider 0 gives the
// slowest tick instead of a division by zero.
TEST_CASE(kodiSliderZeroIsSlowestTick) {
    matrixrain::RainSimulation sim;
    sim.setSpeed(0.0f);
    CHECK_EQ(rainTickIntervalMs(sim.speed()), 300);
}

// Feature reference, "Trail bend": 0.08 at 13 %, 0.37 at 50 %, 0.75 at 100 %; 0.02 at the lowest, 5 %.
TEST_CASE(trailBendMapping) {
    CHECK(std::fabs(gravityLerpRateForBend(5) - 0.02f) < 1e-4f);
    CHECK(std::fabs(gravityLerpRateForBend(13) - 0.08144f) < 1e-4f);
    CHECK(std::fabs(gravityLerpRateForBend(50) - 0.3656f) < 1e-4f);
    CHECK(std::fabs(gravityLerpRateForBend(100) - 0.7496f) < 1e-4f);
}

// Remote v1.6.6 StreamState defaults: a stream that was never spawned points down, not nowhere.
TEST_CASE(streamStateDefaults) {
    matrixrain::StreamState s;
    CHECK_EQ(s.dx, 0);
    CHECK_EQ(s.dy, 1);
    CHECK(s.dyF == 1.0f);
    CHECK(!s.tapStream);
    CHECK_EQ(s.tapTicksLeft, 0);
}

// ---------------------------------------------------------------------------------------------------------------
// StepClock: the add-on's frame clock (port_vs_uc_core.md, "Same feature, different behaviour", items 2 and 3).
// ---------------------------------------------------------------------------------------------------------------

#include "matrixrain/StepClock.h"

namespace {

// Steps and rotation ticks over `seconds` of frames `frameUs` apart, with frame times jittered by +-jitterUs.
struct Run {
    long steps{0};
    long rotations{0};
};
Run runFrames(double seconds, int64_t frameUs, int64_t tickUs, int64_t jitterUs = 0) {
    matrixrain::StepClock clock;
    clock.reset(tickUs);
    Run r;
    const long frames = static_cast<long>(seconds * 1e6 / static_cast<double>(frameUs));
    for (long i = 0; i < frames; ++i) {
        const int64_t j = jitterUs ? ((i % 3) - 1) * jitterUs : 0;  // early, on time, late
        const auto f = clock.advance(frameUs + j, tickUs, 50000);
        r.steps += f.rainSteps;
        r.rotations += f.rotateTicks;
    }
    return r;
}

}  // namespace

// At 60 Hz the fastest tick (25 ms) gives 40 steps a second (1.0.0: at most 30, one per frame).
TEST_CASE(stepClockFasterThanTheFrameRate) {
    const Run r = runFrames(10.0, 16667, 25000);
    CHECK_MSG(r.steps >= 399 && r.steps <= 401, std::to_string(r.steps) + " steps in 10 s");
}

// The default 50 ms tick is 20 steps a second exactly, even with frames landing a little early or late (1.0.0 compared
// whole milliseconds and restarted at the frame time: an early frame slipped the step to the fourth frame).
TEST_CASE(stepClockDefaultSpeedHoldsUnderJitter) {
    const Run r = runFrames(10.0, 16667, 50000, 400);
    CHECK_MSG(r.steps >= 199 && r.steps <= 201, std::to_string(r.steps) + " steps in 10 s");
}

// The slowest tick, 300 ms, at 50 Hz.
TEST_CASE(stepClockSlowest) {
    const Run r = runFrames(30.0, 20000, 300000);
    CHECK_MSG(r.steps >= 99 && r.steps <= 101, std::to_string(r.steps) + " steps in 30 s");
}

// Auto-rotate turns 20 times a second whatever the rain speed (1.0.0 turned once per rain step).
TEST_CASE(stepClockRotationIndependentOfSpeed) {
    for (int64_t tickUs : {25000, 50000, 150000, 300000}) {
        const Run r = runFrames(10.0, 16667, tickUs);
        CHECK_MSG(r.rotations >= 199 && r.rotations <= 201,
                  std::to_string(tickUs) + " us tick: " + std::to_string(r.rotations) + " rotation ticks in 10 s");
    }
}

// A stall (Kodi busy) runs one step, not a burst replaying the lost time; slow frames are capped at 4 steps.
TEST_CASE(stepClockStallAndCap) {
    matrixrain::StepClock clock;
    clock.reset(50000);
    CHECK_EQ(clock.advance(16667, 50000, 50000).rainSteps, 1);  // the first frame steps at once
    auto f = clock.advance(2000000, 50000, 50000);              // 2 s gap
    CHECK_EQ(f.rainSteps, 1);
    CHECK_EQ(f.rotateTicks, 1);
    f = clock.advance(200000, 25000, 50000);  // a 200 ms frame at the fastest tick: 8 due, 4 run, the rest dropped
    CHECK_EQ(f.rainSteps, matrixrain::StepClock::MAX_STEPS_PER_FRAME);
    CHECK(clock.rainBankUs() < 25000);
    CHECK_EQ(clock.advance(-5, 50000, 50000).rainSteps, 1);  // a clock going backwards counts as one tick
}
