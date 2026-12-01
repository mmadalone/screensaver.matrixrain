// Copyright (c) 2026 madalone. Random bursts: the remote's tap effects, played by themselves at random spots.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/BurstDirector.h"

#include "matrixrain/RainSimulation.h"

#include <algorithm>

namespace matrixrain {

namespace {

// The chaos timer's jitter: give or take an eighth of the interval
constexpr int JITTER_DIVISOR = 8;
constexpr int INTERVAL_MIN_MS = 1000;
constexpr int INTERVAL_MAX_MS = 600000;

}  // namespace

BurstEffects BurstDirector::choose(const BurstConfig& config, RainSimulation& rng) {
    BurstEffects e = config.effects;
    if (!config.randomize) return e;

    // Remote InputHandler::handleTapInput: one draw per enabled effect, in this order
    const int chance = std::clamp(config.chance, 10, 90);
    if (e.burst)       e.burst       = (rng.randomInt(100) < chance);
    if (e.flash)       e.flash       = (rng.randomInt(100) < chance);
    if (e.scramble)    e.scramble    = (rng.randomInt(100) < chance);
    if (e.spawn)       e.spawn       = (rng.randomInt(100) < chance);
    if (e.message)     e.message     = (rng.randomInt(100) < chance);
    if (e.squareBurst) e.squareBurst = (rng.randomInt(100) < chance);
    if (e.ripple)      e.ripple      = (rng.randomInt(100) < chance);
    if (e.wipe)        e.wipe        = (rng.randomInt(100) < chance);
    // Guarantee at least one effect fires
    if (!e.any()) {
        const BurstEffects& on = config.effects;
        int enabled[8], count = 0;
        if (on.burst)       enabled[count++] = 0;
        if (on.flash)       enabled[count++] = 1;
        if (on.scramble)    enabled[count++] = 2;
        if (on.spawn)       enabled[count++] = 3;
        if (on.message)     enabled[count++] = 4;
        if (on.squareBurst) enabled[count++] = 5;
        if (on.ripple)      enabled[count++] = 6;
        if (on.wipe)        enabled[count++] = 7;
        if (count > 0) {
            switch (enabled[rng.randomInt(count)]) {
                case 0: e.burst = true; break;
                case 1: e.flash = true; break;
                case 2: e.scramble = true; break;
                case 3: e.spawn = true; break;
                case 4: e.message = true; break;
                case 5: e.squareBurst = true; break;
                case 6: e.ripple = true; break;
                case 7: e.wipe = true; break;
                default: break;
            }
        }
    }
    return e;
}

void BurstDirector::play(const BurstEffects& e, int col, int row, const BurstTarget& target) {
    RainSimulation* sim = target.sim;
    if (sim == nullptr || !e.any()) return;
    const int gridCols = sim->gridCols();
    const int gridRows = sim->gridRows();
    if (gridCols <= 0 || gridRows <= 0) return;

    const float colSp = target.width / static_cast<float>(gridCols);
    const float rowSp = target.height / static_cast<float>(gridRows);
    const int tapCol = std::clamp(col, 0, gridCols - 1);
    const int tapRow = std::clamp(row, 0, gridRows - 1);
    const int colorVariants = target.atlas.colorVariants;
    const int radius = std::max(3, std::min(gridCols, gridRows) / 6);

    // Remote order (InputHandler::handleTapInput)
    if (e.burst)       sim->tapBurst(tapCol, tapRow, colorVariants);
    if (e.squareBurst) sim->tapSquareBurst(tapCol, tapRow, colorVariants);
    if (e.ripple)      sim->tapRipple(tapCol, tapRow, colorVariants);
    if (e.wipe)        sim->tapWipe(tapCol, tapRow, colorVariants);
    if (e.flash)       sim->tapFlash(tapCol, tapRow, radius);
    if (e.scramble)    sim->tapScramble(tapCol, tapRow, radius, target.atlas.glyphCount);
    if (e.spawn)       sim->tapSpawn(tapCol, tapRow, colorVariants);
    if (e.message)     sim->tapMessage(tapCol, tapRow, colorVariants, colSp, rowSp, target.atlas.messageStepW,
                                       target.atlas.messageGlyphOffset, target.atlas.glyphW, target.width,
                                       sim->charset());
}

BurstScheduler::BurstScheduler() : m_rng(std::random_device{}()) { schedule(); }

void BurstScheduler::setIntervalMs(int ms) {
    m_intervalMs = std::clamp(ms, INTERVAL_MIN_MS, INTERVAL_MAX_MS);
    schedule();
}

void BurstScheduler::schedule() {
    const int jitter = m_intervalMs / JITTER_DIVISOR;
    std::uniform_int_distribution<int> dist(-jitter, jitter);
    m_remainingMs = m_intervalMs + dist(m_rng);
}

bool BurstScheduler::advance(int tickMs) {
    m_remainingMs -= std::max(0, tickMs);
    if (m_remainingMs > 0) return false;
    schedule();
    return true;
}

void BurstScheduler::pickCell(int cols, int rows, int& col, int& row) {
    // A margin of a sixth of the grid on each side (at least one cell), so an effect is not cut in half by an edge
    auto pick = [this](int n) {
        if (n <= 2) return std::max(0, n / 2);
        const int margin = std::max(1, n / 6);
        std::uniform_int_distribution<int> d(margin, std::max(margin, n - 1 - margin));
        return d(m_rng);
    };
    col = pick(cols);
    row = pick(rows);
}

}  // namespace matrixrain
