// Copyright (c) 2026 madalone. Rain simulation — implementation.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/RainSimulation.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numeric>  // std::gcd (C++17)

#include "matrixrain/Charsets.h"

namespace matrixrain {

namespace {

constexpr int   TICK_BASE_MS      = 50;     // baseline timer interval at speed 1.0 (20 FPS)
constexpr int   TICK_MIN_MS       = 25;     // max speed cap (~40 FPS)
constexpr int   TICK_MAX_MS       = 150;    // min speed cap (~7 FPS)
constexpr float SPEED_MIN         = 0.1f;
constexpr int   MAX_QUADS         = 16383;  // uint16 index cap
constexpr int   PAUSE_MIN         = 2;
constexpr float PAUSE_SCALE       = 15.0f;
constexpr int   INIT_STAGGER_MULT = 2;
constexpr float GOLDEN_RATIO      = 0.618033988749895f;
constexpr int   CELL_AGE_MAX      = 9999;

inline int isize(const std::vector<int>& v)         { return static_cast<int>(v.size()); }
inline int isize(const std::vector<StreamState>& v) { return static_cast<int>(v.size()); }

// Golden ratio step enforced coprime to n.
int coprimeGoldenStep(int n) {
    if (n <= 1) return 1;
    int step = std::max(1, static_cast<int>(n * static_cast<double>(GOLDEN_RATIO)));
    while (std::gcd(step, n) != 1) ++step;
    return step;
}

// fuzzy compare for floats (Qt's qFuzzyCompare uses 1e-5f).
inline bool fuzzyEq(float a, float b) {
    return std::fabs(a - b) <= 1e-5f * std::min(std::fabs(a), std::fabs(b));
}

// Round half-away-from-zero (matches Qt's qRound for positive/negative floats).
inline int qRoundCompat(float v) {
    return static_cast<int>(v < 0.0f ? std::ceil(v - 0.5f) : std::floor(v + 0.5f));
}

// Direction vector table — indexed by direction name.
struct DirEntry { const char* name; int dx; int dy; };
constexpr DirEntry kDirTable[] = {
    {"down",       0, +1},
    {"up",         0, -1},
    {"right",     +1,  0},
    {"left",      -1,  0},
    {"down-right", +1, +1},
    {"down-left",  -1, +1},
    {"up-right",   +1, -1},
    {"up-left",    -1, -1},
};

const DirEntry* findDir(std::string_view name) {
    for (const auto& e : kDirTable) {
        if (name == e.name) return &e;
    }
    return nullptr;
}

constexpr int kTapDirs[8][2] = {
    {0,1},{0,-1},{1,0},{-1,0},{1,1},{-1,1},{1,-1},{-1,-1}
};

}  // namespace

RainSimulation::RainSimulation()
    : m_rng(std::random_device{}()) {}

void RainSimulation::spawnStream(StreamState& s, bool stagger) {
    s.dx = m_dx;
    s.dy = m_dy;
    s.active = true;
    s.pauseTicks = 0;
    s.stutterFrames = 0;
    s.flashFrames = 0;

    std::uniform_int_distribution<int> lenDist(std::max(4, m_trailLength / 2), m_trailLength);
    int baseLen = lenDist(m_rng);

    if (m_depthEnabled) {
        float range = m_depthIntensity / 100.0f * 0.4f;
        if (m_depthOverlay && (m_rng() % 100) >= 30) {
            s.depthFactor = 1.0f;
        } else {
            std::uniform_real_distribution<float> depthDist(1.0f - range, 1.0f + range);
            s.depthFactor = depthDist(m_rng);
        }
    } else {
        s.depthFactor = 1.0f;
    }

    if (m_depthEnabled) {
        baseLen = std::clamp(static_cast<int>(baseLen * s.depthFactor), 4, MAX_TRAIL_HISTORY - 1);
    }
    s.trailLength = baseLen;

    if (!isDiagonal()) {
        int travelDim = (m_dy != 0) ? m_gridRows : m_gridCols;
        int offset;
        if (stagger) {
            int range = travelDim * (INIT_STAGGER_MULT + 1);
            offset = static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, range))) - travelDim;
        } else {
            offset = static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, travelDim / 2)));
        }
        if (m_dy > 0)      s.headRow = -offset;
        else if (m_dy < 0) s.headRow = m_gridRows - 1 + offset;
        else if (m_dx > 0) s.headCol = -offset;
        else               s.headCol = m_gridCols - 1 + offset;
        if (m_gravityMode) {
            int cols = std::max(1, m_gridCols);
            int rows = std::max(1, m_gridRows);
            int step = coprimeGoldenStep(cols * rows);
            s.headCol = m_gravitySpawnRow % cols;
            s.headRow = (m_gravitySpawnRow / cols) % rows;
            m_gravitySpawnRow = (m_gravitySpawnRow + step) % (cols * rows);
        }
    } else {
        int edgeLen = m_gridCols + m_gridRows;
        int pos = static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, edgeLen)));
        int entryCol, entryRow;

        if (pos < m_gridCols) {
            entryCol = pos;
            entryRow = (m_dy > 0) ? 0 : (m_gridRows - 1);
        } else {
            entryRow = pos - m_gridCols;
            entryCol = (m_dx > 0) ? 0 : (m_gridCols - 1);
        }

        int offset;
        if (stagger) {
            int travelDim = std::max(m_gridCols, m_gridRows);
            int range = travelDim * (INIT_STAGGER_MULT + 1);
            offset = static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, range))) - travelDim;
        } else {
            int stepsCol = (m_dx > 0) ? (m_gridCols - entryCol) : (entryCol + 1);
            int stepsRow = (m_dy > 0) ? (m_gridRows - entryRow) : (entryRow + 1);
            int onScreenTravel = std::min(stepsCol, stepsRow);
            offset = static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, onScreenTravel / 2)));
        }

        if (pos < m_gridCols) {
            s.headCol = entryCol;
            s.headRow = (m_dy > 0) ? -offset : (m_gridRows - 1 + offset);
        } else {
            s.headRow = entryRow;
            s.headCol = (m_dx > 0) ? -offset : (m_gridCols - 1 + offset);
        }
    }

    s.dxF = m_dxF;
    s.dyF = m_dyF;
    s.headColF = static_cast<float>(s.headCol);
    s.headRowF = static_cast<float>(s.headRow);

    s.histHead = 0;
    s.histCount = 0;
    s.pushHistory();
}

