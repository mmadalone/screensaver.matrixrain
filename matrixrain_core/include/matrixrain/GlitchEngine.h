// Copyright (c) 2026 madalone. Glitch/chaos engine for Matrix rain screensaver.
// Pure C++ — no Qt object system. Extracted from RainSimulation.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <random>
#include <vector>

#include "SimContext.h"

namespace matrixrain {

class MessageEngine;

// Forward declarations — StreamState and ChaosType live in RainSimulation.h.
struct StreamState;

// Animated expanding pulse overlay (square or circle).
// Grows 1 cell per tick from center, highlighting cells at the perimeter.
struct PulseOverlay {
    int  centerCol{0};
    int  centerRow{0};
    int  currentSize{0};
    int  maxSize{0};
    int  colorVariant{0};
    bool circular{false};
};

// Short-lived overlay trail spawned by direction glitch.
// Rendered independently of the source stream — purely visual, no simulation impact.
struct GlitchTrail {
    int col{0};
    int row{0};
    int dx{0};
    int dy{0};
    int length{0};
    int framesLeft{0};
    int colorVariant{0};
    // Remote 7c005e6: a wipe streak's own speed.
    int pace{0};       // 0 = the shared Trail-speed clock; > 0 = a wipe's own speed in % (100 = 1 cell / 2 ticks)
    int paceAcc{0};    // progress towards the next cell, 0 .. GlitchEngine::WIPE_PACE_PER_CELL - 1
};

// Glitch and chaos effect engine for Matrix rain.
//
// Manages per-stream micro-glitches (flash, stutter, reverse, direction trails),
// macro chaos events (surge, scramble, freeze, scatter), and per-cell brightness
// overrides.
class GlitchEngine {
 public:
    // Screen wipe speed, in percent of the default pace (one cell every 2 ticks). A streak gains its pace each
    // tick and moves one cell per WIPE_PACE_PER_CELL gained, so 600 % = 3 cells per tick: never more than the
    // shortest streak (3 cells), so a fast streak leaves no gap between two frames (static_assert in the .cpp).
    // Remote 7c005e6.
    static constexpr int WIPE_SPEED_MIN     = 50;
    static constexpr int WIPE_SPEED_MAX     = 600;
    static constexpr int WIPE_SPEED_DEFAULT = 100;
    static constexpr int WIPE_PACE_PER_CELL = 200;

    GlitchEngine() = default;

    // Advance chaos event timers and apply active chaos effects to streams.
    void advanceChaos(std::vector<StreamState>& streams, SimContext& ctx,
                      int glyphCount, int colorVariants);
    // Advance direction-glitch overlay trails (move heads, decrement lifetimes, cull expired).
    // A trail with pace 0 moves one cell when the shared Trail-speed clock fires; a wipe streak (pace > 0) moves at
    // its own pace, one cell at a time. A head scrambles the glyph of the cell it enters, except a message or
    // subliminal cell of `msg` (the guard stream heads use), so a trail cannot garble a message. `msg` may be null
    // (no guard). Remote 0c5e354 / 7c005e6.
    void advanceTrails(SimContext& ctx, int glyphCount, const MessageEngine* msg = nullptr);
    // Spawn a screen wipe: one streak per row (about a quarter skipped at random) that starts on the edge cell and
    // sweeps across the whole grid (a streak that would jump over the edge cell on its first move, short and fast,
    // starts just behind it). `dir` +1 = left edge to right edge, -1 = right to left. `colorVariant` >= 0 colours
    // every streak alike; -1 picks a random colour per streak among `colorVariants`. When the trail list has no
    // room for every streak, an evenly spaced subset of the rows is kept. `speedPct` is the wipe speed in %
    // (clamped to WIPE_SPEED_MIN..WIPE_SPEED_MAX), stored per streak at spawn. Remote 0c5e354 / 7c005e6 / 84bde8b.
    void spawnWipe(int dir, SimContext& ctx, int colorVariant, int colorVariants, int speedPct);
    // Advance square pulse overlays (grow size, cull expired). Writes brightness to messageBright
    // and glyphs to charGrid so perimeter cells render even without stream trails.
    void advancePulses(SimContext& ctx, std::vector<int>& messageBright, int glyphCount);
    // Precompute per-cell brightness values from stream trails into m_glitchBright.
    void precomputeBrightness(const std::vector<StreamState>& streams,
                              const std::vector<int>& brightnessMap, int brightnessLevels,
                              SimContext& ctx, bool invertTrail);
    // Trigger a chaos burst event (compose surge/scramble/freeze/scatter from enabled flags).
    void triggerChaosEvent(std::vector<StreamState>& streams, SimContext& ctx,
                           int glyphCount, int colorVariants);
    // Apply per-stream micro-glitches (flash, stutter, reverse, direction trail spawn).
    void processStreamGlitches(StreamState& s, SimContext& ctx,
                               int glyphCount, int colorVariants);

