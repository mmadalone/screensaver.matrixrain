// Copyright (c) 2026 madalone. Auto-rotation direction mapper — implementation.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/GravityDirection.h"

#include <cmath>

namespace matrixrain {

namespace {
constexpr float kTwoPi = 2.0f * 3.14159265f;  // legacy literal preserved (UCR3 used 3.14159265f)
}

void GravityDirection::startAutoRotation() {
    if (m_autoRotating) return;
    m_autoRotating = true;
    if (m_onActiveChanged) m_onActiveChanged(true);
}

void GravityDirection::stopAutoRotation() {
    if (!m_autoRotating) return;
    m_autoRotating = false;
    if (m_onActiveChanged) m_onActiveChanged(false);
}

void GravityDirection::tick() {
    if (!m_autoRotating) return;
    m_autoAngle = std::fmod(m_autoAngle + m_autoRotateSpeed, kTwoPi);
    m_dxF = std::sin(m_autoAngle);
    m_dyF = std::cos(m_autoAngle);
}

}  // namespace matrixrain
