// Copyright (c) 2026 madalone. matrixrain_core smoke binary (no GoogleTest dep).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// End-to-end runner that proves the carved-out engine boots clean: build a
// minimal AtlasView, init streams, advance N ticks, exercise tap effects,
// flip gravity. Exits non-zero on any internal inconsistency.
//
// This is the Phase-1 proof point on madteevee where libgtest-dev may not be
// installed. The full-fidelity GoogleTest port (Phase 1 task #10) will land
// alongside libgtest-dev in a follow-up.

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/Charsets.h"
#include "matrixrain/GlitchEngine.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/GravityDirection.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/MessageEngine.h"
#include "matrixrain/RainSimulation.h"
#include "matrixrain/SingleLayerRenderer.h"
#include "matrixrain/Types.h"
#include "matrixrain/Vertex.h"

#include <string>

namespace {

constexpr int kCheckpointTicks = 60;  // ~3 s of simulated time at 50 ms/tick

// Build a minimal AtlasView backed by stack-allocated buffers. 8 glyphs ×
// 16 brightness × 1 color variant = 128 UV cells. Just enough to exercise
// the renderer's bounds checks without dragging in glyphatlas.
struct MockAtlas {
    static constexpr int kGlyphCount       = 8;
    static constexpr int kBrightnessLevels = 16;
    static constexpr int kColorVariants    = 1;

    std::vector<int>                  brightnessMap;
    std::vector<matrixrain::UVRect>   glyphUVs;

    MockAtlas() {
        // Brightness map: linear ramp 0..bright-1 over a few entries, then
        // clamped to max. Mirrors the legacy GlyphAtlas precomputed table.
        brightnessMap.assign(128, kBrightnessLevels - 1);
        for (int i = 0; i < kBrightnessLevels && i < static_cast<int>(brightnessMap.size()); ++i)
            brightnessMap[i] = i;

        glyphUVs.resize(kGlyphCount * kBrightnessLevels * kColorVariants);
        for (std::size_t i = 0; i < glyphUVs.size(); ++i)
            glyphUVs[i] = matrixrain::UVRect{0.0f, 0.0f, 0.125f, 0.125f};
    }

    matrixrain::AtlasView view() const {
        matrixrain::AtlasView v{};
        v.glyphW = 16;
        v.glyphH = 16;
        v.charStepW = 14;
        v.charStepH = 14;
        v.messageStepW = 9;
        v.glyphCount = kGlyphCount;
        v.brightnessLevels = kBrightnessLevels;
        v.colorVariants = kColorVariants;
        v.hasDepthVariants = false;
        v.depthVariantBase = 0;
        v.messageGlyphOffset = 0;
        v.atlasW = 128;
        v.atlasH = 128;
        v.brightnessMap = brightnessMap.data();
        v.brightnessMapSize = static_cast<int>(brightnessMap.size());
        v.glyphUVs = glyphUVs.data();
        v.glyphUVsSize = static_cast<int>(glyphUVs.size());
        return v;
    }
};

#define CHECK(cond, msg)                                                       \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "[FAIL] %s:%d  %s\n", __FILE__, __LINE__, msg); \
            std::exit(1);                                                       \
        }                                                                       \
    } while (0)

}  // namespace

