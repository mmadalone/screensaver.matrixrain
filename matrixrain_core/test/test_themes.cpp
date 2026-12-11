// Copyright (c) 2026 madalone. Christmas themes: season window, which theme is on, the theme messages.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The theme setting values themselves (ids, types, ranges, list values) are checked against settings.xml by the
// add-on's tools/settings_check.py.

#include "TestHarness.h"

#include "matrixrain/Charsets.h"
#include "matrixrain/Countdown.h"
#include "matrixrain/Theme.h"

#include <map>
#include <set>
#include <string>

using matrixrain::DayMonth;
using matrixrain::LocalDate;
using matrixrain::Theme;
using matrixrain::ThemeMode;
using matrixrain::ThemeScope;

namespace {
constexpr DayMonth kStart{1, 12}, kEnd{6, 1};  // the defaults: 1 December - 6 January
}

TEST_CASE(seasonWindowWrapsNewYear) {
    CHECK(matrixrain::inSeason(LocalDate{2026, 12, 1}, kStart, kEnd));
    CHECK(matrixrain::inSeason(LocalDate{2026, 12, 31}, kStart, kEnd));
    CHECK(matrixrain::inSeason(LocalDate{2027, 1, 1}, kStart, kEnd));
    CHECK(matrixrain::inSeason(LocalDate{2027, 1, 6}, kStart, kEnd));
    CHECK(!matrixrain::inSeason(LocalDate{2027, 1, 7}, kStart, kEnd));
    CHECK(!matrixrain::inSeason(LocalDate{2026, 11, 30}, kStart, kEnd));
    CHECK(!matrixrain::inSeason(LocalDate{2026, 7, 15}, kStart, kEnd));
    // a window inside one year
    CHECK(matrixrain::inSeason(LocalDate{2026, 12, 10}, DayMonth{1, 12}, DayMonth{26, 12}));
    CHECK(!matrixrain::inSeason(LocalDate{2026, 12, 27}, DayMonth{1, 12}, DayMonth{26, 12}));
}

TEST_CASE(daysIntoSeasonCountsFromLatestStart) {
    CHECK_EQ(matrixrain::daysIntoSeason(LocalDate{2026, 12, 1}, kStart), 0);
    CHECK_EQ(matrixrain::daysIntoSeason(LocalDate{2026, 12, 8}, kStart), 7);
    CHECK_EQ(matrixrain::daysIntoSeason(LocalDate{2027, 1, 6}, kStart), 36);  // started last year
    // 31 November does not exist: counts from 30 November
    CHECK_EQ(matrixrain::daysIntoSeason(LocalDate{2026, 12, 1}, DayMonth{31, 11}), 1);
}

TEST_CASE(activeThemeByMode) {
    const LocalDate inside{2026, 12, 8}, outside{2026, 7, 1};
    CHECK(matrixrain::activeTheme(ThemeMode::Off, Theme::Snowfall, kStart, kEnd, inside) == Theme::None);
    CHECK(matrixrain::activeTheme(ThemeMode::Always, Theme::CandyCane, kStart, kEnd, outside) == Theme::CandyCane);
    CHECK(matrixrain::activeTheme(ThemeMode::InSeason, Theme::Snowfall, kStart, kEnd, inside) == Theme::Snowfall);
    CHECK(matrixrain::activeTheme(ThemeMode::InSeason, Theme::Snowfall, kStart, kEnd, outside) == Theme::None);
    CHECK(matrixrain::activeTheme(ThemeMode::InSeasonRotate, Theme::Snowfall, kStart, kEnd, outside) == Theme::None);
}

TEST_CASE(rotationTakesTurnsDayByDay) {
    const Theme order[] = {Theme::Snowfall, Theme::CandyCane, Theme::ChristmasLights, Theme::SeasonsGreetings};
    for (int d = 0; d < 36; ++d) {
        LocalDate day{2026, 12, 1 + d};
        if (d >= 31) day = LocalDate{2027, 1, d - 30};
        const Theme t = matrixrain::activeTheme(ThemeMode::InSeasonRotate, Theme::Snowfall, kStart, kEnd, day);
        CHECK_MSG(t == order[d % 4], "day " + std::to_string(d));
    }
}

