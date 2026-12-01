// SPDX-License-Identifier: GPL-2.0-or-later
#include "KodiConfigSource.h"

#include <kodi/AddonBase.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace matrix_kodi {

namespace {
// Parse "#aarrggbb" or "#rrggbb" hex color → matrixrain::Color (RGBA).
// Falls back to green-on-black if parse fails.
constexpr matrixrain::Color kFallbackColor{0x00, 0xFF, 0x41};
}  // namespace

matrixrain::Color KodiConfigSource::parseColor(const std::string& hex) {
    if (hex.empty() || hex[0] != '#') return kFallbackColor;
    const std::string body = hex.substr(1);
    if (body.size() != 6 && body.size() != 8) return kFallbackColor;
    auto hexNibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        char lc = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lc >= 'a' && lc <= 'f') return 10 + (lc - 'a');
        return -1;
    };
    auto byte = [&](size_t i) -> int {
        int hi = hexNibble(body[i]);
        int lo = hexNibble(body[i + 1]);
        if (hi < 0 || lo < 0) return -1;
        return (hi << 4) | lo;
    };
    matrixrain::Color c;
    if (body.size() == 8) {
        int a = byte(0); int r = byte(2); int g = byte(4); int b = byte(6);
        if (a < 0 || r < 0 || g < 0 || b < 0) return kFallbackColor;
        c.a = static_cast<uint8_t>(a);
        c.r = static_cast<uint8_t>(r);
        c.g = static_cast<uint8_t>(g);
        c.b = static_cast<uint8_t>(b);
    } else {
        int r = byte(0); int g = byte(2); int b = byte(4);
        if (r < 0 || g < 0 || b < 0) return kFallbackColor;
        c.a = 255;
        c.r = static_cast<uint8_t>(r);
        c.g = static_cast<uint8_t>(g);
        c.b = static_cast<uint8_t>(b);
    }
    return c;
}

KodiConfigSource::KodiConfigSource() = default;

