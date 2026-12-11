// Copyright (c) 2026 madalone. Date countdowns in hidden messages ({DD-MM|text on the day}, ONE/MANY pairs).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHarness.h"

#include "matrixrain/Countdown.h"

#include <string>

using matrixrain::CountdownResult;
using matrixrain::LocalDate;
using matrixrain::daysUntil;
using matrixrain::expandCountdown;
using matrixrain::expandMessageList;

namespace {
constexpr const char* kBirthday = "{14-03|HAPPY BIRTHDAY} DAY/DAYS TO MY BIRTHDAY";
}

TEST_CASE(calendarBasics) {
    CHECK(matrixrain::isLeapYear(2028));
    CHECK(!matrixrain::isLeapYear(2026));
    CHECK(!matrixrain::isLeapYear(2100));
    CHECK(matrixrain::isLeapYear(2000));
    CHECK_EQ(matrixrain::daysInMonth(2028, 2), 29);
    CHECK_EQ(matrixrain::daysInMonth(2026, 2), 28);
    CHECK_EQ(matrixrain::daysInMonth(2026, 13), 0);
    CHECK_EQ(matrixrain::daysBetween(LocalDate{2026, 12, 31}, LocalDate{2027, 1, 1}), 1);
    CHECK_EQ(matrixrain::daysBetween(LocalDate{2027, 1, 1}, LocalDate{2026, 12, 31}), -1);
    CHECK_EQ(matrixrain::daysBetween(LocalDate{2026, 1, 1}, LocalDate{2027, 1, 1}), 365);
    CHECK_EQ(matrixrain::daysBetween(LocalDate{2028, 1, 1}, LocalDate{2029, 1, 1}), 366);
}

TEST_CASE(daysUntilNextDate) {
    const LocalDate dec8{2026, 12, 8};
    CHECK_EQ(daysUntil(dec8, 25, 12), 17);
    CHECK_EQ(daysUntil(dec8, 8, 12), 0);    // today
    CHECK_EQ(daysUntil(dec8, 7, 12), 364);  // yesterday: next year (2027 is not a leap year)
    CHECK_EQ(daysUntil(dec8, 1, 1), 24);    // over New Year
    CHECK_EQ(daysUntil(LocalDate{2026, 3, 1}, 29, 2), matrixrain::daysBetween(LocalDate{2026, 3, 1}, LocalDate{2028, 2, 29}));
    CHECK_EQ(daysUntil(LocalDate{2028, 2, 28}, 29, 2), 1);
    CHECK_EQ(daysUntil(dec8, 31, 4), -1);   // no such date
    CHECK_EQ(daysUntil(dec8, 0, 4), -1);
    CHECK_EQ(daysUntil(dec8, 1, 13), -1);
}

TEST_CASE(countdownDaysAndPlurals) {
    CHECK_EQ(expandCountdown(kBirthday, LocalDate{2027, 2, 25}).text, std::string("17 DAYS TO MY BIRTHDAY"));
    CHECK_EQ(expandCountdown(kBirthday, LocalDate{2027, 3, 13}).text, std::string("1 DAY TO MY BIRTHDAY"));
    CHECK_EQ(expandCountdown(kBirthday, LocalDate{2027, 3, 14}).text, std::string("HAPPY BIRTHDAY"));
    CHECK_EQ(expandCountdown(kBirthday, LocalDate{2027, 3, 15}).text, std::string("365 DAYS TO MY BIRTHDAY"));
    // the pair before the number works too (Spanish / Catalan word order)
    CHECK_EQ(expandCountdown("FALTA/FALTAN {25-12|FELIZ NAVIDAD} DIA/DIAS", LocalDate{2026, 12, 24}).text,
             std::string("FALTA 1 DIA"));
    CHECK_EQ(expandCountdown("FALTA/FALTAN {25-12|FELIZ NAVIDAD} DIA/DIAS", LocalDate{2026, 12, 8}).text,
             std::string("FALTAN 17 DIAS"));
    const CountdownResult r = expandCountdown(kBirthday, LocalDate{2027, 1, 1});
    CHECK(r.hadToken && !r.malformed);
}

