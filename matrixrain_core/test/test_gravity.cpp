// Copyright (c) 2026 madalone. Gravity mode (Auto-rotate) and the Rain layers' direction.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ports of the remote's gravityModeToggle, gravityModeLerp, gravityLerpConvergence, and, adapted from the item to
// the simulation and pipeline level (Kodi has no buttons, so "held direction" becomes a gravity vector set on the
// primary rain): gravityOff_comesBackToTheDirection, layers_syncCarriesThePrimarysTarget,
// layers_comeBackToTheDirectionOnRestore (remote v1.6.6, test_matrixrain.cpp).

#include "TestAccess.h"
#include "TestHarness.h"

#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"

#include <cmath>
#include <string>

using matrixrain::GlyphAtlas;
using matrixrain::LayerPipeline;
using matrixrain::RainSimulation;
using matrixrain::TestAccess;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

struct Single {
    GlyphAtlas     atlas;
    RainSimulation sim;
    explicit Single(const char* dir) {
        sim.setDensity(0.7f);
        sim.setTrailLength(25);
        sim.setDirection(dir);
        atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 16, sim.charset(), 0.88f);
        sim.initStreams(480.0f, 800.0f, atlas.view());
    }
};

// The primary rain and a Rain-layers pipeline built without a font (metrics and blank pixels), as main.cpp sets
// them up: atlas build (which syncs the layers once), then the layers' streams.
struct Layered {
    RainSimulation primary;
    LayerPipeline  pipe;
    explicit Layered(const char* dir, bool gravityFirst = false) {
        primary.setDensity(0.7f);
        primary.setTrailLength(25);
        if (gravityFirst) primary.setGravityMode(true);
        primary.setDirection(dir);
        pipe.setEnabled(true);
        matrixrain::AtlasInputs in;
        in.color = matrixrain::Color{0x00, 0xFF, 0x41};
        in.colorMode = "green";
        in.fontSize = 16;
        in.charset = "katakana";
        in.fadeRate = 0.88f;
        in.glyphSpacingPct = 85;
        matrixrain::BuildTimings t;
        pipe.build(in, t);
    }
    void sync() { pipe.syncLayerConfig(primary, 30); }
    void init() { pipe.initAllLayers(480.0f, 850.0f); }
    bool layersHeadFor(bool gravity, float dx, float dy) const {
        for (int i = 0; i < LayerPipeline::LAYER_COUNT; ++i) {
            const RainSimulation& ls = pipe.layerSim(i);
            if (ls.gravityMode() != gravity || !near(ls.dxF(), dx) || !near(ls.dyF(), dy)) return false;
        }
        return true;
    }
    bool layersOnDirection(const std::string& dir) const {
        for (int i = 0; i < LayerPipeline::LAYER_COUNT; ++i)
            if (pipe.layerSim(i).gravityMode() || pipe.layerSim(i).direction() != dir) return false;
        return true;
    }
    std::string headings() const {
        std::string out;
        for (int i = 0; i < LayerPipeline::LAYER_COUNT; ++i) {
            const RainSimulation& ls = pipe.layerSim(i);
            out += "[" + std::to_string(i) + " g" + std::to_string(ls.gravityMode()) + " '" + ls.direction() + "' " +
                   std::to_string(ls.dxF()) + "," + std::to_string(ls.dyF()) + "] ";
        }
        return out;
    }
};

}  // namespace

TEST_CASE(gravityModeToggle) {
    Single f("left");
    CHECK(!f.sim.gravityMode());
    CHECK(f.sim.direction() == "left");
    CHECK(f.sim.setGravityMode(true));
    CHECK(f.sim.gravityMode());
    f.sim.setGravityDirection(0.7f, 0.7f);
    CHECK_EQ(f.sim.dx(), 1);  // derived: 0.7 > 0.3 -> 1
    CHECK_EQ(f.sim.dy(), 1);
    CHECK(f.sim.setGravityMode(false));
    CHECK(!f.sim.gravityMode());
    CHECK(f.sim.direction() == "left");
    CHECK_EQ(f.sim.dx(), -1);
    CHECK_EQ(f.sim.dy(), 0);
}

TEST_CASE(gravityModeLerp) {
    Single f("down");
    f.sim.setGravityMode(true);
    f.sim.setGravityDirection(1.0f, 0.0f);  // pure right
    f.sim.initStreams(480.0f, 800.0f, f.atlas.view());
    for (int t = 0; t < 100; ++t) f.sim.advanceSimulation(f.atlas.view());
    for (const auto& s : f.sim.streams()) {
        if (!s.active) continue;
        CHECK(std::fabs(s.dxF - 1.0f) < 0.05f);
        CHECK(std::fabs(s.dyF) < 0.05f);
    }
}

TEST_CASE(gravityLerpConvergence) {
    Single f("down");
    f.sim.setGravityMode(true);
    f.sim.setGravityDirection(1.0f, 0.0f);
    for (int t = 0; t < 100; ++t) f.sim.advanceSimulation(f.atlas.view());
    for (const auto& s : f.sim.streams()) {
        if (!s.active) continue;
        CHECK(s.dxF > 0.8f);
        CHECK(std::fabs(s.dyF) < 0.2f);
    }
}