void KodiConfigSource::refreshFromKodi() {
    // Palette + glyph
    m_colorMode = kodi::addon::GetSettingString("colorMode", "green");
    m_color     = parseColor(kodi::addon::GetSettingString("color", "#FF00FF41"));
    m_fontSize  = std::clamp(kodi::addon::GetSettingInt("fontSize", 28), 8, 64);
    m_charset   = kodi::addon::GetSettingString("charset", "katakana");
    m_fadeRate  = std::clamp(kodi::addon::GetSettingInt("fadeRate", 88), 50, 99);
    m_glyphSpacing = std::clamp(kodi::addon::GetSettingInt("glyphSpacing", 65), 30, 100);

    // Motion + visual
    const int spdSlider = std::clamp(kodi::addon::GetSettingInt("matrixSpeed", 50), 0, 100);
    m_speed             = static_cast<float>(spdSlider) / 50.0f;            // 50 → 1.0
    const int denSlider = std::clamp(kodi::addon::GetSettingInt("density",     70), 0, 100);
    m_density           = static_cast<float>(denSlider) / 100.0f;           // 70 → 0.7
    m_trailLength       = std::clamp(kodi::addon::GetSettingInt("trailLength", 25), 5, 120);
    m_glow              = kodi::addon::GetSettingBoolean("glow", true);
    m_glowFade          = std::clamp(kodi::addon::GetSettingInt("glowFade", 65), 0, 100);
    m_depthGlow         = kodi::addon::GetSettingBoolean("depthGlow", false);
    m_depthGlowMin      = std::clamp(kodi::addon::GetSettingInt("depthGlowMin", 20), 0, 100);
    m_direction         = kodi::addon::GetSettingString("direction", "down");
    m_invertTrail       = kodi::addon::GetSettingBoolean("invertTrail", false);

    // Gravity
    m_gravityMode     = kodi::addon::GetSettingBoolean("gravityMode", false);
    m_autoRotateSpeed = std::clamp(kodi::addon::GetSettingInt("autoRotateSpeed", 30), 10, 100);
    m_autoRotateBend  = std::clamp(kodi::addon::GetSettingInt("autoRotateBend",  30), 5,  100);

    // Glitch core
    m_glitch            = kodi::addon::GetSettingBoolean("glitch", false);
    m_glitchRate        = std::clamp(kodi::addon::GetSettingInt("glitchRate", 20), 0, 100);
    m_glitchFlash       = kodi::addon::GetSettingBoolean("glitchFlash", true);
    m_glitchStutter     = kodi::addon::GetSettingBoolean("glitchStutter", true);
    m_glitchReverse     = kodi::addon::GetSettingBoolean("glitchReverse", false);
    m_glitchDirection   = kodi::addon::GetSettingBoolean("glitchDirection", false);
    m_glitchDirRate     = std::clamp(kodi::addon::GetSettingInt("glitchDirRate",   20),  0, 100);
    m_glitchDirMask     = std::clamp(kodi::addon::GetSettingInt("glitchDirMask",  255),  0, 255);
    m_glitchDirFade     = std::clamp(kodi::addon::GetSettingInt("glitchDirFade",   50),  0, 100);
    m_glitchDirSpeed    = std::clamp(kodi::addon::GetSettingInt("glitchDirSpeed",  50),  0, 100);
    m_glitchDirLength   = std::clamp(kodi::addon::GetSettingInt("glitchDirLength", 10),  1, 50);
    m_glitchRandomColor = kodi::addon::GetSettingBoolean("glitchRandomColor", false);

    // Glitch chaos
    m_glitchChaos                = kodi::addon::GetSettingBoolean("glitchChaos", false);
    m_glitchChaosFrequency       = std::clamp(kodi::addon::GetSettingInt("glitchChaosFrequency", 20), 0, 100);
    m_glitchChaosIntensity       = std::clamp(kodi::addon::GetSettingInt("glitchChaosIntensity", 50), 0, 100);
    m_glitchChaosSurge           = kodi::addon::GetSettingBoolean("glitchChaosSurge", true);
    m_glitchChaosScramble        = kodi::addon::GetSettingBoolean("glitchChaosScramble", true);
    m_glitchChaosFreeze          = kodi::addon::GetSettingBoolean("glitchChaosFreeze", true);
    m_glitchChaosSquareBurst     = kodi::addon::GetSettingBoolean("glitchChaosSquareBurst", true);
    m_glitchChaosSquareBurstSize = std::clamp(kodi::addon::GetSettingInt("glitchChaosSquareBurstSize", 5), 1, 20);
    m_glitchChaosRipple          = kodi::addon::GetSettingBoolean("glitchChaosRipple", true);
    m_glitchChaosWipe            = kodi::addon::GetSettingBoolean("glitchChaosWipe",   true);
    m_glitchChaosScatter         = kodi::addon::GetSettingBoolean("glitchChaosScatter", true);
    m_glitchChaosScatterRate     = std::clamp(kodi::addon::GetSettingInt("glitchChaosScatterRate",   30), 0, 100);
    m_glitchChaosScatterLength   = std::clamp(kodi::addon::GetSettingInt("glitchChaosScatterLength", 20), 1, 100);

    // Tap effects
    m_tapBurstCount      = std::clamp(kodi::addon::GetSettingInt("tapBurstCount",      25), 1, 100);
    m_tapBurstLength     = std::clamp(kodi::addon::GetSettingInt("tapBurstLength",      6), 1, 50);
    m_tapSpawnCount      = std::clamp(kodi::addon::GetSettingInt("tapSpawnCount",       6), 1, 50);
    m_tapSpawnLength     = std::clamp(kodi::addon::GetSettingInt("tapSpawnLength",     10), 1, 50);
    m_tapSquareBurstSize = std::clamp(kodi::addon::GetSettingInt("tapSquareBurstSize",  5), 1, 20);

    // Messages + subliminal
    m_messagesEnabled    = kodi::addon::GetSettingBoolean("messagesEnabled", false);
    m_messages           = kodi::addon::GetSettingString ("messages", "WAKE UP,FOLLOW THE WHITE RABBIT,THE MATRIX HAS YOU");
    m_messageInterval    = std::clamp(kodi::addon::GetSettingInt("messageInterval", 60), 5, 600);
    m_messageRandom      = kodi::addon::GetSettingBoolean("messageRandom", false);
    m_messageDirection   = kodi::addon::GetSettingString ("messageDirection", "horizontal-lr");
    m_messageFlash       = kodi::addon::GetSettingBoolean("messageFlash", true);
    m_messagePulse       = kodi::addon::GetSettingBoolean("messagePulse", true);
    m_subliminal         = kodi::addon::GetSettingBoolean("subliminal", false);
    m_subliminalInterval = std::clamp(kodi::addon::GetSettingInt("subliminalInterval", 30), 5, 600);
    m_subliminalDuration = std::clamp(kodi::addon::GetSettingInt("subliminalDuration",  3), 1, 60);
    m_subliminalStream   = kodi::addon::GetSettingBoolean("subliminalStream",  true);
    m_subliminalOverlay  = kodi::addon::GetSettingBoolean("subliminalOverlay", false);
    m_subliminalFlash    = kodi::addon::GetSettingBoolean("subliminalFlash",   true);

    // Depth
    m_depthEnabled   = kodi::addon::GetSettingBoolean("depthEnabled", false);
    m_depthIntensity = std::clamp(kodi::addon::GetSettingInt("depthIntensity", 50), 0, 100);
    m_depthOverlay   = kodi::addon::GetSettingBoolean("depthOverlay", false);

    // Multi-layer
    m_layersEnabled = kodi::addon::GetSettingBoolean("layersEnabled", false);

    // Kodi input

    if (m_onChanged) m_onChanged();
}

