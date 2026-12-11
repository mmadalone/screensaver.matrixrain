// SPDX-License-Identifier: GPL-2.0-or-later
//
// Kodi binary screensaver addon — Matrix Rain.
// Wraps matrixrain_core (Qt-free engine) behind kodi::addon::CInstanceScreensaver.
//
// Render pipeline (one vertex/index upload per frame):
//   matrixrain::RainSimulation  (steps from matrixrain::StepClock, 25-300 ms)
//        ↓ countVisibleQuads (single-layer) OR LayerPipeline.countVisibleQuads
//   SingleLayerRenderer.renderAll OR LayerPipeline.renderAll → MatrixRainVertex[] + uint16[]
//        ↓ glBufferData × 2
//   single layer: one glDrawElements; Rain layers: one per LayerPipeline::lastFrameRanges() entry, each with its
//   layer's texture (far, mid, near, mid overlays)
//
// Atlas: FreeType (matrixrain::GlyphAtlas / LayerPipeline) → matrixrain::Image
//        (BGRA premul) ↓ glTexImage2D(GL_RGBA, ...), size-checked against GL_MAX_TEXTURE_SIZE
// Fragment shader does `tex.bgra * v_color` to recover RGBA from BGRA upload.
//
// Cross-thread settings handoff per PLAN.md §6:
//   SetSetting (Kodi main thread) stages into KodiConfigSource under
//   m_settingsMutex + sets m_settingsDirty; Render (screensaver thread)
//   drains under the lock at frame top.
//
// Multi-layer mode (3 depth planes — far/mid/near) follows UCR3
// matrixrain.cpp:252-461 verbatim. Gravity uses matrixrain::GravityDirection
// driven from the render thread (UCR3 used QTimer at 50 ms; we drive at the
// same cadence from the simulation tick gate). Auto-rotate slider value-to-
// engine mapping mirrors UCR3 setAutoRotateSpeed / setAutoRotateBend.

#include "KodiConfigSource.h"

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/BurstDirector.h"
#include "matrixrain/Charsets.h"
#include "matrixrain/Countdown.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/GravityDirection.h"
#include "matrixrain/LayerPipeline.h"
#include "matrixrain/RainSimulation.h"
#include "matrixrain/SingleLayerRenderer.h"
#include "matrixrain/StepClock.h"
#include "matrixrain/Theme.h"
#include "matrixrain/Types.h"
#include "matrixrain/Vertex.h"

#include <kodi/AddonBase.h>
#include <kodi/Filesystem.h>
#include <kodi/General.h>
#include <kodi/addon-instance/Screensaver.h>
#include <kodi/gui/gl/GL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// ============================================================================
// Shaders. GLES 2.0 syntax (forward-compatible with GLES 3.0 on RPi5 VC7);
// explicit `precision highp float;` per Phase 3 §6 gotcha #6.
// ============================================================================
static constexpr const char* kVertexShader = R"(
#version 100
precision highp float;
attribute vec2 a_position;
attribute vec2 a_texcoord;
attribute vec4 a_color;
uniform vec2 u_screenSize;
varying vec2 v_texcoord;
varying vec4 v_color;
void main() {
    vec2 ndc = vec2(a_position.x / u_screenSize.x * 2.0 - 1.0,
                    1.0 - a_position.y / u_screenSize.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_texcoord = a_texcoord;
    v_color = a_color;
}
)";

// Atlas pixels are in BGRA byte order (matrixrain::Image LE convention).
// Uploaded as GL_RGBA, GL_UNSIGNED_BYTE → GPU samples them with channels
// swapped. `tex.bgra` reverses that swap to recover true RGBA.
static constexpr const char* kFragmentShader = R"(
#version 100
precision highp float;
varying vec2 v_texcoord;
varying vec4 v_color;
uniform sampler2D u_atlas;
void main() {
    vec4 tex = texture2D(u_atlas, v_texcoord);
    gl_FragColor = tex.bgra * v_color;
}
)";

