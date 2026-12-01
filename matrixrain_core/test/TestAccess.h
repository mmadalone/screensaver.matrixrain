// Copyright (c) 2026 madalone. Test-only access to engine internals (the classes befriend matrixrain::TestAccess).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One definition for every test file of an executable, so the struct is the same everywhere (ODR).

#pragma once

#include "matrixrain/RainSimulation.h"

#include <random>
#include <unordered_set>
#include <vector>

namespace matrixrain {

struct TestAccess {
    static std::vector<StreamState>& streams(RainSimulation& s) { return s.m_streams; }
    static std::mt19937&             rng(RainSimulation& s) { return s.m_rng; }
    static int                       spreadCursor(const RainSimulation& s) { return s.m_spreadCursor; }
    static int                       rainStreamCount(const RainSimulation& s) { return s.m_rainStreamCount; }
    static int&                      gravitySpawnRow(RainSimulation& s) { return s.m_gravitySpawnRow; }
    static std::vector<int>&         charGrid(RainSimulation& s) { return s.m_charGrid; }
    static GlitchEngine&             glitch(RainSimulation& s) { return s.m_glitch; }
    static MessageEngine&            message(RainSimulation& s) { return s.m_message; }

    // GlitchEngine
    static std::vector<GlitchTrail>& trails(GlitchEngine& g) { return g.m_glitchTrails; }
    static int&                      dirTrailTickCounter(GlitchEngine& g) { return g.m_dirTrailTickCounter; }

    // MessageEngine
    static std::vector<int>&         messageBright(MessageEngine& m) { return m.m_messageBright; }
    static std::unordered_set<int>&  subliminalSet(MessageEngine& m) { return m.m_subliminalSet; }

    // advanceSimulation's glitch-trail step alone, so direction glitches and chaos add no trails (the remote
    // tests' advanceTrailsOnly)
    static void advanceTrailsOnly(RainSimulation& s, int glyphCount) {
        SimContext ctx(s.m_charGrid, s.gridCols(), s.gridRows(), s.m_rng);
        s.m_glitch.advanceTrails(ctx, glyphCount, &s.m_message);
    }
    static void triggerChaosEvent(RainSimulation& s, int glyphCount, int colorVariants) {
        SimContext ctx(s.m_charGrid, s.gridCols(), s.gridRows(), s.m_rng);
        s.m_glitch.triggerChaosEvent(s.m_streams, ctx, glyphCount, colorVariants);
    }
};

}  // namespace matrixrain
