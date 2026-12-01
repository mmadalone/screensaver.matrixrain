// Copyright (c) 2026 madalone. Glitch/chaos engine — implementation.
// Pure C++ — no Qt. Verbatim port of src/ui/glitchengine.cpp from UCR3.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/GlitchEngine.h"

#include <algorithm>
#include <cstddef>

#include "matrixrain/MessageEngine.h"   // message / subliminal cells a trail must not scramble
#include "matrixrain/RainSimulation.h"  // StreamState, ChaosType

namespace matrixrain {

namespace {

// Named constants moved from rainsimulation.cpp / glitchengine.cpp.
constexpr int STUTTER_MIN_FRAMES    = 2;     // glitch stutter duration range
constexpr int STUTTER_RANGE         = 4;
constexpr int FLASH_MIN_FRAMES      = 1;     // glitch flash duration range
constexpr int FLASH_RANGE           = 2;
constexpr int STUTTER_DENOM         = 200;   // base probability denominator for stutter trigger
constexpr int FLASH_DENOM           = 300;   // base probability denominator for flash trigger
constexpr int DIR_GLITCH_DENOM      = 400;   // base probability denominator for direction glitch
// Chaos events — macro glitch bursts
constexpr int CHAOS_SURGE_MIN       = 8;     // surge flash duration range (frames)
constexpr int CHAOS_SURGE_RANGE     = 8;     // 8-15 frames (~400-750ms)
constexpr int CHAOS_SCRAMBLE_MIN    = 10;    // scramble duration range (frames)
constexpr int CHAOS_SCRAMBLE_RANGE  = 8;     // 10-17 frames (~500-850ms)
constexpr int CHAOS_FREEZE_MIN      = 15;    // freeze stutter duration range (frames)
constexpr int CHAOS_FREEZE_RANGE    = 16;    // 15-30 frames (~750ms-1.5s)
constexpr int CHAOS_SCATTER_MIN_TRAILS = 50; // scatter trail count range
constexpr int CHAOS_SCATTER_MAX_TRAILS = 100;
constexpr int CHAOS_SCATTER_FRAMES  = 8;     // scatter trail extra lifetime
constexpr int CHAOS_INTERVAL_MAX    = 2400;  // max ticks between events (freq=1, ~120s)
constexpr int CHAOS_INTERVAL_MIN    = 50;    // min ticks between events (freq=100, ~2.5s)
constexpr int CHAOS_COMBINE_CHANCE  = 15;    // % chance of combined event (two types)
// Screen wipe (tap effect and chaos event), remote 0c5e354 / 7c005e6
constexpr int WIPE_TRAIL_CAP        = 300;   // shared trail-list cap the tap effects respect
constexpr int WIPE_SKIP_ONE_IN      = 4;     // about a quarter of the rows get no streak (organic look)
constexpr int WIPE_LENGTH_MIN       = 3;     // streak length 3-7
constexpr int WIPE_LENGTH_RANGE     = 5;
// A streak is drawn as its head plus length - 1 cells behind it, so moving more cells per tick than the shortest
// streak is long would leave unlit cells between two frames
static_assert(GlitchEngine::WIPE_SPEED_MAX <= WIPE_LENGTH_MIN * GlitchEngine::WIPE_PACE_PER_CELL,
              "a wipe streak must not move more cells per tick than its shortest length");
static_assert(GlitchEngine::WIPE_SPEED_MIN > 0 && GlitchEngine::WIPE_SPEED_MIN <= GlitchEngine::WIPE_SPEED_DEFAULT &&
              GlitchEngine::WIPE_SPEED_DEFAULT <= GlitchEngine::WIPE_SPEED_MAX, "wipe speed bounds");

struct DirVec { int dx; int dy; };
constexpr DirVec s_allDirs[] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{-1,1},{1,-1},{-1,-1}};

inline int isize(const std::vector<int>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::vector<GlitchTrail>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::vector<PulseOverlay>& v) { return static_cast<int>(v.size()); }

inline void swap_pop(std::vector<GlitchTrail>& v, int i) {
    v[i] = v.back();
    v.pop_back();
}
inline void swap_pop(std::vector<PulseOverlay>& v, int i) {
    v[i] = v.back();
    v.pop_back();
}

}  // namespace