namespace matrix_kodi {

// Upper bound of the on-disk character-image cache (atlas_cache/). One atlas is 0.5-90 MB depending on colour mode
// and font size; this keeps the recent settings' atlases and drops the least recently used beyond it.
constexpr uint64_t kAtlasCacheMaxBytes = 256ull * 1024ull * 1024ull;

// ATTR_DLL_LOCAL as on Kodi's own addon classes (kodi/addon-instance/Screensaver.h): the class is not exported.
class ATTR_DLL_LOCAL CMatrixRainScreensaver : public kodi::addon::CAddonBase,
                                              public kodi::addon::CInstanceScreensaver {
public:
    CMatrixRainScreensaver();
    ~CMatrixRainScreensaver() override;

    bool Start() override;
    void Render() override;
    void Stop() override;

    ADDON_STATUS SetSetting(const std::string& settingName,
                            const kodi::addon::CSettingValue& settingValue) override;

private:
    bool   compileShader(GLuint shader, const char* src, const char* tag);
    GLuint linkProgram(GLuint vs, GLuint fs);
    void   releaseGL();

    // Atlas (re)build + GPU upload from current snapshot. Picks single-layer
    // GlyphAtlas or LayerPipeline based on m_config->layersEnabled().
    bool rebuildAtlas();

    // A texture object with the add-on's sampling parameters.
    GLuint createTexture();
    // Uploads an Image to `tex`. False (and an ERROR in the log) when the image is empty, larger than the GPU's
    // GL_MAX_TEXTURE_SIZE, or the upload fails: then nothing would be drawn from that texture.
    bool uploadImageToTexture(GLuint tex, const matrixrain::Image& img, const char* what);
    // Builds the single-layer atlas into m_atlas and uploads it to m_atlasTex.
    bool buildSingleAtlas(const matrixrain::AtlasInputs& in, bool upload);
    // Loads the add-on's fonts into a GlyphAtlas or the LayerPipeline: the letters font as "cjk" and "mono", the
    // Snowfall theme's snowflakes as "symbols". False when the letters font fails (the snowflakes alone are logged:
    // without them only the snow characters are blank).
    template <typename Target>
    bool loadAddonFonts(Target& target);
    // Once a minute: on a new day, the messages' countdowns are expanded again (the theme stays for the showing).
    void checkDate(std::chrono::steady_clock::time_point now);

    // Fan out current snapshot to RainSimulation + LayerPipeline + GravityDirection.
    void applyConfigToEngine();

    // UCR3-style slider mapping (matrixrain.cpp:600-616). Trail bend uses the engine's gravityLerpRateForBend().
    static float autoRotateSpeedRadPerTick(int slider10to100);

    // One rain step: the Rain layers and the primary rain, then a Random burst when one is due.
    void stepRain(int tickMs);
    // Plays a Random burst at a random spot (the mid layer with Rain layers on).
    void fireBurst();

    // Engine state.
    matrixrain::RainSimulation       m_sim;
    matrixrain::GlyphAtlas           m_atlas;
    matrixrain::SingleLayerRenderer  m_renderer;
    matrixrain::LayerPipeline        m_layerPipeline;
    matrixrain::GravityDirection     m_gravity;

    // Per-frame scratch buffers, reused across calls.
    std::vector<matrixrain::MatrixRainVertex> m_verts;
    std::vector<uint16_t>                     m_indices;
    std::vector<uint8_t>                      m_cellDrawn;
    std::vector<int>                          m_sortOrder;
    std::vector<uint32_t>                     m_streamColors;

    // GL resources.
    GLuint m_program{0};
    GLuint m_vs{0};
    GLuint m_fs{0};
    GLuint m_vbo{0};
    GLuint m_ibo{0};
    GLuint m_atlasTex{0};                                         // single-layer rain
    GLuint m_layerTex[matrixrain::LayerPipeline::LAYER_COUNT]{0, 0, 0};  // Rain layers: one texture per layer
    GLint  m_locScreenSize{-1};
    GLint  m_locAtlas{-1};
    GLint  m_attrPos{-1};
    GLint  m_attrUV{-1};
    GLint  m_attrColor{-1};

    // GPU texture-size cap (queried once in Start) — clamps atlas dimensions
    // so atlas-build doesn't produce a texture that exceeds GL_MAX_TEXTURE_SIZE
    // (4096 on RPi5 V3D, much less than the 8192 that desktop GL drivers expose).
    GLint m_glMaxTextureSize{0};

    // Cross-thread settings handoff. m_config is only read or written with m_settingsMutex held: Kodi calls
    // SetSetting() on another thread, and since 1.2.0 a change rewrites every field (the theme is laid over the
    // stored values again). Render's drawing and the rain steps read the copy below, taken under the lock by
    // applyConfigToEngine().
    std::unique_ptr<KodiConfigSource> m_config;
    std::mutex                        m_settingsMutex;
    std::atomic<bool>                 m_settingsDirty{false};
    std::atomic<bool>                 m_atlasDirty{false};
    std::atomic<bool>                 m_layersToggleDirty{false};
    bool                              m_lastLayersEnabled{false};

    // The settings the drawing and the rain steps use, copied from m_config by applyConfigToEngine()
    struct FrameValues {
        matrixrain::Color       primary{0x00, 0xFF, 0x41};  // the colour mode's colour (resolveColor)
        std::string             colorMode{"green"};
        bool                    depthEnabled{false};
        int                     glowFade{65};
        bool                    depthGlow{false};
        int                     depthGlowMin{20};
        int                     autoRotateBend{30};
        bool                    burstsEnabled{false};
        matrixrain::BurstConfig burstConfig{};
    };
    FrameValues m_frame;

    // Clocks. Kodi hands a screensaver no frame time, so the add-on measures it and StepClock turns it into rain
    // steps and Auto-rotate ticks (fixed-step banks; Auto-rotate on its own 50 ms clock as on the remote).
    std::chrono::steady_clock::time_point m_lastFrameTime{};
    matrixrain::StepClock                 m_clock;
    std::chrono::steady_clock::time_point m_nextDateCheck{};

    // Random bursts (the remote's tap effects, played by themselves)
    matrixrain::BurstScheduler m_bursts;

    bool m_started{false};
    bool m_occlusionLogged{false};
    bool m_haveAtlas{false};

    std::string m_fontPath;
    std::string m_symbolsFontPath;
    std::string m_atlasCacheDir;
};

// =====================================================================
// Static mapper (mirrors UCR3 matrixrain.cpp:603-613)
// =====================================================================

float CMatrixRainScreensaver::autoRotateSpeedRadPerTick(int v) {
    v = std::clamp(v, 10, 100);
    // Map 10..100% to 0.01..0.10 radians/tick (~60 s to ~6 s per revolution).
    return 0.01f + (v - 10) * 0.001f;
}

// =====================================================================
// Lifecycle
// =====================================================================

CMatrixRainScreensaver::CMatrixRainScreensaver()
    : m_config(std::make_unique<KodiConfigSource>()) {}

CMatrixRainScreensaver::~CMatrixRainScreensaver() {
    releaseGL();
}

bool CMatrixRainScreensaver::Start() {
    kodi::Log(ADDON_LOG_INFO, "matrixrain: Start() w=%d h=%d", Width(), Height());
    std::lock_guard<std::mutex> settingsLock(m_settingsMutex);  // m_config is read and filled throughout Start

    // 1. Pull current settings.
    m_config->refreshFromKodi(matrixrain::localToday());
    m_lastLayersEnabled = m_config->layersEnabled();
    m_nextDateCheck = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    if (m_config->malformedMessageCount() > 0) {
        kodi::Log(ADDON_LOG_WARNING,
                  "matrixrain: %d message(s) with a countdown that is not {DD-MM|text}: shown as written",
                  m_config->malformedMessageCount());
    }

    // 2. Resolve asset paths.
    m_fontPath        = kodi::addon::GetAddonPath("resources/fonts/NotoSansMonoCJKjp.otf");
    m_symbolsFontPath = kodi::addon::GetAddonPath("resources/fonts/NotoSansSymbols2-snow.ttf");
    m_atlasCacheDir = kodi::addon::GetUserPath("atlas_cache");
    kodi::vfs::CreateDirectory(m_atlasCacheDir);
    {
        // Keep the character-image cache bounded (it grew without limit up to 1.0.0, ~1 GB on the box) and drop
        // files of the old cache format, which can no longer be used.
        const matrixrain::CachePruneResult pr =
            matrixrain::AtlasBuilder::pruneCacheDir(m_atlasCacheDir, kAtlasCacheMaxBytes);
        if (pr.removedFiles > 0) {
            kodi::Log(ADDON_LOG_INFO, "matrixrain: atlas cache pruned: %d file(s), %llu MB removed, %llu MB kept",
                      pr.removedFiles, static_cast<unsigned long long>(pr.removedBytes >> 20),
                      static_cast<unsigned long long>(pr.keptBytes >> 20));
        }
    }

    // 3. Compile shaders + link program.
    m_vs = glCreateShader(GL_VERTEX_SHADER);
    m_fs = glCreateShader(GL_FRAGMENT_SHADER);
    if (!compileShader(m_vs, kVertexShader,   "vertex"))   return false;
    if (!compileShader(m_fs, kFragmentShader, "fragment")) return false;

    m_program = linkProgram(m_vs, m_fs);
    if (m_program == 0) return false;

    m_locScreenSize = glGetUniformLocation(m_program, "u_screenSize");
    m_locAtlas      = glGetUniformLocation(m_program, "u_atlas");
    m_attrPos       = glGetAttribLocation (m_program, "a_position");
    m_attrUV        = glGetAttribLocation (m_program, "a_texcoord");
    m_attrColor     = glGetAttribLocation (m_program, "a_color");

    // 4. VBO/IBO/atlas-tex.
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_glMaxTextureSize);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ibo);
    m_atlasTex = createTexture();
    for (GLuint& t : m_layerTex) t = createTexture();

    // 5. LayerPipeline pre-load (always loads fonts; build is deferred).
    m_layerPipeline.setEnabled(m_config->layersEnabled());
    loadAddonFonts(m_layerPipeline);

    // 6. Initial atlas build (single or layered per setting).
    if (!rebuildAtlas()) {
        kodi::Log(ADDON_LOG_ERROR, "matrixrain: initial atlas build failed");
        return false;
    }

    // 7. Apply non-atlas config FIRST so initStreams sees user-set direction,
    //    density, depth, etc. (mid-run changes still go through SetSetting +
    //    applyConfigToEngine in Render but for Kodi binary screensavers the
    //    addon is unloaded on every Stop, so Start-time wiring is the only
    //    propagation path — see PLAN.md Appendix F H1).
    applyConfigToEngine();

    // 8. Init streams using the correct config.
    m_sim.initStreams(static_cast<float>(Width()),
                      static_cast<float>(Height()),
                      m_atlas.view());
    if (m_layerPipeline.enabled() && m_layerPipeline.atlasReady()) {
        m_layerPipeline.initAllLayers(static_cast<float>(Width()),
                                      static_cast<float>(Height()));
    }

    // 9. Clocks: the first frame runs one rain step at once (as 1.0.0 did).
    m_lastFrameTime = std::chrono::steady_clock::now();
    m_clock.reset(static_cast<int64_t>(matrixrain::rainTickIntervalMs(m_sim.speed())) * 1000);
    m_occlusionLogged = false;

    m_started = true;
    GLint glMaxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &glMaxTex);
    kodi::Log(ADDON_LOG_INFO,
              "matrixrain: Start ok (theme=%s mode=%s charset=%s size=%d layers=%d depth=%d) "
              "atlasW=%d atlasH=%d glyphCount=%d variants=%d brightness=%d "
              "GL_MAX_TEXTURE_SIZE=%d",
              matrixrain::themeId(m_config->activeTheme()),
              m_config->colorMode().c_str(), m_config->charset().c_str(),
              m_config->fontSize(),
              m_config->layersEnabled() ? 1 : 0,
              m_config->depthEnabled() ? 1 : 0,
              m_atlas.view().atlasW, m_atlas.view().atlasH,
              m_atlas.view().glyphCount, m_atlas.view().colorVariants,
              m_atlas.view().brightnessLevels,
              static_cast<int>(glMaxTex));
    return true;
}

