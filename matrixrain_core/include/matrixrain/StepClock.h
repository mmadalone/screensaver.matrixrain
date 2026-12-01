// Copyright (c) 2026 madalone. The add-on's step clock: how many rain steps and Auto-rotate ticks a frame runs.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Kodi hands a screensaver no frame time; the add-on measures it (steady_clock) and asks this clock how many rain steps
// and Auto-rotate ticks are due. Fixed-step banks in microseconds:
//   - a rain step runs for every full tick interval in the rain bank, at most MAX_STEPS_PER_FRAME per frame, so speeds
//     faster than the frame rate really are faster (the add-on's 1.0.0 ran at most one step per frame and restarted
//     its clock at the frame time, which lost the remainder: every speed above about 75 looked the same);
//   - Auto-rotate turns on its own bank (50 ms on the remote), whatever the rain speed;
//   - a frame gap longer than STALL_US (Kodi busy) counts as one tick, so lost time is not replayed as a burst.
// Header-only and Kodi-free, so it is tested in matrixrain_core.

#pragma once

#include <cstdint>

namespace matrixrain {

class StepClock {
 public:
    static constexpr int     MAX_STEPS_PER_FRAME = 4;
    static constexpr int64_t STALL_US = 250 * 1000;

    struct Frame {
        int rainSteps{0};
        int rotateTicks{0};
    };

    // Start of a showing: the first frame runs one rain step at once.
    void reset(int64_t tickUs) {
        m_rainBankUs = tickUs;
        m_rotateBankUs = 0;
    }

    // One frame `elapsedUs` after the previous one, at rain tick `tickUs` and Auto-rotate tick `rotateUs`.
    Frame advance(int64_t elapsedUs, int64_t tickUs, int64_t rotateUs) {
        Frame f;
        if (tickUs <= 0 || rotateUs <= 0) return f;
        if (elapsedUs < 0 || elapsedUs > STALL_US) elapsedUs = tickUs;
        m_rainBankUs += elapsedUs;
        m_rotateBankUs += elapsedUs;
        while (m_rotateBankUs >= rotateUs) {
            m_rotateBankUs -= rotateUs;
            ++f.rotateTicks;
        }
        while (m_rainBankUs >= tickUs && f.rainSteps < MAX_STEPS_PER_FRAME) {
            m_rainBankUs -= tickUs;
            ++f.rainSteps;
        }
        if (m_rainBankUs >= tickUs) m_rainBankUs %= tickUs;  // still behind after the cap: drop, don't pile up
        return f;
    }

    int64_t rainBankUs() const { return m_rainBankUs; }

 private:
    int64_t m_rainBankUs{0};
    int64_t m_rotateBankUs{0};
};

}  // namespace matrixrain
