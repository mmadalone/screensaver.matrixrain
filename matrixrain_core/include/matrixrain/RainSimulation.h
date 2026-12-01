// Copyright (c) 2026 madalone. Rain simulation logic for Matrix rain screensaver.
// Pure C++ class — no Qt object system. Owns all simulation state and config properties.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "GlitchEngine.h"
#include "MessageEngine.h"
#include "Types.h"

namespace matrixrain {

inline constexpr int MAX_TRAIL_HISTORY = 180;  // max trail length + headroom (3× original)

// The rain's tick, in one place (remote v1.6.6, rainsimulation.h): the add-on's step clock and the timing of
// messages and subliminals all take the interval from rainTickIntervalMs(). Up to the remote's v1.6.5 (and in this
// port up to 1.0.0) the simulation's copy capped the interval at 150 ms while the remote's timer went up to 300.
inline constexpr int RAIN_TICK_BASE_MS = 50;   // the interval at speed 1.0 (20 steps a second)
inline constexpr int RAIN_TICK_MIN_MS  = 25;   // the fastest tick (40 steps a second)
inline constexpr int RAIN_TICK_MAX_MS  = 300;  // the slowest tick

/// The tick interval in ms for a rain speed (speed > 0; RainSimulation keeps it at 0.1 or more).
inline int rainTickIntervalMs(float speed) {
    return std::clamp(static_cast<int>(static_cast<float>(RAIN_TICK_BASE_MS) / speed), RAIN_TICK_MIN_MS,
                      RAIN_TICK_MAX_MS);
}

/// "Trail bend" (5-100 %) as the share of the way a stream's direction moves towards the rain's direction per tick
/// in gravity mode (setGravityLerpRate): 0.02 at 5 %, 0.75 at 100 %. One mapping for the rain and the Rain layers
/// (remote v1.6.6, rainsimulation.h).
inline float gravityLerpRateForBend(int bendPercent) {
    return 0.02f + static_cast<float>(bendPercent - 5) * 0.00768f;
}

// Per-stream state for a single rain column/trail.
// Head advances 1 cell per tick along the (dx, dy) direction vector.
// Maintains a position history ring buffer for curved trail rendering.
struct StreamState {
    int  headCol{0};         // current head column position (rounded from float)
    int  headRow{0};         // current head row position (rounded from float)
    int  dx{0};
    int  dy{1};              // direction vector per tick (-1/0/+1 each, derived from float)
    float headColF{0.0f};    // fractional column position (continuous movement)
    float headRowF{0.0f};    // fractional row position (continuous movement)
    float dxF{0.0f};
    float dyF{1.0f};         // float direction vector (unit length, continuous angle)
    int  trailLength{0};     // visible trail cells behind head
    int  colorVariant{0};    // atlas color variant (rainbow mode)
    bool active{false};      // currently raining
    // A stream a tap (or a Random burst) started, "Stream spawn" (remote v1.6.6). It keeps the direction the tap
    // gave it (gravity mode does not bend it), is never re-spawned, and is taken out of the list once it has left
    // the screen.
    bool tapStream{false};
    int  pauseTicks{0};      // countdown before restarting
    int  stutterFrames{0};   // > 0 = stream paused (stutter glitch)
    int  flashFrames{0};     // > 0 = stream at full brightness (flash glitch)
    int  tapTicksLeft{0};    // a tap stream's remaining life in moving ticks, its guard against never leaving
    float depthFactor{1.0f}; // 3D depth parallax: 0.6 (far) to 1.4 (near)
    int  ordinal{0};         // index in m_streams (set by initStreams); keys the lane and the lane hue in spawnStream

    // Position history ring buffer.
    std::array<int, MAX_TRAIL_HISTORY> histCol{};
    std::array<int, MAX_TRAIL_HISTORY> histRow{};
    int histHead{0};
    int histCount{0};

