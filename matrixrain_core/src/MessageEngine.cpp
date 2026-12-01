// Copyright (c) 2026 madalone. Message/subliminal engine — implementation.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matrixrain/MessageEngine.h"

#include <algorithm>
#include <cstddef>
#include <random>

#include "matrixrain/Charsets.h"
#include "matrixrain/RainSimulation.h"  // StreamState

namespace matrixrain {

namespace {

constexpr int MSG_BRIGHT_DURATION  = 40;   // ticks message chars stay at full brightness
constexpr int MAX_MSG_OVERLAY      = 500;  // cap pixel-positioned message entries
constexpr int MAX_SUBLIMINAL_CELLS = 60;   // cap in-stream subliminal cells

// Message-glyph fallback alphabet (matches CHARS_MESSAGE in legacy GlyphAtlas).
const std::u32string& messageFallbackChars() { return CHARS_MESSAGE; }

inline int isize(const std::vector<int>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::vector<MessageCell>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::vector<SubliminalCell>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::vector<StreamState>& v) { return static_cast<int>(v.size()); }
inline int isize(const std::u32string& s) { return static_cast<int>(s.size()); }

inline bool startsWith(std::string_view s, std::string_view pfx) {
    return s.size() >= pfx.size() && s.compare(0, pfx.size(), pfx) == 0;
}
inline bool endsWith(std::string_view s, std::string_view sfx) {
    return s.size() >= sfx.size()
        && s.compare(s.size() - sfx.size(), sfx.size(), sfx) == 0;
}

}  // namespace

void MessageEngine::resize(int gridCols, int gridRows) {
    auto total = static_cast<std::size_t>(gridCols) * static_cast<std::size_t>(gridRows);
    m_messageBright.assign(total, 0);
    m_messageColor.assign(total, 0);
    m_messageOverlay.clear();
    m_subliminalCells.clear();
    m_subliminalSet.clear();
    m_subliminalTickCounter = 0;
}

bool MessageEngine::isSubliminalCell(int col, int row, int gridRows) const {
    return m_subliminalSet.count(col * gridRows + row) > 0;
}

void MessageEngine::injectMessage(const std::u32string& msg, const AtlasView& atlas, SimContext& ctx,
                                  float screenW, float screenH, std::string_view charset,
                                  int dx, int dy) {
    if (msg.empty() || ctx.gridCols <= 0 || ctx.gridRows <= 0) return;
    if (screenW <= 0 || screenH <= 0) return;

    bool horiz = startsWith(m_messageDirection, "horizontal");
    bool reversed = endsWith(m_messageDirection, "-rl") || endsWith(m_messageDirection, "-bt");

    // "stream" direction: follow the current rain axis but never reverse reading order.
    bool isStream = (m_messageDirection == "stream");
    if (isStream) {
        horiz = (dx != 0 && dy == 0);
        reversed = false;
    }

    float gw = static_cast<float>(atlas.glyphW);
    float gh = static_cast<float>(atlas.glyphH);
    if (gw <= 0 || gh <= 0) return;

    float charStep = horiz
        ? static_cast<float>(atlas.messageStepW)
        : static_cast<float>(atlas.charStepH);
    float screenLen = horiz ? screenW : screenH;
    int perpGridMax = horiz ? ctx.gridRows : ctx.gridCols;
    float perpGridSp = horiz
        ? (ctx.gridRows > 1 ? screenH / ctx.gridRows : gh)
        : (ctx.gridCols > 1 ? screenW / ctx.gridCols : gw);

    float totalLen = isize(msg) * charStep;
    if (totalLen > screenLen) totalLen = screenLen;
    float startPx = std::max(0.0f, (screenLen - totalLen) / 2.0f);

    int perpGrid = static_cast<int>(ctx.rng() % static_cast<unsigned>(std::max(1, perpGridMax)));
    float perpPx = perpGrid * perpGridSp;

    int msgColor = (atlas.colorVariants > 1)
        ? static_cast<int>(ctx.rng() % static_cast<unsigned>(atlas.colorVariants)) : 0;

    const std::u32string& currentChars = charsetString(charset);
    const std::u32string& msgChars = messageFallbackChars();

    for (int i = 0; i < isize(msg); ++i) {
        char32_t ch = toUpperAscii(msg[i]);
        int glyphIdx = -1;
        int charPos = indexOfCodePoint(currentChars, ch);
        if (charPos >= 0) {
            glyphIdx = charPos;
        } else if (atlas.messageGlyphOffset > 0) {
            charPos = indexOfCodePoint(msgChars, ch);
            if (charPos >= 0) glyphIdx = atlas.messageGlyphOffset + charPos;
        }
        if (glyphIdx < 0) continue;

        int ci = reversed ? (isize(msg) - 1 - i) : i;
        float px = horiz ? (startPx + ci * charStep) : perpPx;
        float py = horiz ? perpPx : (startPx + ci * charStep);
        if (px < 0 || px >= screenW + gw) continue;
        if (py < 0 || py >= screenH + gh) continue;

        if (isize(m_messageOverlay) >= MAX_MSG_OVERLAY) break;
        MessageCell cell{px, py, glyphIdx, MSG_BRIGHT_DURATION, msgColor};
        m_messageOverlay.push_back(cell);

        // Mark nearest grid cell for overwrite protection (negative = overlay-rendered).
        float colSp = (ctx.gridCols > 1) ? screenW / ctx.gridCols : gw;
        float rowSp = (ctx.gridRows > 1) ? screenH / ctx.gridRows : gh;
        int col = std::clamp(static_cast<int>(px / colSp), 0, ctx.gridCols - 1);
        int row = std::clamp(static_cast<int>(py / rowSp), 0, ctx.gridRows - 1);
        int gridIdx = col * ctx.gridRows + row;
        if (gridIdx < 0 || gridIdx >= isize(ctx.charGrid)) continue;
        ctx.charGrid[gridIdx] = glyphIdx;
        if (gridIdx < isize(m_messageBright))
            m_messageBright[gridIdx] = -MSG_BRIGHT_DURATION;

        // Surrounding flash: boost adjacent grid cells briefly.
        if (m_messageFlash) {
            static const int adj[][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1}};
            for (const auto& a : adj) {
                int ac = col + a[0], ar = row + a[1];
                if (ac >= 0 && ac < ctx.gridCols && ar >= 0 && ar < ctx.gridRows) {
                    int ai = ac * ctx.gridRows + ar;
                    if (m_messageBright[ai] >= 0 && m_messageBright[ai] < MSG_BRIGHT_DURATION / 3)
                        m_messageBright[ai] = MSG_BRIGHT_DURATION / 3;
                }
            }
        }
    }
}

