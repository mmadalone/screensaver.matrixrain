// KodiConfigSource: IConfigSource implementation reading Kodi addon settings.
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One table (KodiConfigSource.cpp, kSettings) lists every setting the add-on reads: its id, its type, its default,
// its range and what a change needs (a new atlas, the Rain-layers pipeline switched). refreshFromKodi() reads them all
// with the getter of their type; apply() updates one from a SetSetting() callback the same way. Up to 1.0.0 three
// hand-kept name lists did this and drifted apart: Glyph spacing was read as a boolean.
//
// The ids, types, defaults and ranges must match resources/settings.xml; tools/settings_check.py (ctest) compares them.
//
// Snapshot pattern (PLAN.md §6, cross-thread settings handoff): the getters return cached fields; the caller
// (CMatrixRainScreensaver) refreshes and applies under its settings mutex.

#pragma once

#include "matrixrain/BurstDirector.h"
#include "matrixrain/IConfigSource.h"
#include "matrixrain/Types.h"

#include <functional>
#include <string>

namespace kodi {
namespace addon {
class CSettingValue;
}  // namespace addon
}  // namespace kodi

namespace matrix_kodi {

class KodiConfigSource final : public matrixrain::IConfigSource {
public:
    // What a setting change needs, besides the engine fan-out every change gets.
    enum Effect : unsigned {
        kNone         = 0,
        kRebuildAtlas = 1u << 0,  // the glyph images change (colour, characters, size, fade, spacing, Color layers)
        kLayersToggle = 1u << 1,  // Rain layers switched on or off
        kUnknown      = 1u << 7,  // not a setting of this add-on
    };

    KodiConfigSource();
    ~KodiConfigSource() override = default;

    // Reads every setting from Kodi.
    void refreshFromKodi();
    // Updates one setting from a SetSetting() callback, read with the getter of its type. Returns Effect flags.
    unsigned apply(const std::string& name, const kodi::addon::CSettingValue& value);

    // Number of settings in the table (for logging).
    static int settingCount();

    // ----- IConfigSource overrides -----
    matrixrain::Color color()      const override { return parseColor(m_color); }
    std::string       colorMode()  const override { return m_colorMode; }
    int               fontSize()   const override { return m_fontSize; }
    std::string       charset()    const override { return m_charset == "cjk" ? std::string("katakana") : m_charset; }
    int               fadeRate()   const override { return m_fadeRate; }

    float       speed()         const override { return static_cast<float>(m_matrixSpeed) / 50.0f; }   // 50 -> 1.0
    float       density()       const override { return static_cast<float>(m_density) / 100.0f; }      // 70 -> 0.7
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
    int  glitchDirMask()      const override;  // from the eight direction switches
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
    int  glitchChaosWipeSpeed()     const override { return m_glitchChaosWipeSpeed; }
    bool glitchChaosScatter()       const override { return m_glitchChaosScatter; }
    int  glitchChaosScatterRate()   const override { return m_glitchChaosScatterRate; }
    int  glitchChaosScatterLength() const override { return m_glitchChaosScatterLength; }

    int  tapBurstCount()        const override { return m_tapBurstCount; }
    int  tapBurstLength()       const override { return m_tapBurstLength; }
    int  tapSpawnCount()        const override { return m_tapSpawnCount; }
    int  tapSpawnLength()       const override { return m_tapSpawnLength; }
    int  tapSquareBurstSize()   const override { return m_tapSquareBurstSize; }
    int  tapWipeSpeed()         const override { return m_tapWipeSpeed; }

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

    bool running()    const override { return m_running; }
    bool displayOff() const override { return m_displayOff; }
    void onChanged(std::function<void()> cb) override { m_onChanged = std::move(cb); }

    // ----- Kodi-only (not in IConfigSource) -----
    int  glyphSpacing() const { return m_glyphSpacing; }  // 30..100 % of the font size
    // Random bursts: the tap effects played by themselves (BurstDirector)
    bool burstsEnabled()   const { return m_burstsEnabled; }
    int  burstIntervalMs() const { return m_burstInterval * 1000; }
    matrixrain::BurstConfig burstConfig() const;

    // Lifecycle setters (called by the addon shim, not by Kodi settings).
    void setRunning(bool r)    { m_running = r; }
    void setDisplayOff(bool d) { m_displayOff = d; }

    // "#AARRGGBB", "AARRGGBB" (Kodi's colour picker), "#RRGGBB" or "RRGGBB"; green on anything else.
    static matrixrain::Color parseColor(const std::string& hex);

    struct SettingDesc;  // KodiConfigSource.cpp

private:
    friend struct SettingTable;

    // Palette + glyph
    std::string m_colorMode{"green"};
    std::string m_color{"FF00FF41"};  // hex, used by colour mode "custom"
    int         m_fontSize{28};
    std::string m_charset{"katakana"};
    int         m_fadeRate{88};
    int         m_glyphSpacing{100};

    // Motion + visual
    int         m_matrixSpeed{50};
    int         m_density{70};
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
    bool m_glitchDirs[8]{true, true, true, true, true, true, true, true};  // GlitchEngine order: see .cpp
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
    int  m_glitchChaosWipeSpeed{100};
    bool m_glitchChaosScatter{true};
    int  m_glitchChaosScatterRate{30};
    int  m_glitchChaosScatterLength{20};

    // Random bursts (tap effects)
    bool m_burstsEnabled{false};
    int  m_burstInterval{20};  // seconds
    bool m_burstScatter{true};
    bool m_burstFlash{true};
    bool m_burstScramble{true};
    bool m_burstSpawn{true};
    bool m_burstMessage{true};
    bool m_burstSquare{true};
    bool m_burstRipple{true};
    bool m_burstWipe{false};
    bool m_burstRandomize{false};
    int  m_burstChance{50};
    int  m_tapBurstCount{25};
    int  m_tapBurstLength{6};
    int  m_tapSpawnCount{6};
    int  m_tapSpawnLength{10};
    int  m_tapSquareBurstSize{5};
    int  m_tapWipeSpeed{100};

    // Messages + subliminal
    bool        m_messagesEnabled{false};
    std::string m_messages{"WAKE UP,FOLLOW THE WHITE RABBIT,THE MATRIX HAS YOU"};
    int         m_messageInterval{10};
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
    bool m_running{false};
    bool m_displayOff{false};

    std::function<void()> m_onChanged;
};

}  // namespace matrix_kodi
