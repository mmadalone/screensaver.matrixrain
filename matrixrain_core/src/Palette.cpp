// Copyright (c) 2026 madalone. Color preset table for Matrix rain engine.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mirrors GlyphAtlas::resolveColor + s_colorPresets in src/ui/glyphatlas.cpp.

#include "matrixrain/Types.h"

#include <iterator>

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

// Christmas palettes (1.2.0).
constexpr Color kSnow[] = {
    Color{0xFF, 0xFF, 0xFF},  // white
    Color{0xC8, 0xEC, 0xFF},  // ice blue
    Color{0x9C, 0xCB, 0xFF},  // pale blue
};
constexpr Color kCandy[] = {
    Color{0xE8, 0x10, 0x2C},  // candy red
    Color{0xFF, 0xFF, 0xFF},  // white
    Color{0x1F, 0xB0, 0x40},  // holly green
};
constexpr Color kLights[] = {
    Color{0xFF, 0xC2, 0x34},  // gold
    Color{0xFF, 0x2A, 0x2A},  // red
    Color{0x2B, 0xD9, 0x4A},  // green
    Color{0x3A, 0x7B, 0xFF},  // blue
    Color{0xFF, 0x3F, 0xD0},  // magenta
};
}  // namespace

FixedPalette fixedPalette(std::string_view colorMode) {
    if (colorMode == "snow")   return {kSnow, static_cast<int>(std::size(kSnow))};
    if (colorMode == "candy")  return {kCandy, static_cast<int>(std::size(kCandy))};
    if (colorMode == "lights") return {kLights, static_cast<int>(std::size(kLights))};
    return {};
}

bool isMultiHueMode(std::string_view colorMode) {
    return colorMode == "rainbow" || colorMode == "rainbow_gradient" || colorMode == "neon"
           || fixedPalette(colorMode).count > 0;
}

Color resolveColor(std::string_view colorMode, Color fallback) {
    if (isMultiHueMode(colorMode))
        return Color{0xFF, 0xFF, 0xFF};  // Qt::white
    for (const auto& p : kPresets) {
        if (colorMode == p.name) return p.color;
    }
    return fallback;
}

}  // namespace matrixrain