void MessageEngine::injectSubliminalStream(const AtlasView& atlas,
                                           const std::vector<StreamState>& streams, SimContext& ctx,
                                           std::string_view charset) {
    if (m_messageList.empty() || ctx.gridCols <= 0 || ctx.gridRows <= 0) return;

    const std::u32string& msg = m_messageList[ctx.rng() % m_messageList.size()];
    if (msg.empty()) return;

    int minTrail = isize(msg) + 2;
    std::vector<int> candidates;
    for (int i = 0; i < isize(streams); ++i) {
        const auto& s = streams[i];
        if (s.active && s.histCount >= minTrail && s.trailLength >= minTrail)
            candidates.push_back(i);
    }
    if (candidates.empty()) return;

    const auto& s = streams[candidates[ctx.rng() % candidates.size()]];
    const std::u32string& currentChars = charsetString(charset);
    const std::u32string& msgChars = messageFallbackChars();

    int startOffset = 2;  // skip bright head region
    for (int i = 0; i < isize(msg); ++i) {
        int trailIdx = startOffset + i;
        if (trailIdx >= s.histCount) break;

        int tc, tr;
        s.trailPos(trailIdx, tc, tr);
        if (tc < 0 || tc >= ctx.gridCols || tr < 0 || tr >= ctx.gridRows) continue;

        char32_t ch = toUpperAscii(msg[i]);
        int glyphIdx = indexOfCodePoint(currentChars, ch);
        if (glyphIdx < 0 && atlas.messageGlyphOffset > 0) {
            int mi = indexOfCodePoint(msgChars, ch);
            if (mi >= 0) glyphIdx = atlas.messageGlyphOffset + mi;
        }
        if (glyphIdx < 0) continue;

        int gridIdx = tc * ctx.gridRows + tr;
        if (gridIdx < 0 || gridIdx >= isize(ctx.charGrid)) continue;
        if (gridIdx < isize(m_messageBright) && m_messageBright[gridIdx] != 0) continue;

        ctx.charGrid[gridIdx] = glyphIdx;

        if (m_subliminalFlash && gridIdx < isize(m_messageBright)) {
            m_messageBright[gridIdx] = m_subliminalDuration;
            if (gridIdx < isize(m_messageColor)) m_messageColor[gridIdx] = s.colorVariant;
        }

        if (isize(m_subliminalCells) < MAX_SUBLIMINAL_CELLS) {
            m_subliminalCells.push_back({tc, tr, m_subliminalDuration});
            m_subliminalSet.insert(tc * ctx.gridRows + tr);
        }
    }
}