void GlitchEngine::resize(int gridCols, int gridRows) {
    m_glitchBright.assign(static_cast<std::size_t>(gridCols) * static_cast<std::size_t>(gridRows), -1);
    m_glitchTrails.clear();
}

void GlitchEngine::processStreamGlitches(StreamState& s, SimContext& ctx,
                                         int glyphCount, int colorVariants) {
    // Randomly trigger stutter (based on glitch rate)
    if (m_glitch && m_glitchStutter && static_cast<int>(ctx.rng() % STUTTER_DENOM) < m_glitchRate) {
        s.stutterFrames = STUTTER_MIN_FRAMES + static_cast<int>(ctx.rng() % STUTTER_RANGE);
    }

    // Stream flash glitch: trigger randomly
    if (s.flashFrames > 0) s.flashFrames--;
    if (m_glitch && m_glitchFlash && static_cast<int>(ctx.rng() % FLASH_DENOM) < m_glitchRate) {
        s.flashFrames = FLASH_MIN_FRAMES + static_cast<int>(ctx.rng() % FLASH_RANGE);
    }

    // Direction glitch: spawn overlay trail from a random point in this stream's trail
    if (m_glitch && m_glitchDirection &&
        static_cast<int>(ctx.rng() % DIR_GLITCH_DENOM) < m_glitchDirRate) {
        // Pick a random visible trail position as spawn point
        int spawnD = static_cast<int>(ctx.rng() % std::max(1, s.trailLength));
        int sc, sr;
        s.trailPos(spawnD, sc, sr);
        if (sc >= 0 && sc < ctx.gridCols && sr >= 0 && sr < ctx.gridRows) {
            GlitchTrail gt;
            DirVec filtered[8];
            int dirCount = 0;
            for (int i = 0; i < 8; ++i)
                if (m_glitchDirMask & (1 << i))
                    filtered[dirCount++] = s_allDirs[i];
            if (dirCount == 0) return;  // safety
            const auto& d = filtered[ctx.rng() % static_cast<unsigned>(dirCount)];
            gt.dx = d.dx; gt.dy = d.dy;
            gt.col = sc; gt.row = sr;
            gt.length = std::max(3, m_glitchDirLength / 2)
                      + static_cast<int>(ctx.rng() % std::max(1, m_glitchDirLength));
            int extraFrames = m_glitchDirFade * 20 / 100;
            gt.framesLeft = gt.length + extraFrames;
            gt.colorVariant = (m_glitchRandomColor && colorVariants > 1)
                ? static_cast<int>(ctx.rng() % static_cast<unsigned>(colorVariants))
                : s.colorVariant;
            if (isize(m_glitchTrails) < 200)  // cap to prevent unbounded growth
                m_glitchTrails.push_back(gt);
        }
    }

    (void)glyphCount;
}