// Stage-by-name. Used by SetSetting() callbacks to update one field without a
// full refresh. Defensive: silently ignores unknown names.
void KodiConfigSource::stage(const std::string& n, int v) {
    if      (n == "fontSize")                    m_fontSize = std::clamp(v, 8, 64);
    else if (n == "fadeRate")                    m_fadeRate = std::clamp(v, 50, 99);
    else if (n == "glyphSpacing")                m_glyphSpacing = std::clamp(v, 30, 100);
    else if (n == "matrixSpeed")                 m_speed = static_cast<float>(std::clamp(v, 0, 100)) / 50.0f;
    else if (n == "density")                     m_density = static_cast<float>(std::clamp(v, 0, 100)) / 100.0f;
    else if (n == "trailLength")                 m_trailLength = std::clamp(v, 5, 120);
    else if (n == "glowFade")                    m_glowFade = std::clamp(v, 0, 100);
    else if (n == "depthGlowMin")                m_depthGlowMin = std::clamp(v, 0, 100);
    else if (n == "autoRotateSpeed")             m_autoRotateSpeed = std::clamp(v, 10, 100);
    else if (n == "autoRotateBend")              m_autoRotateBend = std::clamp(v, 5, 100);
    else if (n == "glitchRate")                  m_glitchRate = std::clamp(v, 0, 100);
    else if (n == "glitchDirRate")               m_glitchDirRate = std::clamp(v, 0, 100);
    else if (n == "glitchDirMask")               m_glitchDirMask = std::clamp(v, 0, 255);
    else if (n == "glitchDirFade")               m_glitchDirFade = std::clamp(v, 0, 100);
    else if (n == "glitchDirSpeed")              m_glitchDirSpeed = std::clamp(v, 0, 100);
    else if (n == "glitchDirLength")             m_glitchDirLength = std::clamp(v, 1, 50);
    else if (n == "glitchChaosFrequency")        m_glitchChaosFrequency = std::clamp(v, 0, 100);
    else if (n == "glitchChaosIntensity")        m_glitchChaosIntensity = std::clamp(v, 0, 100);
    else if (n == "glitchChaosSquareBurstSize")  m_glitchChaosSquareBurstSize = std::clamp(v, 1, 20);
    else if (n == "glitchChaosScatterRate")      m_glitchChaosScatterRate = std::clamp(v, 0, 100);
    else if (n == "glitchChaosScatterLength")    m_glitchChaosScatterLength = std::clamp(v, 1, 100);
    else if (n == "tapBurstCount")               m_tapBurstCount = std::clamp(v, 1, 100);
    else if (n == "tapBurstLength")              m_tapBurstLength = std::clamp(v, 1, 50);
    else if (n == "tapSpawnCount")               m_tapSpawnCount = std::clamp(v, 1, 50);
    else if (n == "tapSpawnLength")              m_tapSpawnLength = std::clamp(v, 1, 50);
    else if (n == "tapSquareBurstSize")          m_tapSquareBurstSize = std::clamp(v, 1, 20);
    else if (n == "messageInterval")             m_messageInterval = std::clamp(v, 5, 600);
    else if (n == "subliminalInterval")          m_subliminalInterval = std::clamp(v, 5, 600);
    else if (n == "subliminalDuration")          m_subliminalDuration = std::clamp(v, 1, 60);
    else if (n == "depthIntensity")              m_depthIntensity = std::clamp(v, 0, 100);
}