void RainSimulation::initStreams(float screenWidth, float screenHeight, const AtlasView& atlas) {
    if (atlas.glyphW <= 0 || atlas.glyphH <= 0) return;
    m_screenW = screenWidth;
    m_screenH = screenHeight;

    int cellW = std::max(1, atlas.charStepW);
    int cellH = std::max(1, atlas.charStepH);

    bool diag = isDiagonal();

    m_gridCols = std::max(1, static_cast<int>(screenWidth / cellW));
    m_gridRows = std::max(1, static_cast<int>(screenHeight / cellH));

    if (m_gridCols * m_gridRows > MAX_QUADS) {
        if (m_gridCols > m_gridRows)
            m_gridCols = std::max(1, MAX_QUADS / m_gridRows);
        else
            m_gridRows = std::max(1, MAX_QUADS / m_gridCols);
    }

    int baseStreams;
    if (diag)
        baseStreams = m_gridCols + m_gridRows;
    else
        baseStreams = std::max(m_gridCols, m_gridRows);
    int numStreams = std::max(1, static_cast<int>(baseStreams * m_density));

    numStreams = std::min(numStreams, std::max(m_gridCols, m_gridRows) * 3);

    m_streams.resize(static_cast<std::size_t>(numStreams));
    auto total = static_cast<std::size_t>(m_gridCols) * static_cast<std::size_t>(m_gridRows);
    m_charGrid.assign(total, 0);
    m_cellAge.assign(total, CELL_AGE_MAX);
    m_message.resize(m_gridCols, m_gridRows);
    m_glitch.resize(m_gridCols, m_gridRows);
    m_depthVariantBase = atlas.hasDepthVariants ? atlas.depthVariantBase : 0;

    std::uniform_int_distribution<int> charDist(0, std::max(0, atlas.glyphCount - 1));
    for (int i = 0; i < isize(m_charGrid); ++i)
        m_charGrid[i] = charDist(m_rng);

    for (int i = 0; i < numStreams; ++i) {
        auto& s = m_streams[i];

        if (!m_depthEnabled && atlas.colorVariants > 1)
            s.colorVariant = static_cast<int>(i * GOLDEN_RATIO * atlas.colorVariants) % atlas.colorVariants;
        else
            s.colorVariant = atlas.hasDepthVariants ? atlas.depthVariantBase : 0;

        // Spread initial stream positions uniformly across each axis. When
        // numStreams >= gridDim, plain modulo wraps and gives multiple streams
        // per col/row. When numStreams < gridDim (large display, low density),
        // plain modulo would cluster all streams on the low edge — multiply-
        // then-divide spreads them across the full grid so density < 100%
        // leaves uniformly-distributed gaps rather than a blank right strip.
        {
            const int cols = std::max(1, m_gridCols);
            const int rows = std::max(1, m_gridRows);
            const int ns   = std::max(1, numStreams);
            s.headCol = (numStreams >= cols) ? (i % cols) : (i * cols) / ns;
            s.headRow = (numStreams >= rows) ? (i % rows) : (i * rows) / ns;
        }

        spawnStream(s, true);
        assignDepthColorVariant(s, atlas);
    }
    // Logging (qCInfo) intentionally dropped in core. UCR3 wrapper layer can
    // re-add Qt logging at the call site if needed.
}

