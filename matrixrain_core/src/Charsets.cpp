// Copyright (c) 2026 madalone. Charsets implementation.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/Charsets.h"

#include <cstdint>

namespace matrixrain {

// Full-width katakana (square CJK glyphs — no vertical stretching) + digits.
// Matches the literal in src/ui/glyphatlas.cpp (CHARS_KATAKANA) verbatim.
const std::u32string CHARS_KATAKANA = U"アイウエオ"
                                      U"カキクケコ"
                                      U"サシスセソ"
                                      U"タチツテト"
                                      U"ナニヌネノ"
                                      U"ハヒフヘホ"
                                      U"マミムメモ"
                                      U"ヤユヨラリ"
                                      U"ルレロワヲン"
                                      U"0123456789";

const std::u32string CHARS_ASCII   = U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
const std::u32string CHARS_BINARY  = U"01";
const std::u32string CHARS_DIGITS  = U"0123456789";
// ❄ ❅ ❆ three times each, then ✻ ✼ ✽ ❉ ❊ ❋ ✦ ✧ ✶ ✳ once: a repeated character is a repeated atlas cell, so it is
// drawn that much more often. Every code point is in resources/fonts/NotoSansSymbols2-snow.ttf.
const std::u32string CHARS_SNOW    = U"\u2744\u2745\u2746\u2744\u2745\u2746\u2744\u2745\u2746"
                                     U"\u273B\u273C\u273D\u2749\u274A\u274B\u2726\u2727\u2736\u2733";
const std::u32string CHARS_MESSAGE = U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";

const std::u32string& charsetString(std::string_view name) {
    if (name == "ascii")  return CHARS_ASCII;
    if (name == "binary") return CHARS_BINARY;
    if (name == "digits") return CHARS_DIGITS;
    if (name == "snow")   return CHARS_SNOW;
    return CHARS_KATAKANA;  // legacy default — matches GlyphAtlas::charsetString fall-through
}

// ── UTF-8 ↔ UTF-32 ──────────────────────────────────────────────────────────

std::u32string utf8ToU32(std::string_view utf8) {
    std::u32string out;
    out.reserve(utf8.size());  // upper bound — every byte is at most one code point

    std::size_t i = 0;
    while (i < utf8.size()) {
        auto b0 = static_cast<unsigned char>(utf8[i]);
        char32_t cp;
        std::size_t take;

        if (b0 < 0x80) {
            cp = b0;
            take = 1;
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            if ((b1 & 0xC0) != 0x80) { ++i; continue; }
            cp = (char32_t(b0 & 0x1F) << 6) | (b1 & 0x3F);
            take = 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            auto b2 = static_cast<unsigned char>(utf8[i + 2]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) { ++i; continue; }
            cp = (char32_t(b0 & 0x0F) << 12) | (char32_t(b1 & 0x3F) << 6) | (b2 & 0x3F);
            take = 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
            auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            auto b2 = static_cast<unsigned char>(utf8[i + 2]);
            auto b3 = static_cast<unsigned char>(utf8[i + 3]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) { ++i; continue; }
            cp = (char32_t(b0 & 0x07) << 18) | (char32_t(b1 & 0x3F) << 12)
               | (char32_t(b2 & 0x3F) << 6) | (b3 & 0x3F);
            take = 4;
        } else {
            ++i;  // malformed lead byte — skip
            continue;
        }

        out.push_back(cp);
        i += take;
    }
    return out;
}

std::string u32ToUtf8(const std::u32string& u32) {
    std::string out;
    out.reserve(u32.size() * 2);  // ASCII-heavy default
    for (char32_t cp : u32) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x110000) {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::vector<std::u32string> splitCsvU32(std::string_view utf8) {
    std::vector<std::u32string> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= utf8.size(); ++i) {
        if (i == utf8.size() || utf8[i] == ',') {
            std::string_view piece = utf8.substr(start, i - start);
            // Trim ASCII whitespace
            while (!piece.empty() && (piece.front() == ' ' || piece.front() == '\t'
                                       || piece.front() == '\r' || piece.front() == '\n'))
                piece.remove_prefix(1);
            while (!piece.empty() && (piece.back() == ' ' || piece.back() == '\t'
                                       || piece.back() == '\r' || piece.back() == '\n'))
                piece.remove_suffix(1);
            if (!piece.empty()) out.push_back(utf8ToU32(piece));
            start = i + 1;
        }
    }
    return out;
}

}  // namespace matrixrain
