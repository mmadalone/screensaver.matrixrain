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