void CMatrixRainScreensaver::Stop() {
    kodi::Log(ADDON_LOG_INFO, "matrixrain: Stop()");
    m_started = false;
    releaseGL();
}

void CMatrixRainScreensaver::releaseGL() {
    if (m_atlasTex) { glDeleteTextures(1, &m_atlasTex); m_atlasTex = 0; }
    for (GLuint& t : m_layerTex) {
        if (t) { glDeleteTextures(1, &t); t = 0; }
    }
    if (m_vbo)      { glDeleteBuffers (1, &m_vbo);      m_vbo = 0; }
    if (m_ibo)      { glDeleteBuffers (1, &m_ibo);      m_ibo = 0; }
    if (m_program)  { glDeleteProgram(m_program);       m_program = 0; }
    if (m_vs)       { glDeleteShader (m_vs);            m_vs = 0; }
    if (m_fs)       { glDeleteShader (m_fs);            m_fs = 0; }
    m_haveAtlas = false;
}

// =====================================================================
// Settings handoff
// =====================================================================

ADDON_STATUS CMatrixRainScreensaver::SetSetting(
    const std::string& name, const kodi::addon::CSettingValue& v) {
    std::lock_guard<std::mutex> lock(m_settingsMutex);

    // The settings table knows each setting's type and what a change needs (KodiConfigSource.cpp)
    const unsigned effect = m_config->apply(name, v);
    if (effect & KodiConfigSource::kUnknown) {
        kodi::Log(ADDON_LOG_DEBUG, "matrixrain: SetSetting %s: not a setting of this add-on, ignored", name.c_str());
        return ADDON_STATUS_OK;
    }
    m_settingsDirty.store(true, std::memory_order_release);
    if (effect & KodiConfigSource::kRebuildAtlas) m_atlasDirty.store(true, std::memory_order_release);
    if (effect & KodiConfigSource::kLayersToggle) m_layersToggleDirty.store(true, std::memory_order_release);
    kodi::Log(ADDON_LOG_DEBUG, "matrixrain: SetSetting %s -> dirty", name.c_str());
    return ADDON_STATUS_OK;
}

