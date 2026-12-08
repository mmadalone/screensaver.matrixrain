// Copyright (c) 2026 madalone. Charset / message helpers for Matrix rain engine.
// Pure C++ — no Qt. Stores all charset glyph lists as std::u32string (one
// char32_t per Unicode code point) so engine code can index/find at code-point
// granularity without dragging in QString.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace matrixrain {

// Glyph charsets (canonical lists). Entries are Unicode code points, one per
// glyph in the atlas. UCR3 reads these via QStringLiteral; the byte sequences
// here use \u escapes which expand to platform-native UTF-32 code units.
extern const std::u32string CHARS_KATAKANA;
extern const std::u32string CHARS_ASCII;
extern const std::u32string CHARS_BINARY;
extern const std::u32string CHARS_DIGITS;
// Snowfall theme: snowflakes (three times as often) and stars, from the "symbols" font (Noto Sans Symbols 2 subset).
extern const std::u32string CHARS_SNOW;
extern const std::u32string CHARS_MESSAGE;

// Resolve charset name to its glyph code-point list. Mirrors GlyphAtlas::
// charsetString in the legacy Qt-bound implementation. "ascii"/"binary"/
// "digits" return their respective tables; anything else (including "katakana"
// and "cjk") falls back to katakana — same default as legacy.
const std::u32string& charsetString(std::string_view name);

// UTF-8 ↔ UTF-32 conversion. Replaces QString::toUtf8 / QString::fromUtf8 at
// the wrapper seam. Engine code consumes std::u32string for code-point
// indexing; wrappers translate from their native string type.
//
// utf8ToU32: malformed UTF-8 input is decoded leniently — invalid bytes are
// dropped silently. Sufficient for our use case (settings strings come from
// trusted Qt or Kodi config, which are validated upstream).
std::u32string utf8ToU32(std::string_view utf8);
std::string    u32ToUtf8(const std::u32string& u32);

// Uppercase a single code point. ASCII range only — katakana and other scripts
// have no concept of case. Mirrors QChar::toUpper for the message-injection
// hot path (messages are ASCII by design — see CHARS_MESSAGE).
constexpr char32_t toUpperAscii(char32_t c) {
    return (c >= U'a' && c <= U'z') ? static_cast<char32_t>(c - 0x20) : c;
}

// Find the first occurrence of `needle` (single code point) in `haystack`.
// Returns -1 when not found, mirroring QString::indexOf.
inline int indexOfCodePoint(const std::u32string& haystack, char32_t needle) {
    auto pos = haystack.find(needle);
    return (pos == std::u32string::npos) ? -1 : static_cast<int>(pos);
}

// Split a UTF-8 CSV string on ',' and trim ASCII whitespace from each entry.
// Empty entries are skipped (matches Qt::SkipEmptyParts). Returns the parsed
// pieces as std::u32string for direct engine use.
std::vector<std::u32string> splitCsvU32(std::string_view utf8);

}  // namespace matrixrain
