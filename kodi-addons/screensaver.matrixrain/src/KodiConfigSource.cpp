// SPDX-License-Identifier: GPL-2.0-or-later
#include "KodiConfigSource.h"

#include <kodi/AddonBase.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace matrix_kodi {

// ---------------------------------------------------------------------------------------------------------------
// The settings table. One row per setting of resources/settings.xml: id, type, default, range (integers), effect.
// Keep it in step with settings.xml (tools/settings_check.py, run by ctest, compares them).
// ---------------------------------------------------------------------------------------------------------------

struct KodiConfigSource::SettingDesc {
    enum Kind : uint8_t { Int, Bool, Str };
    const char* id;
    Kind        kind;
    int         defInt;   // Int: default; Bool: 0/1
    int         minInt;   // Int only
    int         maxInt;   // Int only
    const char* defStr;   // Str only
    unsigned    effect;   // Effect flags
    int KodiConfigSource::*         intField;
    bool KodiConfigSource::*        boolField;
    std::string KodiConfigSource::* strField;
    int         boolIndex;  // >= 0: element of the m_glitchDirs array instead of boolField
};

struct SettingTable {
    using D = KodiConfigSource::SettingDesc;
    using K = KodiConfigSource;
    static constexpr unsigned A = K::kRebuildAtlas;
    // A theme setting: the theme is picked again, which can change the glyph images and switch the Rain layers
    static constexpr unsigned T = K::kRebuildAtlas | K::kLayersToggle | K::kTheme;

    static constexpr D I(const char* id, int def, int lo, int hi, int K::*f, unsigned eff = 0) {
        return D{id, D::Int, def, lo, hi, nullptr, eff, f, nullptr, nullptr, -1};
    }
    static constexpr D B(const char* id, bool def, bool K::*f, unsigned eff = 0) {
        return D{id, D::Bool, def ? 1 : 0, 0, 1, nullptr, eff, nullptr, f, nullptr, -1};
    }
    static constexpr D Dir(const char* id, int index) {  // one of the eight glitch-trail direction switches
        return D{id, D::Bool, 1, 0, 1, nullptr, 0, nullptr, nullptr, nullptr, index};
    }
    static constexpr D S(const char* id, const char* def, std::string K::*f, unsigned eff = 0) {
        return D{id, D::Str, 0, 0, 0, def, eff, nullptr, nullptr, f, -1};
    }

    // The table, defined below the struct (its helpers' default arguments need the complete struct)
    static const D kSettings[];

    static const D* find(const std::string& id);
    // The row number of a setting the code knows to be in the table
    static std::size_t rowOf(const char* id) { return static_cast<std::size_t>(find(id) - kSettings); }

    static void setInt(K& k, const D& d, int v) { k.*(d.intField) = std::clamp(v, d.minInt, d.maxInt); }
    static void setBool(K& k, const D& d, bool v) {
        if (d.boolIndex >= 0) k.m_glitchDirs[d.boolIndex] = v;
        else k.*(d.boolField) = v;
    }
    static void setStr(K& k, const D& d, const std::string& v) { k.*(d.strField) = v; }

    // A stored value into the row's field
    static void setStored(K& k, const D& d, const K::Stored& v) {
        switch (d.kind) {
            case D::Int:  setInt(k, d, v.i); break;
            case D::Bool: setBool(k, d, v.i != 0); break;
            case D::Str:  setStr(k, d, v.s); break;
        }
    }
};