TEST_CASE(settingIdsMapToEnums) {
    CHECK(matrixrain::themeModeFromId("season") == ThemeMode::InSeason);
    CHECK(matrixrain::themeModeFromId("rotate") == ThemeMode::InSeasonRotate);
    CHECK(matrixrain::themeModeFromId("always") == ThemeMode::Always);
    CHECK(matrixrain::themeModeFromId("bogus") == ThemeMode::Off);
    for (Theme t : {Theme::Snowfall, Theme::CandyCane, Theme::ChristmasLights, Theme::SeasonsGreetings})
        CHECK(matrixrain::themeFromId(matrixrain::themeId(t)) == t);
    CHECK(matrixrain::themeFromId("none") == Theme::None);
    CHECK(matrixrain::themeScopeFromId("colours") == ThemeScope::ColoursOnly);
    CHECK(matrixrain::themeScopeFromId("full") == ThemeScope::FullLook);
}

// Every theme changes the colours in both scopes, never font size, glyph spacing or density, and no id appears twice
// within the colours-only scope.
TEST_CASE(themeOverridesKeepTheOwnersSizes) {
    for (Theme t : {Theme::Snowfall, Theme::CandyCane, Theme::ChristmasLights, Theme::SeasonsGreetings}) {
        const auto rows = matrixrain::themeOverrides(t);
        CHECK(!rows.empty());
        bool coloursInBothScopes = false;
        std::set<std::string> lookIds;
        for (const auto& o : rows) {
            const std::string id = o.id;
            CHECK_MSG(id != "fontSize" && id != "glyphSpacing" && id != "density", id);
            if (id == "colorMode" && !o.fullLookOnly) coloursInBothScopes = true;
            if (!o.fullLookOnly) CHECK_MSG(lookIds.insert(id).second, "duplicate colours-scope id " + id);
        }
        CHECK_MSG(coloursInBothScopes, matrixrain::themeId(t));
    }
    CHECK(matrixrain::themeOverrides(Theme::None).empty());
}

// Greetings and countdown texts use only characters the message engine can draw
TEST_CASE(themeTextsUseTheMessageAlphabet) {
    auto drawable = [](const std::string& csv) {
        for (char c : csv)
            if (c != ',' && matrixrain::CHARS_MESSAGE.find(static_cast<char32_t>(c)) == std::u32string::npos)
                return false;
        return true;
    };
    CHECK(drawable(matrixrain::christmasGreetings()));
    for (int d = 1; d <= 31; ++d) {
        const LocalDate day{2026, 12, d};
        const std::string expanded = matrixrain::expandMessageList(matrixrain::christmasCountdownMessages(day), day);
        CHECK_MSG(drawable(expanded) && !expanded.empty(), "12-" + std::to_string(d) + ": " + expanded);
    }
}

TEST_CASE(christmasCountdownByDate) {
    auto expanded = [](LocalDate d) {
        return matrixrain::expandMessageList(matrixrain::christmasCountdownMessages(d), d);
    };
    CHECK_EQ(expanded(LocalDate{2026, 12, 8}),
             std::string("17 DAYS TO CHRISTMAS,FALTAN 17 DIAS PARA NAVIDAD,FALTEN 17 DIES PER NADAL"));
    CHECK_EQ(expanded(LocalDate{2026, 12, 23}),
             std::string("2 DAYS TO CHRISTMAS,FALTAN 2 DIAS PARA NAVIDAD,FALTEN 2 DIES PER NADAL"));
    CHECK_EQ(expanded(LocalDate{2026, 12, 25}), std::string("MERRY CHRISTMAS,FELIZ NAVIDAD,BON NADAL"));
    CHECK_EQ(expanded(LocalDate{2026, 12, 31}), std::string("HAPPY NEW YEAR,FELIZ 2027,BON ANY NOU"));
    CHECK_EQ(expanded(LocalDate{2027, 1, 1}), std::string("HAPPY NEW YEAR,FELIZ 2027,BON ANY NOU"));
    CHECK(expanded(LocalDate{2027, 1, 5}).empty());
    CHECK_EQ(expanded(LocalDate{2026, 11, 24}).substr(0, 22), std::string("31 DAYS TO CHRISTMAS,F"));
}

