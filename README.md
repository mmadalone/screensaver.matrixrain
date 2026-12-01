# Matrix Rain Screensaver for Kodi

GPU-accelerated matrix-rain screensaver for Kodi 21 (Omega) on Raspberry Pi 5,
ported from the UCR3 (Unfolded Circle Remote 3) firmware's Qt-based engine.

**Status (2026-05-23):** Phase 1 + 2 + 3 closed. Production-ready as a normal
Kodi screensaver. Phase 4 (mid-session DPAD control via JSON-RPC bridge) dropped
as architecturally infeasible — see [PLAN.md](PLAN.md) Appendix G.

---

## What it does

Drop-in replacement for Kodi's stock dim/black screensaver: triggers on the same
idle timeout, renders a full-screen matrix-rain animation with extensive
customization. Dismisses on any input like every other Kodi screensaver.

**Features**

- 9 color modes — `green`, `blue`, `red`, `amber`, `white`, `purple`, `rainbow`,
  `rainbow gradient`, `neon`.
- 4 charsets — `katakana` (classic Matrix), `cjk`, `ascii`, `binary`.
- 8 movement directions (down/up/left/right + 4 diagonals) plus gravity
  auto-rotate.
- 3-plane depth parallax with per-stream depth tinting.
- Glow / fade / trail length / glyph spacing / font size sliders.
- Glitch engine: flash, stutter, reverse-trail, random-color, directional
  glitches.
- Chaos bursts: scramble, freeze, square burst, ripple, wipe, scatter.
- Message + subliminal text injection with configurable timing and direction.
- Per-mode atlas caching to `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/`.

---

## Architecture

```
matrix_screensaver/
├── matrixrain_core/                # Qt-free C++17 static lib (engine).
│   ├── include/matrixrain/         #   public headers
│   └── src/                        #   RainSimulation, GlyphAtlas, AtlasBuilder,
│                                   #   LayerPipeline, SingleLayerRenderer,
│                                   #   GlitchEngine, MessageEngine, GravityDirection,
│                                   #   Palette, Charsets, Vertex
├── kodi-addons/
│   └── screensaver.matrixrain/     # Kodi binary screensaver addon.
│       ├── src/main.cpp            #   GLES 2.0 wrapper + lifecycle
│       ├── src/KodiConfigSource.*  #   settings -> IConfigSource adapter
│       ├── resources/settings.xml  #   Kodi-side settings schema (UI)
│       ├── resources/fonts/        #   FreeType-loaded glyph fonts
│       └── resources/language/.../ #   strings.po (UI labels)
├── scripts/deploy-kodi.sh          # On-device installer (rsync to ~/.kodi).
├── PLAN.md                         # Full architectural log + decision history.
└── UC-Remote-UI/                   # Reference checkout of the upstream UCR3
                                    # firmware fork (read-only — source of the
                                    # carved-out engine).
```

