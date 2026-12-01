// Copyright (c) 2026 madalone. Multi-layer rain pipeline implementation.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 2 port of UCR3's src/ui/matrixrain/layerpipeline.cpp. Algorithms preserved
// line-for-line; Qt translations: QColor->Color, QString->std::string{,_view},
// QImage->matrixrain::Image, QVector<T>->std::vector<T>, QRectF->UVRect, qreal->
// float, qint64->int64_t, quint{8,16,32}->uint{8,16,32}_t. Compose pass replaces
// QPainter::drawImage with a direct BGRA-row memcpy (both source and dest already
// use ARGB premul / BGRA byte order, so byte output is identical).

#include "matrixrain/LayerPipeline.h"

#include "matrixrain/Charsets.h"
#include "matrixrain/SimContext.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <numeric>

namespace matrixrain {

namespace {

int64_t msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
}

// Scale an RGBA-packed quint32 by a 0..1 brightness multiplier (alpha forced 0xFF).
uint32_t scaleVertexColor(uint32_t c, float mul) {
    if (mul >= 1.0f) return c;
    const uint8_t r = static_cast<uint8_t>(((c >> 24) & 0xFF) * mul);
    const uint8_t g = static_cast<uint8_t>(((c >> 16) & 0xFF) * mul);
    const uint8_t b = static_cast<uint8_t>(((c >>  8) & 0xFF) * mul);
    return (static_cast<uint32_t>(r) << 24) |
           (static_cast<uint32_t>(g) << 16) |
           (static_cast<uint32_t>(b) <<  8) | 0xFFu;
}

}  // namespace

LayerPipeline::LayerPipeline() = default;
LayerPipeline::~LayerPipeline() = default;
LayerPipeline::LayerPipeline(LayerPipeline&&) noexcept = default;
LayerPipeline& LayerPipeline::operator=(LayerPipeline&&) noexcept = default;

bool LayerPipeline::loadFont(std::string_view alias, std::string_view fontPath) {
    bool ok = true;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        ok = m_layers[i].atlas.loadFont(alias, fontPath) && ok;
    }
    return ok;
}

