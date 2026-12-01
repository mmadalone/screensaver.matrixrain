# Matrix Rain for Kodi — v1.1 plan (catch up with the remote + tidy)

Written 2026-12-01. Inputs: `port_vs_uc_core.md`, `matrix-screensaver-feature-reference.md`,
`check_findings.md`, `README.md`, `PLAN.md` (Appendix G), the live code, Kodi 21.3 source at `~/xbmc`
(tag `21.3-Omega`), and the remote's code: **`UC-Remote-UI-v1.6.6-wip/`** (copy of the dev PC's tree, v1.6.5 + the
uncommitted v1.6.6 work, with `_ENGINE_CHANGES_since_v1.4.43.diff` = every engine change since the port's baseline).
Tag `v1.6.5` was also fetched into `UC-Remote-UI/` (objects and refs only, working tree untouched) to split the diff
by commit.

## Decisions taken (owner, 2026-12-01)

| Question | Answer |
| --- | --- |
| Engine sync | **All of it**: the 4 visual fixes and the 3 timing fixes |
| Tap effects | **Fire on their own** at random spots ("Random bursts") |
| Clock / date | **Skip** |
| Settings clean-up | **All four**: fix broken settings, digits-only set, working custom colour, complete katakana |

## What the code check found (beyond the docs)

1. **No version control.** `matrix_screensaver/` is not a git repo (only `UC-Remote-UI/` is). The 2026-11-28 snapshot
   is byte-identical to the live code, so nothing has drifted since then.
2. **Baseline is healthy.** Engine + addon build clean with ninja; `matrixrain_core_smoke` passes (100 ticks, 42 streams).
   One compiler warning: `CMatrixRainScreensaver` lacks `ATTR_DLL_LOCAL` (Kodi's own classes are declared with it,
   `kodi/addon-instance/Screensaver.h:187`).
3. **The 5 log errors** come from `tapBurstCount`, `tapBurstLength`, `tapSpawnCount`, `tapSpawnLength`,
   `tapSquareBurstSize`: read in `KodiConfigSource.cpp:100-104`, never declared in `settings.xml`.
4. **Glyph spacing read as the wrong type.** `SetSetting` (`main.cpp:327-345`) keeps a hand-written list of integer
   settings; `glyphSpacing` is missing, so it is read with `GetBoolean()`. Root cause: three separate name lists
   (`refreshFromKodi`, the `stage()` overloads, `SetSetting`) that can drift apart.
5. **Font question settled.** `fc-query` on the bundled font: `30-39 41-5a 30a0-30ef`, so A–Z and 0–9 are present
   (messages and ABC are fine); only ヲ (U+30F2) and ン (U+30F3) are missing, and both are in the katakana set
   (`Charsets.cpp:19`).
6. **Stale-cache hazard for the font fix.** The on-disk atlas cache key (`AtlasBuilder.cpp:84-100`) has colour, mode,
   size, charset, fade, depth and spacing, but **not the font**. A new font file would keep loading the old cached
   images with the two blanks.
7. **Already there, no new code needed:** the engine already has a digits-only set (`CHARS_DIGITS`, `"digits"`,
   `Charsets.cpp:30`); an unknown colour mode already falls back to the custom colour (`Palette.cpp:22-29`); a UTF-8
   decoder already exists (`utf8ToU32`, `Charsets.cpp`), while `main.cpp:494-497` copies message bytes one by one.
8. **Your saved settings** (`~/.kodi/userdata/addon_data/screensaver.matrixrain/settings.xml`): Auto-rotate off,
   speed 30 (83 ms per step), density 100, Color layers and Rain layers on, glitch + chaos + wipe on, messages and
   subliminals on. So the timing fixes don't change what you see today; the every-column and layer-hiding fixes do.