Originally a three-addon split (PLAN.md decision #10), reduced to a single
binary addon on 2026-05-23 when Phase 4 was dropped — the `service.matrixrain`
keymap-installer became dead weight once mid-session DPAD control was ruled out.
See PLAN.md Appendix G for the decision trail.

The engine (`matrixrain_core`) is Qt-free POD/STL code so the Kodi binary
screensaver addon can link against it directly. The UCR3 firmware (separate
repo, not modified by this project) is the reference impl — see
`UC-Remote-UI/src/ui/matrixrain/` for the canonical Qt-bound equivalents.

---

## Build

Prerequisites (Debian trixie / aarch64):

```
sudo apt install build-essential cmake ninja-build libfreetype-dev kodi-addon-dev
```

```bash
cd kodi-addons/screensaver.matrixrain
cmake -B build -G Ninja .
cmake --build build
```

Produces `build/screensaver.matrixrain.so.1.0.0` (~1.2 MB) and `build/addon.xml`
with `@PROJECT_VERSION@` / `@SCREENSAVER_INSTANCE_VERSION@` substituted by the
`kodi-addon-dev` CMake macros.

---

## Deploy

On the target Kodi machine (madteevee):

```bash
./scripts/deploy-kodi.sh
sudo systemctl restart kodi
```

The script rsyncs the addon to `~/.kodi/addons/screensaver.matrixrain/`. A full
Kodi restart is required so its dynamic linker re-mmaps the new .so (Linux
`dlclose`/`dlopen` of the same path during a running Kodi process can return the
cached image rather than reading from disk).

Activate from Kodi UI: `Settings → Player → Screensaver → Matrix Rain`. All
settings live under that addon's *Settings* dialog.

---

## Settings reference

Five top-level categories visible in the Kodi UI (`Settings → Player →
Screensaver → Matrix Rain → Settings`):

| Category | Notable settings |
|---|---|
| **General → Palette** | Color mode, custom color (hex). |
| **General → Motion** | Speed, density, trail length, direction (8 + gravity), glow, glow fade, depth glow, invert trail. |
| **General → Gravity** | Gravity mode, auto-rotate speed, auto-rotate bend. |
| **Glyphs** | Charset, font size, fade rate, **glyph spacing** (new, 30–100). |
| **Effects → Glitch core** | Glitch on/off, rate, flash/stutter/reverse/random-color, directional glitch settings. |
| **Effects → Chaos** | Chaos frequency / intensity / surge / scramble / freeze / square-burst / ripple / wipe / scatter. |
| **Effects → Depth** | Depth enabled, intensity, overlay. |
| **Effects → Layers** | Multi-layer mode (3 planes: far / mid / near). |
| **Messages** | Messages enabled, list (CSV), interval, random, direction, flash, pulse. |
| **Messages → Subliminal** | Subliminal injection settings. |

### Notes on knobs that interact

- **Trail length × fade rate.** Engine uses `pow(fadeRate, dist)` decay applied
  twice (brightnessMap level + atlas pen color). At `fadeRate=60` only 2 cells
  are visible regardless of trail length. To see longer trails, raise `fadeRate`
  toward 95+. Default `fadeRate=88` shows ~10 cells.

- **Glyph spacing.** Lower values pack columns closer together. Default 65;
  UCR3's original 85 looks sparse on 1920×1080. The setting only takes effect on
  next screensaver Start (settings only re-read at Start in this addon model).

- **Atlas size cap.** RPi5 V3D reports `GL_MAX_TEXTURE_SIZE=4096`. For rainbow /
  neon at large font sizes the engine will automatically reduce brightness
  levels (and as last resort glyph cell size) so the atlas fits.

---

## Input behavior

This is a normal Kodi binary screensaver, so:

- **Any input dismisses it.** This is enforced by
  `xbmc/application/ApplicationPowerHandling.cpp:182`
  (`m_screensaverActive = false` is unconditional). No keymap or whitelist
  prevents dismissal — see PLAN.md Appendix G for the full story.
- **Vol+ / Vol− / Mute** dismiss AND adjust Kodi's system volume (default Kodi
  keymap behavior). Same UX as every other screensaver.
- **UC Remote 3** sends inputs via JSON-RPC `Input.ExecuteAction` which calls
  `handleScreenSaver()` before the action runs — also dismisses. If you want
  Vol/Mute on UC Remote to *only* adjust volume without dismissing, the UC
  Remote integration would need to use `Application.SetVolume` /
  `Application.SetMute` instead of `Input.ExecuteAction`. That's a UC-side
  config change, not Kodi-side.

The original Phase 4 plan was to map Vol/Mute/Chan to a JSON-RPC bridge that
controlled density/chaos/speed mid-session without dismissing. It turns out
that's not achievable with the binary `screensaver` addon type — see Appendix G
for the rationale and the three real alternatives (Path A accepted, B and C
ruled out).

---

## Source-of-truth pointers

- Architectural decisions, sequencing, and rejected approaches: **`PLAN.md`** (root).
- Original Phase 1/2 execution log: PLAN.md Appendix E.
- Phase 3 initial execution + the bug list it left open: PLAN.md Appendix F.
- 2026-05-23 closeout session (the fix log + Phase 4 verdict): PLAN.md Appendix G.
- Reference impl (read-only): `UC-Remote-UI/src/ui/matrixrain*`.
- Kodi 21 SDK reference, screensaver lifecycle: PLAN.md Appendix A.
- UCR3 carve-out audit: PLAN.md Appendix B.

---

## License

GPL-2.0-or-later for the Kodi addon (matches Kodi); GPL-3.0-or-later for the
engine core (matches the upstream UCR3 firmware it was carved out of).