void LayerPipeline::build(const AtlasInputs& inputs, BuildTimings& timingsOut,
                          std::string_view cacheDir) {
    const auto t0 = std::chrono::steady_clock::now();
    timingsOut = BuildTimings{};

    // Per-layer scaling [far, mid, near]. Constants verbatim from UCR3 layerpipeline.cpp:73-78.
    static constexpr float fontScales[]     = {LAYER_FAR_FONT_SCALE,    1.0f, LAYER_NEAR_FONT_SCALE};
    static constexpr float speedScales[]    = {LAYER_FAR_SPEED_SCALE,   1.0f, LAYER_NEAR_SPEED_SCALE};
    static constexpr float densityScales[]  = {LAYER_FAR_DENSITY_SCALE, 1.0f, LAYER_NEAR_DENSITY_SCALE};
    static constexpr int   trailPcts[]      = {LAYER_FAR_TRAIL_PCT,     100,  LAYER_NEAR_TRAIL_PCT};
    static constexpr float brightnessMuls[] = {LAYER_FAR_BRIGHTNESS,    1.0f, 1.0f};
    static constexpr bool  interactive[]    = {false,                   true, false};

    for (int i = 0; i < LAYER_COUNT; ++i) {
        m_layers[i].fontScale     = fontScales[i];
        m_layers[i].speedScale    = speedScales[i];
        m_layers[i].densityScale  = densityScales[i];
        m_layers[i].trailPct      = trailPcts[i];
        m_layers[i].brightnessMul = brightnessMuls[i];
        m_layers[i].isInteractive = interactive[i];
    }

    const std::string layerKey = AtlasBuilder::cacheKey(inputs, m_layers[1].atlas.fontFingerprint(inputs.charset));
    timingsOut.cacheKeyMs = msSince(t0);

    // Instance-scoped cache: same inputs + already-built mid layer => skip rebuild.
    // (Per-layer disk cache via AtlasBuilder handles cross-instance persistence.)
    if (layerKey == m_lastCacheKey && atlasReady() && !m_combinedAtlasImage.empty()) {
        timingsOut.cacheHit = true;
        timingsOut.totalMs = msSince(t0);
        m_lastTimings = timingsOut;
        return;
    }

    // Build each layer at its scaled fontSize. Routes through AtlasBuilder so the
    // .atlas disk cache (introduced this phase) can short-circuit raster.
    for (int i = 0; i < LAYER_COUNT; ++i) {
        const auto tBefore = std::chrono::steady_clock::now();
        AtlasInputs layerInputs = inputs;
        layerInputs.fontSize = std::max(8, static_cast<int>(inputs.fontSize * m_layers[i].fontScale + 0.5f));
        const AtlasBuildResult lr = AtlasBuilder::buildSingle(m_layers[i].atlas, layerInputs, cacheDir);
        timingsOut.layerCacheHit[i] = lr.cacheHit;
        timingsOut.layerBuildMs[i] = msSince(tBefore);
    }

    const auto tBeforeCompose = std::chrono::steady_clock::now();

    // Compose: max width, sum height. Each layer's pixels are copied row-by-row
    // into the combined buffer (BGRA premul, so direct byte copy preserves color).
    int maxW = 0;
    int sumH = 0;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        maxW = std::max(maxW, m_layers[i].atlas.image().width);
        sumH += m_layers[i].atlas.image().height;
    }
    if (maxW <= 0 || sumH <= 0) {
        // Degenerate atlas (e.g., FreeType not initialized) -- emit a 1x1 fallback
        // so downstream GPU upload won't crash on a null pointer.
        m_combinedAtlasImage.width = 1;
        m_combinedAtlasImage.height = 1;
        m_combinedAtlasImage.pixels.assign(4, 0);
        timingsOut.totalMs = msSince(t0);
        m_lastTimings = timingsOut;
        return;
    }

    m_combinedAtlasImage.width = maxW;
    m_combinedAtlasImage.height = sumH;
    m_combinedAtlasImage.pixels.assign(static_cast<size_t>(maxW) * static_cast<size_t>(sumH) * 4, 0);

    {
        const size_t dstStride = static_cast<size_t>(maxW) * 4;
        int yOff = 0;
        for (int i = 0; i < LAYER_COUNT; ++i) {
            const Image& src = m_layers[i].atlas.image();
            if (src.empty()) {
                yOff += m_layers[i].atlas.atlasH();
                continue;
            }
            const size_t srcRowBytes = static_cast<size_t>(src.width) * 4;
            for (int row = 0; row < src.height; ++row) {
                const uint8_t* srcRow = src.pixels.data() + static_cast<size_t>(row) * srcRowBytes;
                uint8_t* dstRow = m_combinedAtlasImage.pixels.data()
                                  + (static_cast<size_t>(yOff + row) * dstStride);
                std::memcpy(dstRow, srcRow, srcRowBytes);
            }
            yOff += src.height;
        }
    }
    timingsOut.composeMs = msSince(tBeforeCompose);

    const auto tBeforeRemap = std::chrono::steady_clock::now();
    int combinedW = 0;
    int combinedH = 0;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        combinedW = std::max(combinedW, m_layers[i].atlas.atlasW());
        combinedH += m_layers[i].atlas.atlasH();
    }
    {
        int yOffset = 0;
        for (int i = 0; i < LAYER_COUNT; ++i) {
            m_layers[i].atlas.remapUVs(yOffset, combinedW, combinedH);
            yOffset += m_layers[i].atlas.atlasH();
        }
    }
    // Free per-layer pixel buffers -- combined image now holds all glyph rasters.
    for (int i = 0; i < LAYER_COUNT; ++i) {
        (void)m_layers[i].atlas.takeImage();
    }
    timingsOut.remapMs = msSince(tBeforeRemap);

    m_lastCacheKey = layerKey;
    timingsOut.totalMs = msSince(t0);
    m_lastTimings = timingsOut;
}

