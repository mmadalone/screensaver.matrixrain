// Copyright (c) 2026 madalone. Color preset table for Matrix rain engine.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mirrors GlyphAtlas::resolveColor + s_colorPresets in src/ui/glyphatlas.cpp.

#include "matrixrain/Types.h"

namespace matrixrain {

namespace {
struct PresetEntry { const char* name; Color color; };
constexpr PresetEntry kPresets[] = {
    {"green",  Color{0x00, 0xFF, 0x41}},  // #00ff41
    {"blue",   Color{0x00, 0xB4, 0xD8}},  // #00b4d8
    {"red",    Color{0xFF, 0x00, 0x40}},  // #ff0040
    {"amber",  Color{0xFF, 0xBF, 0x00}},  // #ffbf00
    {"white",  Color{0xFF, 0xFF, 0xFF}},  // #ffffff
    {"purple", Color{0xBF, 0x00, 0xFF}},  // #bf00ff
};
}  // namespace

Color resolveColor(std::string_view colorMode, Color fallback) {
    if (colorMode == "rainbow" || colorMode == "rainbow_gradient" || colorMode == "neon")
        return Color{0xFF, 0xFF, 0xFF};  // Qt::white
    for (const auto& p : kPresets) {
        if (colorMode == p.name) return p.color;
    }
    return fallback;
}

}  // namespace matrixrain