void GlitchEngine::advanceChaos(std::vector<StreamState>& streams, SimContext& ctx,
                                int glyphCount, int colorVariants) {
    std::uniform_int_distribution<int> charDist(0, std::max(0, glyphCount - 1));

    if (m_chaosActiveFrames > 0) {
        m_chaosActiveFrames--;
        if (m_chaosActiveType & ChaosScramble) {
            int total = std::min(ctx.gridCols * ctx.gridRows, isize(ctx.charGrid));
            for (int i = 0; i < total; ++i)
                ctx.charGrid[i] = charDist(ctx.rng);
        }
    } else {
        m_chaosTickCounter--;
        if (m_chaosTickCounter <= 0)
            triggerChaosEvent(streams, ctx, glyphCount, colorVariants);
    }
    // Independent scatter countdown
    if (m_glitchChaosScatter) {
        m_chaosScatterTickCounter--;
        if (m_chaosScatterTickCounter <= 0) {
            int trailCount = CHAOS_SCATTER_MIN_TRAILS +
                static_cast<int>(ctx.rng() % static_cast<unsigned>(
                    CHAOS_SCATTER_MAX_TRAILS - CHAOS_SCATTER_MIN_TRAILS + 1));
            for (int i = 0; i < trailCount && isize(m_glitchTrails) < 200; ++i) {
                GlitchTrail gt;
                gt.col = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridCols)));
                gt.row = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridRows)));
                const auto& d = s_allDirs[ctx.rng() % 8u];
                gt.dx = d.dx; gt.dy = d.dy;
                gt.length = std::max(3, m_glitchChaosScatterLength / 2) +
                    static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, m_glitchChaosScatterLength)));
                gt.framesLeft = gt.length + CHAOS_SCATTER_FRAMES;
                gt.colorVariant = (colorVariants > 1)
                    ? static_cast<int>(ctx.rng() % static_cast<unsigned>(colorVariants)) : 0;
                m_glitchTrails.push_back(gt);
            }
            int scatterInterval = CHAOS_INTERVAL_MAX - (m_glitchChaosScatterRate - 1) *
                (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
            int jitter = scatterInterval / 4;
            m_chaosScatterTickCounter = scatterInterval - jitter / 2 +
                static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, jitter)));
        }
    }
}

void GlitchEngine::advanceTrails(SimContext& ctx, int glyphCount, const MessageEngine* msg) {
    // Shared clock (Trail speed): speed 100 = every tick, 50 = every 2, 10 = every 10
    int tickSkip = std::max(1, 100 / m_glitchDirSpeed);
    m_dirTrailTickCounter++;
    bool advancePositions = (m_dirTrailTickCounter >= tickSkip);
    if (advancePositions) m_dirTrailTickCounter = 0;

    std::uniform_int_distribution<int> charDist(0, std::max(0, glyphCount - 1));

    // One cell forward: the head scrambles the glyph of the cell it enters, unless the cell shows a message
    // (remote 0c5e354)
    auto stepOnce = [&](GlitchTrail& gt) {
        gt.col += gt.dx;
        gt.row += gt.dy;
        if (gt.col >= 0 && gt.col < ctx.gridCols && gt.row >= 0 && gt.row < ctx.gridRows) {
            int gridIdx = gt.col * ctx.gridRows + gt.row;
            if (gridIdx >= 0 && gridIdx < isize(ctx.charGrid)) {
                // Drawn before the guard so the random sequence does not depend on where messages are
                const int glyph = charDist(ctx.rng);
                const bool messageCell = msg && (msg->messageBrightAt(gridIdx) != 0 ||
                                                 msg->isSubliminalCell(gt.col, gt.row, ctx.gridRows));
                if (!messageCell) ctx.charGrid[gridIdx] = glyph;
            }
        }
    };

    for (int i = isize(m_glitchTrails) - 1; i >= 0; --i) {
        auto& gt = m_glitchTrails[i];
        if (gt.pace <= 0) {
            if (advancePositions) stepOnce(gt);
        } else {
            // A wipe streak at its own pace, one cell at a time: a jump would skip the scramble and the message
            // guard of the cells in between (remote 7c005e6)
            gt.paceAcc += gt.pace;
            while (gt.paceAcc >= WIPE_PACE_PER_CELL) {
                gt.paceAcc -= WIPE_PACE_PER_CELL;
                stepOnce(gt);
            }
        }
        gt.framesLeft--;
        if (gt.framesLeft <= 0)
            swap_pop(m_glitchTrails, i);
    }
}

