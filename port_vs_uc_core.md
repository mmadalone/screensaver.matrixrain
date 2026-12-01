# Kodi port vs UC Matrix rain: engine comparison

Written 2026-11-28. Read-only comparison.

- **UC side:** the working tree of `UC-Remote-UI` (v1.6.5 plus the uncommitted v1.6.6 work). Paths `src/...` are in that repo.
- **Kodi side:** `logs/kodi-matrix/kodi_port_snapshot_2026-11-28/`. Below, `port:` stands for that folder (`port:matrixrain_core/src/...`, `port:addon/src/...`).
- **Baseline:** the port was made from tag `v1.4.43`. Method: `git diff v1.4.43` of the engine files against the working tree, `git log v1.4.43..HEAD -- src/ui`, then each change looked for in the port; each port file compared with `git show v1.4.43:<file>`.
- **Engine files unchanged on the UC side since v1.4.43:** `messageengine.*`, `simcontext.h`, `gravitydirection.cpp`, `matrixrain/singlelayerrenderer.*`, `matrixrain/atlasbuilder.*` (`git diff --stat` lists none of them).
- **Version labels:** commits `98a8597`, `641f5c6`, `0c5e354`, `7c005e6`, `84bde8b`, `ba2270a` shipped in v1.6.2; `f0468ec` in v1.6.4; "v1.6.6" = uncommitted working tree.
- **What Kodi cannot use at all:** taps, the remote's buttons, the touch slider and screen-off do not exist for a Kodi screensaver. UC changes that only act through them are listed once, at the end of section 1, not as differences a viewer can see.

## The UC rain has it, the Kodi port does not

### 1. Every column (or row) gets rain over time

