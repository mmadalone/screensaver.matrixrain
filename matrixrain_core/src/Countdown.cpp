// Copyright (c) 2026 madalone. Date countdowns in hidden messages (see Countdown.h).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/Countdown.h"

#include <ctime>
#include <vector>

namespace matrixrain {

namespace {

// Days since 1970-01-01 of a proleptic Gregorian date (H. Hinnant's days_from_civil).
long daysFromCivil(int y, int m, int d) {
    y -= (m <= 2) ? 1 : 0;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u + static_cast<unsigned>(d) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097L + static_cast<long>(doe) - 719468L;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    return s;
}

// One or two digits at s[pos]; advances pos. -1 when there are none.
int readNumber(std::string_view s, std::size_t& pos) {
    int v = 0, n = 0;
    while (pos < s.size() && isDigit(s[pos]) && n < 2) {
        v = v * 10 + (s[pos] - '0');
        ++pos;
        ++n;
    }
    return n > 0 ? v : -1;
}

struct Token {
    std::size_t begin{0}, end{0};  // [begin, end) in the message, braces included
    int         days{0};
    std::string dayText;
};

// Parses the token starting at message[open] == '{'. False when malformed.
bool parseToken(std::string_view message, std::size_t open, const LocalDate& today, Token& out) {
    std::size_t pos = open + 1;
    const int day = readNumber(message, pos);
    if (day < 0 || pos >= message.size() || message[pos] != '-') return false;
    ++pos;
    const int month = readNumber(message, pos);
    if (month < 0 || pos >= message.size()) return false;
    std::string dayText;
    if (message[pos] == '|') {
        const std::size_t close = message.find('}', pos + 1);
        if (close == std::string_view::npos) return false;
        const std::string_view text = message.substr(pos + 1, close - pos - 1);
        if (text.find('{') != std::string_view::npos || text.find('|') != std::string_view::npos) return false;
        // A comma cannot be drawn (it separates messages): "MERRY, XMAS" shows as "MERRY XMAS"
        for (char c : trim(text))
            if (c != ',') dayText += c;
        pos = close;
    }
    if (message[pos] != '}') return false;
    const int days = daysUntil(today, day, month);
    if (days < 0) return false;
    out.begin = open;
    out.end = pos + 1;
    out.days = days;
    out.dayText = std::move(dayText);
    return true;
}

// ONE/MANY pairs of letter-only words in the text between tokens: the first form when n == 1, else the second.
// Anything else with a slash ("24/7", "A1/B") is left as written.
std::string applyPlurals(std::string_view s, int n) {
    std::string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        if (!isLetter(s[i])) {
            out += s[i++];
            continue;
        }
        std::size_t j = i;
        while (j < s.size() && isLetter(s[j])) ++j;
        std::size_t k = j + 1;
        while (k < s.size() && isLetter(s[k])) ++k;
        const bool wordStart = (i == 0 || !isDigit(s[i - 1]));
        const bool wordEnd = (k >= s.size() || !isDigit(s[k]));
        if (j < s.size() && s[j] == '/' && k > j + 1 && wordStart && wordEnd) {
            out.append(n == 1 ? s.substr(i, j - i) : s.substr(j + 1, k - j - 1));
            i = k;
        } else {
            out.append(s.substr(i, j - i));
            i = j;
        }
    }
    return out;
}

}  // namespace

LocalDate localToday() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    if (localtime_r(&now, &tm) == nullptr) return LocalDate{};
    return LocalDate{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday};
}

bool isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int daysInMonth(int year, int month) {
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    return (month == 2 && isLeapYear(year)) ? 29 : kDays[month - 1];
}

int daysBetween(const LocalDate& from, const LocalDate& to) {
    return static_cast<int>(daysFromCivil(to.year, to.month, to.day) - daysFromCivil(from.year, from.month, from.day));
}

int daysUntil(const LocalDate& today, int day, int month) {
    if (month < 1 || month > 12 || day < 1 || day > (month == 2 ? 29 : daysInMonth(2001, month))) return -1;
    int year = today.year;
    if (month < today.month || (month == today.month && day < today.day)) ++year;
    if (month == 2 && day == 29) {
        while (!isLeapYear(year)) ++year;
    }
    return daysBetween(today, LocalDate{year, month, day});
}

CountdownResult expandCountdown(std::string_view message, const LocalDate& today) {
    CountdownResult r;
    std::vector<Token> tokens;
    for (std::size_t i = message.find('{'); i != std::string_view::npos; i = message.find('{', i + 1)) {
        Token t;
        if (!parseToken(message, i, today, t)) {
            r.text = std::string(message);
            r.malformed = true;
            return r;
        }
        i = t.end - 1;
        tokens.push_back(std::move(t));
    }
    if (tokens.empty()) {
        r.text = std::string(message);
        return r;
    }
    r.hadToken = true;
    for (const Token& t : tokens) {
        if (t.days == 0) {  // the day itself: the message becomes the token's text
            r.text = t.dayText;
            return r;
        }
    }
    // The text between tokens, with its word pairs following the nearest token before it (the first token for the
    // text before it: "FALTAN {25-12} DIAS"), and each token's number.
    std::string out;
    std::size_t last = 0;
    for (std::size_t k = 0; k < tokens.size(); ++k) {
        out += applyPlurals(message.substr(last, tokens[k].begin - last), tokens[k == 0 ? 0 : k - 1].days);
        out += std::to_string(tokens[k].days);
        last = tokens[k].end;
    }
    out += applyPlurals(message.substr(last), tokens.back().days);
    r.text = std::move(out);
    return r;
}

std::string expandMessageList(std::string_view csv, const LocalDate& today, int* malformedCount) {
    std::string out;
    int malformed = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= csv.size(); ++i) {
        if (i != csv.size() && csv[i] == '{') {  // a comma inside a token's day text does not end the message
            const std::size_t close = csv.find('}', i);
            if (close != std::string_view::npos) i = close;
            continue;
        }
        if (i != csv.size() && csv[i] != ',') continue;
        const std::string_view piece = trim(csv.substr(start, i - start));
        start = i + 1;
        if (piece.empty()) continue;
        const CountdownResult r = expandCountdown(piece, today);
        if (r.malformed) ++malformed;
        const std::string_view text = trim(r.text);
        if (text.empty()) continue;
        if (!out.empty()) out += ',';
        out.append(text);
    }
    if (malformedCount != nullptr) *malformedCount = malformed;
    return out;
}

}  // namespace matrixrain