// =====================================================================
// Atlas build + config fan-out
// =====================================================================

GLuint CMatrixRainScreensaver::createTexture() {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,     GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,     GL_CLAMP_TO_EDGE);
    return tex;
}

bool CMatrixRainScreensaver::uploadImageToTexture(GLuint tex, const matrixrain::Image& img, const char* what) {
    if (img.empty() || tex == 0) {
        kodi::Log(ADDON_LOG_ERROR, "matrixrain: %s: no image to upload", what);
        return false;
    }
    if (m_glMaxTextureSize > 0 && (img.width > m_glMaxTextureSize || img.height > m_glMaxTextureSize)) {
        kodi::Log(ADDON_LOG_ERROR, "matrixrain: %s: %dx%d exceeds GL_MAX_TEXTURE_SIZE %d, not uploaded", what,
                  img.width, img.height, static_cast<int>(m_glMaxTextureSize));
        return false;
    }
    while (glGetError() != GL_NO_ERROR) {}  // start from a clean error state
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                 img.width, img.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        kodi::Log(ADDON_LOG_ERROR, "matrixrain: %s: texture upload of %dx%d failed (GL error 0x%x)", what, img.width,
                  img.height, static_cast<unsigned>(err));
        return false;
    }
    return true;
}

template <typename Target>
bool CMatrixRainScreensaver::loadAddonFonts(Target& target) {
    bool fontOk = target.loadFont("cjk", m_fontPath);
    fontOk      = target.loadFont("mono", m_fontPath) && fontOk;
    if (!fontOk) kodi::Log(ADDON_LOG_ERROR, "matrixrain: failed to load font %s", m_fontPath.c_str());
    if (!target.loadFont("symbols", m_symbolsFontPath))
        kodi::Log(ADDON_LOG_ERROR, "matrixrain: failed to load font %s", m_symbolsFontPath.c_str());
    return fontOk;
}

void CMatrixRainScreensaver::checkDate(std::chrono::steady_clock::time_point now) {
    if (now < m_nextDateCheck) return;
    m_nextDateCheck = now + std::chrono::minutes(1);
    const matrixrain::LocalDate today = matrixrain::localToday();
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    if (today == m_config->today()) return;
    m_config->setToday(today);
    m_settingsDirty.store(true, std::memory_order_release);  // applied with the next frame's settings
    kodi::Log(ADDON_LOG_INFO, "matrixrain: new day %04d-%02d-%02d: message countdowns updated", today.year,
              today.month, today.day);
}