    void pushHistory() {
        histCol[histHead] = headCol;
        histRow[histHead] = headRow;
        histHead = (histHead + 1) % MAX_TRAIL_HISTORY;
        if (histCount < MAX_TRAIL_HISTORY) histCount++;
    }
    void trailPos(int d, int& c, int& r) const {
        if (d <= 0 || d >= histCount) { c = headCol; r = headRow; return; }
        int idx = (histHead - 1 - d + MAX_TRAIL_HISTORY) % MAX_TRAIL_HISTORY;
        c = histCol[idx];
        r = histRow[idx];
    }
};

// Chaos event type bitmask.
enum ChaosType : int {
    ChaosSurge       = 1 << 0,
    ChaosScramble    = 1 << 1,
    ChaosFreeze      = 1 << 2,
    ChaosScatter     = 1 << 3,
    ChaosSquareBurst = 1 << 4,
    ChaosRipple      = 1 << 5,
    ChaosWipe        = 1 << 6,
};

struct TestAccess;  // defined only by the tests (test/TestAccess.h): reaches private state, no effect on layout

// Pure C++ simulation engine for Matrix rain.
class RainSimulation {
    friend struct TestAccess;

 public:
    RainSimulation();

    // Valid direction strings — UCR3 QML pickers render these tokens.
    static const std::array<const char*, 8>& validDirections() {
        static const std::array<const char*, 8> kDirs = {
            "down", "up", "right", "left",
            "down-right", "down-left", "up-right", "up-left"
        };
        return kDirs;
    }

    void initStreams(float screenWidth, float screenHeight, const AtlasView& atlas);
    void advanceSimulation(const AtlasView& atlas);
    void spawnStream(StreamState& s, bool stagger);

    void triggerChaosBurst(int glyphCount, int colorVariants);
    void triggerFlashAll();

    int randomInt(int max) { return (max > 0) ? static_cast<int>(m_rng() % static_cast<unsigned>(max)) : 0; }

    void tapBurst(int col, int row, int colorVariants);
    void tapSquareBurst(int col, int row, int colorVariants);
    void tapRipple(int col, int row, int colorVariants);
    void tapWipe(int col, int row, int colorVariants);
    void tapFlash(int col, int row, int radius);
    void tapScramble(int col, int row, int radius, int glyphCount);
    /// Start "Spawn count" streams at (col, row), each in one of the 8 directions and "Spawn length" long. They are
    /// added at the end of the stream list as tap streams (StreamState::tapStream): they keep their own direction,
    /// are not re-spawned, and leave the list when they have left the screen. At most TAP_STREAMS_MAX of them exist
    /// at a time; a tap that finds the list full starts fewer. (Remote v1.6.6; up to the port's 1.0.0 this looked
    /// for a free stream among the rain's own and never found one.)
    void tapSpawn(int col, int row, int colorVariants);
    /// The most tap streams at a time: what one tap asks for at the highest "Spawn count" (12 - 12/4 + 12/2)
    static constexpr int TAP_STREAMS_MAX = 15;
    /// The rain's own streams: the first rainStreamCount() entries of streams(); tap streams come after them
    int rainStreamCount() const { return m_rainStreamCount; }
    void tapMessage(int col, int row, int colorVariants, float colSp, float rowSp,
                    int messageStepW, int messageGlyphOffset, int glyphW,
                    float screenWidth, std::string_view charset);
    void clearSubliminalCells() { m_message.clearSubliminals(); }

    // Direction helpers
    bool isDiagonal() const { return m_dx != 0 && m_dy != 0; }
    int dx() const { return m_dx; }
    int dy() const { return m_dy; }
    float dxF() const { return m_dxF; }
    float dyF() const { return m_dyF; }
    bool gravityMode() const { return m_gravityMode; }
    bool setGravityMode(bool g);
    /// Gravity mode off, and the rain on @p direction (one of validDirections()) instead of the direction this
    /// simulation saved when it entered gravity mode; the streams are snapped to it as setGravityMode(false) does.
    /// Not in gravity mode: the same as setDirection(). For the Rain layers, which come back to the primary rain's
    /// direction (remote v1.6.6). @return true if gravity mode or the direction changed.
    bool leaveGravityModeFor(std::string_view direction);
    bool setGravityDirection(float dx, float dy);
    void setGravityLerpRate(float rate) { m_gravityLerpRate = rate; }

    // Screen-off "fall-off" support.
    bool spawnSuppress() const { return m_spawnSuppress; }
    bool setSpawnSuppress(bool s) {
        if (m_spawnSuppress == s) return false;
        m_spawnSuppress = s;
        return true;
    }

    float drainSpeedMultiplier() const { return m_drainSpeedMultiplier; }
    bool setDrainSpeedMultiplier(float m);

    int drainMode() const { return m_drainMode; }
    bool setDrainMode(int m);
    bool setDrainWaveSpeed(int s);

    void resetAfterScreenOff(const AtlasView& atlas);

