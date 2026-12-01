// Copyright (c) 2026 madalone. Auto-rotation direction mapper for Matrix rain.
// Pure C++ — no QObject, no QTimer. Caller drives tick() at the desired cadence.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

namespace matrixrain {

// Smoothly rotates the rain direction around a full circle by accumulating an
// angle increment per tick(). Caller polls dxF()/dyF() after each tick().
//
// Original UCR3 GravityDirection drove itself with QTimer at AUTO_ROTATE_MS=50.
// The wrapper layer (UCR3 Qt: matrixrain.cpp; Kodi: render thread) now owns the
// timer and calls tick() at the same 50 ms cadence to preserve behavior 1:1.
//
// startAutoRotation() / stopAutoRotation() flip the m_autoRotating flag and
// invoke onActiveChanged() so the wrapper can start/stop its timer in lockstep.
class GravityDirection {
 public:
    GravityDirection() = default;

    float dxF() const { return m_dxF; }
    float dyF() const { return m_dyF; }

    // Toggle the auto-rotating flag. Idempotent. Fires onActiveChanged callback
    // (if set) when the flag actually changes — wrappers use this to start/stop
    // their per-platform timer.
    void startAutoRotation();
    void stopAutoRotation();
    bool isAutoRotating() const { return m_autoRotating; }

    // Set rotation speed in radians per tick (higher = faster rotation).
    void setAutoRotateSpeed(float radiansPerTick) { m_autoRotateSpeed = radiansPerTick; }
    float autoRotateSpeed() const { return m_autoRotateSpeed; }

    float autoAngle() const { return m_autoAngle; }

    // Advance auto-rotation by one tick. No-op if !isAutoRotating(). Updates
    // (m_dxF, m_dyF) to the unit vector at the new angle.
    void tick();

    // Backwards-compat alias for legacy call sites + tests. Forwards to tick().
    void tickAutoRotation() { tick(); }

    // Wrapper-side timer hook. Called whenever the active flag flips so the
    // wrapper can start/stop its 50 ms QTimer (UCR3) or render-thread schedule
    // (Kodi). Callback is NOT invoked during construction; only on toggle.
    void setOnActiveChanged(std::function<void(bool)> cb) {
        m_onActiveChanged = std::move(cb);
    }

 private:
    float m_dxF{0.0f};
    float m_dyF{1.0f};

    float m_autoAngle{0.0f};
    float m_autoRotateSpeed{0.03f};
    bool  m_autoRotating{false};

    std::function<void(bool)> m_onActiveChanged;

 public:
    // Caller-tunable for wrapper layer: legacy UCR3 polled at AUTO_ROTATE_MS=50.
    // Exposed here so platform code references one source of truth.
    static constexpr int AUTO_ROTATE_MS = 50;
};

}  // namespace matrixrain