void LayerPipeline::syncLayerConfig(const RainSimulation& primarySim, int autoRotateBend) {
    for (int i = 0; i < LAYER_COUNT; ++i) {
        RainSimulation& ls = m_layers[i].sim;
        ls.setSpeed(primarySim.speed() * m_layers[i].speedScale);
        ls.setDensity(primarySim.density() * m_layers[i].densityScale);
        ls.setTrailLength(primarySim.trailLength() * m_layers[i].trailPct / 100);
        ls.setCharset(primarySim.charset());
        ls.setGlow(primarySim.glow());
        ls.setInvertTrail(primarySim.invertTrail());
        ls.setDepthEnabled(primarySim.depthEnabled());
        ls.setDepthIntensity(primarySim.depthIntensity());
        ls.setDepthOverlay(primarySim.depthOverlay());
        // Direction and gravity: the layers rain the way the primary rain does (remote v1.6.6). In gravity mode they
        // take the vector it heads for; otherwise its Direction, and a layer still in gravity mode leaves it for that
        // direction. Up to 1.0.0 the Direction was set before gravity mode, so a layer entering gravity mode saved
        // "down" whatever the Direction was.
        if (primarySim.gravityMode()) {
            ls.setGravityMode(true);
            ls.setGravityDirection(primarySim.dxF(), primarySim.dyF());
        } else {
            ls.leaveGravityModeFor(primarySim.direction());
        }
        ls.setGravityLerpRate(gravityLerpRateForBend(autoRotateBend));

        if (m_layers[i].isInteractive) {
            ls.setGlitch(primarySim.glitch());
            ls.setGlitchRate(primarySim.glitchRate());
            ls.setGlitchFlash(primarySim.glitchFlash());
            ls.setGlitchStutter(primarySim.glitchStutter());
            ls.setGlitchReverse(primarySim.glitchReverse());
            ls.setGlitchDirection(primarySim.glitchDirection());
            ls.setGlitchDirRate(primarySim.glitchDirRate());
            ls.setGlitchDirMask(primarySim.glitchDirMask());
            ls.setGlitchDirFade(primarySim.glitchDirFade());
            ls.setGlitchDirSpeed(primarySim.glitchDirSpeed());
            ls.setGlitchDirLength(primarySim.glitchDirLength());
            ls.setGlitchRandomColor(primarySim.glitchRandomColor());
            ls.setGlitchChaos(primarySim.glitchChaos());
            ls.setGlitchChaosFrequency(primarySim.glitchChaosFrequency());
            ls.setGlitchChaosSurge(primarySim.glitchChaosSurge());
            ls.setGlitchChaosScramble(primarySim.glitchChaosScramble());
            ls.setGlitchChaosFreeze(primarySim.glitchChaosFreeze());
            ls.setGlitchChaosScatter(primarySim.glitchChaosScatter());
            ls.setGlitchChaosSquareBurst(primarySim.glitchChaosSquareBurst());
            ls.setGlitchChaosSquareBurstSize(primarySim.glitchChaosSquareBurstSize());
            ls.setGlitchChaosRipple(primarySim.glitchChaosRipple());
            ls.setGlitchChaosWipe(primarySim.glitchChaosWipe());
            ls.setGlitchChaosWipeSpeed(primarySim.glitchChaosWipeSpeed());
            ls.setGlitchChaosIntensity(primarySim.glitchChaosIntensity());
            ls.setGlitchChaosScatterRate(primarySim.glitchChaosScatterRate());
            ls.setGlitchChaosScatterLength(primarySim.glitchChaosScatterLength());
            ls.setMessagesEnabled(primarySim.messagesEnabled());
            ls.setMessages(primarySim.messages());
            ls.setMessageInterval(primarySim.messageInterval());
            ls.setMessageRandom(primarySim.messageRandom());
            ls.setMessageDirection(primarySim.messageDirection());
            ls.setMessageFlash(primarySim.messageFlash());
            ls.setMessagePulse(primarySim.messagePulse());
            ls.setSubliminal(primarySim.subliminal());
            ls.setSubliminalInterval(primarySim.subliminalInterval());
            ls.setSubliminalDuration(primarySim.subliminalDuration());
            ls.setSubliminalStream(primarySim.subliminalStream());
            ls.setSubliminalOverlay(primarySim.subliminalOverlay());
            ls.setSubliminalFlash(primarySim.subliminalFlash());
            ls.setTapBurstCount(primarySim.tapBurstCount());
            ls.setTapBurstLength(primarySim.tapBurstLength());
            ls.setTapSpawnCount(primarySim.tapSpawnCount());
            ls.setTapSpawnLength(primarySim.tapSpawnLength());
            ls.setTapSquareBurstSize(primarySim.tapSquareBurstSize());
            ls.setTapWipeSpeed(primarySim.tapWipeSpeed());
        } else {
            ls.setGlitch(false);
            ls.setGlitchChaos(false);
            ls.setMessagesEnabled(false);
            ls.setSubliminal(false);
        }
    }
}