    bool setDrainPauseTicks(int t);

    bool isStreamOffScreen(const StreamState& s) const;

    // Const accessors for rendering.
    const std::vector<StreamState>& streams() const { return m_streams; }
    const std::vector<int>& charGrid() const { return m_charGrid; }
    const std::vector<GlitchTrail>& glitchTrails() const { return m_glitch.trails(); }
    const std::vector<int>& glitchBright() const { return m_glitch.glitchBright(); }
    const std::vector<int>& messageBright() const { return m_message.messageBright(); }
    const std::vector<int>& messageColor() const { return m_message.messageColor(); }
    const std::vector<MessageCell>& messageOverlay() const { return m_message.messageOverlay(); }
    const std::vector<int>& cellAge() const { return m_cellAge; }
    int gridCols() const { return m_gridCols; }
    int gridRows() const { return m_gridRows; }

    // Config getters.
    float speed()       const { return m_speed; }
    float density()     const { return m_density; }
    int   trailLength() const { return m_trailLength; }
    bool  glow()        const { return m_glow; }
    bool  glitch()      const { return m_glitch.glitch(); }
    int   glitchRate()  const { return m_glitch.glitchRate(); }
    bool  glitchFlash()   const { return m_glitch.glitchFlash(); }
    bool  glitchStutter() const { return m_glitch.glitchStutter(); }
    bool  glitchReverse()    const { return m_glitch.glitchReverse(); }
    bool  glitchDirection()  const { return m_glitch.glitchDirection(); }
    int   glitchDirRate()    const { return m_glitch.glitchDirRate(); }
    int   glitchDirMask()    const { return m_glitch.glitchDirMask(); }
    int   glitchDirFade()    const { return m_glitch.glitchDirFade(); }
    int   glitchDirSpeed()   const { return m_glitch.glitchDirSpeed(); }
    int   glitchDirLength()  const { return m_glitch.glitchDirLength(); }
    bool  glitchRandomColor() const { return m_glitch.glitchRandomColor(); }
    bool  glitchChaos()           const { return m_glitch.glitchChaos(); }
    int   glitchChaosFrequency()  const { return m_glitch.glitchChaosFrequency(); }
    bool  glitchChaosSurge()      const { return m_glitch.glitchChaosSurge(); }
    bool  glitchChaosScramble()   const { return m_glitch.glitchChaosScramble(); }
    bool  glitchChaosFreeze()     const { return m_glitch.glitchChaosFreeze(); }
    bool  glitchChaosScatter()       const { return m_glitch.glitchChaosScatter(); }
    bool  glitchChaosSquareBurst()       const { return m_glitch.glitchChaosSquareBurst(); }
    int   glitchChaosSquareBurstSize()   const { return m_glitch.glitchChaosSquareBurstSize(); }
    bool  glitchChaosRipple()            const { return m_glitch.glitchChaosRipple(); }
    bool  glitchChaosWipe()              const { return m_glitch.glitchChaosWipe(); }
    int   glitchChaosWipeSpeed()         const { return m_glitch.glitchChaosWipeSpeed(); }
    int   tapBurstCount()                const { return m_tapBurstCount; }
    int   tapBurstLength()               const { return m_tapBurstLength; }
    int   tapSpawnCount()                const { return m_tapSpawnCount; }
    int   tapSpawnLength()               const { return m_tapSpawnLength; }
    int   tapSquareBurstSize()           const { return m_tapSquareBurstSize; }
    int   tapWipeSpeed()                 const { return m_tapWipeSpeed; }
    int   glitchChaosIntensity()      const { return m_glitch.glitchChaosIntensity(); }
    int   glitchChaosScatterRate()    const { return m_glitch.glitchChaosScatterRate(); }
    int   glitchChaosScatterLength()  const { return m_glitch.glitchChaosScatterLength(); }
    bool  depthEnabled()    const { return m_depthEnabled; }
    int   depthIntensity()  const { return m_depthIntensity; }
    bool  depthOverlay()    const { return m_depthOverlay; }
    bool  invertTrail()     const { return m_invertTrail; }
    const std::string& charset()   const { return m_charset; }
    const std::string& direction() const { return m_direction; }
    // Forwarded to MessageEngine.
    bool                  messagesEnabled()    const { return m_message.messagesEnabled(); }
    const std::u32string& messages()           const { return m_message.messages(); }
    int                   messageInterval()    const { return m_message.messageInterval(); }
    bool                  messageRandom()      const { return m_message.messageRandom(); }
    const std::string&    messageDirection()   const { return m_message.messageDirection(); }
    bool                  messageFlash()       const { return m_message.messageFlash(); }
    bool                  messagePulse()       const { return m_message.messagePulse(); }
    bool                  subliminal()         const { return m_message.subliminal(); }
    int                   subliminalInterval() const { return m_message.subliminalInterval(); }
    int                   subliminalDuration() const { return m_message.subliminalDuration(); }
    bool                  subliminalStream()   const { return m_message.subliminalStream(); }
    bool                  subliminalOverlay()  const { return m_message.subliminalOverlay(); }
    bool                  subliminalFlash()    const { return m_message.subliminalFlash(); }

