// Copyright (c) 2026 madalone. Simulation context for Matrix rain screensaver.
// Groups grid state + RNG passed to every engine method per frame.
// Pure C++ — no Qt.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <random>
#include <vector>

namespace matrixrain {

// Stack-allocated per advanceSimulation() call. Reference members tie it to
// one frame's lifetime (synchronous use only).
struct SimContext {
    std::vector<int>& charGrid;
    const int gridCols;
    const int gridRows;
    std::mt19937& rng;

    SimContext(std::vector<int>& grid, int cols, int rows, std::mt19937& gen)
        : charGrid(grid), gridCols(cols), gridRows(rows), rng(gen) {}
    SimContext(const SimContext&) = delete;
    SimContext& operator=(const SimContext&) = delete;

    // Compute trail brightness distance accounting for invert-trail mode.
    static inline int trailDist(int d, int trailLength, bool invertTrail) {
        return invertTrail ? (trailLength - 1 - d) : d;
    }
};

}  // namespace matrixrain