void LayerPipeline::advanceTick() {
    for (int i = 0; i < LAYER_COUNT; ++i) {
        m_layers[i].sim.advanceSimulation(m_layers[i].atlas.view());
    }
}

void LayerPipeline::applyDirection(std::string_view dir) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setDirection(dir);
}
void LayerPipeline::applyGravityOn() {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setGravityMode(true);
}
void LayerPipeline::applyGravityOff(std::string_view direction) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.leaveGravityModeFor(direction);
}
void LayerPipeline::applyGravityDirection(float dx, float dy) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setGravityDirection(dx, dy);
}
void LayerPipeline::applyGravityLerpRate(float rate) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setGravityLerpRate(rate);
}
void LayerPipeline::applySpawnSuppress(bool v) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setSpawnSuppress(v);
}
void LayerPipeline::applyDrainSpeedMultiplier(float v) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setDrainSpeedMultiplier(v);
}
void LayerPipeline::applyDrainMode(int v) {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.setDrainMode(v);
}
void LayerPipeline::applyClearSubliminalCells() {
    for (int i = 0; i < LAYER_COUNT; ++i) m_layers[i].sim.clearSubliminalCells();
}
void LayerPipeline::applyResetAfterScreenOff() {
    for (int i = 0; i < LAYER_COUNT; ++i) {
        m_layers[i].sim.resetAfterScreenOff(m_layers[i].atlas.view());
    }
}

Image LayerPipeline::takeCombinedAtlasImage() noexcept {
    Image out = std::move(m_combinedAtlasImage);
    m_combinedAtlasImage = Image{};
    return out;
}

void LayerPipeline::initAllLayers(float width, float height) {
    for (int i = 0; i < LAYER_COUNT; ++i) {
        m_layers[i].sim.initStreams(width, height, m_layers[i].atlas.view());
        const int cells = m_layers[i].sim.gridCols() * m_layers[i].sim.gridRows();
        m_layers[i].cellDrawn.assign(static_cast<size_t>(std::max(0, cells)), 0);
    }
}