void GlitchEngine::spawnWipe(int dir, SimContext& ctx, int colorVariant, int colorVariants, int speedPct) {
    if (ctx.gridCols <= 0 || ctx.gridRows <= 0) return;
    dir = (dir < 0) ? -1 : 1;

    // The rows that get a streak: every row, about a quarter skipped at random
    std::vector<int> rows;
    rows.reserve(static_cast<std::size_t>(ctx.gridRows));
    for (int r = 0; r < ctx.gridRows; ++r) {
        if (static_cast<int>(ctx.rng() % WIPE_SKIP_ONE_IN) == 0) continue;
        rows.push_back(r);
    }
    // All or nothing against the shared cap: with too little room, keep an evenly spaced subset so the wipe still
    // covers the whole height instead of filling the top and dropping the bottom
    const int room = WIPE_TRAIL_CAP - isize(m_glitchTrails);
    if (room <= 0 || rows.empty()) return;
    const int count = std::min(room, isize(rows));

    // A streak gains its pace (the wipe speed, % of one cell per 2 ticks) every tick and moves one cell per
    // WIPE_PACE_PER_CELL gained; it is drawn back from its head. Starting on the edge cell (or `behind` cells before
    // it, below), it needs (cols + length - 1 + behind) moves until its tail has left the far edge:
    // ceil((cols + length + behind) * 200 / pace) ticks give at least that many, plus one move of slack. The pace is
    // stored per streak, so a setting changed mid-wipe cannot strand one. The first move lines up with the shared
    // Trail-speed clock, so at 100 % and the default Trail speed a wipe moves on the same ticks as the other trails.
    const int pace = std::clamp(speedPct, WIPE_SPEED_MIN, WIPE_SPEED_MAX);
    const int tickSkip = std::max(1, 100 / m_glitchDirSpeed);
    const int phase = std::min(m_dirTrailTickCounter, tickSkip - 1) * WIPE_PACE_PER_CELL / tickSkip;
    auto ceilDiv = [](int a, int b) { return (a + b - 1) / b; };
    // Cells the first advance moves: a streak shorter than that + 1 would jump over its edge cell (drawn from the
    // head back), so such a streak starts that many cells behind the edge and enters the edge cell like any other.
    // 0 up to 400 %, so the default keeps its exact path (remote 84bde8b).
    const int firstMoves = (phase + pace) / WIPE_PACE_PER_CELL;
    const int rowCount = isize(rows);
    for (int i = 0; i < count; ++i) {
        const int r = rows[static_cast<std::size_t>(static_cast<long long>(i) * rowCount / count)];
        GlitchTrail gt;
        gt.row = r;
        gt.dx = dir;
        gt.dy = 0;
        gt.length = WIPE_LENGTH_MIN + static_cast<int>(ctx.rng() % WIPE_LENGTH_RANGE);
        const int behind = std::max(0, firstMoves - (gt.length - 1));
        gt.col = (dir > 0) ? -behind : ctx.gridCols - 1 + behind;
        gt.framesLeft = ceilDiv((ctx.gridCols + gt.length + behind) * WIPE_PACE_PER_CELL, pace) +
                        ceilDiv(WIPE_PACE_PER_CELL, pace);
        gt.colorVariant = (colorVariant >= 0) ? colorVariant
                        : (colorVariants > 1) ? static_cast<int>(ctx.rng() % static_cast<unsigned>(colorVariants))
                                              : 0;
        gt.pace = pace;
        gt.paceAcc = phase;
        m_glitchTrails.push_back(gt);
    }
}