bool RainSimulation::isStreamOffScreen(const StreamState& s) const {
    int headC = qRoundCompat(s.headColF);
    int headR = qRoundCompat(s.headRowF);
    int tailCol = qRoundCompat(s.headColF - (s.trailLength - 1) * s.dxF);
    int tailRow = qRoundCompat(s.headRowF - (s.trailLength - 1) * s.dyF);
    bool offH, offV;
    if (s.dxF < -0.01f)       offH = std::max(headC, tailCol) < 0;
    else if (s.dxF > 0.01f)   offH = std::min(headC, tailCol) >= m_gridCols;
    else                       offH = (std::max(headC, tailCol) < 0 || std::min(headC, tailCol) >= m_gridCols);
    if (s.dyF < -0.01f)       offV = std::max(headR, tailRow) < 0;
    else if (s.dyF > 0.01f)   offV = std::min(headR, tailRow) >= m_gridRows;
    else                       offV = (std::max(headR, tailRow) < 0 || std::min(headR, tailRow) >= m_gridRows);
    return offH || offV;
}

void RainSimulation::advanceSimulation(const AtlasView& atlas) {
    if (m_gridCols <= 0 || m_gridRows <= 0) return;

    std::uniform_int_distribution<int> lenDist(std::max(4, m_trailLength / 2), m_trailLength);
    std::uniform_int_distribution<int> pauseDist(PAUSE_MIN,
        std::max(PAUSE_MIN + 1, static_cast<int>(PAUSE_SCALE / m_speed)));
    std::uniform_int_distribution<int> charDist(0, std::max(0, atlas.glyphCount - 1));

    SimContext ctx(m_charGrid, m_gridCols, m_gridRows, m_rng);

    if (m_glitch.glitch() && m_glitch.glitchChaos())
        m_glitch.advanceChaos(m_streams, ctx, atlas.glyphCount, atlas.colorVariants);

    if (m_drainCleanupPending) {
        m_drainCleanupPending = false;
        for (int i = 0; i < isize(m_charGrid); ++i) {
            if (m_charGrid[i] < 0) m_charGrid[i] = charDist(m_rng);
        }
        for (int i = 0; i < isize(m_streams); ++i) {
            if (!m_streams[i].active && m_streams[i].pauseTicks > 1) {
                m_streams[i].pauseTicks = 1;
            }
        }
    }

    if (m_drainMode != 0) {
        if (m_drainWaveRow < 0) m_drainWaveRow = 0;
        else m_drainWaveRow += m_drainWaveSpeed;
        int capRow = std::min(m_drainWaveRow, m_gridRows - 1);
        for (int c = 0; c < m_gridCols; ++c) {
            int base = c * m_gridRows;
            for (int r = 0; r <= capRow; ++r) {
                m_cellAge[base + r] = CELL_AGE_MAX;
                m_charGrid[base + r] = -1;
            }
        }
        ++m_drainTickCount;
    }

    for (int idx = 0; idx < isize(m_streams); ++idx) {
        auto& s = m_streams[idx];

        if (!s.active) {
            s.pauseTicks--;
            if (s.pauseTicks <= 0) {
                if (m_spawnSuppress) continue;
                spawnStream(s, false);
                assignDepthColorVariant(s, atlas);
            }
            continue;
        }

        if (s.stutterFrames > 0) {
            s.stutterFrames--;
            continue;
        }

        m_glitch.processStreamGlitches(s, ctx, atlas.glyphCount, atlas.colorVariants);

        if (m_gravityMode) {
            s.dxF += (m_dxF - s.dxF) * m_gravityLerpRate;
            s.dyF += (m_dyF - s.dyF) * m_gravityLerpRate;
            float len = std::sqrt(s.dxF * s.dxF + s.dyF * s.dyF);
            if (len > 0.001f) { s.dxF /= len; s.dyF /= len; }
            s.dx = (s.dxF > 0.3f) ? 1 : (s.dxF < -0.3f) ? -1 : 0;
            s.dy = (s.dyF > 0.3f) ? 1 : (s.dyF < -0.3f) ? -1 : 0;
        }

        if (m_drainMode != 0 && s.headRow <= m_drainWaveRow) {
            s.active = false;
            s.pauseTicks = pauseDist(m_rng);
            continue;
        }

        float speedScale = s.depthFactor;
        if (m_spawnSuppress) speedScale *= m_drainSpeedMultiplier;
        s.headColF += s.dxF * speedScale;
        s.headRowF += s.dyF * speedScale;
        s.headCol = qRoundCompat(s.headColF);
        s.headRow = qRoundCompat(s.headRowF);
        s.pushHistory();

        if (s.headCol >= 0 && s.headCol < m_gridCols &&
            s.headRow >= 0 && s.headRow < m_gridRows) {
            int headIdx = s.headCol * m_gridRows + s.headRow;
            if (m_message.messageBrightAt(headIdx) == 0 &&
                !m_message.isSubliminalCell(s.headCol, s.headRow, m_gridRows)) {
                m_charGrid[headIdx] = charDist(m_rng);
                m_cellAge[headIdx] = 0;
            }
        }

        if (m_glitch.glitch()) {
            for (int g = 0; g < 2; ++g) {
                if (static_cast<int>(m_rng() % 100) < m_glitch.glitchRate()) {
                    int offset = 1 + static_cast<int>(m_rng() % static_cast<unsigned>(std::max(1, s.trailLength - 1)));
                    int fc, fr;
                    s.trailPos(offset, fc, fr);
                    if (fc >= 0 && fc < m_gridCols && fr >= 0 && fr < m_gridRows) {
                        int glitchIdx = fc * m_gridRows + fr;
                        if (m_message.messageBrightAt(glitchIdx) == 0 &&
                            !m_message.isSubliminalCell(fc, fr, m_gridRows))
                            m_charGrid[glitchIdx] = charDist(m_rng);
                    }
                }
            }
        }

        if (isStreamOffScreen(s)) {
            s.active = false;
            s.pauseTicks = pauseDist(m_rng);
        }
    }

    m_glitch.advanceTrails(ctx, atlas.glyphCount);

    // Reconstruct brightness map vector view from AtlasView pointers.
    static thread_local std::vector<int> tlsBrightnessMap;
    tlsBrightnessMap.assign(atlas.brightnessMap,
                            atlas.brightnessMap + atlas.brightnessMapSize);

    m_glitch.precomputeBrightness(m_streams, tlsBrightnessMap, atlas.brightnessLevels,
                                  ctx, m_invertTrail);
    m_glitch.advancePulses(ctx, m_message.messageBrightMut(), atlas.glyphCount);

    int timerMs = std::clamp(static_cast<int>(TICK_BASE_MS / m_speed), TICK_MIN_MS, TICK_MAX_MS);
    m_message.advanceInjection(atlas, m_streams, ctx,
                               m_screenW, m_screenH, m_charset, m_dx, m_dy, timerMs);

    m_message.advanceDecay(atlas, ctx);

    for (int i = 0; i < isize(m_cellAge); ++i) {
        if (m_cellAge[i] < CELL_AGE_MAX) ++m_cellAge[i];
    }
}

