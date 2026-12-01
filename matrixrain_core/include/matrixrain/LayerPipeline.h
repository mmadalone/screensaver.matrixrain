// Copyright (c) 2026 madalone. Multi-layer rain pipeline (3 depth planes: far, mid, near).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/matrixrain/layerpipeline.{h,cpp}. Translates Qt
// types to matrixrain core types (Color / std::string / std::vector / float /
// int64_t / uint8/16/32). Compose pass is a manual BGRA-row memcpy (replaces
// QPainter::drawImage) but produces byte-identical output (both QImage::Format_
// ARGB32_Premultiplied on LE and matrixrain::Image use BGRA byte order).

#pragma once

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/LayerOcclusion.h"
#include "matrixrain/RainSimulation.h"
#include "matrixrain/Types.h"
#include "matrixrain/Vertex.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace matrixrain {

// Per-layer scaling constants. Values mirror UCR3 layerpipeline.h:28-36 verbatim.
constexpr float LAYER_FAR_FONT_SCALE      = 0.65f;
constexpr float LAYER_NEAR_FONT_SCALE     = 1.35f;
constexpr float LAYER_FAR_SPEED_SCALE     = 0.5f;
constexpr float LAYER_NEAR_SPEED_SCALE    = 1.5f;
constexpr float LAYER_FAR_DENSITY_SCALE   = 0.35f;
constexpr float LAYER_NEAR_DENSITY_SCALE  = 0.25f;
constexpr int   LAYER_FAR_TRAIL_PCT       = 50;
constexpr int   LAYER_NEAR_TRAIL_PCT      = 120;
constexpr float LAYER_FAR_BRIGHTNESS      = 0.30f;

// Phase-timing instrumentation output from LayerPipeline::build(). qint64 -> int64_t.
struct BuildTimings {
    int64_t cacheKeyMs{0};
    int64_t layerBuildMs[3]{0, 0, 0};
    int64_t syncMs{0};
    int64_t totalMs{0};
    bool    cacheHit{false};             // the pipeline already held these atlases (nothing was built)
    bool    layerCacheHit[3]{false, false, false};  // per layer: AtlasBuilder memory or disk cache hit
};

class LayerPipeline {
 public:
    static constexpr int LAYER_COUNT = 3;

    LayerPipeline();
    ~LayerPipeline();

    // Owns 3 GlyphAtlas instances (each PIMPL FreeType) -- non-copyable, movable.
    LayerPipeline(const LayerPipeline&)            = delete;
    LayerPipeline& operator=(const LayerPipeline&) = delete;
    LayerPipeline(LayerPipeline&&) noexcept;
    LayerPipeline& operator=(LayerPipeline&&) noexcept;

    // ----- Configuration (main thread) -----
    bool enabled() const { return m_enabled; }
    void setEnabled(bool v) {
        if (m_enabled == v) return;
        m_enabled = v;
        m_needsRebuild = true;
    }
    bool needsRebuild() const { return m_needsRebuild; }
    void clearNeedsRebuild()  { m_needsRebuild = false; }

    // Load a TTF/OTF font face into all 3 layer atlases under `alias`. Mirrors
    // GlyphAtlas::loadFont; required before build() so each layer can rasterize.
    bool loadFont(std::string_view alias, std::string_view fontPath);

    // ----- Atlas / build (main thread) -----
    // Build 3 layer atlases (with per-layer scaled fontSizes). Each layer keeps its own image and UV space and goes
    // to the GPU as its own texture: stacked into one (up to 1.1.0) they exceeded GL_MAX_TEXTURE_SIZE in the multi-hue
    // modes (neon at font 28: 4092 x 10848 on a 4096 GPU) and nothing was drawn. Per-layer caching is delegated to AtlasBuilder::buildSingle (which handles
    // both in-memory and on-disk .atlas binary cache when cacheDir is non-empty).
    // Writes phase timings into timingsOut. Caller invokes syncLayerConfig()
    // afterwards to forward the primary sim's runtime config to the 3 layer sims.
    void build(const AtlasInputs& inputs, BuildTimings& timingsOut,
               std::string_view cacheDir = {});

    // Forward primary sim config to all 3 layer sims with per-layer scaling.
    // Per-tick after build (and on settings changes); cheap -- setters guard on
    // value change.
    void syncLayerConfig(const RainSimulation& primarySim, int autoRotateBend);

    // Advance all 3 layer simulations by one tick (caller-driven cadence).
    void advanceTick();

    // ----- Setter fan-out helpers (main thread) -----
    void applyDirection(std::string_view dir);
    // Gravity mode on for every layer; off only together with the direction the layers come back to, the primary
    // rain's (RainSimulation::leaveGravityModeFor). Remote v1.6.6: before, each layer came back to a direction it
    // had saved itself, "down" when it had entered gravity mode before its first sync.
    void applyGravityOn();
    void applyGravityOff(std::string_view direction);
    void applyGravityDirection(float dx, float dy);
    void applyGravityLerpRate(float rate);
    void applySpawnSuppress(bool v);
    void applyDrainSpeedMultiplier(float v);
    void applyDrainMode(int v);
    void applyClearSubliminalCells();
    void applyResetAfterScreenOff();

    // ----- Render (called at GPU sync point; main thread blocked) -----
    void initAllLayers(float width, float height);