// Gravity mode switched off after turning: the rain is on its Direction again, its vector and every stream with
// it. "Auto-rotate first" is Kodi's order at Start() when Auto-rotate is on and the Direction is set afterwards:
// up to 1.0.0 the rain then came back to "down" whatever the Direction was.
TEST_CASE(gravityOff_comesBackToTheDirection) {
    struct Row { const char* dir; float wx; float wy; bool autoRotateFirst; };
    const Row rows[] = {{"left", -1, 0, false}, {"right", 1, 0, true}, {"down", 0, 1, true}, {"up-left", -1, -1, true}};
    for (const Row& r : rows) {
        GlyphAtlas atlas;
        RainSimulation sim;
        atlas.buildMetricsOnly(matrixrain::Color{0x00, 0xFF, 0x41}, "green", 16, "katakana", 0.88f);
        if (r.autoRotateFirst) sim.setGravityMode(true);
        sim.setDirection(r.dir);
        if (!r.autoRotateFirst) sim.setGravityMode(true);
        sim.initStreams(480.0f, 850.0f, atlas.view());
        sim.setGravityDirection(0.6f, -0.8f);  // the rotation somewhere else
        for (int t = 0; t < 20; ++t) sim.advanceSimulation(atlas.view());
        sim.setGravityMode(false);

        int astray = 0;
        for (const auto& s : sim.streams())
            if (!near(s.dxF, r.wx) || !near(s.dyF, r.wy)) ++astray;
        CHECK_MSG(!sim.gravityMode() && sim.direction() == r.dir && near(sim.dxF(), r.wx) && near(sim.dyF(), r.wy) &&
                      sim.dx() == static_cast<int>(r.wx) && sim.dy() == static_cast<int>(r.wy) && astray == 0,
                  std::string(r.dir) + (r.autoRotateFirst ? " auto-rotate first" : " direction first") + ": '" +
                      sim.direction() + "' " + std::to_string(sim.dxF()) + "," + std::to_string(sim.dyF()) + ", " +
                      std::to_string(astray) + " streams astray");
    }
}

// Every sync the layers take the vector the primary rain heads for, whoever set it.
TEST_CASE(layers_syncCarriesThePrimarysTarget) {
    Layered f("down");
    f.primary.setGravityMode(true);
    f.sync();
    f.init();
    const float targets[][2] = {{1.0f, 0.0f}, {0.0f, -1.0f}, {-0.6f, 0.8f}, {0.0f, 1.0f}};
    for (const auto& t : targets) {
        f.primary.setGravityDirection(t[0], t[1]);
        f.sync();
        f.pipe.advanceTick();
        CHECK_MSG(f.layersHeadFor(true, t[0], t[1]), std::to_string(t[0]) + "," + std::to_string(t[1]) + ": " +
                                                         f.headings());
    }
}

// The layers come back to the primary rain's Direction when gravity mode ends, also when they entered gravity mode
// before their first sync (each would otherwise come back to "down", the direction it had saved itself).
TEST_CASE(layers_comeBackToTheDirectionOnRestore) {
    struct Row { const char* dir; bool gravityBeforeFirstSync; };
    const Row rows[] = {{"left", true}, {"left", false}, {"up-right", true}, {"down", true}};
    for (const Row& r : rows) {
        Layered f(r.dir);
        if (r.gravityBeforeFirstSync) {
            f.pipe.applyGravityOn();  // the layers enter gravity mode before any sync of this showing
        } else {
            f.sync();
        }
        f.primary.setGravityMode(true);
        f.primary.setGravityDirection(0.0f, -1.0f);  // held "up"
        f.sync();
        f.init();
        for (int t = 0; t < 10; ++t) {
            f.sync();
            f.pipe.advanceTick();
        }
        const bool held = f.layersHeadFor(true, 0.0f, -1.0f);
        f.primary.setGravityMode(false);
        f.sync();
        CHECK_MSG(held && f.primary.direction() == r.dir && f.layersOnDirection(r.dir),
                  std::string(r.dir) + (r.gravityBeforeFirstSync ? " early" : " late") + ": held " +
                      std::to_string(held) + "; " + f.headings());
    }
}

// Kodi's Start() order with Auto-rotate on: gravity mode on, then the Direction, then the atlas build syncs the
// layers. The layers' saved direction is the primary's Direction, so leaving gravity mode lands them on it.
TEST_CASE(layers_kodiStartOrderWithAutoRotate) {
    Layered f("left", /*gravityFirst=*/true);
    f.sync();
    f.init();
    f.primary.setGravityDirection(0.0f, 1.0f);
    f.sync();
    CHECK(f.layersHeadFor(true, 0.0f, 1.0f));
    f.primary.setGravityMode(false);
    f.sync();
    CHECK_MSG(f.primary.direction() == "left" && f.layersOnDirection("left"), f.headings());
}
