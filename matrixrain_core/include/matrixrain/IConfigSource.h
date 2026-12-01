// Copyright (c) 2026 madalone. Settings-getter interface for the engine core.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pure-getter interface that the engine reads from on applyConfig().
// Each platform supplies its own implementation:
//   • UCR3: QtConfigSource — reads ScreensaverConfig Q_PROPERTYs.
//   • Kodi: KodiConfigSource — reads kodi::addon::CAddonBase::GetSetting<T>() at addon-data path.
//
// The setting names mirror the Q_PROPERTY surface from src/ui/matrixrain.h
// (Appendix D in PLAN.md). Values stored at PLAN.md Appendix B Section 2.
//
// Engine never caches getter results across frames — the wrapper signals a
// setting change via onChanged() and the engine re-reads on the next tick.

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Types.h"

namespace matrixrain {

class IConfigSource {
 public:
    virtual ~IConfigSource() = default;

    // ── Palette & glyph (5) ────────────────────────────────────────────────
    virtual Color       color()      const = 0;   // base color (legacy hex)
    virtual std::string colorMode()  const = 0;   // green/blue/red/amber/white/purple/rainbow/rainbowPlus/neon
    virtual int         fontSize()   const = 0;   // 8..32
    virtual std::string charset()    const = 0;   // ascii/katakana/cjk/binary/custom
    virtual int         fadeRate()   const = 0;   // 0..100  (mapped from matrixFade slider)

    // ── Motion + visual (9) ────────────────────────────────────────────────
    virtual float       speed()         const = 0;
    virtual float       density()       const = 0;
    virtual int         trailLength()   const = 0;
    virtual bool        glow()          const = 0;
    virtual int         glowFade()      const = 0;
    virtual bool        depthGlow()     const = 0;
    virtual int         depthGlowMin()  const = 0;
    virtual std::string direction()     const = 0;  // down/up/right/left + 4 diagonals
    virtual bool        invertTrail()   const = 0;

    // ── Gravity / auto-rotate (3 — gravityAvailable is wrapper-side only) ──
    virtual bool  gravityMode()      const = 0;
    virtual int   autoRotateSpeed()  const = 0;   // 10..100
    virtual int   autoRotateBend()   const = 0;   // 5..100

    // ── Glitch core (12) ──────────────────────────────────────────────────
    virtual bool glitch()             const = 0;
    virtual int  glitchRate()         const = 0;
    virtual bool glitchFlash()        const = 0;
    virtual bool glitchStutter()      const = 0;
    virtual bool glitchReverse()      const = 0;
    virtual bool glitchDirection()    const = 0;
    virtual int  glitchDirRate()      const = 0;
    virtual int  glitchDirMask()      const = 0;
    virtual int  glitchDirFade()      const = 0;
    virtual int  glitchDirSpeed()     const = 0;
    virtual int  glitchDirLength()    const = 0;
    virtual bool glitchRandomColor()  const = 0;

    // ── Glitch chaos (13) ─────────────────────────────────────────────────
    virtual bool glitchChaos()              const = 0;
    virtual int  glitchChaosFrequency()     const = 0;
    virtual int  glitchChaosIntensity()     const = 0;
    virtual bool glitchChaosSurge()         const = 0;
    virtual bool glitchChaosScramble()      const = 0;
    virtual bool glitchChaosFreeze()        const = 0;
    virtual bool glitchChaosSquareBurst()   const = 0;
    virtual int  glitchChaosSquareBurstSize() const = 0;
    virtual bool glitchChaosRipple()        const = 0;
    virtual bool glitchChaosWipe()          const = 0;
    virtual int  glitchChaosWipeSpeed()     const = 0;   // 50..600 % (remote 7c005e6)
    virtual bool glitchChaosScatter()       const = 0;
    virtual int  glitchChaosScatterRate()   const = 0;
    virtual int  glitchChaosScatterLength() const = 0;

    // ── Tap effects (5 properties + the mode toggles) ─────────────────────
    virtual int  tapBurstCount()        const = 0;
    virtual int  tapBurstLength()       const = 0;
    virtual int  tapSpawnCount()        const = 0;
    virtual int  tapSpawnLength()       const = 0;
    virtual int  tapSquareBurstSize()   const = 0;
    virtual int  tapWipeSpeed()         const = 0;   // 50..600 % (remote 7c005e6)

    // ── Messages + subliminal (13) ────────────────────────────────────────
    virtual bool        messagesEnabled()    const = 0;
    virtual std::string messages()           const = 0;   // CSV
    virtual int         messageInterval()    const = 0;
    virtual bool        messageRandom()      const = 0;
    virtual std::string messageDirection()   const = 0;   // horizontal-lr/rl, vertical-tb/bt, stream
    virtual bool        messageFlash()       const = 0;
    virtual bool        messagePulse()       const = 0;
    virtual bool        subliminal()         const = 0;
    virtual int         subliminalInterval() const = 0;
    virtual int         subliminalDuration() const = 0;
    virtual bool        subliminalStream()   const = 0;
    virtual bool        subliminalOverlay()  const = 0;
    virtual bool        subliminalFlash()    const = 0;

    // ── Depth (3) ─────────────────────────────────────────────────────────
    virtual bool depthEnabled()    const = 0;
    virtual int  depthIntensity()  const = 0;
    virtual bool depthOverlay()    const = 0;

    // ── Multi-layer (1) ───────────────────────────────────────────────────
    virtual bool layersEnabled() const = 0;

    // ── Lifecycle (2 — running drives engine on/off, displayOff for screen-off) ─
    virtual bool running()      const = 0;
    virtual bool displayOff()   const = 0;

    // ── Change notification ────────────────────────────────────────────────
    // The platform invokes the supplied callback on any setting change. Engine
    // marks itself dirty and re-reads at the next tick boundary. NOT called
    // from inside an engine method (the platform owns the dispatch order).
    virtual void onChanged(std::function<void()> cb) = 0;
};

}  // namespace matrixrain