void MessageEngine::injectSubliminalOverlay(const AtlasView& atlas,
                                            const std::vector<StreamState>& streams, SimContext& ctx,
                                            float screenW, float screenH,
                                            std::string_view charset) {
    if (m_messageList.empty() || ctx.gridCols <= 0 || ctx.gridRows <= 0) return;
    if (screenW <= 0 || screenH <= 0) return;

    const std::u32string& msg = m_messageList[ctx.rng() % m_messageList.size()];
    if (msg.empty()) return;

    std::vector<int> activeStreams;
    for (int i = 0; i < isize(streams); ++i) {
        if (streams[i].active && streams[i].histCount > 3)
            activeStreams.push_back(i);
    }
    if (activeStreams.empty()) return;

    const auto& s = streams[activeStreams[ctx.rng() % activeStreams.size()]];
    int trailOffset = 2 + (s.histCount > 4
        ? static_cast<int>(ctx.rng() % static_cast<unsigned>(s.histCount - 3)) : 0);
    int anchorCol, anchorRow;
    s.trailPos(trailOffset, anchorCol, anchorRow);

    float colSp = (ctx.gridCols > 1) ? screenW / ctx.gridCols : static_cast<float>(atlas.glyphW);
    float rowSp = (ctx.gridRows > 1) ? screenH / ctx.gridRows : static_cast<float>(atlas.glyphH);
    float anchorPxY = anchorRow * rowSp;
    float stepW = static_cast<float>(atlas.messageStepW);
    float totalW = isize(msg) * stepW;
    float startPxX = anchorCol * colSp - totalW / 2.0f;

    int msgColor = (atlas.colorVariants > 1)
        ? static_cast<int>(ctx.rng() % static_cast<unsigned>(atlas.colorVariants)) : 0;
    int bright = m_subliminalFlash ? MSG_BRIGHT_DURATION : std::max(3, m_subliminalDuration / 2);

    const std::u32string& currentChars = charsetString(charset);
    const std::u32string& msgChars = messageFallbackChars();

    for (int i = 0; i < isize(msg); ++i) {
        char32_t ch = toUpperAscii(msg[i]);
        int gi = indexOfCodePoint(currentChars, ch);
        if (gi < 0 && atlas.messageGlyphOffset > 0) {
            int mi = indexOfCodePoint(msgChars, ch);
            if (mi >= 0) gi = atlas.messageGlyphOffset + mi;
        }
        if (gi < 0) continue;

        float charPx = startPxX + i * stepW;
        float gwF = static_cast<float>(atlas.glyphW);
        if (charPx < -gwF || charPx >= screenW + gwF) continue;

        if (isize(m_messageOverlay) >= MAX_MSG_OVERLAY) break;
        MessageCell cell{charPx, anchorPxY, gi, bright, msgColor};
        m_messageOverlay.push_back(cell);

        // Grid overwrite protection.
        int col = std::clamp(static_cast<int>(charPx / colSp), 0, ctx.gridCols - 1);
        if (anchorRow >= 0 && anchorRow < ctx.gridRows) {
            int idx = col * ctx.gridRows + anchorRow;
            if (idx >= 0 && idx < isize(ctx.charGrid)) {
                ctx.charGrid[idx] = gi;
                if (idx < isize(m_messageBright)) m_messageBright[idx] = -bright;
            }
        }
    }
}

void MessageEngine::advanceInjection(const AtlasView& atlas,
                                     const std::vector<StreamState>& streams, SimContext& ctx,
                                     float screenW, float screenH, std::string_view charset,
                                     int dx, int dy, int timerMs) {
    if (m_messagesEnabled && !m_messageList.empty()) {
        m_messageTickCounter++;
        int ticksPerMsg = std::max(1, m_messageInterval * 1000 / timerMs);
        if (m_messageTickCounter >= ticksPerMsg) {
            m_messageTickCounter = 0;
            const std::u32string& msg = m_messageRandom
                ? m_messageList[ctx.rng() % m_messageList.size()]
                : m_messageList[m_nextMessageIndex++ % m_messageList.size()];
            injectMessage(msg, atlas, ctx, screenW, screenH, charset, dx, dy);
        }
    }

    if (m_subliminal && !m_messageList.empty() && (m_subliminalStream || m_subliminalOverlay)) {
        m_subliminalTickCounter++;
        int ticksPerSub = std::max(1, m_subliminalInterval * 1000 / timerMs);
        if (m_subliminalTickCounter >= ticksPerSub) {
            m_subliminalTickCounter = 0;
            bool doStream = m_subliminalStream;
            bool doOverlay = m_subliminalOverlay;
            if (doStream && doOverlay) {
                if (ctx.rng() % 2 == 0) doStream = false;
                else doOverlay = false;
            }
            if (doStream)
                injectSubliminalStream(atlas, streams, ctx, charset);
            if (doOverlay)
                injectSubliminalOverlay(atlas, streams, ctx, screenW, screenH, charset);
        }
    }
}