    // Counts trail + residual + glitch + message + overlay quads across 3 layers.
    // Resets per-layer cellDrawn arrays as a side effect (renderAll relies on it), and builds the occluder masks
    // renderAll reads (remote 641f5c6): call it, then renderAll, for every frame. sortScratch: a caller-owned
    // scratch buffer, so the count does not allocate per frame.
    int countVisibleQuads(int glowFade, std::vector<int>& sortScratch);

    // Characters drawn and hidden behind a nearer layer, per layer (far, mid, near), in the last renderAll:
    // trails and the mid residual glow. For the add-on's log.
    struct OcclusionStats {
        int drawn[3]{0, 0, 0};
        int hidden[3]{0, 0, 0};
    };
    const OcclusionStats& lastFrameOcclusion() const noexcept { return m_frameStats; }
    // The theta of the occlusion (OCCLUDER_MIN_TRAIL_BRIGHTNESS by default); a value above 1 switches hiding off.
    // Takes effect at the next initAllLayers.
    void setOccluderMinBrightness(float theta) { m_occluderMinBrightness = theta; }
    const LayerOcclusion& occlusion() const noexcept { return m_occlusion; }

    // Render all 3 layers in painter's order (far -> mid -> near). Mid-layer-
    // exclusive: residual glow cells + glitch trails + message flash + message
    // overlay. sortOrderScratch / streamColorScratch are caller-owned per-frame
    // scratch buffers shared with the single-layer render path.
    void renderAll(MatrixRainVertex* verts, uint16_t* ixBuf,
                   int& vi, int& ii,
                   float width, float height,
                   uint32_t baseVertexColor,
                   std::vector<int>& sortOrderScratch,
                   std::vector<uint32_t>& streamColorScratch,
                   int glowFade,
                   Color primaryColor,
                   std::string_view colorMode);

    // ----- Accessors -----
    // Mid (layer index 1) is interactive -- routed glitch/chaos/tap from caller.
    RainSimulation&   midSim()             { return m_layers[1].sim; }
    // Read-only view of one layer's simulation, 0 = far .. LAYER_COUNT - 1 = near (remote v1.6.6)
    const RainSimulation& layerSim(int layer) const { return m_layers[layer].sim; }
    const GlyphAtlas& midAtlas() const     { return m_layers[1].atlas; }

    // One layer's atlas image (0 = far .. LAYER_COUNT - 1 = near), for its own GPU texture. Each one is within the
    // GPU limit the atlas was built for (AtlasInputs::maxTextureSize).
    const Image& layerImage(int layer) const noexcept { return m_layers[layer].atlas.image(); }

    // The index ranges of the last renderAll, in draw order, each drawn with its layer's texture: far trails, mid
    // trails and glow, near trails, mid overlays (glitch trails, messages, pulses). Empty ranges are left out; the
    // ranges cover every emitted index once.
    struct DrawRange {
        int layer;
        int firstIndex;
        int indexCount;
    };
    const std::vector<DrawRange>& lastFrameRanges() const noexcept { return m_frameRanges; }

    // Mid layer atlas built (gates initAllLayers + the addon's renderable check).
    bool atlasReady() const { return m_layers[1].atlas.glyphW() > 0; }

    const BuildTimings& timings() const { return m_lastTimings; }

 private:
    struct RainLayer {
        RainSimulation sim;
        GlyphAtlas     atlas;
        std::vector<uint8_t> cellDrawn;  // per-cell depth priority (0=undrawn, 1/2/3=far/mid/near)
        float fontScale{1.0f};
        float speedScale{1.0f};
        float densityScale{1.0f};
        int   trailPct{100};
        float brightnessMul{1.0f};
        bool  isInteractive{false};
    };

    void renderLayerStreamTrails(int layerIdx, MatrixRainVertex* verts, uint16_t* ixBuf,
                                 int& vi, int& ii,
                                 float width, float height,
                                 std::vector<int>& sortOrderScratch,
                                 std::vector<uint32_t>& streamColorScratch,
                                 Color primaryColor,
                                 std::string_view colorMode);
    void renderLayerResidualCells(int layerIdx, MatrixRainVertex* verts, uint16_t* ixBuf,
                                  int& vi, int& ii,
                                  float width, float height,
                                  uint32_t baseVertexColor,
                                  int glowFade);
    void renderMidInteractiveOverlays(MatrixRainVertex* verts, uint16_t* ixBuf,
                                      int& vi, int& ii,
                                      float width, float height,
                                      uint32_t baseVertexColor);

    // Occlusion (remote 641f5c6): the layers' grid and atlas facts, configure from them, and reconfigure only when
    // they changed.
    LayerOcclusion::Facts occlusionFacts() const;
    void configureOcclusion(float width, float height);
    void ensureOcclusion(float width, float height);

    RainLayer    m_layers[LAYER_COUNT];
    std::vector<DrawRange> m_frameRanges;
    bool         m_enabled{false};
    bool         m_needsRebuild{false};
    BuildTimings m_lastTimings;

    // Instance-scoped cache key. The disk cache (per-layer .atlas files) provides
    // cross-instance persistence; this gates redundant build() calls within the
    // same instance lifetime.
    std::string  m_lastCacheKey;

    LayerOcclusion m_occlusion;
    float          m_occluderMinBrightness{OCCLUDER_MIN_TRAIL_BRIGHTNESS};
    OcclusionStats m_frameStats;

    friend struct TestAccess;  // test-only access (test/TestAccess.h); no effect on layout
};

}  // namespace matrixrain
