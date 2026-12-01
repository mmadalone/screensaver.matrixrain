// Copyright (c) 2026 madalone. Vertex format + render primitives for Matrix rain.
// Pure C++ — no Qt. Shared by single-layer and multi-layer render paths.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lifted from layerpipeline.h (UCR3) so Phase 1 engine code can be Qt-free.
// LayerPipeline (Phase 2) will #include this header instead of defining the
// vertex format inline.

#pragma once

#include <cstdint>

#include "Types.h"

namespace matrixrain {

// Custom vertex format: position + texcoord + RGBA color.
// 20 bytes per vertex. The 4-byte RGBA is normalized by GL from 0-255 to 0.0-1.0
// automatically. Default white (0xFF) = texture * 1.0 = unchanged.
struct MatrixRainVertex {
    float x, y;
    float tx, ty;
    uint8_t r, g, b, a;

    void set(float px, float py, float u, float v,
             uint8_t cr = 0xFF, uint8_t cg = 0xFF, uint8_t cb = 0xFF, uint8_t ca = 0xFF) {
        x = px; y = py; tx = u; ty = v; r = cr; g = cg; b = cb; a = ca;
    }
};

// uint16 index limit: 16383 quads × 4 vertices = 65532 < 65535.
// Enforced in emitQuad AND in RainSimulation::initStreams (MAX_QUADS grid cap).
inline constexpr int MAX_EMIT_VERTICES = 16383 * 4;

// Pack a Color into uint32_t RGBA (R<<24 | G<<16 | B<<8 | A) for vertex color.
// The legacy UCR3 packColor(QColor) discards alpha and forces 0xFF; preserved here
// for byte-identical output.
inline constexpr uint32_t packColor(const Color& c) {
    return (uint32_t(c.r) << 24) | (uint32_t(c.g) << 16) | (uint32_t(c.b) << 8) | 0xFFu;
}

// Emit one textured+colored quad (2 triangles, 4 vertices, 6 indices).
// color is packed RGBA: R<<24 | G<<16 | B<<8 | A. Default 0xFFFFFFFF (white) = unchanged.
inline void emitQuad(MatrixRainVertex* verts, uint16_t* ixBuf,
                     int& vi, int& ii,
                     float x, float y, float w, float h,
                     float u0, float v0, float u1, float v1,
                     uint32_t color = 0xFFFFFFFFu) {
    if (vi + 4 > MAX_EMIT_VERTICES) return;  // uint16 overflow guard
    uint8_t cr = static_cast<uint8_t>((color >> 24) & 0xFFu);
    uint8_t cg = static_cast<uint8_t>((color >> 16) & 0xFFu);
    uint8_t cb = static_cast<uint8_t>((color >>  8) & 0xFFu);
    uint8_t ca = static_cast<uint8_t>( color        & 0xFFu);
    verts[vi+0].set(x,   y,   u0, v0, cr, cg, cb, ca);
    verts[vi+1].set(x+w, y,   u1, v0, cr, cg, cb, ca);
    verts[vi+2].set(x+w, y+h, u1, v1, cr, cg, cb, ca);
    verts[vi+3].set(x,   y+h, u0, v1, cr, cg, cb, ca);
    uint16_t base = static_cast<uint16_t>(vi);
    ixBuf[ii++] = base; ixBuf[ii++] = static_cast<uint16_t>(base + 1); ixBuf[ii++] = static_cast<uint16_t>(base + 2);
    ixBuf[ii++] = base; ixBuf[ii++] = static_cast<uint16_t>(base + 2); ixBuf[ii++] = static_cast<uint16_t>(base + 3);
    vi += 4;
}

// Depth priority: far=1, normal=2, near=3. Higher priority overwrites lower.
inline constexpr uint8_t depthPriority(float depthFactor) {
    if (depthFactor < 0.93f) return 1;
    if (depthFactor > 1.07f) return 3;
    return 2;
}

// Compute continuous depth tint from depthFactor (0.6=far to 1.4=near).
// Returns packed RGBA. Lerp toward target colors: far→dim teal, near→bright chartreuse.
// Definition lives in Vertex.cpp (kept out-of-line because of the lerp math).
uint32_t depthColor(float depthFactor, const Color& baseColor, int depthIntensity);

}  // namespace matrixrain