    // Config setters.
    bool setSpeed(float s);
    bool setDensity(float d);
    bool setTrailLength(int t);
    bool setGlow(bool g)            { if (m_glow == g) { return false; } m_glow = g; return true; }
    bool setGlitch(bool g)          { return m_glitch.setGlitch(g); }
    bool setGlitchFlash(bool v)     { return m_glitch.setGlitchFlash(v); }
    bool setGlitchStutter(bool v)   { return m_glitch.setGlitchStutter(v); }
    bool setGlitchReverse(bool v)   { return m_glitch.setGlitchReverse(v); }
    bool setGlitchDirection(bool v) { return m_glitch.setGlitchDirection(v); }
    bool setGlitchDirMask(int v)  { return m_glitch.setGlitchDirMask(v); }
    bool setGlitchDirFade(int v)  { return m_glitch.setGlitchDirFade(v); }
    bool setGlitchDirSpeed(int v) { return m_glitch.setGlitchDirSpeed(v); }
    bool setGlitchRandomColor(bool v) { return m_glitch.setGlitchRandomColor(v); }
    bool setGlitchRate(int r)       { return m_glitch.setGlitchRate(r); }
    bool setGlitchDirRate(int r)    { return m_glitch.setGlitchDirRate(r); }
    bool setGlitchDirLength(int v)  { return m_glitch.setGlitchDirLength(v); }
    bool setGlitchChaos(bool v)     { return m_glitch.setGlitchChaos(v); }
    bool setGlitchChaosFrequency(int v)    { return m_glitch.setGlitchChaosFrequency(v); }
    bool setGlitchChaosSurge(bool v)       { return m_glitch.setGlitchChaosSurge(v); }
    bool setGlitchChaosScramble(bool v)    { return m_glitch.setGlitchChaosScramble(v); }
    bool setGlitchChaosFreeze(bool v)      { return m_glitch.setGlitchChaosFreeze(v); }
    bool setGlitchChaosScatter(bool v)        { return m_glitch.setGlitchChaosScatter(v); }
    bool setGlitchChaosSquareBurst(bool v)        { return m_glitch.setGlitchChaosSquareBurst(v); }
    bool setGlitchChaosSquareBurstSize(int v)     { return m_glitch.setGlitchChaosSquareBurstSize(v); }
    bool setGlitchChaosRipple(bool v)             { return m_glitch.setGlitchChaosRipple(v); }
    bool setGlitchChaosWipe(bool v)               { return m_glitch.setGlitchChaosWipe(v); }
    bool setGlitchChaosWipeSpeed(int v)           { return m_glitch.setGlitchChaosWipeSpeed(v); }
    bool setTapBurstCount(int v);
    bool setTapBurstLength(int v);
    bool setTapSpawnCount(int v);
    bool setTapSpawnLength(int v);
    bool setTapSquareBurstSize(int v);
    // The tap's (on Kodi: a Random burst's) "Wipe speed", 50-600 % (remote 7c005e6)
    bool setTapWipeSpeed(int v) {
        v = std::clamp(v, GlitchEngine::WIPE_SPEED_MIN, GlitchEngine::WIPE_SPEED_MAX);
        if (m_tapWipeSpeed == v) { return false; }
        m_tapWipeSpeed = v;
        return true;
    }
    bool setGlitchChaosIntensity(int v)   { return m_glitch.setGlitchChaosIntensity(v); }
    bool setGlitchChaosScatterRate(int v)   { return m_glitch.setGlitchChaosScatterRate(v); }
    bool setGlitchChaosScatterLength(int v) { return m_glitch.setGlitchChaosScatterLength(v); }
    bool setDepthEnabled(bool v);
    bool setDepthIntensity(int v);
    bool setDepthOverlay(bool v);
    bool setInvertTrail(bool v) { if (m_invertTrail == v) { return false; } m_invertTrail = v; return true; }
    bool setCharset(std::string_view c) {
        if (m_charset == c) return false;
        m_charset.assign(c);
        return true;
    }
    bool setDirection(std::string_view d);
    // Forwarded to MessageEngine.
    bool setMessagesEnabled(bool v)              { return m_message.setMessagesEnabled(v); }
    bool setMessages(const std::u32string& m)    { return m_message.setMessages(m); }
    bool setMessageInterval(int v)               { return m_message.setMessageInterval(v); }
    bool setMessageRandom(bool v)                { return m_message.setMessageRandom(v); }
    bool setMessageDirection(std::string_view d) { return m_message.setMessageDirection(d); }
    bool setMessageFlash(bool v)                 { return m_message.setMessageFlash(v); }
    bool setMessagePulse(bool v)                 { return m_message.setMessagePulse(v); }
    bool setSubliminal(bool v)                   { return m_message.setSubliminal(v); }
    bool setSubliminalInterval(int v)            { return m_message.setSubliminalInterval(v); }
    bool setSubliminalDuration(int v)            { return m_message.setSubliminalDuration(v); }
    bool setSubliminalStream(bool v)             { return m_message.setSubliminalStream(v); }
    bool setSubliminalOverlay(bool v)            { return m_message.setSubliminalOverlay(v); }
    bool setSubliminalFlash(bool v)              { return m_message.setSubliminalFlash(v); }