int LayerPipeline::countVisibleQuads(int glowFade) {
    int totalQuads = 0;

    for (int li = 0; li < LAYER_COUNT; ++li) {
        RainSimulation& ls = m_layers[li].sim;
        const int gridCols = ls.gridCols();
        const int gridRows = ls.gridRows();
        const auto& streams = ls.streams();
        const bool depthOn = ls.depthEnabled();
        const GlyphAtlas& la = m_layers[li].atlas;

        const int cellCount = gridCols * gridRows;
        m_layers[li].cellDrawn.assign(static_cast<size_t>(std::max(0, cellCount)), 0);

        std::vector<int> order(streams.size());
        std::iota(order.begin(), order.end(), 0);
        if (depthOn) {
            std::sort(order.begin(), order.end(), [&streams](int a, int b) {
                return streams[static_cast<size_t>(a)].depthFactor
                     < streams[static_cast<size_t>(b)].depthFactor;
            });
        }

        for (int si : order) {
            const auto& s = streams[static_cast<size_t>(si)];
            if (!s.active) continue;
            const uint8_t prio = depthOn ? depthPriority(s.depthFactor) : uint8_t{1};
            for (int step = 0; step < s.trailLength; ++step) {
                int c = 0;
                int r = 0;
                s.trailPos(step, c, r);
                if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;
                const int cellIdx = c * gridRows + r;
                if (m_layers[li].cellDrawn[static_cast<size_t>(cellIdx)] >= prio) continue;
                m_layers[li].cellDrawn[static_cast<size_t>(cellIdx)] = prio;
                ++totalQuads;
            }
        }

        if (m_layers[li].isInteractive) {
            const auto& cellAge = ls.cellAge();
            const int bmapSize2 = static_cast<int>(la.brightnessMap().size());
            const int maxGlowAge2 = (glowFade <= 0) ? 0 : std::min(bmapSize2, std::max(4, bmapSize2 * glowFade / 100));
            for (size_t i = 0; i < cellAge.size(); ++i) {
                if (m_layers[li].cellDrawn[i] == 0 && cellAge[i] < maxGlowAge2) {
                    ++totalQuads;
                }
            }

            const auto& glitchTrails = ls.glitchTrails();
            for (const auto& gt : glitchTrails) {
                for (int step = 0; step < gt.length; ++step) {
                    const int c = gt.col - step * gt.dx;
                    const int r = gt.row - step * gt.dy;
                    if (c >= 0 && c < gridCols && r >= 0 && r < gridRows) ++totalQuads;
                }
            }
            const auto& messageBright = ls.messageBright();
            for (size_t i = 0; i < messageBright.size(); ++i) {
                if (messageBright[i] > 0) ++totalQuads;
            }
            const auto& overlay = ls.messageOverlay();
            const int blevels = la.brightnessLevels();
            const int cvariants = la.colorVariants();
            const int uvSize = static_cast<int>(la.glyphUVs().size());
            for (const auto& mc : overlay) {
                if (mc.glyphIdx < 0) continue;
                const int cv = std::min(mc.colorVariant, std::max(0, cvariants - 1));
                const int uvIdx = mc.glyphIdx * blevels * cvariants + cv * blevels;
                if (uvIdx >= 0 && uvIdx < uvSize) ++totalQuads;
            }
        }
    }

    return totalQuads;
}

void LayerPipeline::renderAll(MatrixRainVertex* verts, uint16_t* ixBuf,
                              int& vi, int& ii,
                              float width, float height,
                              uint32_t baseVertexColor,
                              std::vector<int>& sortOrderScratch,
                              std::vector<uint32_t>& streamColorScratch,
                              int glowFade,
                              Color primaryColor,
                              std::string_view colorMode) {
    for (int li = 0; li < LAYER_COUNT; ++li) {
        std::fill(m_layers[li].cellDrawn.begin(), m_layers[li].cellDrawn.end(), uint8_t{0});
    }

    for (int li = 0; li < LAYER_COUNT; ++li) {
        renderLayerStreamTrails(li, verts, ixBuf, vi, ii,
                                width, height,
                                sortOrderScratch, streamColorScratch,
                                primaryColor, colorMode);
        if (m_layers[li].isInteractive) {
            renderLayerResidualCells(li, verts, ixBuf, vi, ii,
                                     width, height,
                                     baseVertexColor, glowFade);
        }
    }

    renderMidInteractiveOverlays(verts, ixBuf, vi, ii, width, height, baseVertexColor);
}

