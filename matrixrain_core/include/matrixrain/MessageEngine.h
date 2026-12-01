// Copyright (c) 2026 madalone. Message/subliminal engine for Matrix rain screensaver.
// Pure C++ — no Qt object system. Extracted from RainSimulation.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "Charsets.h"   // for u32 helpers + charset constants used in implementation
#include "SimContext.h"
#include "Types.h"      // AtlasView

namespace matrixrain {

// Forward declarations — StreamState lives in RainSimulation.h.
struct StreamState;

// Pixel-positioned message character rendered independently of the rain grid.
// Used for overlay messages with tight spacing that bypass the cell grid.
struct MessageCell {
    float px{0.0f};
    float py{0.0f};
    int   glyphIdx{0};
    int   framesLeft{0};
    int   colorVariant{0};
};

// In-stream subliminal cell — tracks injected message chars in the rain grid.
struct SubliminalCell {
    int col{0};
    int row{0};
    int framesLeft{0};
};

// Message and subliminal text engine for Matrix rain.
//
// Handles two message systems: grid-aligned messages (injected into the rain
// character grid with flash/pulse effects) and subliminal messages (brief
// in-stream or overlay injections).
class MessageEngine {
 public:
    MessageEngine() = default;

    // Resize arrays (called by RainSimulation::initStreams).
    void resize(int gridCols, int gridRows);

    // Inject a message into the rain grid along the configured direction.
    // `msg` is the message content (Unicode code points); `charset` is the
    // charset NAME ("ascii"/"katakana"/...); the engine resolves the glyph
    // table internally via charsetString().
    void injectMessage(const std::u32string& msg, const AtlasView& atlas, SimContext& ctx,
                       float screenW, float screenH, std::string_view charset,
                       int dx, int dy);
    // Inject subliminal text by replacing characters in active rain streams.
    void injectSubliminalStream(const AtlasView& atlas,
                                const std::vector<StreamState>& streams, SimContext& ctx,
                                std::string_view charset);
    // Inject subliminal text as pixel-positioned overlay characters outside the grid.
    void injectSubliminalOverlay(const AtlasView& atlas,
                                 const std::vector<StreamState>& streams, SimContext& ctx,
                                 float screenW, float screenH,
                                 std::string_view charset);
    // Advance message injection timers and trigger new messages/subliminals when due.
    void advanceInjection(const AtlasView& atlas,
                          const std::vector<StreamState>& streams, SimContext& ctx,
                          float screenW, float screenH, std::string_view charset,
                          int dx, int dy, int timerMs);
    // Decay active message brightness, expire subliminal cells and overlay characters.
    void advanceDecay(const AtlasView& atlas, SimContext& ctx);
    bool isSubliminalCell(int col, int row, int gridRows) const;

    // Const accessors for rendering.
    const std::vector<int>& messageBright() const { return m_messageBright; }
    const std::vector<int>& messageColor() const { return m_messageColor; }
    const std::vector<MessageCell>& messageOverlay() const { return m_messageOverlay; }

    // Config property getters.
    bool                    messagesEnabled()    const { return m_messagesEnabled; }
    const std::u32string&   messages()           const { return m_messages; }
    int                     messageInterval()    const { return m_messageInterval; }
    bool                    messageRandom()      const { return m_messageRandom; }
    const std::string&      messageDirection()   const { return m_messageDirection; }
    bool                    messageFlash()       const { return m_messageFlash; }
    bool                    messagePulse()       const { return m_messagePulse; }
    bool                    subliminal()         const { return m_subliminal; }
    int                     subliminalInterval() const { return m_subliminalInterval; }
    int                     subliminalDuration() const { return m_subliminalDuration; }
    bool                    subliminalStream()   const { return m_subliminalStream; }
    bool                    subliminalOverlay()  const { return m_subliminalOverlay; }
    bool                    subliminalFlash()    const { return m_subliminalFlash; }

    // Config property setters (return true if value changed).
    bool setMessagesEnabled(bool v);
    bool setMessages(const std::u32string& m);
    bool setMessageInterval(int v);
    bool setMessageRandom(bool v) {
        if (m_messageRandom == v) { return false; } m_messageRandom = v; return true;
    }
    bool setMessageDirection(std::string_view d);
    bool setMessageFlash(bool v) {
        if (m_messageFlash == v) { return false; } m_messageFlash = v; return true;
    }
    bool setMessagePulse(bool v) {
        if (m_messagePulse == v) { return false; } m_messagePulse = v; return true;
    }
    bool setSubliminal(bool v) {
        if (m_subliminal == v) { return false; } m_subliminal = v; return true;
    }
    bool setSubliminalInterval(int v);
    bool setSubliminalDuration(int v);
    bool setSubliminalStream(bool v) {
        if (m_subliminalStream == v) { return false; } m_subliminalStream = v; return true;
    }
    bool setSubliminalOverlay(bool v) {
        if (m_subliminalOverlay == v) { return false; } m_subliminalOverlay = v; return true;
    }
    bool setSubliminalFlash(bool v) {
        if (m_subliminalFlash == v) { return false; } m_subliminalFlash = v; return true;
    }

    // Tap/sim mutation methods.
    int messageBrightAt(int idx) const {
        return (idx >= 0 && idx < static_cast<int>(m_messageBright.size())) ? m_messageBright[idx] : 0;
    }
    void setMessageBrightAt(int idx, int value) {
        if (idx >= 0 && idx < static_cast<int>(m_messageBright.size())) m_messageBright[idx] = value;
    }
    std::vector<int>& messageBrightMut() { return m_messageBright; }
    bool appendOverlayCell(const MessageCell& cell, int cap = 500) {
        if (static_cast<int>(m_messageOverlay.size()) >= cap) return false;
        m_messageOverlay.push_back(cell);
        return true;
    }
    int overlayCount() const { return static_cast<int>(m_messageOverlay.size()); }
    const std::vector<std::u32string>& messageList() const { return m_messageList; }
    const std::vector<SubliminalCell>& subliminalCells() const { return m_subliminalCells; }
    const std::unordered_set<int>&     subliminalSet()   const { return m_subliminalSet; }
    void clearSubliminals() { m_subliminalCells.clear(); m_subliminalSet.clear(); }

 private:
    // Runtime state.
    std::vector<int>            m_messageBright;     // per-cell brightness countdown
                                                      // positive = flash glow, negative = overlay-rendered char
    std::vector<MessageCell>    m_messageOverlay;    // pixel-positioned message chars
    std::vector<SubliminalCell> m_subliminalCells;   // active in-stream subliminal chars
    std::unordered_set<int>     m_subliminalSet;     // gridIdx set for O(1) lookup
    std::vector<std::u32string> m_messageList;

    // Internal state (not accessed externally).
    std::vector<int>            m_messageColor;      // per-cell color variant for message rendering
    int m_messageTickCounter{0};
    int m_nextMessageIndex{0};
    int m_subliminalTickCounter{0};

    // Config properties.
    bool             m_messagesEnabled{true};
    std::u32string   m_messages;
    int              m_messageInterval{10};
    bool             m_messageRandom{true};
    std::string      m_messageDirection{"horizontal-lr"};
    bool             m_messageFlash{true};
    bool             m_messagePulse{true};
    bool             m_subliminal{false};
    int              m_subliminalInterval{5};
    int              m_subliminalDuration{8};
    bool             m_subliminalStream{true};
    bool             m_subliminalOverlay{true};
    bool             m_subliminalFlash{false};

    friend struct TestAccess;  // test-only access (test/TestAccess.h); no effect on layout
};

}  // namespace matrixrain