void GlitchEngine::advancePulses(SimContext& ctx, std::vector<int>& messageBright, int glyphCount) {
    std::uniform_int_distribution<int> charDist(0, std::max(0, glyphCount - 1));
    for (int i = isize(m_pulses) - 1; i >= 0; --i) {
        auto& p = m_pulses[i];
        int sz = p.currentSize;

        auto highlightCell = [&](int c, int r) {
            if (c < 0 || c >= ctx.gridCols || r < 0 || r >= ctx.gridRows) return;
            int idx = c * ctx.gridRows + r;
            if (idx < 0 || idx >= isize(messageBright)) return;
            messageBright[idx] = 3;
            if (idx < isize(ctx.charGrid))
                ctx.charGrid[idx] = charDist(ctx.rng);
        };

        if (p.circular) {
            // Circle: highlight cells at Chebyshev distance == sz that are within Euclidean radius
            int r2lo = (sz > 0) ? (sz - 1) * (sz - 1) : 0;
            int r2hi = sz * sz;
            for (int dc = -sz; dc <= sz; ++dc) {
                for (int dr = -sz; dr <= sz; ++dr) {
                    int d2 = dc * dc + dr * dr;
                    if (d2 <= r2hi && d2 > r2lo)
                        highlightCell(p.centerCol + dc, p.centerRow + dr);
                }
            }
        } else {
            // Square: highlight perimeter
            int cMin = p.centerCol - sz, cMax = p.centerCol + sz;
            int rMin = p.centerRow - sz, rMax = p.centerRow + sz;
            for (int c = cMin; c <= cMax; ++c) {
                highlightCell(c, rMin);
                if (rMax != rMin) highlightCell(c, rMax);
            }
            for (int r = rMin + 1; r < rMax; ++r) {
                highlightCell(cMin, r);
                if (cMax != cMin) highlightCell(cMax, r);
            }
        }

        p.currentSize++;
        if (p.currentSize > p.maxSize)
            swap_pop(m_pulses, i);
    }
}

void GlitchEngine::precomputeBrightness(const std::vector<StreamState>& streams,
                                        const std::vector<int>& brightnessMap, int brightnessLevels,
                                        SimContext& ctx, bool invertTrail) {
    std::fill(m_glitchBright.begin(), m_glitchBright.end(), -1);
    if (!m_glitch || (!m_glitchReverse && m_glitchRate <= 0)) return;

    for (const auto& s : streams) {
        if (!s.active || s.flashFrames > 0) continue;
        for (int d = 1; d < s.trailLength; ++d) {
            int c, r;
            s.trailPos(d, c, r);
            if (c < 0 || c >= ctx.gridCols || r < 0 || r >= ctx.gridRows) continue;
            int dist = SimContext::trailDist(d, s.trailLength, invertTrail);
            int gridIdx = c * ctx.gridRows + r;
            if (gridIdx < 0 || gridIdx >= isize(m_glitchBright)) continue;
            if (m_glitchReverse && dist > 2 && static_cast<int>(ctx.rng() % 100) < m_glitchRate / 4) {
                int bright = (dist < isize(brightnessMap)) ? brightnessMap[dist] : brightnessLevels - 1;
                m_glitchBright[gridIdx] = std::max(0, bright - brightnessLevels / 2 - static_cast<int>(ctx.rng() % 3));
            } else if (dist > 1 && static_cast<int>(ctx.rng() % 100) < m_glitchRate / 3) {
                int bright = (dist < isize(brightnessMap)) ? brightnessMap[dist] : brightnessLevels - 1;
                m_glitchBright[gridIdx] = std::max(0, bright - brightnessLevels / 2);
            }
        }
    }
}

