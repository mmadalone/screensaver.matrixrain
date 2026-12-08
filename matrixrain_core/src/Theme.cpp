// Copyright (c) 2026 madalone. Christmas themes (see Theme.h).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/Theme.h"

#include <algorithm>
#include <iterator>
#include <vector>

namespace matrixrain {

namespace {

// Override rows. tools/settings_check.py (add-on ctest) reads the Look/LookS/Full/FullS lines of this file and
// checks every id, type and value against resources/settings.xml: keep one row per line in this form.
constexpr SettingOverride Look(const char* id, int value) { return {id, value, nullptr, false}; }
constexpr SettingOverride LookS(const char* id, const char* text) { return {id, 0, text, false}; }
constexpr SettingOverride Full(const char* id, int value) { return {id, value, nullptr, true}; }
constexpr SettingOverride FullS(const char* id, const char* text) { return {id, 0, text, true}; }

// The calm base every full look starts from (themeOverrides puts it first; a theme's own row for the same id comes
// later and wins): down, no gravity, no glitches, no chaos, no bursts, messages now and then in random order.
constexpr SettingOverride kCalmBase[] = {
    FullS("direction", "down"),
    Full("invertTrail", false),
    Full("gravityMode", false),
    Full("glow", true),
    Full("glitch", false),
    Full("glitchChaos", false),
    Full("burstsEnabled", false),
    Full("messagesEnabled", true),
    Full("messageInterval", 20),
    Full("messageRandom", true),
    Full("messageFlash", true),
    Full("messagePulse", false),
    Full("subliminal", false),
};

// Snowfall: snowflakes and stars in white and ice blue, drifting slowly with short trails; on the Rain layers small
// far flakes and big near ones.
constexpr SettingOverride kSnowfall[] = {
    LookS("colorMode", "snow"),
    LookS("charset", "snow"),
    Full("matrixSpeed", 20),
    Full("trailLength", 6),
    Full("fadeRate", 82),
    Full("glowFade", 35),
    Full("layersEnabled", true),
};

// Candy Cane: the katakana rain in red, white and green columns, with a few glitches.
constexpr SettingOverride kCandyCane[] = {
    LookS("colorMode", "candy"),
    FullS("charset", "katakana"),
    Full("matrixSpeed", 50),
    Full("trailLength", 25),
    Full("fadeRate", 88),
    Full("glowFade", 65),
    Full("glitch", true),
    Full("glitchRate", 10),
};

// Christmas Lights: columns like strings of fairy lights (gold, red, green, blue, magenta), slow, with twinkling
// flashes and multicoloured rings and squares popping up like bulbs.
constexpr SettingOverride kChristmasLights[] = {
    LookS("colorMode", "lights"),
    FullS("charset", "katakana"),
    Full("matrixSpeed", 30),
    Full("trailLength", 20),
    Full("fadeRate", 88),
    Full("glowFade", 70),
    Full("glitchChaos", true),
    Full("glitchChaosFrequency", 15),
    Full("glitchChaosIntensity", 40),
    Full("glitchChaosSurge", true),
    Full("glitchChaosScramble", false),
    Full("glitchChaosFreeze", false),
    Full("glitchChaosSquareBurst", true),
    Full("glitchChaosRipple", true),
    Full("glitchChaosWipe", false),
    Full("glitchChaosScatter", false),
    Full("burstsEnabled", true),
    Full("burstInterval", 6),
    Full("burstRandomize", false),
    Full("burstScatter", true),
    Full("burstFlash", true),
    Full("burstScramble", false),
    Full("burstSpawn", false),
    Full("burstMessage", false),
    Full("burstSquare", true),
    Full("burstRipple", true),
    Full("burstWipe", false),
};

// Season's Greetings: gold rain, greetings every few seconds with flash and pulse, and quick subliminal ones.
constexpr SettingOverride kSeasonsGreetings[] = {
    LookS("colorMode", "custom"),
    LookS("color", "FFFFC83C"),
    FullS("charset", "katakana"),
    Full("matrixSpeed", 40),
    Full("trailLength", 25),
    Full("fadeRate", 88),
    Full("glowFade", 65),
    Full("messageInterval", 8),
    Full("messagePulse", true),
    Full("subliminal", true),
    Full("subliminalInterval", 20),
};

template <std::size_t N>
std::vector<SettingOverride> withCalmBase(const SettingOverride (&rows)[N]) {
    std::vector<SettingOverride> out(std::begin(kCalmBase), std::end(kCalmBase));
    out.insert(out.end(), std::begin(rows), std::end(rows));
    return out;
}

}  // namespace

ThemeMode themeModeFromId(std::string_view id) {
    if (id == "always") return ThemeMode::Always;
    if (id == "season") return ThemeMode::InSeason;
    if (id == "rotate") return ThemeMode::InSeasonRotate;
    return ThemeMode::Off;
}

Theme themeFromId(std::string_view id) {
    if (id == "snowfall") return Theme::Snowfall;
    if (id == "candycane") return Theme::CandyCane;
    if (id == "lights") return Theme::ChristmasLights;
    if (id == "greetings") return Theme::SeasonsGreetings;
    return Theme::None;
}

ThemeScope themeScopeFromId(std::string_view id) {
    return id == "colours" ? ThemeScope::ColoursOnly : ThemeScope::FullLook;
}

const char* themeId(Theme theme) {
    switch (theme) {
        case Theme::Snowfall:         return "snowfall";
        case Theme::CandyCane:        return "candycane";
        case Theme::ChristmasLights:  return "lights";
        case Theme::SeasonsGreetings: return "greetings";
        case Theme::None:             break;
    }
    return "none";
}

bool inSeason(const LocalDate& today, DayMonth start, DayMonth end) {
    const int t = today.month * 100 + today.day;
    const int s = start.month * 100 + start.day;
    const int e = end.month * 100 + end.day;
    return (s <= e) ? (t >= s && t <= e) : (t >= s || t <= e);
}

int daysIntoSeason(const LocalDate& today, DayMonth start) {
    auto startIn = [&](int year) {
        const int month = std::clamp(start.month, 1, 12);
        return LocalDate{year, month, std::clamp(start.day, 1, daysInMonth(year, month))};
    };
    LocalDate s = startIn(today.year);
    if (daysBetween(s, today) < 0) s = startIn(today.year - 1);
    return daysBetween(s, today);
}

Theme activeTheme(ThemeMode mode, Theme chosen, DayMonth start, DayMonth end, const LocalDate& today) {
    switch (mode) {
        case ThemeMode::Off:
            return Theme::None;
        case ThemeMode::Always:
            return chosen;
        case ThemeMode::InSeason:
            return inSeason(today, start, end) ? chosen : Theme::None;
        case ThemeMode::InSeasonRotate:
            if (!inSeason(today, start, end)) return Theme::None;
            return static_cast<Theme>(1 + daysIntoSeason(today, start) % THEME_COUNT);
    }
    return Theme::None;
}

std::vector<SettingOverride> themeOverrides(Theme theme) {
    switch (theme) {
        case Theme::Snowfall:         return withCalmBase(kSnowfall);
        case Theme::CandyCane:        return withCalmBase(kCandyCane);
        case Theme::ChristmasLights:  return withCalmBase(kChristmasLights);
        case Theme::SeasonsGreetings: return withCalmBase(kSeasonsGreetings);
        case Theme::None:             break;
    }
    return {};
}

const char* christmasGreetings() {
    return "MERRY CHRISTMAS,HO HO HO,SEASONS GREETINGS,HAPPY HOLIDAYS,"
           "FELIZ NAVIDAD,FELICES FIESTAS,"
           "BON NADAL,BONES FESTES";
}

std::string christmasCountdownMessages(const LocalDate& today) {
    const int m = today.month, d = today.day;
    if (m == 12 && d >= 24 && d <= 26) return "MERRY CHRISTMAS,FELIZ NAVIDAD,BON NADAL";
    if ((m == 12 && d >= 27) || (m == 1 && d == 1)) {
        const int newYear = (m == 12) ? today.year + 1 : today.year;
        return "HAPPY NEW YEAR,FELIZ " + std::to_string(newYear) + ",BON ANY NOU";
    }
    if (m <= 2) return std::string();  // Christmas is over
    return "{25-12|MERRY CHRISTMAS} DAY/DAYS TO CHRISTMAS,"
           "FALTA/FALTAN {25-12|FELIZ NAVIDAD} DIA/DIAS PARA NAVIDAD,"
           "FALTA/FALTEN {25-12|BON NADAL} DIA/DIES PER NADAL";
}

std::string themeMessages(Theme theme, ThemeScope scope, bool countdown, std::string_view ownMessages,
                          const LocalDate& today) {
    if (theme == Theme::None) return std::string(ownMessages);
    std::string out;
    auto add = [&out](std::string_view list) {
        if (list.empty()) return;
        if (!out.empty()) out += ',';
        out.append(list);
    };
    if (scope == ThemeScope::ColoursOnly) add(ownMessages);
    add(christmasGreetings());
    if (countdown) add(christmasCountdownMessages(today));
    return out;
}

}  // namespace matrixrain