TEST_CASE(countdownWithoutDayText) {
    // No text for the day: the message is left out on that day, shown with the number otherwise
    CHECK_EQ(expandCountdown("{14-03} DAYS LEFT", LocalDate{2027, 3, 10}).text, std::string("4 DAYS LEFT"));
    CHECK(expandCountdown("{14-03} DAYS LEFT", LocalDate{2027, 3, 14}).text.empty());
    CHECK(expandCountdown("{14-03|} DAYS LEFT", LocalDate{2027, 3, 14}).text.empty());
}

TEST_CASE(messagesWithoutTokenAreUntouched) {
    const CountdownResult r = expandCountdown("WAKE UP NEO", LocalDate{2026, 12, 8});
    CHECK_EQ(r.text, std::string("WAKE UP NEO"));
    CHECK(!r.hadToken && !r.malformed);
    // a slash without a token is not a plural pair (it is left for the message engine as before)
    CHECK_EQ(expandCountdown("AND/OR", LocalDate{2026, 12, 8}).text, std::string("AND/OR"));
}

TEST_CASE(malformedTokensShownAsWritten) {
    for (const char* m : {"{32-01|X} DAYS", "{25-12 DAYS", "{XMAS} DAYS", "{25/12} DAYS", "{31-04|X} DAYS",
                          "{25-12|A{B} DAYS", "{-12} DAYS", "{}"}) {
        const CountdownResult r = expandCountdown(m, LocalDate{2026, 12, 8});
        CHECK_MSG(r.malformed && r.text == m, std::string(m) + " -> " + r.text);
    }
}

TEST_CASE(messageListExpansion) {
    int malformed = -1;
    const std::string out = expandMessageList(
        std::string("WAKE UP, ") + kBirthday + ",{08-12} TODAY ONLY HIDDEN,{99-99} BAD", LocalDate{2027, 3, 14},
        &malformed);
    // the birthday message is its day text; the {08-12} one shows its number; the bad token stays as written
    CHECK_EQ(out, std::string("WAKE UP,HAPPY BIRTHDAY,269 TODAY ONLY HIDDEN,{99-99} BAD"));
    CHECK_EQ(malformed, 1);
    CHECK_EQ(expandMessageList("{14-03} X,, ,A", LocalDate{2027, 3, 14}), std::string("A"));
    CHECK_EQ(expandMessageList("", LocalDate{2027, 3, 14}), std::string());
}

// Word pairs are letters only, outside the tokens, and follow the nearest token before them
TEST_CASE(pluralPairsOnlyTouchWordPairs) {
    const LocalDate dec11{2026, 12, 11};
    CHECK_EQ(expandCountdown("{25-12}DAY/DAYS", dec11).text, std::string("14DAYS"));
    CHECK_EQ(expandCountdown("T-{25-12} OPEN 24/7", dec11).text, std::string("T-14 OPEN 24/7"));
    CHECK_EQ(expandCountdown("{25-12}/{01-01}", dec11).text, std::string("14/21"));
    CHECK_EQ(expandCountdown("{25-12} DAY/DAYS AND {01-01} DAY/DAYS", LocalDate{2026, 12, 31}).text,
             std::string("359 DAYS AND 1 DAY"));
    CHECK_EQ(expandCountdown("A1/B {25-12}", dec11).text, std::string("A1/B 14"));
}

// A comma in a token's day text belongs to the token: the message is not split, and the comma is not shown
TEST_CASE(commaInDayTextStaysInTheMessage) {
    int malformed = -1;
    CHECK_EQ(expandMessageList("{25-12|MERRY, XMAS} DAYS,WAKE UP", LocalDate{2026, 12, 25}, &malformed),
             std::string("MERRY XMAS,WAKE UP"));
    CHECK_EQ(malformed, 0);
    CHECK_EQ(expandMessageList("{25-12|MERRY, XMAS} DAYS,WAKE UP", LocalDate{2026, 12, 11}),
             std::string("14 DAYS,WAKE UP"));
    // an unclosed brace does not swallow the next messages
    CHECK_EQ(expandMessageList("{25-12 OOPS,WAKE UP", LocalDate{2026, 12, 11}, &malformed),
             std::string("{25-12 OOPS,WAKE UP"));
    CHECK_EQ(malformed, 1);
}