void GlitchEngine::triggerChaosEvent(std::vector<StreamState>& streams, SimContext& ctx,
                                     int glyphCount, int colorVariants) {
    // Collect enabled non-scatter event types (scatter has its own timer)
    std::vector<int> enabled;
    if (m_glitchChaosSurge)       enabled.push_back(ChaosSurge);
    if (m_glitchChaosScramble)    enabled.push_back(ChaosScramble);
    if (m_glitchChaosFreeze)      enabled.push_back(ChaosFreeze);
    if (m_glitchChaosSquareBurst) enabled.push_back(ChaosSquareBurst);
    if (m_glitchChaosRipple)      enabled.push_back(ChaosRipple);
    if (m_glitchChaosWipe)        enabled.push_back(ChaosWipe);
    if (enabled.empty()) {
        int interval = CHAOS_INTERVAL_MAX - (m_glitchChaosFrequency - 1) *
            (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
        m_chaosTickCounter = interval;
        return;
    }

    // Pick primary event type
    m_chaosActiveType = enabled[ctx.rng() % static_cast<unsigned>(enabled.size())];

    // 15% chance of combined event (add a second type)
    if (enabled.size() >= 2 && static_cast<int>(ctx.rng() % 100) < CHAOS_COMBINE_CHANCE) {
        int second = enabled[ctx.rng() % static_cast<unsigned>(enabled.size())];
        m_chaosActiveType |= second;
    }

    // Intensity scaling: 1->0.02x, 50->1x, 100->2x
    float intensityScale = m_glitchChaosIntensity / 50.0f;

    // Apply initial burst for each active type
    if (m_chaosActiveType & ChaosSurge) {
        int dur = static_cast<int>((CHAOS_SURGE_MIN + ctx.rng() % CHAOS_SURGE_RANGE) * intensityScale);
        dur = std::max(2, dur);
        for (auto& s : streams) {
            if (s.active) s.flashFrames = dur;
        }
        m_chaosActiveFrames = std::max(m_chaosActiveFrames, dur);
    }

    if (m_chaosActiveType & ChaosFreeze) {
        int dur = static_cast<int>((CHAOS_FREEZE_MIN + ctx.rng() % CHAOS_FREEZE_RANGE) * intensityScale);
        dur = std::max(2, dur);
        for (auto& s : streams) {
            if (s.active) s.stutterFrames = dur;
        }
        m_chaosActiveFrames = std::max(m_chaosActiveFrames, dur);
    }

    if (m_chaosActiveType & ChaosScramble) {
        int dur = static_cast<int>((CHAOS_SCRAMBLE_MIN + ctx.rng() % CHAOS_SCRAMBLE_RANGE) * intensityScale);
        dur = std::max(2, dur);
        for (auto& s : streams) {
            if (s.active) s.flashFrames = std::max(s.flashFrames, std::min(dur, 5));
        }
        m_chaosActiveFrames = std::max(m_chaosActiveFrames, dur);
    }

    if (m_chaosActiveType & ChaosSquareBurst) {
        int burstCount = std::max(1, static_cast<int>(1 + 2 * intensityScale));
        int maxSz = std::clamp(m_glitchChaosSquareBurstSize, 2, 10);
        for (int b = 0; b < burstCount && isize(m_pulses) < 10; ++b) {
            PulseOverlay p;
            p.centerCol = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridCols)));
            p.centerRow = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridRows)));
            p.currentSize = 0;
            p.maxSize = maxSz + static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, maxSz)));
            p.colorVariant = (colorVariants > 1)
                ? static_cast<int>(ctx.rng() % static_cast<unsigned>(colorVariants)) : 0;
            p.circular = false;
            m_pulses.push_back(p);
        }
    }

    if (m_chaosActiveType & ChaosRipple) {
        int burstCount = std::max(1, static_cast<int>(1 + 2 * intensityScale));
        for (int b = 0; b < burstCount && isize(m_pulses) < 10; ++b) {
            PulseOverlay p;
            p.centerCol = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridCols)));
            p.centerRow = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, ctx.gridRows)));
            p.currentSize = 0;
            p.maxSize = 6 + static_cast<int>(ctx.rng() % 8);  // radius 6-13
            p.colorVariant = (colorVariants > 1)
                ? static_cast<int>(ctx.rng() % static_cast<unsigned>(colorVariants)) : 0;
            p.circular = true;
            m_pulses.push_back(p);
        }
    }

    if (m_chaosActiveType & ChaosWipe) {
        // A screen wipe from a random side, edge to edge, with a random colour per streak, at the Chaos wipe speed
        // (remote 0c5e354 / 7c005e6). Up to 1.0.0 it started at a random column, covered at most the middle 40 rows
        // and each streak lived only its length + 6 ticks.
        int dir = (static_cast<int>(ctx.rng() % 2) == 0) ? 1 : -1;
        spawnWipe(dir, ctx, -1, colorVariants, m_glitchChaosWipeSpeed);
    }

    (void)glyphCount;
    (void)colorVariants;

    // Reset countdown with jitter
    int interval = CHAOS_INTERVAL_MAX - (m_glitchChaosFrequency - 1) *
        (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
    int jitter = interval / 4;
    m_chaosTickCounter = interval - jitter / 2
        + static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, jitter)));
}

