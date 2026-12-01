// Copyright (c) 2026 madalone. depthColor implementation.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Verbatim port of layerpipeline.cpp:23-57 from QColor → matrixrain::Color.
// QColor::redF()/greenF()/blueF() return [0,1] floats from 0-255 channels;
// matrixrain::Color stores 0-255 directly so we divide here. Output bytes are
// byte-identical to the legacy implementation by construction.

#include "matrixrain/Vertex.h"

#include <algorithm>
#include <cstdint>

namespace matrixrain {

namespace {
constexpr float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
constexpr int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
}  // namespace

uint32_t depthColor(float depthFactor, const Color& baseColor, int depthIntensity) {
    float t = clampf((depthFactor - 1.0f) / 0.4f, -1.0f, 1.0f);  // [-1, +1]
    float intNorm = (clampi(depthIntensity, 10, 100) - 10) / 90.0f;

    float br = baseColor.r / 255.0f;
    float bg = baseColor.g / 255.0f;
    float bb = baseColor.b / 255.0f;

    constexpr float farR = 0.0f,  farG = 0.55f, farB = 0.65f;   // teal
    constexpr float nearR = 0.5f, nearG = 1.0f,  nearB = 0.0f;  // chartreuse

    float r, g, b;
    if (t < 0.0f) {
        float lerp = -t * intNorm;
        float dim = 1.0f - (-t) * (0.30f + 0.25f * intNorm);
        r = (br + (farR - br) * lerp) * dim;
        g = (bg + (farG - bg) * lerp) * dim;
        b = (bb + (farB - bb) * lerp) * dim;
    } else {
        float lerp = t * intNorm;
        float boost = 1.0f + t * 0.08f * intNorm;
        r = (br + (nearR - br) * lerp) * boost;
        g = (bg + (nearG - bg) * lerp) * boost;
        b = (bb + (nearB - bb) * lerp) * boost;
    }

    r = clampf(r, 0.0f, 1.0f);
    g = clampf(g, 0.0f, 1.0f);
    b = clampf(b, 0.0f, 1.0f);

    auto cr = static_cast<uint8_t>(r * 255.0f + 0.5f);
    auto cg = static_cast<uint8_t>(g * 255.0f + 0.5f);
    auto cb = static_cast<uint8_t>(b * 255.0f + 0.5f);
    return (uint32_t(cr) << 24) | (uint32_t(cg) << 16) | (uint32_t(cb) << 8) | 0xFFu;
}

}  // namespace matrixrain