void KodiConfigSource::stage(const std::string& n, bool v) {
    if      (n == "glow")                    m_glow = v;
    else if (n == "depthGlow")               m_depthGlow = v;
    else if (n == "invertTrail")             m_invertTrail = v;
    else if (n == "gravityMode")             m_gravityMode = v;
    else if (n == "glitch")                  m_glitch = v;
    else if (n == "glitchFlash")             m_glitchFlash = v;
    else if (n == "glitchStutter")           m_glitchStutter = v;
    else if (n == "glitchReverse")           m_glitchReverse = v;
    else if (n == "glitchDirection")         m_glitchDirection = v;
    else if (n == "glitchRandomColor")       m_glitchRandomColor = v;
    else if (n == "glitchChaos")             m_glitchChaos = v;
    else if (n == "glitchChaosSurge")        m_glitchChaosSurge = v;
    else if (n == "glitchChaosScramble")     m_glitchChaosScramble = v;
    else if (n == "glitchChaosFreeze")       m_glitchChaosFreeze = v;
    else if (n == "glitchChaosSquareBurst")  m_glitchChaosSquareBurst = v;
    else if (n == "glitchChaosRipple")       m_glitchChaosRipple = v;
    else if (n == "glitchChaosWipe")         m_glitchChaosWipe = v;
    else if (n == "glitchChaosScatter")      m_glitchChaosScatter = v;
    else if (n == "messagesEnabled")         m_messagesEnabled = v;
    else if (n == "messageRandom")           m_messageRandom = v;
    else if (n == "messageFlash")            m_messageFlash = v;
    else if (n == "messagePulse")            m_messagePulse = v;
    else if (n == "subliminal")              m_subliminal = v;
    else if (n == "subliminalStream")        m_subliminalStream = v;
    else if (n == "subliminalOverlay")       m_subliminalOverlay = v;
    else if (n == "subliminalFlash")         m_subliminalFlash = v;
    else if (n == "depthEnabled")            m_depthEnabled = v;
    else if (n == "depthOverlay")            m_depthOverlay = v;
    else if (n == "layersEnabled")           m_layersEnabled = v;
}

void KodiConfigSource::stage(const std::string& n, float v) {
    if      (n == "matrixSpeed")  m_speed = v;
    else if (n == "density")      m_density = v;
}

void KodiConfigSource::stage(const std::string& n, const std::string& v) {
    if      (n == "colorMode")        m_colorMode = v;
    else if (n == "color")            m_color = parseColor(v);
    else if (n == "charset")          m_charset = v;
    else if (n == "direction")        m_direction = v;
    else if (n == "messages")         m_messages = v;
    else if (n == "messageDirection") m_messageDirection = v;
}

}  // namespace matrix_kodi