// --- Property setters ---

bool RainSimulation::setSpeed(float s) {
    s = std::max(SPEED_MIN, s);
    if (fuzzyEq(m_speed, s)) return false;
    m_speed = s;
    return true;
}

bool RainSimulation::setDensity(float d) {
    if (fuzzyEq(m_density, d)) return false;
    m_density = d;
    return true;
}

bool RainSimulation::setTrailLength(int t) {
    t = std::clamp(t, 4, 180);
    if (m_trailLength == t) return false;
    m_trailLength = t;
    std::uniform_int_distribution<int> lenDist(std::max(4, t / 2), t);
    for (auto& s : m_streams)
        s.trailLength = lenDist(m_rng);
    return true;
}

void RainSimulation::resetAfterScreenOff(const AtlasView& atlas) {
    if (m_gridCols <= 0 || m_gridRows <= 0 || m_screenW <= 0 || m_screenH <= 0) return;
    m_drainCleanupPending = false;
    m_spawnSuppress = false;
    m_drainMode = 0;
    m_drainWaveRow = -1;
    m_glitch.resize(m_gridCols, m_gridRows);
    m_message.resize(m_gridCols, m_gridRows);
    initStreams(m_screenW, m_screenH, atlas);
}

bool RainSimulation::setDirection(std::string_view d) {
    auto* e = findDir(d);
    if (e == nullptr || m_direction == d) return false;
    m_direction.assign(d);
    m_dx = e->dx;
    m_dy = e->dy;
    m_dxF = static_cast<float>(m_dx);
    m_dyF = static_cast<float>(m_dy);
    // Push direction to existing streams so the change takes effect immediately
    // instead of waiting for off-screen respawns. Skip when gravity drives
    // direction — gravity reads m_dxF/m_dyF separately and per-stream lerp
    // would interfere.
    if (!m_gravityMode) {
        for (auto& s : m_streams) {
            s.dx = m_dx; s.dy = m_dy;
            s.dxF = m_dxF; s.dyF = m_dyF;
        }
    }
    return true;
}