bool CMatrixRainScreensaver::buildSingleAtlas(const matrixrain::AtlasInputs& in, bool upload) {
    if (!loadAddonFonts(m_atlas)) return false;
    const matrixrain::AtlasBuildResult r = matrixrain::AtlasBuilder::buildSingle(m_atlas, in, m_atlasCacheDir);
    if (!m_atlas.isBuilt()) return false;
    if (upload && !uploadImageToTexture(m_atlasTex, m_atlas.image(), "atlas")) return false;
    kodi::Log(ADDON_LOG_INFO,
              "matrixrain: atlas built (mode=%s charset=%s size=%d cacheHit=%d total=%lldms variants=%d)",
              in.colorMode.c_str(), in.charset.c_str(), in.fontSize, r.cacheHit ? 1 : 0,
              static_cast<long long>(r.totalMs), m_atlas.colorVariants());
    return true;
}

bool CMatrixRainScreensaver::rebuildAtlas() {
    matrixrain::AtlasInputs in;
    in.color          = m_config->color();
    in.colorMode      = m_config->colorMode();
    in.fontSize       = m_config->fontSize();
    in.charset        = m_config->charset();
    in.fadeRate       = static_cast<float>(m_config->fadeRate()) / 100.0f;
    in.depthEnabled   = m_config->depthEnabled();
    in.depthIntensity = m_config->depthIntensity();
    in.maxTextureSize  = static_cast<int>(m_glMaxTextureSize);
    in.glyphSpacingPct = m_config->glyphSpacing();

    if (m_layerPipeline.enabled()) {
        // Rain layers: three atlases, each uploaded to its own texture (one stacked texture exceeded the GPU limit
        // in the multi-hue modes and drew nothing).
        matrixrain::BuildTimings t;
        m_layerPipeline.build(in, t, m_atlasCacheDir);
        m_layerPipeline.syncLayerConfig(m_sim, m_config->autoRotateBend());
        m_layerPipeline.clearNeedsRebuild();

        bool layersOk = m_layerPipeline.atlasReady();
        if (!layersOk) kodi::Log(ADDON_LOG_ERROR, "matrixrain: layer pipeline atlas build failed");
        static const char* const kLayerNames[] = {"far layer", "mid layer", "near layer"};
        for (int i = 0; layersOk && i < matrixrain::LayerPipeline::LAYER_COUNT; ++i)
            layersOk = uploadImageToTexture(m_layerTex[i], m_layerPipeline.layerImage(i), kLayerNames[i]);

        // The single-layer m_atlas is the primary sim's AtlasView (grid sizing, brightness map), as on the remote
        // (matrixrain.cpp:358). Uploaded only if the layers fall back to it.
        if (!buildSingleAtlas(in, !layersOk)) return false;
        if (!layersOk) {
            // Rather than a black screen: plain rain for this showing
            kodi::Log(ADDON_LOG_ERROR, "matrixrain: Rain layers unavailable, showing single-layer rain instead");
            m_layerPipeline.setEnabled(false);
            m_lastLayersEnabled = false;
        } else {
            kodi::Log(ADDON_LOG_INFO,
                      "matrixrain: layer atlas built (mode=%s totalMs=%lld cacheHit far/mid/near=%d/%d/%d "
                      "far/mid/near %dx%d/%dx%d/%dx%d)",
                      in.colorMode.c_str(), static_cast<long long>(t.totalMs),
                      (t.cacheHit || t.layerCacheHit[0]) ? 1 : 0, (t.cacheHit || t.layerCacheHit[1]) ? 1 : 0,
                      (t.cacheHit || t.layerCacheHit[2]) ? 1 : 0,
                      m_layerPipeline.layerImage(0).width, m_layerPipeline.layerImage(0).height,
                      m_layerPipeline.layerImage(1).width, m_layerPipeline.layerImage(1).height,
                      m_layerPipeline.layerImage(2).width, m_layerPipeline.layerImage(2).height);
        }
        m_haveAtlas = true;
        return true;
    }

    // Single-layer path.
    if (!buildSingleAtlas(in, true)) return false;
    m_haveAtlas = true;
    return true;
}