void MessageEngine::advanceDecay(const AtlasView& atlas, SimContext& ctx) {
    for (int i = 0; i < isize(m_messageBright); ++i) {
        if (m_messageBright[i] > 0) m_messageBright[i]--;
        else if (m_messageBright[i] < 0) m_messageBright[i]++;
    }
    std::uniform_int_distribution<int> charDist(0, std::max(0, atlas.glyphCount - 1));
    for (int i = isize(m_subliminalCells) - 1; i >= 0; --i) {
        auto& sc = m_subliminalCells[i];
        if (--sc.framesLeft <= 0) {
            int idx = sc.col * ctx.gridRows + sc.row;
            if (idx >= 0 && idx < isize(ctx.charGrid)) {
                ctx.charGrid[idx] = charDist(ctx.rng);
                if (idx < isize(m_messageBright)) m_messageBright[idx] = 0;
            }
            m_subliminalSet.erase(idx);
            m_subliminalCells[i] = m_subliminalCells.back();
            m_subliminalCells.pop_back();
        }
    }
    for (int i = isize(m_messageOverlay) - 1; i >= 0; --i) {
        if (--m_messageOverlay[i].framesLeft <= 0) {
            m_messageOverlay[i] = m_messageOverlay.back();
            m_messageOverlay.pop_back();
        }
    }
}

// --- Property setters ---

bool MessageEngine::setMessagesEnabled(bool v) {
    if (m_messagesEnabled == v) return false;
    m_messagesEnabled = v;
    return true;
}

bool MessageEngine::setMessages(const std::u32string& m) {
    if (m_messages == m) return false;
    m_messages = m;
    // Split CSV: caller passes a comma-separated UTF-32 string. We re-split here
    // so the storage list reflects the canonical message-list ordering.
    m_messageList.clear();
    std::u32string current;
    for (char32_t c : m) {
        if (c == U',') {
            // trim
            std::size_t start = 0, end = current.size();
            while (start < end && (current[start] == U' ' || current[start] == U'\t'
                                    || current[start] == U'\r' || current[start] == U'\n'))
                ++start;
            while (end > start && (current[end - 1] == U' ' || current[end - 1] == U'\t'
                                    || current[end - 1] == U'\r' || current[end - 1] == U'\n'))
                --end;
            if (end > start) m_messageList.emplace_back(current.substr(start, end - start));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        std::size_t start = 0, end = current.size();
        while (start < end && (current[start] == U' ' || current[start] == U'\t'
                                || current[start] == U'\r' || current[start] == U'\n'))
            ++start;
        while (end > start && (current[end - 1] == U' ' || current[end - 1] == U'\t'
                                || current[end - 1] == U'\r' || current[end - 1] == U'\n'))
            --end;
        if (end > start) m_messageList.emplace_back(current.substr(start, end - start));
    }
    m_nextMessageIndex = 0;
    return true;
}

bool MessageEngine::setMessageInterval(int v) {
    v = std::clamp(v, 1, 120);
    if (m_messageInterval == v) return false;
    m_messageInterval = v;
    return true;
}

bool MessageEngine::setMessageDirection(std::string_view d) {
    if (m_messageDirection == d) return false;
    if (d != "horizontal-lr" && d != "horizontal-rl"
        && d != "vertical-tb" && d != "vertical-bt"
        && d != "stream") return false;
    m_messageDirection.assign(d);
    return true;
}

bool MessageEngine::setSubliminalInterval(int v) {
    v = std::clamp(v, 1, 30);
    if (m_subliminalInterval == v) return false;
    m_subliminalInterval = v;
    return true;
}

bool MessageEngine::setSubliminalDuration(int v) {
    v = std::clamp(v, 2, 40);
    if (m_subliminalDuration == v) return false;
    m_subliminalDuration = v;
    return true;
}

}  // namespace matrixrain