9. **v1.6.6 is available** in `UC-Remote-UI-v1.6.6-wip/`. Against v1.6.5 it changes, on the engine side, only
   `rainsimulation.{h,cpp}`, `layerpipeline.{h,cpp}` and one getter in `gravitydirection.h`: the tap "Stream spawn"
   rework (own pool of 15; the port's copy never finds a free stream), one shared tick helper (25–300 ms) and one
   shared Trail-bend mapping (`gravityLerpRateForBend`, duplicated today in `main.cpp:188-192`), default values on
   every `StreamState` field, and the Rain layers following the primary rain's direction (`leaveGravityModeFor`).
   The tap dispatcher (`inputhandler.cpp`) is unchanged since v1.6.5; the rest of v1.6.6 is remote-only (steering,
   held OK, display-off).

## Guiding rules for the work

- **Port, don't reinvent.** Each remote fix is brought over from its commit as close to line-for-line as the Qt→STL
  swap allows (`QVector`→`std::vector`, `qBound`→`std::clamp`, `quint8`→`uint8_t`), with the commit hash in a
  comment, so later remote fixes stay easy to carry over.
- **Engine logic lives in `matrixrain_core`; Kodi plumbing stays in the addon.** New logic (the burst director) goes
  in the core, where it can be tested without Kodi.
- **Tests come with each change.** The remote's commits ship tests (Qt Test). The engine-level ones get ported to a
  plain C++ test runner under `matrixrain_core/test/` and run through CTest — no new libraries.
- **One commit per step**, each building and passing tests, so any step can be undone on its own.

## Phase 0 — Safety net (no visible change)

1. `git init` in `matrix_screensaver/`; `.gitignore` for `build/`, `UC-Remote-UI/` (its own repo), `UC-Remote-UI-v1.6.6-wip/` (reference copy),
   `kodi_port_snapshot_2026-11-28/`. First commit = today's code exactly.
2. Turn `test/` into a CTest suite: keep `smoke_main.cpp`, add a tiny assert helper and one file per area
   (`test_streams.cpp`, `test_glitch.cpp`, `test_layers.cpp`, `test_bursts.cpp`, `test_timing.cpp`).
3. Add `ATTR_DLL_LOCAL` to the screensaver class (kills the warning, matches Kodi convention).

## Phase 1 — Bring the rain up to the remote (engine, `matrixrain_core`)

| Step | What you'll see | Source | Port files |
| --- | --- | --- | --- |
| 1a | Every column gets rain over time; no permanently empty columns, also on the far and near Rain layers | `98a8597` | `RainSimulation.{h,cpp}` (`goldenLane`, lane picked at each spawn, `m_spreadCursor`) |
| 1b | Glitch streaks leave message letters alone | `0c5e354` (`stepOnce` guard) | `GlitchEngine.cpp` |
| 1c | Screen wipe sweeps edge to edge across the whole screen | `0c5e354`, `84bde8b` | `GlitchEngine.{h,cpp}`, `RainSimulation.cpp` |
| 1d | New "Wipe speed" setting (50–600 %) for the chaos wipe (and the bursts' wipe) | `7c005e6` | `GlitchEngine.h`, `RainSimulation.h`, `LayerPipeline.cpp` |
| 1e | Rain layers: a lit nearer character hides what is behind it; layers read as solid planes | `641f5c6` | new `LayerOcclusion.{h,cpp}`, `GlyphAtlas` ink sizes, `LayerPipeline.{h,cpp}` |
| 1f | Slowest speed goes down to 300 ms per step (was capped at 150) | v1.6.6 `rainTickIntervalMs`, `gravityLerpRateForBend` | shared helpers in `RainSimulation.h`, used by messages, the layers and the addon (replaces `main.cpp`'s own copies) |
| 1g | Rain layers always rain the way the main rain does (no layer stuck facing down) | v1.6.6 `leaveGravityModeFor`, `syncLayerConfig` | `RainSimulation.{h,cpp}`, `LayerPipeline.{h,cpp}` |
| 1h | None (safety): every stream field starts at a defined value | v1.6.6 `StreamState` initialisers | `RainSimulation.h` |

Notes:
- **1e is the big one** (~380 lines of engine + pipeline changes). It is CPU culling done once per frame; at 1080p
  with your settings the far layer has ~17,000 cells. Measure frame time before/after on the Pi (debug log line);
  accept only if a frame still fits in 16.7 ms with margin.
- **Source for every step** is `UC-Remote-UI-v1.6.6-wip/` (the final code), cross-checked against the single
  commits in `UC-Remote-UI/` (v1.4.43 → v1.6.5) so each port commit matches one remote change.
- The remote's tests for these changes are in `UC-Remote-UI-v1.6.6-wip/test/matrixrain/test_matrixrain.cpp`; the
  engine-level ones are ported with each step.

## Phase 2 — Timing in the Kodi wrapper (`main.cpp`)

Kodi hands a screensaver no frame time, so the addon keeps its own clock (as Kodi's own screensavers do). Today it
does one step at most per frame and restarts its clock at the frame time, which loses time.

1. **Fixed-step clock** (the standard game-loop pattern): add the real time since the last frame (microsecond
   precision, not whole ms) to a bank; run a step for every full tick in the bank. Up to 4 steps per frame, so
   speeds above ~75 really are faster than 30 steps/s. After a stall (> 250 ms, e.g. Kodi busy) the bank is emptied
   instead of replaying a burst. Also fixes the "default speed may run a quarter slow" doubt.
2. **Auto-rotate on its own 50 ms clock**, separate from the rain step, as on the remote (`AUTO_ROTATE_MS = 50`
   already sits unused in `GravityDirection.h:66`).
3. The latent "layers start facing down" order (`rebuildAtlas` syncs layers before `applyConfigToEngine`,
   `main.cpp:388` vs `:520`) is fixed by step 1g; the wrapper's extra `applyGravityDirection` call becomes
   redundant with the v1.6.6 `syncLayerConfig` and is removed.

## Phase 3 — Random bursts (tap effects firing on their own)

1. **Stream spawn fix** (dead in the port today): port the v1.6.6 `tapSpawn` rework (own stream pool of 15 after the
   rain's streams, keep their own direction, flash 3 ticks, never reused, safety limit `cols + rows + length`
   moves, `removeTapStreams`).
2. **Tap wipe edge to edge + its own Wipe speed** (`RainSimulation::tapWipe`, v1.6.5).
3. **New `BurstDirector` in the core**: a Qt-free copy of the remote's tap dispatcher
   (`inputhandler.cpp:140-220`: per-effect switches, "Randomize" chance, at least one always plays, radius
   `max(3, min(cols, rows) / 6)`). It picks a random cell and fires on the mid layer when Rain layers are on.
4. **Timer** in the addon, on the rain's clock: "Burst interval" with ± jitter like the chaos timer.
5. **Settings** (new "Random bursts" section, off by default): on/off, interval, the 8 effect switches (remote
   defaults: wipe off, the rest on), Randomize + Chance, and the existing count/length/size values — now declared,
   which removes the 5 log errors.

## Phase 4 — Settings clean-up (`settings.xml`, `KodiConfigSource`, `strings.po`)

1. **One settings table** in `KodiConfigSource` (name, type, default, min, max) drives `refreshFromKodi`, `stage` and
   `SetSetting`. Fixes the Glyph-spacing type bug and stops the lists drifting apart again.
2. **Remove "CJK (full)"** from the list (identical to Katakana). The engine keeps accepting `cjk` as Katakana.
3. **"123" digits-only** option added to Characters (engine support already exists).
4. **Custom colour that works**: add "Custom" to the Color list; the colour field becomes Kodi's own colour picker
   (`<control type="colorbutton">`, in 21.3 since `SettingControl.h:305`), shown only while Color = Custom; the
   parser accepts the picker's `AARRGGBB` as well as today's `#AARRGGBB`.
5. **Sliders that match the engine**: Direction trail speed 10–100, Direction trail length 3–30, Square burst size
   2–10, message Interval 5–120 s, subliminal Interval 1–30 s, subliminal Duration 2–40.
6. **8 direction switches** replace the 0–255 "Direction trail mask"; the addon builds the mask from them (engine
   unchanged). At least one stays on.
7. Messages decoded with the existing `utf8ToU32`.
8. Show/hide dependent rows (`<dependencies>`), e.g. Wipe speed only while Screen wipe is on.

## Phase 5 — Font with all 46 katakana

1. Install Debian's packages: `fonts-noto-cjk` (full Noto Sans Mono CJK JP, SIL OFL) and `python3-fonttools`.
2. Rebuild the subset with `pyftsubset`: 0–9, A–Z, space, U+30A0–U+30FF (adds ヲ, ン). Expected size still tiny
   (~25 KB). Ship the OFL licence text next to it (the remote does the same, `441ecef`).
3. **Add a font fingerprint to the atlas cache key** (and bump the cache file version) so the old cached images are
   not reused. Clear `atlas_cache/` once on deploy as a belt-and-braces step.

## Phase 6 — Release

1. Version 1.0.0 → **1.1.0** (`CMakeLists.txt`), `<news>` block in `addon.xml.in`.
2. `scripts/deploy-kodi.sh`, then `sudo systemctl restart kodi` (needed for a new `.so`, README "Deploy").
3. Check: Kodi log has no `matrixrain` errors at start; frame-time log line in range; you look at it on the TV with
   your settings, then with Rain layers off, Auto-rotate on, speed 10 and speed 100, Random bursts on.
4. Update `README.md` and add Appendix H to `PLAN.md`.

## Changes that break or alter something (flagged)

| Change | Who notices | Effect |
| --- | --- | --- |
| Every-column rain (1a) | You (density 100 + Rain layers) | Far/near layers fill in; the rain looks denser. Intended. |
| Layer hiding (1e) | You (Rain layers on) | Less see-through clutter. Intended. |
| Edge-to-edge wipe (1c) | You (wipe on) | Wipes become big, visible sweeps. If too much, turn Screen wipe off or lower Wipe speed. |
| Speed range / multi-step (1f, 2.1) | Anyone at speed < 17 or > 75 | Slower at the bottom, faster at the top. Not your 30. |
| Auto-rotate clock (2.2) | Anyone with Auto-rotate on | Rotation speed no longer depends on Animation speed. You have it off. |
| Slider ranges (4.5) | Saved values outside the new range | Kodi resets that one setting to its default. Yours are all inside. |
| CJK option removed (4.2) | Anyone who picked CJK | Kodi falls back to the default (Katakana), which looks identical. You use Katakana. |
| Direction mask → switches (4.6) | Anyone with a custom mask | Goes back to all directions on. Yours is the default 255. |
| Font + cache key (5) | Everyone, once | First start after the update rebuilds the character images (a second or so). |
| Settings code (4.1) | Developers | Internal rewrite of how settings are read; no setting IDs change except those listed. |

## Still open (my defaults unless you say otherwise)

- **Kodi-tuned defaults stay** (font 28, trail 25, Glyph spacing 65, Trail bend 30, glitch off). Only new settings
  take the remote's defaults.
- **Column density stays 0–100.** The remote allows up to 500; can be a follow-up.
- Leftover `kodiChanSpeed` / `kodiMuteChaos` / `kodiVolDensity` in your settings file are harmless and left alone.
