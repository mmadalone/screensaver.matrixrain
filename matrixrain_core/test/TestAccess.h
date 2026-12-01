// Copyright (c) 2026 madalone. Test-only access to engine internals (the classes befriend matrixrain::TestAccess).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One definition for every test file of an executable, so the struct is the same everywhere (ODR).

#pragma once

#include "matrixrain/RainSimulation.h"

#include <random>
#include <vector>

namespace matrixrain {

struct TestAccess {
    static std::vector<StreamState>& streams(RainSimulation& s) { return s.m_streams; }
    static std::mt19937&             rng(RainSimulation& s) { return s.m_rng; }
    static int                       spreadCursor(const RainSimulation& s) { return s.m_spreadCursor; }
    static int                       rainStreamCount(const RainSimulation& s) { return s.m_rainStreamCount; }
    static int&                      gravitySpawnRow(RainSimulation& s) { return s.m_gravitySpawnRow; }
};

}  // namespace matrixrain
