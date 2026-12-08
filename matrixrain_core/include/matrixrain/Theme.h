// Copyright (c) 2026 madalone. Christmas themes: which one is on today, what it sets, its messages.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A theme is a ready-made look laid over the owner's settings without changing them: a list of setting values
// (by setting id, the ids of the Kodi add-on's settings.xml) that replace the stored ones while the theme is on.
// Each value applies either to both scopes (colours and characters) or to the "full look" scope only. The add-on
// never writes the stored settings, so with the theme off everything is as the owner set it.
//
// Font size, glyph spacing and density are never part of a theme.

#pragma once

#include "matrixrain/Countdown.h"

#include <string>
#include <string_view>
#include <vector>

namespace matrixrain {

enum class ThemeMode { Off, Always, InSeason, InSeasonRotate };
enum class Theme { None, Snowfall, CandyCane, ChristmasLights, SeasonsGreetings };
enum class ThemeScope { FullLook, ColoursOnly };

constexpr int THEME_COUNT = 4;  // Snowfall .. SeasonsGreetings, the order "a different theme each day" takes

// Setting values (settings.xml) <-> enums. Unknown values: Off / None / FullLook.
ThemeMode   themeModeFromId(std::string_view id);   // off | always | season | rotate
Theme       themeFromId(std::string_view id);       // snowfall | candycane | lights | greetings
ThemeScope  themeScopeFromId(std::string_view id);  // full | colours
const char* themeId(Theme theme);                   // "none" for None

struct DayMonth {
    int day{1};
    int month{1};
};

// Whether today is within [start, end] (both included); a start after the end wraps over New Year (1 Dec - 6 Jan).
bool inSeason(const LocalDate& today, DayMonth start, DayMonth end);
// Days since the latest start on or before today (0 on the start day). A start day past the end of its month
// (31-11) counts from the month's last day.
int daysIntoSeason(const LocalDate& today, DayMonth start);

// The theme to show today: none when Off or out of season; `chosen` when Always or in season; in rotation, the
// theme of the day (Snowfall on the season's first day, then Candy Cane, Christmas Lights, Season's Greetings, ...).
Theme activeTheme(ThemeMode mode, Theme chosen, DayMonth start, DayMonth end, const LocalDate& today);

// One setting value of a theme. Integers and switches use `value` (0/1 for a switch), text settings `text`.
struct SettingOverride {
    const char* id;
    int         value;
    const char* text;          // non-null: a text setting
    bool        fullLookOnly;  // false: also in the "colours and characters" scope
};

// The theme's setting values in the order to apply them (a later row for the same id wins); empty for None. The
// caller skips fullLookOnly ones in the ColoursOnly scope.
std::vector<SettingOverride> themeOverrides(Theme theme);

// Greetings in English, Spanish and Catalan (message alphabet only: no accents, no Ñ), comma-separated.
const char* christmasGreetings();

// The Christmas countdown for today, comma-separated, with countdown tokens (expand with expandMessageList):
// counting down to Christmas, MERRY CHRISTMAS / FELIZ NAVIDAD / BON NADAL on 24-26 December, HAPPY NEW YEAR /
// FELIZ <year> / BON ANY NOU from 27 December to 1 January, nothing from 2 January to the end of February.
std::string christmasCountdownMessages(const LocalDate& today);

// The message list while `theme` is on (comma-separated, tokens not yet expanded): greetings, plus the countdown when
// `countdown`; in the ColoursOnly scope added after the owner's own messages. None: the owner's messages.
std::string themeMessages(Theme theme, ThemeScope scope, bool countdown, std::string_view ownMessages,
                          const LocalDate& today);

}  // namespace matrixrain