int main() {
    std::printf("matrixrain_core smoke: starting\n");

    // ── 1. Charset / palette plumbing ──────────────────────────────────────
    CHECK(matrixrain::CHARS_ASCII.size() == 36, "ASCII charset size");
    CHECK(matrixrain::CHARS_BINARY == U"01", "binary charset value");
    CHECK(matrixrain::charsetString("ascii") == matrixrain::CHARS_ASCII,
          "ascii dispatch");
    CHECK(matrixrain::charsetString("unknown") == matrixrain::CHARS_KATAKANA,
          "fallback dispatch");

    auto green = matrixrain::resolveColor("green", matrixrain::Color{0, 0, 0});
    CHECK(green.r == 0x00 && green.g == 0xFF && green.b == 0x41, "green preset");
    auto rainbow = matrixrain::resolveColor("rainbow", matrixrain::Color{0, 0, 0});
    CHECK(rainbow.r == 0xFF && rainbow.g == 0xFF && rainbow.b == 0xFF, "rainbow → white");

    auto utf32 = matrixrain::utf8ToU32("HELLO");
    CHECK(utf32 == U"HELLO", "utf8→32 ASCII");
    auto utf32cjk = matrixrain::utf8ToU32(u8"アイウ");
    CHECK(utf32cjk.size() == 3, "utf8→32 CJK length");

    // ── 2. GravityDirection + tick callback ────────────────────────────────
    matrixrain::GravityDirection gravity;
    int activeChanges = 0;
    bool lastActive = false;
    gravity.setOnActiveChanged([&](bool a) { ++activeChanges; lastActive = a; });
    gravity.setAutoRotateSpeed(0.05f);
    CHECK(!gravity.isAutoRotating(), "gravity init !active");
    gravity.startAutoRotation();
    CHECK(gravity.isAutoRotating() && lastActive, "gravity active flips");
    CHECK(activeChanges == 1, "callback fired once");
    for (int i = 0; i < 10; ++i) gravity.tick();
    CHECK(gravity.dxF() != 0.0f || gravity.dyF() != 1.0f, "gravity advanced");
    gravity.stopAutoRotation();
    CHECK(!gravity.isAutoRotating() && !lastActive, "gravity stops");
    CHECK(activeChanges == 2, "callback fired on stop");

    // ── 3. RainSimulation init + advance ───────────────────────────────────
    MockAtlas atlas;
    auto av = atlas.view();
    matrixrain::RainSimulation sim;
    CHECK(sim.gridCols() == 0 && sim.gridRows() == 0, "uninit grid");
    sim.initStreams(480.0f, 850.0f, av);  // UCR3 portrait dims
    CHECK(sim.gridCols() > 0 && sim.gridRows() > 0, "init populates grid");
    CHECK(!sim.streams().empty(), "streams allocated");
    CHECK(sim.charGrid().size()
          == static_cast<std::size_t>(sim.gridCols()) * static_cast<std::size_t>(sim.gridRows()),
          "charGrid size matches grid");

    for (int i = 0; i < kCheckpointTicks; ++i) {
        sim.advanceSimulation(av);
    }

    // ── 4. Tap effects ─────────────────────────────────────────────────────
    sim.tapBurst(5, 5, 1);
    sim.tapSquareBurst(10, 10, 1);
    sim.tapRipple(15, 15, 1);
    sim.tapWipe(8, 0, 1);
    sim.tapFlash(5, 5, 3);
    sim.tapScramble(3, 3, 4, av.glyphCount);
    sim.tapSpawn(0, 0, 1);
    for (int i = 0; i < 10; ++i) sim.advanceSimulation(av);

    // ── 5. Direction + gravity transitions ────────────────────────────────
    CHECK(sim.setDirection("up"), "direction change accepted");
    CHECK(sim.direction() == "up", "direction reflected");
    CHECK(!sim.setDirection("up"), "no-change idempotent");
    CHECK(!sim.setDirection("invalid"), "invalid rejected");

    CHECK(sim.setGravityMode(true), "gravity on");
    CHECK(sim.setGravityDirection(0.7f, 0.7f), "gravity dir set");
    for (int i = 0; i < 5; ++i) sim.advanceSimulation(av);
    CHECK(sim.setGravityMode(false), "gravity off restores saved direction");
    CHECK(sim.direction() == "up", "saved direction restored");

    // ── 6. Setting clamps ──────────────────────────────────────────────────
    sim.setSpeed(0.0f);   // should clamp to SPEED_MIN (0.1)
    CHECK(sim.speed() >= 0.1f, "speed clamped to SPEED_MIN");
    sim.setTrailLength(9999);
    CHECK(sim.trailLength() == 180, "trailLength clamped to MAX_TRAIL_HISTORY");

    // ── 7. Message + subliminal pipeline ───────────────────────────────────
    CHECK(sim.setMessages(U"HELLO,WAKE UP, NEO"), "messages set");
    sim.setMessagesEnabled(true);
    sim.setSubliminal(true);
    sim.setMessageInterval(1);  // every second so something fires within smoke
    for (int i = 0; i < 25; ++i) sim.advanceSimulation(av);
    // We only check it didn't blow up; rendering parity comes later.

    // ── 8. SingleLayerRenderer counts + render ────────────────────────────
    matrixrain::SingleLayerRenderer renderer;
    std::vector<uint8_t>  cellDrawn;
    std::vector<int>      sortOrderScratch;
    std::vector<uint32_t> streamColorScratch;

    int needed = renderer.countVisibleQuads(sim, av, cellDrawn, sortOrderScratch, /*glowFade=*/50);
    CHECK(needed >= 0, "quad count non-negative");

    std::vector<matrixrain::MatrixRainVertex> verts(matrixrain::MAX_EMIT_VERTICES);
    std::vector<uint16_t>                     ixBuf(matrixrain::MAX_EMIT_VERTICES * 6);
    int vi = 0, ii = 0;
    renderer.renderAll(verts.data(), ixBuf.data(), vi, ii,
                       sim, av, cellDrawn, sortOrderScratch, streamColorScratch,
                       480.0f, 850.0f,
                       /*baseVertexColor=*/0xFFFFFFFF,
                       /*glowFade=*/50,
                       /*depthGlow=*/false, /*depthGlowMin=*/40,
                       matrixrain::Color{0x00, 0xFF, 0x41},
                       std::string_view{"green"});
    CHECK(vi >= 0, "vi non-negative after render");
    CHECK(ii == (vi / 4) * 6, "indices match emitted quads");

    // ── 9. Vertex helpers ─────────────────────────────────────────────────
    auto packed = matrixrain::packColor(matrixrain::Color{0x12, 0x34, 0x56});
    CHECK((packed >> 24) == 0x12u, "pack R");
    CHECK(((packed >> 16) & 0xFFu) == 0x34u, "pack G");
    CHECK(((packed >> 8) & 0xFFu) == 0x56u, "pack B");
    CHECK((packed & 0xFFu) == 0xFFu, "pack alpha forced 0xFF");

    auto deepFar = matrixrain::depthColor(0.6f, matrixrain::Color{0x00, 0xFF, 0x41}, 100);
    auto deepNear = matrixrain::depthColor(1.4f, matrixrain::Color{0x00, 0xFF, 0x41}, 100);
    CHECK(deepFar != deepNear, "depthColor lerp produces distinct values");

    // ── 10. AtlasBuilder + GlyphAtlas (Phase 2) ───────────────────────────
    {
        using namespace matrixrain;

        AtlasInputs inA;
        inA.color = Color{0x00, 0xFF, 0x41};
        inA.colorMode = "green";
        inA.fontSize = 16;
        inA.charset = "katakana";
        inA.fadeRate = 0.88f;

        AtlasInputs inB = inA;
        inB.colorMode = "rainbow";

        const std::string keyA1 = AtlasBuilder::cacheKey(inA);
        const std::string keyA2 = AtlasBuilder::cacheKey(inA);
        const std::string keyB  = AtlasBuilder::cacheKey(inB);
        CHECK(keyA1.size() == 16, "cacheKey is 16 chars");
        CHECK(keyA1 == keyA2,     "cacheKey deterministic across calls");
        CHECK(keyA1 != keyB,      "cacheKey distinguishes inputs");
        for (char c : keyA1) {
            CHECK((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'),
                  "cacheKey is lowercase hex");
        }

        // No font loaded -- build() proceeds with face=nullptr (no raster), atlas
        // metadata + UV table are still computed correctly. Sufficient for cache
        // semantics test; pixel parity needs the font path (next session).
        GlyphAtlas realAtlas;
        AtlasBuildResult r1 = AtlasBuilder::buildSingle(realAtlas, inA);
        CHECK(!r1.cacheHit,         "first build is cache miss");
        CHECK(realAtlas.isBuilt(),  "atlas reports built after first call");
        AtlasBuildResult r2 = AtlasBuilder::buildSingle(realAtlas, inA);
        CHECK(r2.cacheHit,          "in-memory cache hits on repeat");
        CHECK(r2.rasterMs == 0,     "cache hit skips raster");

        AtlasView avAtlas = realAtlas.view();
        CHECK(avAtlas.glyphCount > 0,           "atlas view has glyphs");
        CHECK(avAtlas.brightnessLevels == 16,   "single-color mode uses 16 brightness levels");
        CHECK(avAtlas.colorVariants == 1,       "single-color mode uses 1 color variant");
        CHECK(avAtlas.messageGlyphOffset > 0,   "katakana atlas appends message charset");
    }

    // ── 11. LayerPipeline (Phase 2 multi-layer) ───────────────────────────
    {
        using namespace matrixrain;

        LayerPipeline pipe;
        CHECK(!pipe.enabled(),       "LayerPipeline disabled by default");
        CHECK(!pipe.needsRebuild(),  "LayerPipeline doesn't need rebuild initially");
        pipe.setEnabled(true);
        CHECK(pipe.enabled(),        "setEnabled(true) flips flag");
        CHECK(pipe.needsRebuild(),   "setEnabled(true) marks rebuild");
        CHECK(!pipe.atlasReady(),    "atlas not ready before build");

        AtlasInputs inputs;
        inputs.color    = Color{0x00, 0xFF, 0x41};
        inputs.colorMode = "green";
        inputs.fontSize = 16;
        inputs.charset  = "katakana";
        inputs.fadeRate = 0.88f;

        BuildTimings t;
        pipe.build(inputs, t);  // no font loaded -- builds empty atlases
        CHECK(t.totalMs >= 0,    "build emits non-negative timings");
    }

    std::printf("matrixrain_core smoke: %d ticks, %d quads emitted, %d active streams\n",
                kCheckpointTicks + 10 + 5 + 25, vi / 4,
                static_cast<int>(sim.streams().size()));
    std::printf("matrixrain_core smoke: PASS\n");
    return 0;
}