// --- Setters with clamping ---

bool GlitchEngine::setGlitchDirMask(int v) {
    v = std::clamp(v, 1, 255);
    if (m_glitchDirMask == v) return false;
    m_glitchDirMask = v;
    return true;
}
bool GlitchEngine::setGlitchDirFade(int v) {
    v = std::clamp(v, 0, 100);
    if (m_glitchDirFade == v) return false;
    m_glitchDirFade = v;
    return true;
}
bool GlitchEngine::setGlitchDirSpeed(int v) {
    v = std::clamp(v, 10, 100);
    if (m_glitchDirSpeed == v) return false;
    m_glitchDirSpeed = v;
    return true;
}
bool GlitchEngine::setGlitchRate(int r) {
    r = std::clamp(r, 1, 100);
    if (m_glitchRate == r) return false;
    m_glitchRate = r;
    return true;
}
bool GlitchEngine::setGlitchDirRate(int r) {
    r = std::clamp(r, 1, 100);
    if (m_glitchDirRate == r) return false;
    m_glitchDirRate = r;
    return true;
}
bool GlitchEngine::setGlitchDirLength(int v) {
    v = std::clamp(v, 3, 30);
    if (m_glitchDirLength == v) return false;
    m_glitchDirLength = v;
    return true;
}
bool GlitchEngine::setGlitchChaosSquareBurstSize(int v) {
    v = std::clamp(v, 2, 10);
    if (m_glitchChaosSquareBurstSize == v) return false;
    m_glitchChaosSquareBurstSize = v;
    return true;
}
bool GlitchEngine::setGlitchChaosIntensity(int v) {
    v = std::clamp(v, 1, 100);
    if (m_glitchChaosIntensity == v) return false;
    m_glitchChaosIntensity = v;
    return true;
}
bool GlitchEngine::setGlitchChaosScatterLength(int v) {
    v = std::clamp(v, 3, 40);
    if (m_glitchChaosScatterLength == v) return false;
    m_glitchChaosScatterLength = v;
    return true;
}

bool GlitchEngine::setGlitchChaos(bool v) {
    if (m_glitchChaos == v) return false;
    m_glitchChaos = v;
    if (v) {
        int interval = CHAOS_INTERVAL_MAX - (m_glitchChaosFrequency - 1) *
            (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
        m_chaosTickCounter = interval;
        int scatterInterval = CHAOS_INTERVAL_MAX - (m_glitchChaosScatterRate - 1) *
            (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
        m_chaosScatterTickCounter = scatterInterval;
    } else {
        m_chaosTickCounter = 0;
        m_chaosScatterTickCounter = 0;
        m_chaosActiveFrames = 0;
        m_chaosActiveType = 0;
    }
    return true;
}

bool GlitchEngine::setGlitchChaosFrequency(int v) {
    v = std::clamp(v, 1, 100);
    if (m_glitchChaosFrequency == v) return false;
    m_glitchChaosFrequency = v;
    if (m_glitchChaos && m_chaosActiveFrames == 0) {
        int interval = CHAOS_INTERVAL_MAX - (v - 1) *
            (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
        if (m_chaosTickCounter > interval)
            m_chaosTickCounter = interval;
    }
    return true;
}

bool GlitchEngine::setGlitchChaosScatterRate(int v) {
    v = std::clamp(v, 1, 100);
    if (m_glitchChaosScatterRate == v) return false;
    m_glitchChaosScatterRate = v;
    if (m_glitchChaos && m_glitchChaosScatter) {
        int interval = CHAOS_INTERVAL_MAX - (v - 1) *
            (CHAOS_INTERVAL_MAX - CHAOS_INTERVAL_MIN) / 99;
        if (m_chaosScatterTickCounter > interval)
            m_chaosScatterTickCounter = interval;
    }
    return true;
}

}  // namespace matrixrain