// The ranges are the engine's: a slider never offers a value the engine would clamp (1.0.0 did).
const SettingTable::D SettingTable::kSettings[] = {
    // Christmas themes
    S("themeMode", "season", &K::m_themeMode, T),
    S("theme", "snowfall", &K::m_theme, T),
    S("themeScope", "full", &K::m_themeScope, T),
    B("christmasCountdown", true, &K::m_christmasCountdown, T),
    I("seasonStartDay", 1, 1, 31, &K::m_seasonStartDay, T),
    I("seasonStartMonth", 12, 1, 12, &K::m_seasonStartMonth, T),
    I("seasonEndDay", 6, 1, 31, &K::m_seasonEndDay, T),
    I("seasonEndMonth", 1, 1, 12, &K::m_seasonEndMonth, T),
    // General -> Palette
    S("colorMode", "green", &K::m_colorMode, A),
    S("color", "FF00FF41", &K::m_color, A),
    // General -> Motion
    I("matrixSpeed", 50, 0, 100, &K::m_matrixSpeed),
    I("density", 70, 0, 100, &K::m_density),
    I("trailLength", 25, 5, 120, &K::m_trailLength),
    B("glow", true, &K::m_glow),
    I("glowFade", 65, 0, 100, &K::m_glowFade),
    B("depthGlow", false, &K::m_depthGlow),
    I("depthGlowMin", 20, 0, 100, &K::m_depthGlowMin),
    S("direction", "down", &K::m_direction),
    B("invertTrail", false, &K::m_invertTrail),
    // General -> Gravity
    B("gravityMode", false, &K::m_gravityMode),
    I("autoRotateSpeed", 30, 10, 100, &K::m_autoRotateSpeed),
    I("autoRotateBend", 30, 5, 100, &K::m_autoRotateBend),
    // Glyphs
    S("charset", "katakana", &K::m_charset, A),
    I("fontSize", 28, 8, 64, &K::m_fontSize, A),
    I("fadeRate", 88, 50, 99, &K::m_fadeRate, A),
    I("glyphSpacing", 100, 30, 100, &K::m_glyphSpacing, A),
    // Effects -> Glitch
    B("glitch", false, &K::m_glitch),
    I("glitchRate", 20, 1, 100, &K::m_glitchRate),
    B("glitchFlash", true, &K::m_glitchFlash),
    B("glitchStutter", true, &K::m_glitchStutter),
    B("glitchReverse", false, &K::m_glitchReverse),
    B("glitchRandomColor", false, &K::m_glitchRandomColor),
    B("glitchDirection", false, &K::m_glitchDirection),
    I("glitchDirRate", 20, 1, 100, &K::m_glitchDirRate),
    // GlitchEngine's direction order (s_allDirs): down, up, right, left, down-right, down-left, up-right, up-left
    Dir("glitchDirDown", 0),
    Dir("glitchDirUp", 1),
    Dir("glitchDirRight", 2),
    Dir("glitchDirLeft", 3),
    Dir("glitchDirDownRight", 4),
    Dir("glitchDirDownLeft", 5),
    Dir("glitchDirUpRight", 6),
    Dir("glitchDirUpLeft", 7),
    I("glitchDirFade", 50, 0, 100, &K::m_glitchDirFade),
    I("glitchDirSpeed", 50, 10, 100, &K::m_glitchDirSpeed),
    I("glitchDirLength", 10, 3, 30, &K::m_glitchDirLength),
    // Effects -> Chaos
    B("glitchChaos", false, &K::m_glitchChaos),
    I("glitchChaosFrequency", 20, 1, 100, &K::m_glitchChaosFrequency),
    I("glitchChaosIntensity", 50, 1, 100, &K::m_glitchChaosIntensity),
    B("glitchChaosSurge", true, &K::m_glitchChaosSurge),
    B("glitchChaosScramble", true, &K::m_glitchChaosScramble),
    B("glitchChaosFreeze", true, &K::m_glitchChaosFreeze),
    B("glitchChaosSquareBurst", true, &K::m_glitchChaosSquareBurst),
    I("glitchChaosSquareBurstSize", 5, 2, 10, &K::m_glitchChaosSquareBurstSize),
    B("glitchChaosRipple", true, &K::m_glitchChaosRipple),
    B("glitchChaosWipe", true, &K::m_glitchChaosWipe),
    I("glitchChaosWipeSpeed", 100, 50, 600, &K::m_glitchChaosWipeSpeed),
    B("glitchChaosScatter", true, &K::m_glitchChaosScatter),
    I("glitchChaosScatterRate", 30, 1, 100, &K::m_glitchChaosScatterRate),
    I("glitchChaosScatterLength", 20, 3, 40, &K::m_glitchChaosScatterLength),
    // Effects -> Random bursts
    B("burstsEnabled", false, &K::m_burstsEnabled),
    I("burstInterval", 20, 5, 300, &K::m_burstInterval),
    B("burstScatter", true, &K::m_burstScatter),
    I("tapBurstCount", 25, 10, 50, &K::m_tapBurstCount),
    I("tapBurstLength", 6, 2, 15, &K::m_tapBurstLength),
    B("burstFlash", true, &K::m_burstFlash),
    B("burstScramble", true, &K::m_burstScramble),
    B("burstSpawn", true, &K::m_burstSpawn),
    I("tapSpawnCount", 6, 2, 12, &K::m_tapSpawnCount),
    I("tapSpawnLength", 10, 3, 20, &K::m_tapSpawnLength),
    B("burstMessage", true, &K::m_burstMessage),
    B("burstSquare", true, &K::m_burstSquare),
    I("tapSquareBurstSize", 5, 2, 10, &K::m_tapSquareBurstSize),
    B("burstRipple", true, &K::m_burstRipple),
    B("burstWipe", false, &K::m_burstWipe),
    I("tapWipeSpeed", 100, 50, 600, &K::m_tapWipeSpeed),
    B("burstRandomize", false, &K::m_burstRandomize),
    I("burstChance", 50, 10, 90, &K::m_burstChance),
    // Effects -> Color layers, Rain layers
    B("depthEnabled", false, &K::m_depthEnabled, A),
    I("depthIntensity", 50, 10, 100, &K::m_depthIntensity, A),
    B("depthOverlay", false, &K::m_depthOverlay),
    B("layersEnabled", false, &K::m_layersEnabled, A | K::kLayersToggle),
    // Messages
    B("messagesEnabled", false, &K::m_messagesEnabled),
    S("messages", "WAKE UP,FOLLOW THE WHITE RABBIT,THE MATRIX HAS YOU", &K::m_messages),
    I("messageInterval", 10, 5, 120, &K::m_messageInterval),
    B("messageRandom", false, &K::m_messageRandom),
    S("messageDirection", "horizontal-lr", &K::m_messageDirection),
    B("messageFlash", true, &K::m_messageFlash),
    B("messagePulse", true, &K::m_messagePulse),
    B("subliminal", false, &K::m_subliminal),
    I("subliminalInterval", 30, 1, 30, &K::m_subliminalInterval),
    I("subliminalDuration", 3, 2, 40, &K::m_subliminalDuration),
    B("subliminalStream", true, &K::m_subliminalStream),
    B("subliminalOverlay", false, &K::m_subliminalOverlay),
    B("subliminalFlash", true, &K::m_subliminalFlash),
};