bool RainSimulation::setDepthEnabled(bool v) {
    if (m_depthEnabled == v) return false;
    m_depthEnabled = v;
    return true;
}
bool RainSimulation::setDepthIntensity(int v) {
    v = std::clamp(v, 10, 100);
    if (m_depthIntensity == v) return false;
    m_depthIntensity = v;
    return true;
}
bool RainSimulation::setDepthOverlay(bool v) {
    if (m_depthOverlay == v) return false;
    m_depthOverlay = v;
    return true;
}

void RainSimulation::assignDepthColorVariant(StreamState& s, const AtlasView& atlas) {
    if (!m_depthEnabled) return;
    if (atlas.colorVariants > 1) {
        int cv = atlas.colorVariants;
        int baseIdx = static_cast<int>(m_rng() % static_cast<unsigned>(cv));
        int maxBias = cv / 4;
        float depthNorm = (s.depthFactor - 1.0f) / 0.4f;
        int bias = static_cast<int>(depthNorm * maxBias);
        s.colorVariant = ((baseIdx - bias) % cv + cv) % cv;
    }
}

bool RainSimulation::setGravityMode(bool g) {
    if (m_gravityMode == g) return false;
    m_gravityMode = g;
    if (g) {
        m_savedDirection = m_direction;
        m_direction.clear();
    } else {
        if (!m_savedDirection.empty()) {
            setDirection(m_savedDirection);
            m_savedDirection.clear();
        }
        for (auto& s : m_streams) {
            s.dxF = m_dxF;
            s.dyF = m_dyF;
            s.dx = m_dx;
            s.dy = m_dy;
        }
    }
    return true;
}

bool RainSimulation::setGravityDirection(float dx, float dy) {
    if (!m_gravityMode) return false;
    m_dxF = dx;
    m_dyF = dy;
    m_dx = (m_dxF > 0.3f) ? 1 : (m_dxF < -0.3f) ? -1 : 0;
    m_dy = (m_dyF > 0.3f) ? 1 : (m_dyF < -0.3f) ? -1 : 0;
    if (m_dx == 0 && m_dy == 0) m_dy = 1;
    return true;
}

bool RainSimulation::setDrainSpeedMultiplier(float m) {
    m = std::clamp(m, 1.0f, 8.0f);
    if (fuzzyEq(m_drainSpeedMultiplier, m)) return false;
    m_drainSpeedMultiplier = m;
    return true;
}

bool RainSimulation::setDrainMode(int m) {
    if (m < 0) m = 0;
    if (m > 2) m = 2;
    if (m_drainMode == m) return false;
    int prev = m_drainMode;
    m_drainMode = m;
    m_drainTickCount = 0;
    m_drainWaveRow = -1;
    m_drainPauseTicksRemaining = (m == 2) ? m_drainPauseTicks : 0;
    if (m == 0 && prev != 0) m_drainCleanupPending = true;
    return true;
}

bool RainSimulation::setDrainWaveSpeed(int s) {
    s = std::clamp(s, 1, 10);
    if (m_drainWaveSpeed == s) return false;
    m_drainWaveSpeed = s;
    return true;
}

