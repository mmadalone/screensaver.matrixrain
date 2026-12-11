// Copyright (c) 2026 madalone. Date countdowns in hidden messages.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A message may hold a countdown token {DD-MM|text on the day}:
//   - on other days the token becomes the number of days until the next DD-MM ("17");
//   - on DD-MM itself the whole message becomes the text after '|' (no text: the message is left out that day).
// Word pairs written ONE/MANY (letters only) in a message with a token take the first form when the number of the
// nearest token before them is 1 (the first token's, before any token), the second otherwise ("DAY/DAYS"). Other
// text with a slash ("24/7") is left as written. A comma in a token's day text belongs to the token (the list is not
// split there) and is not shown. The message alphabet (A-Z 0-9 space) has no '{', '|', '}' or '/', so nothing that
// could be shown before is affected. A malformed token ("{32-01}", "{25-12", "{XMAS}") leaves the message as written.
//
//   {14-03|HAPPY BIRTHDAY} DAY/DAYS TO MY BIRTHDAY  ->  "17 DAYS TO MY BIRTHDAY", "1 DAY TO MY BIRTHDAY",
//                                                       on 14 March "HAPPY BIRTHDAY"
// 29-02 counts to the next leap year's 29 February.

#pragma once

#include <string>
#include <string_view>

namespace matrixrain {

struct LocalDate {
    int year{2000};
    int month{1};  // 1..12
    int day{1};    // 1..31

    bool operator==(const LocalDate& o) const { return year == o.year && month == o.month && day == o.day; }
    bool operator!=(const LocalDate& o) const { return !(*this == o); }
};

// Today in the local time zone.
LocalDate localToday();

bool isLeapYear(int year);
int  daysInMonth(int year, int month);  // 0 for a month outside 1..12
// Days from `from` to `to` (negative when `to` is earlier).
int  daysBetween(const LocalDate& from, const LocalDate& to);
// Days from today until the next day/month (0 on the day itself); -1 for a date that does not exist (31-04).
int  daysUntil(const LocalDate& today, int day, int month);

struct CountdownResult {
    std::string text;           // the message to show; empty: leave it out today
    bool        hadToken{false};
    bool        malformed{false};  // a '{' that is not a valid token: text is the message as written
};

// Expands the countdown tokens of one message.
CountdownResult expandCountdown(std::string_view message, const LocalDate& today);

// Expands every message of a comma-separated list; messages that are empty today are left out.
// malformedCount (optional) receives the number of messages with a malformed token.
std::string expandMessageList(std::string_view csv, const LocalDate& today, int* malformedCount = nullptr);

}  // namespace matrixrain