void CMatrixRainScreensaver::applyConfigToEngine() {
    // Motion + visual.
    m_sim.setSpeed       (m_config->speed());
    m_sim.setDensity     (m_config->density());
    m_sim.setTrailLength (m_config->trailLength());
    m_sim.setGlow        (m_config->glow());
    m_sim.setInvertTrail (m_config->invertTrail());
    m_sim.setDirection   (m_config->direction());
    m_sim.setCharset     (m_config->charset());

    // Gravity. Three-piece wiring (mirrors UCR3 setGravityMode +
    // setAutoRotateSpeed + setAutoRotateBend).
    const bool gravOn = m_config->gravityMode();
    m_sim.setGravityMode(gravOn);
    m_sim.setGravityLerpRate(matrixrain::gravityLerpRateForBend(m_config->autoRotateBend()));
    m_gravity.setAutoRotateSpeed(autoRotateSpeedRadPerTick(m_config->autoRotateSpeed()));
    if (gravOn) m_gravity.startAutoRotation(); else m_gravity.stopAutoRotation();

    // Glitch core.
    m_sim.setGlitch          (m_config->glitch());
    m_sim.setGlitchRate      (m_config->glitchRate());
    m_sim.setGlitchFlash     (m_config->glitchFlash());
    m_sim.setGlitchStutter   (m_config->glitchStutter());
    m_sim.setGlitchReverse   (m_config->glitchReverse());
    m_sim.setGlitchDirection (m_config->glitchDirection());
    m_sim.setGlitchDirRate   (m_config->glitchDirRate());
    m_sim.setGlitchDirMask   (m_config->glitchDirMask());
    m_sim.setGlitchDirFade   (m_config->glitchDirFade());
    m_sim.setGlitchDirSpeed  (m_config->glitchDirSpeed());
    m_sim.setGlitchDirLength (m_config->glitchDirLength());
    m_sim.setGlitchRandomColor(m_config->glitchRandomColor());

    // Glitch chaos.
    m_sim.setGlitchChaos              (m_config->glitchChaos());
    m_sim.setGlitchChaosFrequency     (m_config->glitchChaosFrequency());
    m_sim.setGlitchChaosIntensity     (m_config->glitchChaosIntensity());
    m_sim.setGlitchChaosSurge         (m_config->glitchChaosSurge());
    m_sim.setGlitchChaosScramble      (m_config->glitchChaosScramble());
    m_sim.setGlitchChaosFreeze        (m_config->glitchChaosFreeze());
    m_sim.setGlitchChaosSquareBurst   (m_config->glitchChaosSquareBurst());
    m_sim.setGlitchChaosSquareBurstSize(m_config->glitchChaosSquareBurstSize());
    m_sim.setGlitchChaosRipple        (m_config->glitchChaosRipple());
    m_sim.setGlitchChaosWipe          (m_config->glitchChaosWipe());
    m_sim.setGlitchChaosWipeSpeed     (m_config->glitchChaosWipeSpeed());
    m_sim.setGlitchChaosScatter       (m_config->glitchChaosScatter());
    m_sim.setGlitchChaosScatterRate   (m_config->glitchChaosScatterRate());
    m_sim.setGlitchChaosScatterLength (m_config->glitchChaosScatterLength());

    // Tap-effect settings: used by Random bursts (fireBurst), the remote's tap effects played by themselves.
    m_sim.setTapBurstCount      (m_config->tapBurstCount());
    m_sim.setTapBurstLength     (m_config->tapBurstLength());
    m_sim.setTapSpawnCount      (m_config->tapSpawnCount());
    m_sim.setTapSpawnLength     (m_config->tapSpawnLength());
    m_sim.setTapSquareBurstSize (m_config->tapSquareBurstSize());
    m_sim.setTapWipeSpeed       (m_config->tapWipeSpeed());
    m_bursts.setIntervalMs      (m_config->burstIntervalMs());

    // Messages + subliminal.
    m_sim.setMessages(matrixrain::utf8ToU32(m_config->messages()));  // UTF-8 from Kodi's settings
    m_sim.setMessagesEnabled    (m_config->messagesEnabled());
    m_sim.setMessageInterval    (m_config->messageInterval());
    m_sim.setMessageRandom      (m_config->messageRandom());
    m_sim.setMessageDirection   (m_config->messageDirection());
    m_sim.setMessageFlash       (m_config->messageFlash());
    m_sim.setMessagePulse       (m_config->messagePulse());
    m_sim.setSubliminal         (m_config->subliminal());
    m_sim.setSubliminalInterval (m_config->subliminalInterval());
    m_sim.setSubliminalDuration (m_config->subliminalDuration());
    m_sim.setSubliminalStream   (m_config->subliminalStream());
    m_sim.setSubliminalOverlay  (m_config->subliminalOverlay());
    m_sim.setSubliminalFlash    (m_config->subliminalFlash());

    // Depth.
    m_sim.setDepthEnabled   (m_config->depthEnabled());
    m_sim.setDepthIntensity (m_config->depthIntensity());
    m_sim.setDepthOverlay   (m_config->depthOverlay());

    // The drawing's and the rain steps' copy (read without the lock)
    m_frame.primary        = matrixrain::resolveColor(m_config->colorMode(), m_config->color());
    m_frame.colorMode      = m_config->colorMode();
    m_frame.depthEnabled   = m_config->depthEnabled();
    m_frame.glowFade       = std::clamp(m_config->glowFade(), 0, 100);
    m_frame.depthGlow      = m_config->depthGlow();
    m_frame.depthGlowMin   = m_config->depthGlowMin();
    m_frame.autoRotateBend = m_config->autoRotateBend();
    m_frame.burstsEnabled  = m_config->burstsEnabled();
    m_frame.burstConfig    = m_config->burstConfig();

    // Layered fan-out — sync per-layer scaled config from primary sim.
    // Cheap (setters guard on value change), per UCR3 matrixrain.cpp:256.
    if (m_layerPipeline.enabled()) {
        m_layerPipeline.syncLayerConfig(m_sim, m_config->autoRotateBend());
    }
}

// =====================================================================
// Render
// =====================================================================

