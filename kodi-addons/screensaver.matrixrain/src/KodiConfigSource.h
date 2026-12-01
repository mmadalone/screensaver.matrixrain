// KodiConfigSource: IConfigSource implementation reading Kodi addon settings.
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Snapshot pattern (per PLAN.md §6 cross-thread settings handoff):
//   - refreshFromKodi() pulls every setting via kodi::GetSettingX().
//   - All IConfigSource getters return cached fields.
//   - Caller (CMatrixRainScreensaver) calls refreshFromKodi() between frames
//     when m_settingsDirty is set, under m_settingsMutex.
//   - Slider values map: matrixSpeed/density (int 0-100) → float (/50 / /100).

#pragma once

#include "matrixrain/IConfigSource.h"
#include "matrixrain/Types.h"

#include <functional>
#include <string>

namespace matrix_kodi {

class KodiConfigSource final : public matrixrain::IConfigSource {
public:
    KodiConfigSource();
    ~KodiConfigSource() override = default;

    void refreshFromKodi();

    // Stage one setting from a SetSetting() callback. Light parser by name
    // dispatch -- saves a full Kodi-API roundtrip on every keypress, but the
    // next refreshFromKodi() resyncs anyway.
    void stage(const std::string& name, int    intVal);
    void stage(const std::string& name, bool   boolVal);
    void stage(const std::string& name, float  floatVal);
    void stage(const std::string& name, const std::string& strVal);

    // ----- IConfigSource overrides -----
    matrixrain::Color color()      const override { return m_color; }
    std::string       colorMode()  const override { return m_colorMode; }
    int               fontSize()   const override { return m_fontSize; }
    std::string       charset()    const override { return m_charset; }
    int               fadeRate()   const override { return m_fadeRate; }
    int               glyphSpacing() const { return m_glyphSpacing; }  // 30..100; non-virtual, Kodi-only

    float       speed()         const override { return m_speed; }
    float       density()       const override { return m_density; }
    int         trailLength()   const override { return m_trailLength; }
    bool        glow()          const override { return m_glow; }
    int         glowFade()      const override { return m_glowFade; }
    bool        depthGlow()     const override { return m_depthGlow; }
    int         depthGlowMin()  const override { return m_depthGlowMin; }
    std::string direction()     const override { return m_direction; }
    bool        invertTrail()   const override { return m_invertTrail; }

    bool gravityMode()      const override { return m_gravityMode; }
    int  autoRotateSpeed()  const override { return m_autoRotateSpeed; }
    int  autoRotateBend()   const override { return m_autoRotateBend; }

    bool glitch()             const override { return m_glitch; }
    int  glitchRate()         const override { return m_glitchRate; }
    bool glitchFlash()        const override { return m_glitchFlash; }
    bool glitchStutter()      const override { return m_glitchStutter; }
    bool glitchReverse()      const override { return m_glitchReverse; }
    bool glitchDirection()    const override { return m_glitchDirection; }
    int  glitchDirRate()      const override { return m_glitchDirRate; }
    int  glitchDirMask()      const override { return m_glitchDirMask; }
    int  glitchDirFade()      const override { return m_glitchDirFade; }
    int  glitchDirSpeed()     const override { return m_glitchDirSpeed; }
    int  glitchDirLength()    const override { return m_glitchDirLength; }
    bool glitchRandomColor()  const override { return m_glitchRandomColor; }

    bool glitchChaos()              const override { return m_glitchChaos; }
    int  glitchChaosFrequency()     const override { return m_glitchChaosFrequency; }
    int  glitchChaosIntensity()     const override { return m_glitchChaosIntensity; }
    bool glitchChaosSurge()         const override { return m_glitchChaosSurge; }
    bool glitchChaosScramble()      const override { return m_glitchChaosScramble; }
    bool glitchChaosFreeze()        const override { return m_glitchChaosFreeze; }
    bool glitchChaosSquareBurst()   const override { return m_glitchChaosSquareBurst; }
    int  glitchChaosSquareBurstSize() const override { return m_glitchChaosSquareBurstSize; }
    bool glitchChaosRipple()        const override { return m_glitchChaosRipple; }
    bool glitchChaosWipe()          const override { return m_glitchChaosWipe; }
    bool glitchChaosScatter()       const override { return m_glitchChaosScatter; }
    int  glitchChaosScatterRate()   const override { return m_glitchChaosScatterRate; }
    int  glitchChaosScatterLength() const override { return m_glitchChaosScatterLength; }

    int  tapBurstCount()        const override { return m_tapBurstCount; }
    int  tapBurstLength()       const override { return m_tapBurstLength; }
    int  tapSpawnCount()        const override { return m_tapSpawnCount; }
    int  tapSpawnLength()       const override { return m_tapSpawnLength; }
    int  tapSquareBurstSize()   const override { return m_tapSquareBurstSize; }