void LayerPipeline::renderLayerStreamTrails(int layerIdx, MatrixRainVertex* verts, uint16_t* ixBuf,
                                            int& vi, int& ii,
                                            float width, float height,
                                            std::vector<int>& sortOrderScratch,
                                            std::vector<uint32_t>& streamColorScratch,
                                            Color primaryColor,
                                            std::string_view colorMode) {
    RainSimulation& ls = m_layers[layerIdx].sim;
    const GlyphAtlas& la = m_layers[layerIdx].atlas;
    const int gridCols = ls.gridCols();
    const int gridRows = ls.gridRows();
    if (gridCols <= 0 || gridRows <= 0) return;

    const float colSp = width / static_cast<float>(gridCols);
    const float rowSp = height / static_cast<float>(gridRows);
    const float gw = static_cast<float>(la.glyphW());
    const float gh = static_cast<float>(la.glyphH());

    const auto& streams = ls.streams();
    const auto& charGrid = ls.charGrid();
    const auto& glitchBright = ls.glitchBright();
    const auto& messageBright = ls.messageBright();
    const bool simGlow = ls.glow();
    const bool simInvertTrail = ls.invertTrail();
    const bool simMessagePulse = ls.messagePulse();
    const auto& bmap = la.brightnessMap();
    const int bmapSize = static_cast<int>(bmap.size());
    const int blevels = la.brightnessLevels();
    const bool depthOn = ls.depthEnabled();
    const float brightMul = m_layers[layerIdx].brightnessMul;

    auto& order = sortOrderScratch;
    order.resize(streams.size());
    std::iota(order.begin(), order.end(), 0);

    const Color baseColor = resolveColor(colorMode, primaryColor);
    const uint32_t baseVC = depthOn ? packColor(baseColor) : 0xFFFFFFFFu;
    auto& streamColors = streamColorScratch;
    streamColors.assign(streams.size(), baseVC);

    if (depthOn) {
        std::sort(order.begin(), order.end(), [&streams](int a, int b) {
            return streams[static_cast<size_t>(a)].depthFactor
                 < streams[static_cast<size_t>(b)].depthFactor;
        });
        for (size_t i = 0; i < streams.size(); ++i) {
            streamColors[i] = depthColor(streams[i].depthFactor, baseColor, ls.depthIntensity());
        }
    }

    if (brightMul < 1.0f) {
        for (size_t i = 0; i < streamColors.size(); ++i) {
            streamColors[i] = scaleVertexColor(streamColors[i], brightMul);
        }
    }

    const auto& glyphUVs = la.glyphUVs();
    const int uvSize = static_cast<int>(glyphUVs.size());
    const int cvariants = la.colorVariants();
    const int charGridSize = static_cast<int>(charGrid.size());
    const int glitchBrightSize = static_cast<int>(glitchBright.size());
    const int messageBrightSize = static_cast<int>(messageBright.size());

    for (int si : order) {
        const auto& s = streams[static_cast<size_t>(si)];
        if (!s.active) continue;
        const uint8_t prio = depthOn ? depthPriority(s.depthFactor) : uint8_t{1};
        for (int step = 0; step < s.trailLength; ++step) {
            int c = 0;
            int r = 0;
            s.trailPos(step, c, r);
            if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;
            const int cellIdx = c * gridRows + r;
            if (m_layers[layerIdx].cellDrawn[static_cast<size_t>(cellIdx)] >= prio) continue;
            m_layers[layerIdx].cellDrawn[static_cast<size_t>(cellIdx)] = prio;

            const int dist = SimContext::trailDist(step, s.trailLength, simInvertTrail);
            int bright = (dist < bmapSize) ? bmap[static_cast<size_t>(dist)] : (blevels - 1);
            if (dist == 0 && simGlow) bright = 0;

            if (s.flashFrames > 0) {
                bright = 0;
            } else {
                if (cellIdx >= 0 && cellIdx < glitchBrightSize
                    && glitchBright[static_cast<size_t>(cellIdx)] >= 0) {
                    bright = glitchBright[static_cast<size_t>(cellIdx)];
                }
            }

            if (cellIdx >= 0 && cellIdx < messageBrightSize
                && messageBright[static_cast<size_t>(cellIdx)] > 0) {
                bright = (simMessagePulse && (messageBright[static_cast<size_t>(cellIdx)] % 4 < 2))
                       ? std::min(2, blevels - 1)
                       : 0;
            }

            float cx = static_cast<float>(c) * colSp;
            const float cy = static_cast<float>(r) * rowSp;
            if (depthOn) {
                if (s.depthFactor < 0.93f) cx += colSp * 0.35f;
                if (s.depthFactor < 0.93f) {
                    const int minBright = blevels * 2 / 5;
                    bright = std::max(bright, minBright);
                }
                float fadeMod = 1.0f;
                if (s.depthFactor < 0.93f) fadeMod = 0.7f;
                else if (s.depthFactor > 1.07f) fadeMod = 1.3f;
                bright = std::clamp(static_cast<int>(bright * fadeMod), 0, blevels - 1);
            }

            if (cellIdx < 0 || cellIdx >= charGridSize) continue;
            const int glyphIdx = charGrid[static_cast<size_t>(cellIdx)];
            if (glyphIdx < 0) continue;
            const int cv = std::min(s.colorVariant, std::max(0, cvariants - 1));
            const int uvIdx = glyphIdx * blevels * cvariants + cv * blevels + bright;
            if (uvIdx < 0 || uvIdx >= uvSize) continue;

            const UVRect& uv = glyphUVs[static_cast<size_t>(uvIdx)];
            emitQuad(verts, ixBuf, vi, ii,
                     cx, cy, gw, gh,
                     uv.x, uv.y, uv.x + uv.w, uv.y + uv.h,
                     streamColors[static_cast<size_t>(si)]);
        }
    }
}

