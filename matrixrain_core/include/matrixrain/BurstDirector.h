// Copyright (c) 2026 madalone. Random bursts: the remote's tap effects, played by themselves at random spots.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Kodi screensaver gets no input (any key ends it), so the remote's tap effects cannot be triggered by a tap. The
// add-on plays them on a timer instead ("Random bursts"):
//   BurstScheduler  decides when: an interval in milliseconds of rain time, with the chaos timer's +-1/8 jitter, and
//                   the random spot. It has its own random generator, so the rain's random sequence is unchanged.
//   BurstDirector   decides which effects play and plays them: a Qt-free copy of the remote's tap dispatcher
//                   (UC-Remote-UI-v1.6.6-wip/src/ui/matrixrain/inputhandler.cpp, InputHandler::handleTapInput): the
//                   per-effect switches, the Randomize chance (drawn from the primary rain's generator in the remote's
//                   order), at least one effect always plays, the reach max(3, min(cols, rows) / 6), and with Rain
//                   layers on the effects play on the mid layer.

#pragma once

#include "matrixrain/Types.h"

#include <cstdint>
#include <random>

namespace matrixrain {

class RainSimulation;

// Which tap effects play. Order and defaults as the remote's settings (Screen wipe and Randomize off).
struct BurstEffects {
    bool burst{true};        // "Scatter burst"
    bool flash{true};        // "Flash shockwave"
    bool scramble{true};     // "Character scramble"
    bool spawn{true};        // "Stream spawn"
    bool message{true};      // "Show message"
    bool squareBurst{true};  // "Square burst"
    bool ripple{true};       // "Ripple"
    bool wipe{false};        // "Screen wipe"

    bool any() const { return burst || flash || scramble || spawn || message || squareBurst || ripple || wipe; }
};

struct BurstConfig {
    BurstEffects effects;
    bool randomize{false};  // "Randomize": each enabled effect plays with `chance` %, at least one always plays
    int  chance{50};        // 10-90 %
};

// Where and how a burst plays: the simulation the effects go to (the mid layer with Rain layers on) and its atlas.
struct BurstTarget {
    RainSimulation* sim{nullptr};
    AtlasView       atlas{};
    float           width{0.0f};   // screen size in pixels (message placement)
    float           height{0.0f};
};

class BurstDirector {
 public:
    // The effects that play for one burst. With Randomize on, each enabled effect is drawn with `chance` % from
    // `rng` (the primary rain's generator, in the remote's order: burst, flash, scramble, spawn, message, square
    // burst, ripple, wipe); if none was drawn, one of the enabled ones is picked. Nothing enabled: nothing plays.
    static BurstEffects choose(const BurstConfig& config, RainSimulation& rng);

    // Plays `effects` at cell (col, row) of the target, in the remote's order. The cell is clamped to the grid.
    static void play(const BurstEffects& effects, int col, int row, const BurstTarget& target);
};

class BurstScheduler {
 public:
    BurstScheduler();

    // The interval between two bursts, in ms (clamped to 1 s .. 10 min). Restarts the countdown.
    void setIntervalMs(int ms);
    int  intervalMs() const { return m_intervalMs; }

    // Advances the countdown by one rain tick of `tickMs`. True when a burst is due (then the next is scheduled).
    bool advance(int tickMs);

    // A random cell of a cols x rows grid, away from the outermost cells so the effects have room.
    void pickCell(int cols, int rows, int& col, int& row);

    void seed(uint32_t s) { m_rng.seed(s); }
    int  remainingMs() const { return m_remainingMs; }

 private:
    void schedule();

    std::mt19937 m_rng;
    int          m_intervalMs{20000};
    int          m_remainingMs{20000};
};

}  // namespace matrixrain