void CMatrixRainScreensaver::Render() {
    if (!m_started) return;

    // 1. Apply staged settings between frames.
    if (m_settingsDirty.exchange(false, std::memory_order_acq_rel)) {
        std::lock_guard<std::mutex> lock(m_settingsMutex);

        // Pick up layers toggle BEFORE applyConfig (so the right pipeline
        // gets the new values).
        if (m_layersToggleDirty.exchange(false, std::memory_order_acq_rel)) {
            const bool target = m_config->layersEnabled();
            if (target != m_lastLayersEnabled) {
                m_layerPipeline.setEnabled(target);
                if (target) {
                    loadAddonFonts(m_layerPipeline);
                }
                m_lastLayersEnabled = target;
                m_atlasDirty.store(true, std::memory_order_release);
            }
        }

        applyConfigToEngine();

        if (m_atlasDirty.exchange(false, std::memory_order_acq_rel) ||
            m_layerPipeline.needsRebuild()) {
            rebuildAtlas();
            m_sim.initStreams(static_cast<float>(Width()),
                              static_cast<float>(Height()),
                              m_atlas.view());
            if (m_layerPipeline.enabled() && m_layerPipeline.atlasReady()) {
                m_layerPipeline.initAllLayers(static_cast<float>(Width()),
                                              static_cast<float>(Height()));
            }
        }
    }
    if (!m_haveAtlas) return;

    // 2. Clocks (matrixrain::StepClock): rain steps for the time since the last frame, several per frame at speeds
    //    faster than the frame rate, and Auto-rotate on its own 50 ms clock whatever the rain speed.
    {
        const auto now = std::chrono::steady_clock::now();
        checkDate(now);
        const int64_t elapsedUs =
            std::chrono::duration_cast<std::chrono::microseconds>(now - m_lastFrameTime).count();
        m_lastFrameTime = now;
        const int tickMs = matrixrain::rainTickIntervalMs(m_sim.speed());  // 25-300 ms, shared with the engine
        constexpr int64_t rotateUs = static_cast<int64_t>(matrixrain::GravityDirection::AUTO_ROTATE_MS) * 1000;
        const matrixrain::StepClock::Frame f =
            m_clock.advance(elapsedUs, static_cast<int64_t>(tickMs) * 1000, rotateUs);

        for (int i = 0; i < f.rotateTicks && m_gravity.isAutoRotating(); ++i) {
            m_gravity.tick();
            // The primary rain takes the vector; syncLayerConfig passes it on to the Rain layers every step.
            if (m_sim.gravityMode()) m_sim.setGravityDirection(m_gravity.dxF(), m_gravity.dyF());
        }
        for (int i = 0; i < f.rainSteps; ++i) stepRain(tickMs);
    }

    // 3. Compute base vertex color (UCR3 matrixrain.cpp:415-417).
    // Depth on  → atlas is rendered white; per-vertex provides the hue.
    // Depth off → atlas already has the colors baked in; vertex is white.
    const matrixrain::Color primary = m_frame.primary;
    const uint32_t baseVertex = m_frame.depthEnabled
        ? matrixrain::packColor(primary)
        : 0xFFFFFFFFu;
    const int glowFade = m_frame.glowFade;

    // 4. Count + size geometry, depending on render path.
    const bool layered = m_layerPipeline.enabled() && m_layerPipeline.atlasReady();
    int n = 0;
    if (layered) {
        // also builds the occluder masks renderAll reads (nearer Rain layers hide what is behind them)
        n = m_layerPipeline.countVisibleQuads(glowFade, m_sortOrder);
    } else {
        n = m_renderer.countVisibleQuads(
                m_sim, m_atlas.view(), m_cellDrawn, m_sortOrder, glowFade);
    }
    if (n <= 0) return;

    // Cap at uint16 index limit (LayerPipeline + glitch overflow guard,
    // UCR3 matrixrain.cpp:432).
    n = std::min(n, matrixrain::MAX_EMIT_VERTICES / 4);
    if (static_cast<int>(m_verts.size())   < n * 4) m_verts.resize  (n * 4);
    if (static_cast<int>(m_indices.size()) < n * 6) m_indices.resize(n * 6);

    int vi = 0;
    int ii = 0;
    if (layered) {
        m_layerPipeline.renderAll(
            m_verts.data(), m_indices.data(), vi, ii,
            static_cast<float>(Width()), static_cast<float>(Height()),
            baseVertex,
            m_sortOrder, m_streamColors,
            glowFade,
            primary, m_frame.colorMode);
        if (!m_occlusionLogged) {
            m_occlusionLogged = true;
            const auto& st = m_layerPipeline.lastFrameOcclusion();
            kodi::Log(ADDON_LOG_INFO,
                      "matrixrain: Rain layers first frame: far %d drawn %d hidden | mid %d drawn %d hidden | "
                      "near %d drawn",
                      st.drawn[0], st.hidden[0], st.drawn[1], st.hidden[1], st.drawn[2]);
        }
    } else {
        // m_cellDrawn.fill(0) is load-bearing — countVisibleQuads filled it with
        // priority bytes for occlusion; renderStreamTrails needs a clear slate so
        // the same priority gate runs from scratch (mirrors UCR3 matrixrain.cpp:467).
        std::fill(m_cellDrawn.begin(), m_cellDrawn.end(), uint8_t{0});
        m_renderer.renderAll(
            m_verts.data(), m_indices.data(), vi, ii,
            m_sim, m_atlas.view(),
            m_cellDrawn, m_sortOrder, m_streamColors,
            static_cast<float>(Width()), static_cast<float>(Height()),
            baseVertex,
            glowFade,
            m_frame.depthGlow, m_frame.depthGlowMin,
            primary, m_frame.colorMode);
    }
    if (vi <= 0 || ii <= 0) return;

    // 5. Upload + draw.
    glUseProgram(m_program);
    glUniform2f(m_locScreenSize,
                static_cast<float>(Width()),
                static_cast<float>(Height()));
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(m_locAtlas, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // premultiplied alpha
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vi * sizeof(matrixrain::MatrixRainVertex)),
                 m_verts.data(), GL_STREAM_DRAW);

    constexpr GLsizei stride = sizeof(matrixrain::MatrixRainVertex);
    glEnableVertexAttribArray(static_cast<GLuint>(m_attrPos));
    glVertexAttribPointer(static_cast<GLuint>(m_attrPos), 2, GL_FLOAT, GL_FALSE,
                          stride, reinterpret_cast<const void*>(0));
    glEnableVertexAttribArray(static_cast<GLuint>(m_attrUV));
    glVertexAttribPointer(static_cast<GLuint>(m_attrUV), 2, GL_FLOAT, GL_FALSE,
                          stride, reinterpret_cast<const void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(static_cast<GLuint>(m_attrColor));
    glVertexAttribPointer(static_cast<GLuint>(m_attrColor), 4, GL_UNSIGNED_BYTE, GL_TRUE,
                          stride, reinterpret_cast<const void*>(4 * sizeof(float)));

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(ii * sizeof(uint16_t)),
                 m_indices.data(), GL_STREAM_DRAW);

    if (layered) {
        // One draw per layer range, in the pipeline's order (far, mid, near, mid overlays), each with its texture
        for (const auto& r : m_layerPipeline.lastFrameRanges()) {
            glBindTexture(GL_TEXTURE_2D, m_layerTex[r.layer]);
            glDrawElements(GL_TRIANGLES, r.indexCount, GL_UNSIGNED_SHORT,
                           reinterpret_cast<const void*>(static_cast<uintptr_t>(r.firstIndex) * sizeof(uint16_t)));
        }
    } else {
        glBindTexture(GL_TEXTURE_2D, m_atlasTex);
        glDrawElements(GL_TRIANGLES, ii, GL_UNSIGNED_SHORT, nullptr);
    }

    glDisableVertexAttribArray(static_cast<GLuint>(m_attrPos));
    glDisableVertexAttribArray(static_cast<GLuint>(m_attrUV));
    glDisableVertexAttribArray(static_cast<GLuint>(m_attrColor));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glUseProgram(0);
}