void LayerPipeline::renderLayerResidualCells(int layerIdx, MatrixRainVertex* verts, uint16_t* ixBuf,
                                             int& vi, int& ii,
                                             float width, float height,
                                             uint32_t baseVertexColor,
                                             int glowFade) {
    RainSimulation& ls = m_layers[layerIdx].sim;
    const GlyphAtlas& la = m_layers[layerIdx].atlas;
    const int gridCols = ls.gridCols();
    const int gridRows = ls.gridRows();
    if (gridCols <= 0 || gridRows <= 0) return;

    const float colSp = width / static_cast<float>(gridCols);
    const float rowSp = height / static_cast<float>(gridRows);
    const float gw = static_cast<float>(la.glyphW());
    const float gh = static_cast<float>(la.glyphH());
    const float brightMul = m_layers[layerIdx].brightnessMul;

    const auto& charGrid = ls.charGrid();
    const auto& cellAge = ls.cellAge();
    const auto& bmap = la.brightnessMap();
    const int bmapSize = static_cast<int>(bmap.size());
    const int blevels = la.brightnessLevels();
    const int cvariants = la.colorVariants();
    const auto& glyphUVs = la.glyphUVs();
    const int uvSize = static_cast<int>(glyphUVs.size());

    const uint32_t residualColor = scaleVertexColor(baseVertexColor, brightMul);
    const int maxGlowAge = (glowFade <= 0) ? 0
                                            : std::min(bmapSize, std::max(4, bmapSize * glowFade / 100));

    const int cellAgeSize = static_cast<int>(cellAge.size());
    const int charGridSize = static_cast<int>(charGrid.size());

    for (int idx = 0; idx < cellAgeSize; ++idx) {
        if (m_layers[layerIdx].cellDrawn[static_cast<size_t>(idx)] > 0) continue;
        const int age = cellAge[static_cast<size_t>(idx)];
        if (age >= maxGlowAge) continue;

        const int c = idx / gridRows;
        const int r = idx % gridRows;
        if (c >= gridCols) continue;

        if (idx >= charGridSize) continue;
        const int glyphIdx = charGrid[static_cast<size_t>(idx)];
        if (glyphIdx < 0) continue;
        if (age < 0 || age >= bmapSize) continue;
        const int bright = bmap[static_cast<size_t>(age)];
        const int baseCV = la.hasDepthVariants() ? la.depthVariantBase() : 0;
        const int uvIdx = glyphIdx * blevels * cvariants + baseCV * blevels + bright;
        if (uvIdx < 0 || uvIdx >= uvSize) continue;

        const UVRect& uv = glyphUVs[static_cast<size_t>(uvIdx)];
        emitQuad(verts, ixBuf, vi, ii,
                 static_cast<float>(c) * colSp, static_cast<float>(r) * rowSp, gw, gh,
                 uv.x, uv.y, uv.x + uv.w, uv.y + uv.h,
                 residualColor);
    }
}