    bool        messagesEnabled()    const override { return m_messagesEnabled; }
    std::string messages()           const override { return m_messages; }
    int         messageInterval()    const override { return m_messageInterval; }
    bool        messageRandom()      const override { return m_messageRandom; }
    std::string messageDirection()   const override { return m_messageDirection; }
    bool        messageFlash()       const override { return m_messageFlash; }
    bool        messagePulse()       const override { return m_messagePulse; }
    bool        subliminal()         const override { return m_subliminal; }
    int         subliminalInterval() const override { return m_subliminalInterval; }
    int         subliminalDuration() const override { return m_subliminalDuration; }
    bool        subliminalStream()   const override { return m_subliminalStream; }
    bool        subliminalOverlay()  const override { return m_subliminalOverlay; }
    bool        subliminalFlash()    const override { return m_subliminalFlash; }

    bool depthEnabled()    const override { return m_depthEnabled; }
    int  depthIntensity()  const override { return m_depthIntensity; }
    bool depthOverlay()    const override { return m_depthOverlay; }

    bool layersEnabled() const override { return m_layersEnabled; }

    bool running()      const override { return m_running; }
    bool displayOff()   const override { return m_displayOff; }

    void onChanged(std::function<void()> cb) override { m_onChanged = std::move(cb); }

    // Kodi-input toggles (NOT in IConfigSource — Kodi-only).

    // Lifecycle setters (called by the addon shim, not by Kodi settings).
    void setRunning(bool r)    { m_running = r; }
    void setDisplayOff(bool d) { m_displayOff = d; }

private:
    static matrixrain::Color parseColor(const std::string& hex);

    // Palette + glyph
    matrixrain::Color m_color{0x00, 0xFF, 0x41};
    std::string       m_colorMode{"green"};
    int               m_fontSize{28};
    std::string       m_charset{"katakana"};
    int               m_fadeRate{88};
    int               m_glyphSpacing{65};  // % of fontSize used for inter-cell pitch (Glyph spacing setting)

    // Motion + visual
    float       m_speed{1.0f};
    float       m_density{0.7f};
    int         m_trailLength{25};
    bool        m_glow{true};
    int         m_glowFade{65};
    bool        m_depthGlow{false};
    int         m_depthGlowMin{20};
    std::string m_direction{"down"};
    bool        m_invertTrail{false};

    // Gravity
    bool m_gravityMode{false};
    int  m_autoRotateSpeed{30};
    int  m_autoRotateBend{30};

    // Glitch core
    bool m_glitch{false};
    int  m_glitchRate{20};
    bool m_glitchFlash{true};
    bool m_glitchStutter{true};
    bool m_glitchReverse{false};
    bool m_glitchDirection{false};
    int  m_glitchDirRate{20};
    int  m_glitchDirMask{255};
    int  m_glitchDirFade{50};
    int  m_glitchDirSpeed{50};
    int  m_glitchDirLength{10};
    bool m_glitchRandomColor{false};

    // Glitch chaos
    bool m_glitchChaos{false};
    int  m_glitchChaosFrequency{20};
    int  m_glitchChaosIntensity{50};
    bool m_glitchChaosSurge{true};
    bool m_glitchChaosScramble{true};
    bool m_glitchChaosFreeze{true};
    bool m_glitchChaosSquareBurst{true};
    int  m_glitchChaosSquareBurstSize{5};
    bool m_glitchChaosRipple{true};
    bool m_glitchChaosWipe{true};
    bool m_glitchChaosScatter{true};
    int  m_glitchChaosScatterRate{30};
    int  m_glitchChaosScatterLength{20};

    // Tap effects
    int m_tapBurstCount{25};
    int m_tapBurstLength{6};
    int m_tapSpawnCount{6};
    int m_tapSpawnLength{10};
    int m_tapSquareBurstSize{5};

    // Messages + subliminal
    bool        m_messagesEnabled{false};
    std::string m_messages{"WAKE UP,FOLLOW THE WHITE RABBIT,THE MATRIX HAS YOU"};
    int         m_messageInterval{60};
    bool        m_messageRandom{false};
    std::string m_messageDirection{"horizontal-lr"};
    bool        m_messageFlash{true};
    bool        m_messagePulse{true};
    bool        m_subliminal{false};
    int         m_subliminalInterval{30};
    int         m_subliminalDuration{3};
    bool        m_subliminalStream{true};
    bool        m_subliminalOverlay{false};
    bool        m_subliminalFlash{true};

    // Depth
    bool m_depthEnabled{false};
    int  m_depthIntensity{50};
    bool m_depthOverlay{false};

    // Multi-layer
    bool m_layersEnabled{false};

    // Lifecycle
    bool m_running{true};
    bool m_displayOff{false};

    // Kodi-input toggles

    std::function<void()> m_onChanged;
};

}  // namespace matrix_kodi