bool RainSimulation::setDrainPauseTicks(int t) {
    t = std::clamp(t, 0, 60);
    if (m_drainPauseTicks == t) return false;
    m_drainPauseTicks = t;
    return true;
}

void RainSimulation::triggerChaosBurst(int glyphCount, int colorVariants) {
    SimContext ctx(m_charGrid, m_gridCols, m_gridRows, m_rng);
    m_glitch.triggerChaosEvent(m_streams, ctx, glyphCount, colorVariants);
}

void RainSimulation::triggerFlashAll() {
    for (auto& s : m_streams) {
        if (s.active) s.flashFrames = 8;
    }
}

bool RainSimulation::setTapBurstCount(int v) {
    v = std::clamp(v, 10, 50);
    if (m_tapBurstCount == v) return false;
    m_tapBurstCount = v;
    return true;
}
bool RainSimulation::setTapBurstLength(int v) {
    v = std::clamp(v, 2, 15);
    if (m_tapBurstLength == v) return false;
    m_tapBurstLength = v;
    return true;
}
bool RainSimulation::setTapSpawnCount(int v) {
    v = std::clamp(v, 2, 12);
    if (m_tapSpawnCount == v) return false;
    m_tapSpawnCount = v;
    return true;
}
bool RainSimulation::setTapSpawnLength(int v) {
    v = std::clamp(v, 3, 20);
    if (m_tapSpawnLength == v) return false;
    m_tapSpawnLength = v;
    return true;
}
bool RainSimulation::setTapSquareBurstSize(int v) {
    v = std::clamp(v, 2, 10);
    if (m_tapSquareBurstSize == v) return false;
    m_tapSquareBurstSize = v;
    return true;
}

// --- Tap effects ---

void RainSimulation::tapBurst(int col, int row, int colorVariants) {
    int count = std::clamp(m_tapBurstCount, 10, 50);
    int len   = std::clamp(m_tapBurstLength, 2, 15);
    int tapCV = (m_depthVariantBase > 0) ? m_depthVariantBase
              : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    int trailCount = count - count / 4 + randomInt(count / 2 + 1);
    for (int i = 0; i < trailCount && m_glitch.trailCount() < 300; ++i) {
        GlitchTrail gt;
        const auto& d = kTapDirs[randomInt(8)];
        gt.dx = d[0]; gt.dy = d[1];
        gt.col = col; gt.row = row;
        gt.length = std::max(2, len / 2) + randomInt(len);
        gt.framesLeft = gt.length + 6;
        gt.colorVariant = tapCV;
        m_glitch.appendTrail(gt);
    }
}

void RainSimulation::tapSquareBurst(int col, int row, int colorVariants) {
    if (m_glitch.pulseCount() >= 10) return;
    int maxSz = std::clamp(m_tapSquareBurstSize, 2, 10);
    PulseOverlay p;
    p.centerCol = col;
    p.centerRow = row;
    p.currentSize = 0;
    p.maxSize = maxSz + randomInt(std::max(1, maxSz));
    p.colorVariant = (m_depthVariantBase > 0) ? m_depthVariantBase
                   : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    p.circular = false;
    m_glitch.appendPulse(p);
}

void RainSimulation::tapRipple(int col, int row, int colorVariants) {
    if (m_glitch.pulseCount() >= 10) return;
    PulseOverlay p;
    p.centerCol = col;
    p.centerRow = row;
    p.currentSize = 0;
    p.maxSize = 6 + randomInt(8);
    p.colorVariant = (m_depthVariantBase > 0) ? m_depthVariantBase
                   : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    p.circular = true;
    m_glitch.appendPulse(p);
}

void RainSimulation::tapWipe(int col, int row, int colorVariants) {
    (void)row;
    int dir = (col < m_gridCols / 2) ? 1 : -1;
    int tapCV = (m_depthVariantBase > 0) ? m_depthVariantBase
              : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    int height = std::min(m_gridRows, 40);
    int startRow = std::max(0, (m_gridRows - height) / 2);
    for (int r = startRow; r < startRow + height && m_glitch.trailCount() < 300; ++r) {
        if (randomInt(4) == 0) continue;
        GlitchTrail gt;
        gt.col = col;
        gt.row = r;
        gt.dx = dir; gt.dy = 0;
        gt.length = 3 + randomInt(5);
        gt.framesLeft = gt.length + 6;
        gt.colorVariant = tapCV;
        m_glitch.appendTrail(gt);
    }
}