    void assignDepthColorVariant(StreamState& s, const AtlasView& atlas);

 private:
    // Takes tap streams out of the list: the ones that are over (finishedOnly), or all of them.
    void removeTapStreams(bool finishedOnly);

    std::vector<StreamState> m_streams;
    std::vector<int> m_charGrid;
    std::vector<int> m_cellAge;
    int m_gridCols{0};
    int m_gridRows{0};
    float m_screenW{0};
    float m_screenH{0};
    std::mt19937 m_rng;
    GlitchEngine m_glitch;
    MessageEngine m_message;
    int m_dx{0};
    int m_dy{1};
    float m_dxF{0.0f};
    float m_dyF{1.0f};
    bool m_gravityMode{false};
    float m_gravityLerpRate{0.08f};
    // Gravity-mode 2-D spawn walk: a flat cell index (col + row * cols), advanced by coprimeGoldenStep(cols * rows)
    // so every cell is visited. initStreams does not reset it.
    int m_gravitySpawnRow{0};
    // Cardinal lane walk when there are fewer streams than lanes: the next k of goldenLane(k, lanes).
    // initStreams sets it to the stream count (streams 0..N-1 start on goldenLane(0..N-1)). Remote 98a8597.
    int m_spreadCursor{0};
    int m_atlasColorVariants{1};  // atlas.colorVariants at initStreams; > 1 = per-lane golden hue in spawnStream
    // The rain's own streams: the first m_rainStreamCount entries of m_streams (set by initStreams); tap streams
    // in flight come after them (remote v1.6.6).
    int m_rainStreamCount{0};
    std::string m_savedDirection;

    bool m_spawnSuppress{false};
    float m_drainSpeedMultiplier{1.0f};
    int m_drainMode{0};
    int m_drainTickCount{0};
    int m_drainWaveRow{-1};
    int m_drainWaveSpeed{2};
    int m_drainPauseTicks{8};
    int m_drainPauseTicksRemaining{0};
    bool m_drainCleanupPending{false};

    // Config properties.
    float m_speed{1.0f};
    float m_density{0.7f};
    int   m_trailLength{25};
    bool  m_glow{true};
    std::string m_charset{"ascii"};
    bool  m_depthEnabled{false};
    int   m_depthIntensity{50};
    bool  m_depthOverlay{false};
    int   m_depthVariantBase{0};
    bool  m_invertTrail{false};
    int   m_tapBurstCount{25};
    int   m_tapBurstLength{6};
    int   m_tapSpawnCount{6};
    int   m_tapSpawnLength{10};
    int   m_tapSquareBurstSize{5};
    int   m_tapWipeSpeed{GlitchEngine::WIPE_SPEED_DEFAULT};
    std::string m_direction{"down"};
};

}  // namespace matrixrain
