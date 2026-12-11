// Copyright (c) 2026 madalone. AtlasBuilder + FNV-1a 64-bit cache key.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/AtlasBuilder.h"
#include "matrixrain/Charsets.h"
#include "matrixrain/GlyphAtlas.h"
#include "matrixrain/Types.h"

#include <array>
#include <charconv>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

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

std::string AtlasBuilder::cacheKey(const AtlasInputs& inputs, uint64_t fontFingerprint) {
    std::string canonical;
    canonical.reserve(96);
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
    canonical += std::to_string(inputs.glyphSpacingPct);  // affects charStepW
    // 1.1.0: the font file (a new font must not reuse images rasterised from the old one) and the cache format, so
    // a 1.0.0 file is never even looked up under a current key.
    canonical += "|font:";
    canonical += toHex16(fontFingerprint);
    // 1.2.0: what the names stand for, so a change to a palette's colours or a charset's characters (the snow
    // charset's flakes) gets new images under the same names; and the cache format (fmt3: cells sized by the
    // charset's own font, not the tallest font used).
    std::string content;
    const FixedPalette palette = fixedPalette(inputs.colorMode);
    for (int i = 0; i < palette.count; ++i) {
        content += colorHex(palette.colors[i]);
        content += ',';
    }
    content += u32ToUtf8(charsetString(inputs.charset));
    canonical += "|content:";
    canonical += toHex16(fnv1a64(content));
    canonical += "|fmt3";
    return toHex16(fnv1a64(canonical));
}

AtlasBuildResult AtlasBuilder::buildSingle(GlyphAtlas& outAtlas, const AtlasInputs& inputs,
                                           std::string_view cacheDir) {
    AtlasBuildResult r;
    const auto t0 = std::chrono::steady_clock::now();

    const std::string key = cacheKey(inputs, outAtlas.fontFingerprint(inputs.charset));
    r.cacheKeyMs = msSince(t0);

    // 1) In-memory hit -- this atlas already holds the content for this key (the key is kept per atlas: up to 1.0.0
    //    one process-wide slot could let one atlas stand for another's content).
    if (outAtlas.isBuilt() && outAtlas.builtKey() == key && !outAtlas.image().empty()) {
        r.cacheHit = true;
        r.totalMs = msSince(t0);
        return r;
    }

    // 2) Disk hit -- the metrics from the same layout as a fresh build (GPU texture-size clamp included), the pixels
    //    from <cacheDir>/<key>.atlas when its header matches that layout exactly.
    if (!cacheDir.empty()) {
        const std::string path = joinCachePath(cacheDir, key);
        outAtlas.buildMetricsOnly(inputs.color, inputs.colorMode, inputs.fontSize, inputs.charset, inputs.fadeRate,
                                  inputs.depthEnabled, inputs.depthIntensity, inputs.maxTextureSize,
                                  inputs.glyphSpacingPct);
        if (outAtlas.isBuilt() && outAtlas.loadFromFile(path)) {
            // Most recently used first when the cache is pruned
            std::error_code ec;
            std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);
            outAtlas.setBuiltKey(key);
            r.cacheHit = true;
            r.totalMs = msSince(t0);
            return r;
        }
    }

    // 3) Cache miss -- fresh FreeType raster, then write through to disk.
    const auto tBuildStart = std::chrono::steady_clock::now();
    outAtlas.build(inputs.color, inputs.colorMode, inputs.fontSize, inputs.charset,
                   inputs.fadeRate, inputs.depthEnabled, inputs.depthIntensity,
                   inputs.maxTextureSize, inputs.glyphSpacingPct);
    r.rasterMs = msSince(tBuildStart);

    if (outAtlas.isBuilt() && !outAtlas.image().empty()) {
        outAtlas.setBuiltKey(key);
        if (!cacheDir.empty()) {
            const std::string path = joinCachePath(cacheDir, key);
            outAtlas.saveToFile(path);  // best-effort; failure isn't fatal
        }
    }
    r.cacheHit = false;
    r.totalMs = msSince(t0);
    return r;
}

CachePruneResult AtlasBuilder::pruneCacheDir(std::string_view cacheDir, uint64_t maxBytes) {
    namespace fs = std::filesystem;
    CachePruneResult res;
    if (cacheDir.empty()) return res;

    struct Entry {
        fs::path            path;
        uint64_t            bytes;
        fs::file_time_type  mtime;
    };
    std::vector<Entry> current;
    std::error_code ec;
    fs::directory_iterator it(fs::path(std::string(cacheDir)), ec);
    if (ec) return res;
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const fs::path& p = it->path();
        const bool atlasFile = p.extension() == ".atlas";
        const bool staleTmp  = p.extension() == ".tmp";  // left by a write that never finished
        if (!atlasFile && !staleTmp) continue;
        std::error_code e2;
        if (!it->is_regular_file(e2) || e2) continue;
        const uint64_t bytes = static_cast<uint64_t>(it->file_size(e2));
        if (e2) continue;
        if (staleTmp || !GlyphAtlas::isCurrentCacheFile(p.string())) {
            // an older format (1.0.0 files cannot be used any more) or a leftover temporary file
            if (fs::remove(p, e2)) {
                ++res.removedFiles;
                res.removedBytes += bytes;
            }
            continue;
        }
        const auto mtime = it->last_write_time(e2);
        if (e2) continue;
        current.push_back({p, bytes, mtime});
        res.keptBytes += bytes;
    }

    // Oldest first out, until the rest fits
    std::sort(current.begin(), current.end(),
              [](const Entry& a, const Entry& b) { return a.mtime < b.mtime; });
    for (const Entry& e : current) {
        if (res.keptBytes <= maxBytes) break;
        std::error_code e2;
        if (fs::remove(e.path, e2)) {
            ++res.removedFiles;
            res.removedBytes += e.bytes;
            res.keptBytes -= e.bytes;
        }
    }
    return res;
}

}  // namespace matrixrain