void RainSimulation::tapFlash(int col, int row, int radius) {
    for (auto& s : m_streams) {
        if (!s.active) continue;
        int dc = std::abs(s.headCol - col);
        int dr = std::abs(s.headRow - row);
        if (dc <= radius && dr <= radius)
            s.flashFrames = std::max(s.flashFrames, 10 - std::max(dc, dr));
    }
}

void RainSimulation::tapScramble(int col, int row, int radius, int glyphCount) {
    std::uniform_int_distribution<int> charDist(0, std::max(0, glyphCount - 1));
    int scrambleR = std::max(2, radius / 2);
    for (int c = col - scrambleR; c <= col + scrambleR; ++c) {
        for (int r = row - scrambleR; r <= row + scrambleR; ++r) {
            if (c < 0 || c >= m_gridCols || r < 0 || r >= m_gridRows) continue;
            int idx = c * m_gridRows + r;
            if (idx >= 0 && idx < isize(m_charGrid))
                m_charGrid[idx] = charDist(m_rng);
        }
    }
}

void RainSimulation::tapSpawn(int col, int row, int colorVariants) {
    int count = std::clamp(m_tapSpawnCount, 2, 12);
    int len   = std::clamp(m_tapSpawnLength, 3, 20);
    int tapCV = (m_depthVariantBase > 0) ? m_depthVariantBase
              : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    int spawnCount = count - count / 4 + randomInt(count / 2 + 1);
    for (int i = 0; i < spawnCount; ++i) {
        for (auto& s : m_streams) {
            if (s.active || s.pauseTicks > 0) continue;
            const auto& d = kTapDirs[randomInt(8)];
            s.headCol = col; s.headRow = row;
            s.headColF = static_cast<float>(col);
            s.headRowF = static_cast<float>(row);
            s.dx = d[0]; s.dy = d[1];
            s.dxF = static_cast<float>(d[0]);
            s.dyF = static_cast<float>(d[1]);
            s.trailLength = std::max(3, len / 2) + randomInt(len);
            s.colorVariant = tapCV;
            s.active = true;
            s.stutterFrames = 0;
            s.flashFrames = 3;
            s.histHead = 0; s.histCount = 0;
            s.pushHistory();
            break;
        }
    }
}

void RainSimulation::tapMessage(int col, int row, int colorVariants, float colSp, float rowSp,
                                int messageStepW, int messageGlyphOffset, int glyphW,
                                float screenWidth, std::string_view charset) {
    if (m_message.messageList().empty()) return;
    const std::u32string& msg = m_message.messageList()[
        randomInt(static_cast<int>(m_message.messageList().size()))];
    int msgColor = (m_depthVariantBase > 0) ? m_depthVariantBase
                 : (colorVariants > 1) ? randomInt(colorVariants) : 0;
    float stepW = static_cast<float>(messageStepW);
    float tapPxX = col * colSp;
    float tapPxY = row * rowSp;
    float totalW = msg.size() * stepW;
    float startPx = tapPxX - totalW / 2.0f;

    const std::u32string& currentChars = charsetString(charset);
    const std::u32string& msgChars = CHARS_MESSAGE;

    for (int i = 0; i < static_cast<int>(msg.size()); ++i) {
        char32_t ch = toUpperAscii(msg[i]);
        int gi = indexOfCodePoint(currentChars, ch);
        if (gi < 0 && messageGlyphOffset > 0) {
            int mi = indexOfCodePoint(msgChars, ch);
            if (mi >= 0) gi = messageGlyphOffset + mi;
        }
        if (gi < 0) continue;
        float charPx = startPx + i * stepW;
        float gwF = static_cast<float>(glyphW);
        if (charPx < -gwF || charPx >= screenWidth + gwF) continue;

        if (m_message.overlayCount() >= 500) break;
        m_message.appendOverlayCell({charPx, tapPxY, gi, 40, msgColor});

        int c = std::clamp(static_cast<int>(charPx / colSp), 0, m_gridCols - 1);
        if (row >= 0 && row < m_gridRows) {
            int idx = c * m_gridRows + row;
            if (idx >= 0 && idx < isize(m_charGrid)) {
                m_charGrid[idx] = gi;
                m_message.setMessageBrightAt(idx, -40);
            }
        }
    }
}

}  // namespace matrixrain