const SettingTable::D* SettingTable::find(const std::string& id) {
    for (const D& d : kSettings)
        if (id == d.id) return &d;
    return nullptr;
}

int KodiConfigSource::settingCount() { return static_cast<int>(std::size(SettingTable::kSettings)); }

KodiConfigSource::KodiConfigSource() : m_stored(std::size(SettingTable::kSettings)) {
    // Until the first refresh: every row at its default
    for (std::size_t r = 0; r < m_stored.size(); ++r) {
        const SettingDesc& d = SettingTable::kSettings[r];
        if (d.kind == SettingDesc::Str) m_stored[r].s = d.defStr;
        else m_stored[r].i = d.defInt;
    }
}

void KodiConfigSource::refreshFromKodi(const matrixrain::LocalDate& today) {
    for (std::size_t r = 0; r < m_stored.size(); ++r) {
        const SettingDesc& d = SettingTable::kSettings[r];
        Stored& v = m_stored[r];
        switch (d.kind) {
            case SettingDesc::Int:
                v.i = std::clamp(kodi::addon::GetSettingInt(d.id, d.defInt), d.minInt, d.maxInt);
                break;
            case SettingDesc::Bool:
                v.i = kodi::addon::GetSettingBoolean(d.id, d.defInt != 0) ? 1 : 0;
                break;
            case SettingDesc::Str:
                v.s = kodi::addon::GetSettingString(d.id, d.defStr);
                break;
        }
        if (d.effect & kTheme) SettingTable::setStored(*this, d, v);  // pickTheme reads these fields
    }
    m_today = today;
    pickTheme();
    recomputeEffective();
    if (m_onChanged) m_onChanged();
}

unsigned KodiConfigSource::apply(const std::string& name, const kodi::addon::CSettingValue& value) {
    const SettingDesc* d = SettingTable::find(name);
    if (d == nullptr) return kUnknown;
    Stored& v = m_stored[static_cast<std::size_t>(d - SettingTable::kSettings)];
    switch (d->kind) {
        case SettingDesc::Int:  v.i = std::clamp(value.GetInt(), d->minInt, d->maxInt); break;
        case SettingDesc::Bool: v.i = value.GetBoolean() ? 1 : 0; break;
        case SettingDesc::Str:  v.s = value.GetString(); break;
    }
    if (d->effect & kTheme) {
        SettingTable::setStored(*this, *d, v);
        pickTheme();
    }
    recomputeEffective();
    return d->effect;
}