TEST_CASE(themeMessagesByScope) {
    const LocalDate dec8{2026, 12, 8};
    const std::string own = "WAKE UP";
    CHECK_EQ(matrixrain::themeMessages(Theme::None, ThemeScope::FullLook, true, own, dec8), own);
    const std::string full = matrixrain::themeMessages(Theme::Snowfall, ThemeScope::FullLook, false, own, dec8);
    CHECK_EQ(full, std::string(matrixrain::christmasGreetings()));
    const std::string colours = matrixrain::themeMessages(Theme::Snowfall, ThemeScope::ColoursOnly, true, own, dec8);
    CHECK(colours.rfind("WAKE UP,MERRY CHRISTMAS", 0) == 0);
    CHECK(colours.find("{25-12|") != std::string::npos);  // countdown tokens, expanded by the caller
    // empty own messages: no leading comma
    CHECK(matrixrain::themeMessages(Theme::CandyCane, ThemeScope::ColoursOnly, false, "", dec8)[0] != ',');
}

// Snowfall's characters stay Matrix code: the katakana, with a snowflake about one character in 15
TEST_CASE(snowCharsetIsKatakanaWithRareFlakes) {
    const std::u32string& snow = matrixrain::charsetString("snow");
    CHECK(snow.compare(0, matrixrain::CHARS_KATAKANA.size(), matrixrain::CHARS_KATAKANA) == 0);
    int flakes = 0;
    for (char32_t c : snow)
        if (c >= U'❄' && c <= U'❆') ++flakes;
    CHECK_EQ(flakes, static_cast<int>(snow.size() - matrixrain::CHARS_KATAKANA.size()));
    CHECK(flakes * 12 <= static_cast<int>(snow.size()) && flakes * 20 >= static_cast<int>(snow.size()));
}

// Settings that only work together: Chaos runs only with Glitch on, subliminal messages show only in the stream or as
// an overlay. A theme that turns one on in its full look must turn on what it needs (up to 1.2.0's first build
// Christmas Lights turned Chaos on with Glitch off, so its twinkle never fired).
TEST_CASE(themesTurnOnWhatTheirEffectsNeed) {
    for (Theme t : {Theme::Snowfall, Theme::CandyCane, Theme::ChristmasLights, Theme::SeasonsGreetings}) {
        std::map<std::string, int> v;  // the full look's values, applied in order
        for (const auto& o : matrixrain::themeOverrides(t))
            if (o.text == nullptr) v[o.id] = o.value;
        const std::string name = matrixrain::themeId(t);
        if (v.count("glitchChaos") && v["glitchChaos"]) CHECK_MSG(v.count("glitch") && v["glitch"], name);
        if (v.count("subliminal") && v["subliminal"])
            CHECK_MSG((v.count("subliminalStream") && v["subliminalStream"]) ||
                          (v.count("subliminalOverlay") && v["subliminalOverlay"]),
                      name);
    }
}

// A start day the month does not have (31 November) counts as the month's last day for both the season window and
// the rotation, so the rotation's first in-season day is Snowfall
TEST_CASE(impossibleStartDayIsTheMonthsLastDay) {
    const DayMonth start{31, 11};
    CHECK(matrixrain::inSeason(LocalDate{2026, 11, 30}, start, kEnd));
    CHECK(!matrixrain::inSeason(LocalDate{2026, 11, 29}, start, kEnd));
    CHECK(matrixrain::activeTheme(ThemeMode::InSeasonRotate, Theme::None, start, kEnd, LocalDate{2026, 11, 30}) ==
          Theme::Snowfall);
    CHECK(matrixrain::activeTheme(ThemeMode::InSeasonRotate, Theme::None, start, kEnd, LocalDate{2026, 12, 1}) ==
          Theme::CandyCane);
    // 29 February in a year without one: the 28th
    CHECK(matrixrain::inSeason(LocalDate{2027, 2, 28}, DayMonth{29, 2}, DayMonth{10, 3}));
}
