// Copyright (c) 2026 madalone. Streams and the grid: rules that the remote and the port share.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MockAtlas.h"
#include "TestHarness.h"

#include "matrixrain/RainSimulation.h"

#include <algorithm>

using matrixrain::RainSimulation;
using mrtest::MockAtlas;

// Grid = screen / cell step (feature reference, "The grid").
TEST_CASE(gridFromCellStep) {
    MockAtlas atlas;  // step 14
    RainSimulation sim;
    sim.initStreams(480.0f, 850.0f, atlas.view());
    CHECK_EQ(sim.gridCols(), 480 / 14);
    CHECK_EQ(sim.gridRows(), 850 / 14);
}

// How many streams: max(columns, rows) x density for up/down/left/right (feature reference, "Streams").
TEST_CASE(streamCountCardinal) {
    MockAtlas atlas;
    RainSimulation sim;
    sim.setDensity(0.5f);
    sim.initStreams(480.0f, 850.0f, atlas.view());
    const int base = std::max(sim.gridCols(), sim.gridRows());
    CHECK_EQ(static_cast<int>(sim.streams().size()), static_cast<int>(base * 0.5f));
}

// Diagonal rain: (columns + rows) x density.
TEST_CASE(streamCountDiagonal) {
    MockAtlas atlas;
    RainSimulation sim;
    sim.setDirection("down-right");
    sim.setDensity(0.5f);
    sim.initStreams(480.0f, 850.0f, atlas.view());
    const int base = sim.gridCols() + sim.gridRows();
    CHECK_EQ(static_cast<int>(sim.streams().size()), static_cast<int>(base * 0.5f));
}

// The character grid covers every cell.
TEST_CASE(charGridCoversGrid) {
    MockAtlas atlas;
    RainSimulation sim;
    sim.initStreams(1920.0f, 1080.0f, atlas.view());
    CHECK_EQ(sim.charGrid().size(),
             static_cast<std::size_t>(sim.gridCols()) * static_cast<std::size_t>(sim.gridRows()));
}

// Running the rain keeps every head's trail length within the configured bounds (half to full, at least 4).
TEST_CASE(trailLengthBounds) {
    MockAtlas atlas;
    RainSimulation sim;
    sim.setTrailLength(40);
    sim.initStreams(480.0f, 850.0f, atlas.view());
    for (int i = 0; i < 200; ++i) sim.advanceSimulation(atlas.view());
    for (const auto& s : sim.streams()) {
        CHECK(s.trailLength >= 4);
        CHECK(s.trailLength <= 40);
    }
}