void CMatrixRainScreensaver::stepRain(int tickMs) {
    if (m_layerPipeline.enabled()) {
        m_layerPipeline.syncLayerConfig(m_sim, m_frame.autoRotateBend);
        m_layerPipeline.advanceTick();
    }
    m_sim.advanceSimulation(m_atlas.view());
    if (m_frame.burstsEnabled && m_bursts.advance(tickMs)) fireBurst();
}

void CMatrixRainScreensaver::fireBurst() {
    const float w = static_cast<float>(Width()), h = static_cast<float>(Height());
    const bool layered = m_layerPipeline.enabled() && m_layerPipeline.atlasReady();
    // With Rain layers on the effects play on the mid layer, as the remote's taps do
    const matrixrain::BurstTarget target = layered
        ? matrixrain::BurstTarget{&m_layerPipeline.midSim(), m_layerPipeline.midAtlas().view(), w, h}
        : matrixrain::BurstTarget{&m_sim, m_atlas.view(), w, h};
    int col = 0, row = 0;
    m_bursts.pickCell(target.sim->gridCols(), target.sim->gridRows(), col, row);
    // Which effects: drawn from the primary rain's generator, as the remote's tap dispatcher does
    const matrixrain::BurstEffects effects = matrixrain::BurstDirector::choose(m_frame.burstConfig, m_sim);
    matrixrain::BurstDirector::play(effects, col, row, target);
}

// =====================================================================
// Shader helpers
// =====================================================================

bool CMatrixRainScreensaver::compileShader(GLuint sh, const char* src, const char* tag) {
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok == GL_TRUE) return true;
    char log[1024] = {};
    GLsizei n = 0;
    glGetShaderInfoLog(sh, static_cast<GLsizei>(sizeof(log) - 1), &n, log);
    kodi::Log(ADDON_LOG_ERROR, "matrixrain: %s shader compile failed: %s", tag, log);
    return false;
}

GLuint CMatrixRainScreensaver::linkProgram(GLuint vs, GLuint fs) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok == GL_TRUE) return prog;
    char log[1024] = {};
    GLsizei n = 0;
    glGetProgramInfoLog(prog, static_cast<GLsizei>(sizeof(log) - 1), &n, log);
    kodi::Log(ADDON_LOG_ERROR, "matrixrain: program link failed: %s", log);
    glDeleteProgram(prog);
    return 0;
}

}  // namespace matrix_kodi

ADDONCREATOR(matrix_kodi::CMatrixRainScreensaver)