    // Resize arrays (called by RainSimulation::initStreams).
    void resize(int gridCols, int gridRows);

    // Const accessors for rendering.
    const std::vector<GlitchTrail>& trails() const { return m_glitchTrails; }
    const std::vector<int>& glitchBright() const { return m_glitchBright; }

    // Config property getters.
    bool glitch()              const { return m_glitch; }
    int  glitchRate()          const { return m_glitchRate; }
    bool glitchFlash()         const { return m_glitchFlash; }
    bool glitchStutter()       const { return m_glitchStutter; }
    bool glitchReverse()       const { return m_glitchReverse; }
    bool glitchDirection()     const { return m_glitchDirection; }
    int  glitchDirRate()       const { return m_glitchDirRate; }
    int  glitchDirMask()       const { return m_glitchDirMask; }
    int  glitchDirFade()       const { return m_glitchDirFade; }
    int  glitchDirSpeed()      const { return m_glitchDirSpeed; }
    int  glitchDirLength()     const { return m_glitchDirLength; }
    bool glitchRandomColor()   const { return m_glitchRandomColor; }
    bool glitchChaos()              const { return m_glitchChaos; }
    int  glitchChaosFrequency()     const { return m_glitchChaosFrequency; }
    bool glitchChaosSurge()         const { return m_glitchChaosSurge; }
    bool glitchChaosScramble()      const { return m_glitchChaosScramble; }
    bool glitchChaosFreeze()        const { return m_glitchChaosFreeze; }
    bool glitchChaosScatter()       const { return m_glitchChaosScatter; }
    bool glitchChaosSquareBurst()   const { return m_glitchChaosSquareBurst; }
    int  glitchChaosSquareBurstSize() const { return m_glitchChaosSquareBurstSize; }
    bool glitchChaosRipple()           const { return m_glitchChaosRipple; }
    bool glitchChaosWipe()             const { return m_glitchChaosWipe; }
    int  glitchChaosWipeSpeed()        const { return m_glitchChaosWipeSpeed; }
    int  glitchChaosIntensity()    const { return m_glitchChaosIntensity; }
    int  glitchChaosScatterRate()  const { return m_glitchChaosScatterRate; }
    int  glitchChaosScatterLength() const { return m_glitchChaosScatterLength; }

