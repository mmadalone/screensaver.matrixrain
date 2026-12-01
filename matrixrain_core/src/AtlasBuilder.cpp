// Copyright (c) 2026 madalone. AtlasBuilder + FNV-1a 64-bit cache key.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/GlyphAtlas.h"

#include <array>
#include <charconv>
#include <chrono>
#include <cstring>
#include <string>
#include <system_error>

namespace matrixrain {

namespace {

// FNV-1a 64-bit constants (https://datatracker.ietf.org/doc/html/draft-eastlake-fnv-13).
constexpr uint64_t FNV_OFFSET_BASIS = 0xcbf29ce484222325ULL;
constexpr uint64_t FNV_PRIME        = 0x100000001b3ULL;

uint64_t fnv1a64(const std::string& s) {
    uint64_t h = FNV_OFFSET_BASIS;
    for (unsigned char c : s) {
        h ^= static_cast<uint64_t>(c);
        h *= FNV_PRIME;
    }
    return h;
}

constexpr char kHexDigits[] = "0123456789abcdef";

std::string toHex16(uint64_t h) {
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<size_t>(i)] = kHexDigits[h & 0xF];
        h >>= 4;
    }
    return out;
}

// "#aarrggbb" lowercase. Matches UCR3 QColor::name(QColor::HexArgb) format.
std::string colorHex(Color c) {
    char buf[9];
    buf[0] = '#';
    buf[1] = kHexDigits[(c.a >> 4) & 0xF]; buf[2] = kHexDigits[c.a & 0xF];
    buf[3] = kHexDigits[(c.r >> 4) & 0xF]; buf[4] = kHexDigits[c.r & 0xF];
    buf[5] = kHexDigits[(c.g >> 4) & 0xF]; buf[6] = kHexDigits[c.g & 0xF];
    buf[7] = kHexDigits[(c.b >> 4) & 0xF]; buf[8] = kHexDigits[c.b & 0xF];
    return std::string(buf, 9);
}

// Locale-independent float -> string in 'g' format, precision 10. std::to_chars
// is mandated to be locale-independent; matches QByteArray::number(double,'g',10)
// closely enough that any two semantically identical input values produce the
// same byte sequence (both write/verify go through this same formatter).
std::string fmtFloat(float v) {
    std::array<char, 32> buf{};
    auto res = std::to_chars(buf.data(), buf.data() + buf.size(), v,
                             std::chars_format::general, 10);
    if (res.ec != std::errc{}) return "0";
    return std::string(buf.data(), static_cast<size_t>(res.ptr - buf.data()));
}

std::string joinCachePath(std::string_view dir, const std::string& key) {
    std::string path;
    path.reserve(dir.size() + 1 + key.size() + 6);
    path.assign(dir);
    if (!path.empty() && path.back() != '/') path += '/';
    path += key;
    path += ".atlas";
    return path;
}

int64_t msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

std::string AtlasBuilder::s_lastKey;

std::string AtlasBuilder::cacheKey(const AtlasInputs& inputs) {
    std::string canonical;
    canonical.reserve(64);
    canonical += colorHex(inputs.color);
    canonical += '|';
    canonical += inputs.colorMode;
    canonical += '|';
    canonical += std::to_string(inputs.fontSize);
    canonical += '|';
    canonical += inputs.charset;
    canonical += '|';
    canonical += fmtFloat(inputs.fadeRate);
    canonical += '|';
    canonical += inputs.depthEnabled ? "1" : "0";
    canonical += '|';
    canonical += std::to_string(inputs.glyphSpacingPct);  // affects charStepW persisted in atlas metadata
    return toHex16(fnv1a64(canonical));
}

AtlasBuildResult AtlasBuilder::buildSingle(GlyphAtlas& outAtlas, const AtlasInputs& inputs,
                                           std::string_view cacheDir) {
    AtlasBuildResult r;
    const auto t0 = std::chrono::steady_clock::now();

    const std::string key = cacheKey(inputs);
    r.cacheKeyMs = msSince(t0);

    // 1) In-memory cache hit -- caller's outAtlas already holds the matching state.
    if (key == s_lastKey && outAtlas.isBuilt()) {
        r.cacheHit = true;
        r.totalMs = msSince(t0);
        return r;
    }

    // 2) Disk cache hit -- restore atlas from .atlas file at <cacheDir>/<key>.atlas.
    if (!cacheDir.empty()) {
        const std::string path = joinCachePath(cacheDir, key);
        if (outAtlas.loadFromFile(path)) {
            // Reject caches that exceed the current GPU's texture limit. Older
            // caches built without the maxTextureSize clamp (or built on a
            // different GPU) would silently upload-fail.
            const auto v = outAtlas.view();
            const bool fits = (inputs.maxTextureSize <= 0) ||
                              (v.atlasW <= inputs.maxTextureSize &&
                               v.atlasH <= inputs.maxTextureSize);
            if (fits) {
                s_lastKey = key;
                r.cacheHit = true;
                r.totalMs = msSince(t0);
                return r;
            }
            // Else: fall through to a fresh build that will write back a
            // smaller atlas at the same cache path.
        }
    }

    // 3) Cache miss -- fresh FreeType raster, then write through to disk.
    const auto tBuildStart = std::chrono::steady_clock::now();
    outAtlas.build(inputs.color, inputs.colorMode, inputs.fontSize, inputs.charset,
                   inputs.fadeRate, inputs.depthEnabled, inputs.depthIntensity,
                   inputs.maxTextureSize, inputs.glyphSpacingPct);
    r.rasterMs = msSince(tBuildStart);

    if (!cacheDir.empty() && outAtlas.isBuilt()) {
        const std::string path = joinCachePath(cacheDir, key);
        outAtlas.saveToFile(path);  // best-effort; failure isn't fatal
    }
    s_lastKey = key;
    r.cacheHit = false;
    r.totalMs = msSince(t0);
    return r;
}

}  // namespace matrixrain