- **Remote:** when there are fewer streams than columns, each stream that re-enters moves to the next column of a golden-ratio walk, so every column rains within a few runs; no column stays empty.
- **Kodi:** each stream keeps the column it got at the start for the whole showing. With fewer streams than columns, the same columns stay empty all the time (spread evenly, see section 3, item 1).
- **When it shows on Kodi:** vertical rain (down/up) on a landscape TV whenever Column density is below 100 % (Kodi's slider stops at 100 %). Example at Kodi's defaults (1920 × 1080, font 28, Glyph spacing 65 % → cells of 18 px → 106 columns × 60 rows): density 70 % gives 74 streams for 106 columns, so 32 columns never rain. With **Rain layers on**, the far layer (35 % of the density) and the near layer (25 %) are always below one stream per column, even at density 100 % (the owner's Kodi setting): about two thirds of the far layer's and three quarters of the near layer's columns stay empty all showing. On the remote the same layers rain in every column over time.
- **UC:** `src/ui/rainsimulation.cpp:35` (`goldenLane`), `:115-136` (lane chosen at every spawn; `:123` the sparse case), `initStreams` sets `m_spreadCursor`. Commit `98a8597` "rain reaches every column and row" (v1.6.2).
- **Port:** absent. `port:matrixrain_core/src/RainSimulation.cpp:227-233` sets the column once at start; `spawnStream` (`:107-127`) only resets the travel axis, so the column never changes.

### 2. Rain layers: nearer characters hide the ones behind them

- **Remote:** with Rain layers on, a lit near-layer character hides the mid and far characters behind it, and a lit mid character hides far ones (while brighter than 30 % of a head, about the first 10 cells of a trail). The three layers read as solid planes in front of each other.
- **Kodi:** all three layers are drawn on top of each other with no hiding; far and mid characters show through the near layer's characters, so the layered rain looks more cluttered and see-through. The owner's Kodi has Rain layers on, so this applies to his setup.
- **UC:** `src/ui/matrixrain/layerocclusion.{h,cpp}` (new file), `src/ui/matrixrain/layerpipeline.cpp:660` and `:728` (the hide test), ink sizes from `src/ui/glyphatlas.cpp` `setInkMetrics`. Commit `641f5c6` (v1.6.2).
- **Port:** absent. `port:matrixrain_core/src/LayerPipeline.cpp:290` `countVisibleQuads(int glowFade)` and `renderAll` (`:367`) have no occlusion step (the v1.4.43 code).

### 3. Screen wipe sweeps the whole screen, edge to edge

- **Remote:** the "Screen wipe" chaos event sends streaks across every row (about one row in four skipped), starting at the left or right edge and running until the tail leaves the far edge.
- **Kodi:** the wipe starts at a random column somewhere on screen, covers at most 40 rows centred vertically, and each streak lives only its length + 6 ticks. At the default Trail speed (one move every 2nd tick) a streak moves about 4 to 6 cells and vanishes. A viewer sees a short flicker of streaks in the middle band of the screen, not a sweep. On a 1080p grid of 60 rows the top and bottom 10 rows never get any.
- **Note:** Screen wipe is on by default in Kodi (`port:addon/resources/settings.xml`, `glitchChaosWipe` default true; the owner's Kodi has it on), off by default on the remote.
- **UC:** `src/ui/glitchengine.cpp:187` `spawnWipe`, called at `:404` (chaos); commits `0c5e354` (edge to edge), `84bde8b` (a fast streak still draws its edge column), all v1.6.2.
- **Port:** old behaviour at `port:matrixrain_core/src/GlitchEngine.cpp:338-354` (`height = min(rows, 40)`, `framesLeft = length + 6`, start at a random `col`).

### 4. Wipe speed setting

- **Remote:** "Wipe speed" 50–600 % (default 100 %: one cell every 2nd tick) for the chaos wipe (and for the tap wipe).
- **Kodi:** no such setting; wipe streaks move on the glitch "Trail speed" clock.
- **UC:** `src/ui/glitchengine.h:220` `m_glitchChaosWipeSpeed`, pace logic `src/ui/glitchengine.cpp:168-178`; commit `7c005e6` (v1.6.2).
- **Port:** absent (no `glitchChaosWipeSpeed` in `port:addon/resources/settings.xml`, `GlitchEngine.h` or `KodiConfigSource`).

### 5. Glitch trails no longer garble message letters

- **Remote:** a glitch trail (Direction change, Scatter, a wipe streak) that crosses a hidden or subliminal message leaves its letters alone; the stream heads already did so.
- **Kodi:** a glitch trail writes a random character into every cell it enters, message letters included, so a trail crossing a message garbles letters for the rest of the message's time. Relevant to the owner's Kodi: messages, subliminals, Direction change, Scatter and Wipe are all on there.
- **UC:** `src/ui/glitchengine.cpp:151-164` (`stepOnce`, guard at `:159`); commit `0c5e354` (v1.6.2).
- **Port:** old behaviour at `port:matrixrain_core/src/GlitchEngine.cpp:163-170` (no message check).

### 6. UC changes that a Kodi screensaver cannot show (no taps, buttons, touch slider or screen-off)

Listed for completeness; none is a visible difference on Kodi.

- **Stream spawn tap effect now starts streams** (v1.6.6, `src/ui/rainsimulation.cpp` `tapSpawn`, `TAP_STREAMS_MAX = 15` at `src/ui/rainsimulation.h:152`). The port keeps the v1.4.43 code that never found a free stream (`port:matrixrain_core/src/RainSimulation.cpp:676-702`). Dead code on Kodi.
- **Tap wipe edge to edge and its Wipe speed** (v1.6.2, `src/ui/rainsimulation.cpp:673`); the port's `tapWipe` is the old one (`port:...RainSimulation.cpp:633-651`). Dead code on Kodi.
- **Held d-pad direction, OK twice, Auto-rotate resuming** (`endSteer`, `resumeAutoRotation`, `src/ui/matrixrain.cpp`, v1.6.6; d-pad direction surviving screen-off, `ba2270a`, v1.6.2). No buttons on Kodi.
- **Rain layers follow the direction the primary rain heads for, and return to its Direction when gravity mode ends** (v1.6.6, `src/ui/matrixrain/layerpipeline.cpp:268-275`, `RainSimulation::leaveGravityModeFor`, `setDirection` saving the Direction while in gravity mode). In the port the layers get the rotation vector on every rotation tick (`port:addon/src/main.cpp:576-583`) and gravity mode is never switched off during a showing (settings are read at `Start()`), so the old flaws (a direction held before the first sync; a layer coming back to "down") cannot appear. The port does carry the latent case: at `Start()` the layers' saved direction becomes "down" whatever the Direction is (`rebuildAtlas` syncs the layers before `applyConfigToEngine`, `port:addon/src/main.cpp:388` then `:520`), harmless while gravity mode never turns off mid-showing.
- **A speed change no longer holds the rain still** (`m_rearmAtSpeed`, `src/ui/matrixrain.cpp:588-604`, `f0468ec`, v1.6.4): only for live speed changes from the touch slider.
- **Starting values of Rotation speed and Trail bend actually applied** (v1.6.6, `src/ui/matrixrain.cpp:165-172`): fixes a UC-only fault (setters skipped the starting value). The port always applies its values (`port:addon/src/main.cpp:451-452`), so it never had that fault; its defaults differ, see section 2, item 4.
- **Messages and subliminals timed with the real tick at slow speeds** (v1.6.6, `rainTickIntervalMs`, `src/ui/rainsimulation.h:27`, used at `src/ui/rainsimulation.cpp:443`): UC had 150 ms in the message timing and 300 ms in its timer. The port uses 150 ms in both places (`port:matrixrain_core/src/RainSimulation.cpp:382` and `port:addon/src/main.cpp:569`), so its messages are already on time; its tick cap differs, see section 2, item 1.
- **Opening in the dark, atlas build waiting for the wake, `motionState()`** (v1.6.6): screen-off and test plumbing.

## Same feature, different behaviour

### 1. The slowest Animation speeds are faster on Kodi

- **Remote:** tick = 50 ms / speed, kept between 25 and 300 ms; Animation speed 10 gives 250 ms (4 steps a second).
- **Kodi:** the same formula but kept between 25 and **150** ms. Every Kodi speed below one third (Animation speed slider under about 17, and the slider goes down to 0) runs at 150 ms, about 6.7 steps a second; the rain cannot get as slow as on the remote (1.67 times faster at the bottom).
- **UC:** `src/ui/rainsimulation.h:21-29` (`RAIN_TICK_MAX_MS = 300`, `rainTickIntervalMs`), used by the item's timer. The item's 300 ms cap was already there at v1.4.43 (`TICK_MAX_MS = 300` in `matrixrain.cpp`); only the simulation's copy had 150.
- **Port:** `port:addon/src/main.cpp:569` (`std::clamp(..., 25, 150)`), taken from the simulation's copy (`port:matrixrain_core/src/RainSimulation.cpp:20`).

### 2. Kodi steps the rain at most once per drawn frame

- **Remote:** a timer runs the steps; at the top speed, 25 ms, that is 40 steps a second.
- **Kodi:** the step runs inside `Render()`: at most one step per frame, and the clock restarts at the frame time (`m_lastTickTime = now`), so a step interval rounds up to whole frames. On a 60 Hz display any interval under 33 ms becomes 33 ms: Kodi's Animation speed above about 75 all look the same (30 steps a second), while the remote keeps speeding up to 40. On a 50 Hz display the ceiling is 25 steps a second.
- **UC:** `src/ui/matrixrain.cpp` (`startTimerAtSpeed`, `m_timer.start(speedIntervalMs())`).
- **Port:** `port:addon/src/main.cpp:566-592`.
- The effect at the default speed (50 ms, exactly 3 frames at 60 Hz) is under "Could not settle".

### 3. Auto-rotate turns with the rain's speed on Kodi

- **Remote:** the rotation has its own 50 ms clock, so "Rotation speed" alone sets how fast the direction turns (30 % = a full turn in about 10.5 s), whatever the Animation speed.
- **Kodi:** the rotation advances once per rain step. It matches the remote only at Animation speed 50. At Animation speed 100 it turns about 1.5 times faster on a 60 Hz display (2 times without the frame limit of item 2); at Animation speed 16 and below it turns 3 times slower (150 ms steps).
- **UC:** `src/ui/gravitydirection.cpp:10` (`setInterval(AUTO_ROTATE_MS)`), `src/ui/gravitydirection.h:50` (`AUTO_ROTATE_MS = 50`). Same at v1.4.43.
- **Port:** `port:addon/src/main.cpp:576-584` calls `m_gravity.tick()` inside the step gate; `port:matrixrain_core/include/matrixrain/GravityDirection.h:66` keeps an unused `AUTO_ROTATE_MS = 50`.

### 4. Trail bend default: Kodi bends much tighter

- **Remote (v1.6.6):** Rotation speed 30 %, Trail bend 13 % (0.08 of the turn per step), the values the remote really ran at before v1.6.6.
- **Kodi:** Rotation speed 30 % (same), Trail bend **30 %** = 0.21 per step, so trails curve about 2.6 times more sharply by default. (The owner's Kodi uses 60 % / 50 %.)
- **UC:** `src/ui/matrixrain.h:508-509`; mapping `gravityLerpRateForBend`, `src/ui/rainsimulation.h:33-35`.
- **Port:** `port:addon/resources/settings.xml:131` (`autoRotateBend`, default 30), `port:addon/src/KodiConfigSource.cpp:81`; same mapping at `port:addon/src/main.cpp:188-192`.

### 5. Character spacing (grid pitch)

- **Remote:** fixed: characters every 0.85 × font size.
- **Kodi:** a "Glyph spacing" setting, 30–100 % of the font size, default **65 %** (the owner's: 64 %). Columns and rows sit closer together than on the remote at the same font size, so neighbouring characters overlap more and the grid has about 1.3 times more columns and rows.
- **UC:** `src/ui/glyphatlas.cpp:28` (`GRID_STEP_RATIO = 0.85f`).
- **Port:** `port:matrixrain_core/src/GlyphAtlas.cpp:135`, `:153-154`; setting `port:addon/resources/settings.xml:177`.

### 6. Font for ABC, 01 and the message letters

- **Remote:** Kana uses Noto Sans Mono CJK JP; ABC, 01 and 123 use the system's monospace font.
- **Kodi:** every character set is drawn from the one bundled `NotoSansMonoCJKjp.otf` (both font slots load the same file), so Latin letters and digits have Noto's shapes.
- **UC:** `src/ui/glyphatlas.cpp:90-95`.
- **Port:** `port:addon/src/main.cpp:252-253`, `:400-401`, `:414-415`; `port:matrixrain_core/src/GlyphAtlas.cpp:94-100`. Whether that file has Latin glyphs at all is under "Could not settle".

### 7. Character set choices

- **Remote:** Kana, ABC, 01, 123.
- **Kodi:** katakana, cjk, ascii, binary. No 123 (digits only) choice; "cjk" draws exactly what "katakana" draws (`charsetString` maps both to the katakana list).
- **Port:** `port:addon/resources/settings.xml:146-157`; `port:matrixrain_core/src/Charsets.cpp:28-33`. UC: `src/ui/glyphatlas.cpp:73-75`.

### 8. Setting ranges and mappings that change what a viewer can get

Same engine rule on both sides; the settings feed it differently.

| Setting | Remote | Kodi | What a viewer sees |
| --- | --- | --- | --- |
| Trail fade | slider 20–100 → fade 0.80–0.96 (default 0.88) | `fadeRate` 50–99 → fade 0.50–0.99 (default 0.88; owner 0.85) | Same default. Kodi can go much steeper (tails nearly gone after a few cells) and slightly gentler. |
| Trail length | slider 5–100 → 5–180 cells, default 83 cells | `trailLength` 5–120 cells as typed, default 25 | Kodi's default trails are about a third as long. |
| Column density | 20–500 % | 0–100 % | Kodi cannot pack more than one stream per lane, so (with section 1, item 1) vertical rain below 100 % always has empty columns. |
| Message interval | 5–60 s | slider 5–600 s, but the engine caps it at 120 s | On Kodi everything above 120 s behaves as 120 s. |
| Subliminal interval | 1–30 s, default 5 | slider 5–600 s, default 30, engine caps at 30 s | Kodi's slider does nothing above 30. |
| Subliminal duration | 2–40 ticks, default 8 | slider 1–60, default 3, engine clamps to 2–40 | 1 acts as 2; above 40 acts as 40. |
| Glitch defaults | Glitch on, intensity 30, Reverse glow on, Direction change on (frequency 30, length 5, fade 20); Chaos frequency 50; Scatter frequency 50, length 8; Wipe off | Glitch off, rate 20, Reverse off, Direction change off (rate 20, length 10, fade 50); Chaos frequency 20; Scatter rate 30, length 20; Wipe on | Different look out of the box only. |
| Message defaults | Hidden messages on, text empty, Random order on | messages off, three film quotes, random off | Defaults only. |

Sources: Kodi `port:addon/resources/settings.xml` (lines 35-60, 168, 375-428), `port:addon/src/KodiConfigSource.cpp:56-145`; engine clamps `port:matrixrain_core/src/MessageEngine.cpp:374`, `:390`, `:397` (the same clamps as UC `src/ui/messageengine.cpp`); remote values from `matrix-screensaver-feature-reference.md`.

## Only the Kodi port has it

### 1. Even spread of the streams at the start (its own fix of a v1.4.43 fault)

- **What:** with fewer streams than columns, v1.4.43 put stream `i` in column `i % columns`, so all streams sat in the left-hand columns and the right part of the screen stayed empty. The port spreads them evenly instead (`(i × columns) / streams`). The empty columns are then spread across the screen, but they stay empty for the whole showing (section 1, item 1). The remote fixed the same fault differently in v1.6.2 (every column takes a turn).
- **Why:** the port's comment: on a large display at low density "plain modulo would cluster all streams on the low edge".
- **Where:** `port:matrixrain_core/src/RainSimulation.cpp:221-233`; v1.4.43 `src/ui/rainsimulation.cpp:223-224`.

### 2. Glyph spacing setting

- See section 2, item 5. `port:addon/resources/settings.xml:177`, `port:matrixrain_core/src/GlyphAtlas.cpp:135`.

### 3. GPU texture-size limit

- **What:** before building the character images, the port checks the GPU's largest texture (`GL_MAX_TEXTURE_SIZE`). If the atlas would be too tall, it first cuts the number of brightness steps (at least 2), then shrinks the character cells (not under 8 px). A viewer could see coarser fading along the trails, or characters smaller than the chosen font size, in Rainbow, Rainbow+ and Neon at large font sizes.
- **Why:** the comment: the Raspberry Pi 5 reports 4096, and an atlas over that "silently fails / truncates ... and the screen goes blank"; at font 28 in rainbow or neon the atlas would be about 4676 × 5904.
- **Where:** `port:matrixrain_core/src/GlyphAtlas.cpp:230-256`; `port:addon/src/main.cpp:240`, `:381`.
- Whether it triggers at the owner's settings: "Could not settle".

### 4. Character images cached on disk

- **What:** built atlases are saved under the add-on's user folder and reused at the next start. Faster start, nothing visible. (The remote keeps an in-memory cache only.)
- **Where:** `port:matrixrain_core/src/AtlasBuilder.cpp`, `port:matrixrain_core/src/GlyphAtlas.cpp:509` onwards; `port:addon/src/main.cpp:221-222`.

### 5. A new Direction turns the running streams at once

- **What:** `setDirection` also turns every running stream to the new direction (outside gravity mode). v1.4.43 and today's UC leave running streams alone; the remote restarts the streams after a Direction change instead.
- **Visible?** Practically never on Kodi: settings are read at `Start()`, before the streams exist.
- **Where:** `port:matrixrain_core/src/RainSimulation.cpp:437-446`; UC `src/ui/rainsimulation.cpp` `setDirection` has no such loop.

### 6. Glitch trails cleared when the grid is rebuilt

- **What:** `GlitchEngine::resize` also empties the list of glitch trails; v1.4.43 and today's UC keep them. Only matters at a rebuild during a showing (not normally on Kodi).
- **Where:** `port:matrixrain_core/src/GlitchEngine.cpp:56-59`; v1.4.43 `src/ui/glitchengine.cpp:35-38`.

## Same on both sides

Checked against v1.4.43 and today's code (for areas UC has not changed since v1.4.43, port = v1.4.43 = today):

- Stream count (`max(columns, rows)` or `columns + rows` for diagonals, × density, capped at 3 × max), trail length per stream (half to full value, at least 4), pause between runs (2 to 15 / speed ticks), re-entry and start-up stagger, diagonal entry, gravity-mode 2-D golden spawn walk.
- Brightness: 16 / 8 / 6 levels, `fade^b` ramp, 128-entry distance map, head at full brightness, Invert trail, afterglow age rule (`128 × Glow fade / 100`, at least 4) and its colour.
- Colours: the six single-colour hex values, Rainbow (12 hues), Rainbow+ (24), Neon (24 picked hues, lightness 0.75 / 0.85).
- Color layers: depth factor range, Overlay mode 30 %, speed and trail scaling, teal / chartreuse tint (`depthColor`), far band shifted 0.35 column with a brightness floor and 0.7 fade, near band 1.3 fade, the three overlap bands, hue shift per depth.
- Depth glow (shrinking afterglow, Min size), and that it does nothing with Rain layers on.
- Rain layers table (65 / 100 / 135 % size, 35 / 100 / 25 % streams, 50 / 100 / 120 % trail, speed 0.5 / 1 / 1.5, far brightness 30 %, glitches and messages on the mid layer only), apart from section 1, items 1 and 2.
- Glitches: character swap, brightness flicker, reverse glow, column flash, column stutter, Direction change (chances, length, life, direction mask), the one Trail-speed clock, the 200 / 300 trail caps.
- Chaos events: interval formula and jitter, 15 % combined event, Surge, Scramble, Freeze, Square burst, Ripple, Scatter with its own timer, the 10-pulse cap; all except Screen wipe (section 1, item 3).
- Hidden messages and subliminal messages: 40-tick duration, letter step 0.55 × font size, surrounding flash, brightness pulse, placement and directions, in-stream and overlay subliminals, caps (500 overlay cells, 60 subliminal cells), the guard that keeps stream heads and the character swap off message cells.
- Gravity turning rule (`direction += (target − direction) × bend`, renormalised), the Rotation speed and Trail bend formulas, rotation start angle 0 (down).

## Could not settle

- **Does Kodi's font have Latin letters?** Kodi draws every character set, and the message letters, from `resources/fonts/NotoSansMonoCJKjp.otf`. If that file is the same 23 KB katakana subset the remote ships, letters A–Z (ABC set, messages) may be missing or fall back to blank glyphs on Kodi; the remote draws those with the system monospace font. The font file is not in the snapshot, so its glyph coverage could not be checked. (On the remote the katakana set's digits 0–9 come from the same subset, so digits are probably present.)
- **The real step rate at the default speed on Kodi.** 50 ms is exactly three 60 Hz frames, and the port compares whole milliseconds (`duration_cast<milliseconds>` truncates), so a frame that lands a fraction early is counted as 49 ms and the step slips to the fourth frame (66.7 ms). The rain may therefore run up to a quarter slower than the remote at the same setting. It depends on Kodi's frame timing on the Raspberry Pi 5 and needs a measurement.
- **Whether the texture-size limit (section 3, item 3) changes anything at the owner's settings** (green, katakana, font 28, Color layers and Rain layers on): it depends on the FreeType line height of the font at each layer's size; the single-colour atlas is probably well under 4096, but this was not computed.
- **Three settings in the owner's installed Kodi file have no code in the snapshot:** `kodiChanSpeed`, `kodiMuteChaos`, `kodiVolDensity` (`port:installed/user_settings.xml`); `KodiConfigSource::refreshFromKodi` has only an empty "Kodi input" heading (`port:addon/src/KodiConfigSource.cpp:142`) and `port:addon/resources/settings.xml` does not declare them. They are probably left over from an older build; what they did could not be checked here.