void LayerPipeline::renderMidInteractiveOverlays(MatrixRainVertex* verts, uint16_t* ixBuf,
                                                 int& vi, int& ii,
                                                 float width, float height,
                                                 uint32_t baseVertexColor) {
    constexpr int midIdx = 1;
    RainSimulation& mid = m_layers[midIdx].sim;
    const GlyphAtlas& midAtlasRef = m_layers[midIdx].atlas;
    const int gridCols = mid.gridCols();
    const int gridRows = mid.gridRows();
    const float colSp = (gridCols > 1) ? (width / static_cast<float>(gridCols))
                                       : static_cast<float>(midAtlasRef.glyphW());
    const float rowSp = (gridRows > 1) ? (height / static_cast<float>(gridRows))
                                       : static_cast<float>(midAtlasRef.glyphH());
    const float gw = static_cast<float>(midAtlasRef.glyphW());
    const float gh = static_cast<float>(midAtlasRef.glyphH());

    const auto& charGrid = mid.charGrid();
    const auto& glitchTrails = mid.glitchTrails();
    const auto& glyphUVs = midAtlasRef.glyphUVs();
    const int uvSize = static_cast<int>(glyphUVs.size());
    const int blevels = midAtlasRef.brightnessLevels();
    const int cvariants = midAtlasRef.colorVariants();
    const int charGridSize = static_cast<int>(charGrid.size());

    for (const auto& gt : glitchTrails) {
        for (int step = 0; step < gt.length; ++step) {
            const int c = gt.col - step * gt.dx;
            const int r = gt.row - step * gt.dy;
            if (c < 0 || c >= gridCols || r < 0 || r >= gridRows) continue;
            const int gridIdx = c * gridRows + r;
            if (gridIdx < 0 || gridIdx >= charGridSize) continue;
            const int glyphIdx = charGrid[static_cast<size_t>(gridIdx)];
            if (glyphIdx < 0) continue;
            const int cv = std::min(gt.colorVariant, std::max(0, cvariants - 1));
            const int uvIdx = glyphIdx * blevels * cvariants + cv * blevels;
            if (uvIdx < 0 || uvIdx >= uvSize) continue;
            const UVRect& uv = glyphUVs[static_cast<size_t>(uvIdx)];
            emitQuad(verts, ixBuf, vi, ii,
                     static_cast<float>(c) * colSp, static_cast<float>(r) * rowSp, gw, gh,
                     uv.x, uv.y, uv.x + uv.w, uv.y + uv.h,
                     baseVertexColor);
        }
    }

    const auto& messageBright = mid.messageBright();
    const auto& messageColor = mid.messageColor();
    const bool simMessagePulse = mid.messagePulse();
    const int messageBrightSize = static_cast<int>(messageBright.size());
    const int messageColorSize = static_cast<int>(messageColor.size());

    for (int idx = 0; idx < messageBrightSize; ++idx) {
        if (messageBright[static_cast<size_t>(idx)] <= 0) continue;
        const int c = idx / gridRows;
        const int r = idx % gridRows;
        if (c >= gridCols || r >= gridRows) continue;
        if (idx >= charGridSize) continue;
        const int glyphIdx = charGrid[static_cast<size_t>(idx)];
        if (glyphIdx < 0) continue;
        const int cv = (idx < messageColorSize)
            ? std::min(messageColor[static_cast<size_t>(idx)], std::max(0, cvariants - 1))
            : 0;
        const int bright = (simMessagePulse && (messageBright[static_cast<size_t>(idx)] % 4 < 2))
                           ? std::min(2, blevels - 1)
                           : 0;
        const int uvIdx = glyphIdx * blevels * cvariants + cv * blevels + bright;
        if (uvIdx < 0 || uvIdx >= uvSize) continue;
        const UVRect& uv = glyphUVs[static_cast<size_t>(uvIdx)];
        emitQuad(verts, ixBuf, vi, ii,
                 static_cast<float>(c) * colSp, static_cast<float>(r) * rowSp, gw, gh,
                 uv.x, uv.y, uv.x + uv.w, uv.y + uv.h,
                 baseVertexColor);
    }

    const auto& messageOverlay = mid.messageOverlay();
    for (const auto& mc : messageOverlay) {
        if (mc.glyphIdx < 0) continue;
        int uvIdx = mc.glyphIdx * blevels * cvariants
                  + std::min(mc.colorVariant, std::max(0, cvariants - 1)) * blevels;
        if (simMessagePulse && (mc.framesLeft % 4 < 2)) {
            uvIdx += std::min(2, blevels - 1);
        }
        if (uvIdx < 0 || uvIdx >= uvSize) continue;
        const UVRect& uv = glyphUVs[static_cast<size_t>(uvIdx)];
        emitQuad(verts, ixBuf, vi, ii,
                 mc.px, mc.py, gw, gh,
                 uv.x, uv.y, uv.x + uv.w, uv.y + uv.h,
                 baseVertexColor);
    }
}

}  // namespace matrixrain