void KodiConfigSource::setToday(const matrixrain::LocalDate& today) {
    m_today = today;
    recomputeEffective();
}

void KodiConfigSource::pickTheme() {
    m_activeTheme = matrixrain::activeTheme(
        matrixrain::themeModeFromId(m_themeMode), matrixrain::themeFromId(m_theme),
        matrixrain::DayMonth{m_seasonStartDay, m_seasonStartMonth},
        matrixrain::DayMonth{m_seasonEndDay, m_seasonEndMonth}, m_today);
}

void KodiConfigSource::recomputeEffective() {
    // 1. The owner's values
    for (std::size_t r = 0; r < m_stored.size(); ++r)
        SettingTable::setStored(*this, SettingTable::kSettings[r], m_stored[r]);

    // 2. The theme's, in order (a later row for the same setting wins); full-look rows only in that scope
    const matrixrain::ThemeScope scope = matrixrain::themeScopeFromId(m_themeScope);
    for (const matrixrain::SettingOverride& o : matrixrain::themeOverrides(m_activeTheme)) {
        if (o.fullLookOnly && scope != matrixrain::ThemeScope::FullLook) continue;
        const SettingDesc* d = SettingTable::find(o.id);
        if (d == nullptr || (d->effect & kTheme)) continue;  // tools/settings_check.py rules both out
        Stored v;
        if (o.text != nullptr) v.s = o.text;
        else v.i = o.value;
        if ((d->kind == SettingDesc::Str) != (o.text != nullptr)) continue;  // type mismatch: also checked there
        SettingTable::setStored(*this, *d, v);
    }

    // 3. The messages: the theme's list (greetings, Christmas countdown in season), countdown tokens expanded
    const bool countdown = m_activeTheme != matrixrain::Theme::None && m_christmasCountdown &&
                           matrixrain::inSeason(m_today, matrixrain::DayMonth{m_seasonStartDay, m_seasonStartMonth},
                                                matrixrain::DayMonth{m_seasonEndDay, m_seasonEndMonth});
    const std::string& own = m_stored[SettingTable::rowOf("messages")].s;
    m_messages = matrixrain::expandMessageList(
        matrixrain::themeMessages(m_activeTheme, scope, countdown, own, m_today), m_today, &m_malformedMessages);
}

int KodiConfigSource::glitchDirMask() const {
    int mask = 0;
    for (int i = 0; i < 8; ++i)
        if (m_glitchDirs[i]) mask |= 1 << i;
    // At least one direction stays on (the remote's rule): all switched off means "down" only, as the engine's
    // 1..255 clamp would give.
    return mask != 0 ? mask : 1;
}

matrixrain::BurstConfig KodiConfigSource::burstConfig() const {
    matrixrain::BurstConfig c;
    c.effects.burst = m_burstScatter;
    c.effects.flash = m_burstFlash;
    c.effects.scramble = m_burstScramble;
    c.effects.spawn = m_burstSpawn;
    c.effects.message = m_burstMessage;
    c.effects.squareBurst = m_burstSquare;
    c.effects.ripple = m_burstRipple;
    c.effects.wipe = m_burstWipe;
    c.randomize = m_burstRandomize;
    c.chance = m_burstChance;
    return c;
}

matrixrain::Color KodiConfigSource::parseColor(const std::string& hex) {
    constexpr matrixrain::Color kFallback{0x00, 0xFF, 0x41};
    std::string body = (!hex.empty() && hex[0] == '#') ? hex.substr(1) : hex;
    if (body.size() != 6 && body.size() != 8) return kFallback;
    auto nibble = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        const char lc = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (lc >= 'a' && lc <= 'f') return 10 + (lc - 'a');
        return -1;
    };
    auto byteAt = [&](size_t i) -> int {
        const int hi = nibble(body[i]), lo = nibble(body[i + 1]);
        return (hi < 0 || lo < 0) ? -1 : (hi << 4) | lo;
    };
    const size_t off = (body.size() == 8) ? 2 : 0;  // AARRGGBB: the alpha comes first
    const int a = (off == 2) ? byteAt(0) : 255;
    const int r = byteAt(off), g = byteAt(off + 2), b = byteAt(off + 4);
    if (a < 0 || r < 0 || g < 0 || b < 0) return kFallback;
    return matrixrain::Color{static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b),
                             static_cast<uint8_t>(a)};
}

}  // namespace matrix_kodi