    // Config property setters (return true if value changed).
    bool setGlitch(bool g)          { if (m_glitch == g) { return false; } m_glitch = g; return true; }
    bool setGlitchFlash(bool v)     { if (m_glitchFlash == v) { return false; } m_glitchFlash = v; return true; }
    bool setGlitchStutter(bool v)   { if (m_glitchStutter == v) { return false; } m_glitchStutter = v; return true; }
    bool setGlitchReverse(bool v)   { if (m_glitchReverse == v) { return false; } m_glitchReverse = v; return true; }
    bool setGlitchDirection(bool v) { if (m_glitchDirection == v) { return false; } m_glitchDirection = v; return true; }
    bool setGlitchDirMask(int v);
    bool setGlitchDirFade(int v);
    bool setGlitchDirSpeed(int v);
    bool setGlitchRandomColor(bool v) { if (m_glitchRandomColor == v) { return false; } m_glitchRandomColor = v; return true; }
    bool setGlitchRate(int r);
    bool setGlitchDirRate(int r);
    bool setGlitchDirLength(int v);
    bool setGlitchChaos(bool v);
    bool setGlitchChaosFrequency(int v);
    bool setGlitchChaosSurge(bool v)    { if (m_glitchChaosSurge == v) { return false; } m_glitchChaosSurge = v; return true; }
    bool setGlitchChaosScramble(bool v) { if (m_glitchChaosScramble == v) { return false; } m_glitchChaosScramble = v; return true; }
    bool setGlitchChaosFreeze(bool v)   { if (m_glitchChaosFreeze == v) { return false; } m_glitchChaosFreeze = v; return true; }
    bool setGlitchChaosScatter(bool v)     { if (m_glitchChaosScatter == v) { return false; } m_glitchChaosScatter = v; return true; }
    bool setGlitchChaosSquareBurst(bool v) { if (m_glitchChaosSquareBurst == v) { return false; } m_glitchChaosSquareBurst = v; return true; }
    bool setGlitchChaosRipple(bool v)      { if (m_glitchChaosRipple == v) { return false; } m_glitchChaosRipple = v; return true; }
    bool setGlitchChaosWipe(bool v)        { if (m_glitchChaosWipe == v) { return false; } m_glitchChaosWipe = v; return true; }
    bool setGlitchChaosWipeSpeed(int v) {
        v = std::clamp(v, WIPE_SPEED_MIN, WIPE_SPEED_MAX);
        if (m_glitchChaosWipeSpeed == v) { return false; }
        m_glitchChaosWipeSpeed = v;
        return true;
    }
    bool setGlitchChaosSquareBurstSize(int v);
    bool setGlitchChaosIntensity(int v);
    bool setGlitchChaosScatterRate(int v);
    bool setGlitchChaosScatterLength(int v);

    // Tap/chaos mutation methods.
    bool appendTrail(const GlitchTrail& trail, int cap = 300) {
        if (static_cast<int>(m_glitchTrails.size()) >= cap) return false;
        m_glitchTrails.push_back(trail);
        return true;
    }
    bool appendPulse(const PulseOverlay& pulse, int cap = 10) {
        if (static_cast<int>(m_pulses.size()) >= cap) return false;
        m_pulses.push_back(pulse);
        return true;
    }
    int trailCount() const { return static_cast<int>(m_glitchTrails.size()); }
    int pulseCount() const { return static_cast<int>(m_pulses.size()); }

 private:
    // Runtime state
    std::vector<GlitchTrail>  m_glitchTrails;   // active overlay trails from direction glitch
    std::vector<PulseOverlay> m_pulses;         // active expanding pulse overlays (square + circle)
    std::vector<int>          m_glitchBright;   // per-cell glitch brightness override (-1 = no override)
    int m_chaosTickCounter{0};
    int m_chaosScatterTickCounter{0};
    int m_chaosActiveFrames{0};
    int m_chaosActiveType{0};

    // Config properties
    bool m_glitch{true};
    int  m_glitchRate{30};
    bool m_glitchFlash{true};
    bool m_glitchStutter{true};
    bool m_glitchReverse{true};
    bool m_glitchDirection{true};
    int  m_glitchDirRate{30};
    int  m_glitchDirMask{0xFF};       // 8-bit bitmask, one per direction
    int  m_glitchDirFade{20};         // extra lifetime for glitch trails (0-100, maps to 0-20 frames)
    int  m_glitchDirSpeed{50};        // trail animation speed (10-100)
    int  m_dirTrailTickCounter{0};    // tick counter for speed-based advancement
    int  m_glitchDirLength{5};
    bool m_glitchRandomColor{false};
    bool m_glitchChaos{false};
    int  m_glitchChaosFrequency{50};
    bool m_glitchChaosSurge{true};
    bool m_glitchChaosScramble{true};
    bool m_glitchChaosFreeze{true};
    bool m_glitchChaosScatter{true};
    bool m_glitchChaosSquareBurst{true};
    int  m_glitchChaosSquareBurstSize{5};
    bool m_glitchChaosRipple{true};
    bool m_glitchChaosWipe{false};
    int  m_glitchChaosWipeSpeed{WIPE_SPEED_DEFAULT};
    int  m_glitchChaosIntensity{50};
    int  m_glitchChaosScatterRate{50};
    int  m_glitchChaosScatterLength{8};

    friend struct TestAccess;  // test-only access (test/TestAccess.h); no effect on layout
};

}  // namespace matrixrain
