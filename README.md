# Matrix Rain Screensaver for Kodi

GPU-accelerated matrix-rain screensaver for Kodi 21 (Omega) on Raspberry Pi 5,
ported from the UCR3 (Unfolded Circle Remote 3) firmware's Qt-based engine.

**Status (2026-12-08):** version 1.2.0 adds Christmas themes and date countdowns in
messages ([PLAN.md](PLAN.md) Appendix J). Since 1.1.0 the engine is caught
up with the remote's v1.6.6 (every column rains, Rain layers hide what is behind
them, edge-to-edge screen wipe with Wipe speed, glitch trails spare messages, one
tick rule, Stream spawn), plus Random bursts and a settings clean-up — see
[PLAN.md](PLAN.md) Appendix H. Mid-session DPAD control stays impossible (a Kodi
screensaver ends on any input; Appendix G).

---

## What it does

Drop-in replacement for Kodi's stock dim/black screensaver: triggers on the same
idle timeout, renders a full-screen matrix-rain animation with extensive
customization. Dismisses on any input like every other Kodi screensaver.

**Features**

- 12 color modes — `green`, `blue`, `red`, `amber`, `white`, `purple`, `rainbow`,
  `rainbow gradient`, `neon`, `snow`, `candy`, `lights` — plus `custom` (Kodi's colour picker).
- 5 charsets — `katakana` (classic Matrix, all 46 kana), `ascii`, `binary`, `digits`,
  `snow` (the katakana with a snowflake about one character in 15).
- Christmas themes laid over your settings without changing them — Snowfall, Candy Cane,
  Christmas Lights, Season's Greetings — always, in season (default 1 Dec – 6 Jan, on by
  default) or a different one each day; full look or colours only; Christmas countdown
  messages in English, Spanish and Catalan.
- 8 movement directions (down/up/left/right + 4 diagonals) plus Auto-rotate
  (gravity), turning on its own clock.
- Every column (or row) rains over time, also at low density.
- Color layers (per-stream depth tint) and 3 Rain layers (far / mid / near) in
  which the lit characters of a nearer layer hide the ones behind them.
- Glow / fade / trail length / glyph spacing / font size sliders.
- Glitch engine: flash, stutter, reverse, random-color, directional trails (8
  direction switches); glitch trails never scramble message letters.
- Chaos events: surge, scramble, freeze, square burst, ripple, edge-to-edge screen
  wipe with its own speed, scatter.
- Random bursts: the remote's tap effects (scatter burst, flash shockwave,
  character scramble, stream spawn, show message, square burst, ripple, screen
  wipe) played by themselves at random spots.
- Message + subliminal text injection with configurable timing and direction, with date
  countdowns: `{14-03|HAPPY BIRTHDAY} DAY/DAYS TO MY BIRTHDAY` shows "17 DAYS TO MY BIRTHDAY",
  "1 DAY TO MY BIRTHDAY", and on 14 March "HAPPY BIRTHDAY".
- Per-mode atlas cache in `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/`,
  kept under 256 MB.

---

## Architecture

```
matrix_screensaver/
├── matrixrain_core/                # Qt-free C++17 static lib (engine).
│   ├── include/matrixrain/         #   public headers
│   ├── src/                        #   RainSimulation, GlyphAtlas, AtlasBuilder,
│   │                               #   LayerPipeline, LayerOcclusion, SingleLayerRenderer,
│   │                               #   GlitchEngine, MessageEngine, GravityDirection,
│   │                               #   BurstDirector, Palette, Charsets, Vertex
│   │                               #   (StepClock is header-only)
│   └── test/                       #   CTest suite (no dependencies) + bench_frame
├── kodi-addons/
│   └── screensaver.matrixrain/     # Kodi binary screensaver addon.
│       ├── src/main.cpp            #   GLES 2.0 wrapper + lifecycle
│       ├── src/KodiConfigSource.*  #   settings table -> IConfigSource adapter
│       ├── tools/settings_check.py #   settings.xml == the table == strings.po (ctest)
│       ├── resources/settings.xml  #   Kodi-side settings schema (UI)
│       ├── resources/fonts/        #   FreeType-loaded glyph fonts
│       └── resources/language/.../ #   strings.po (UI labels)
├── scripts/deploy-kodi.sh          # On-device installer (rsync to ~/.kodi).
├── PLAN.md                         # Full architectural log + decision history.
├── UC-Remote-UI/                   # Reference checkout of the remote-ui fork at
│                                   # v1.4.43 (+ tag v1.6.5), read-only, not in git.
└── UC-Remote-UI-v1.6.6-wip/        # Copy of the remote's v1.6.6 tree (read-only,
                                    # not in git): the source of the 1.1.0 port.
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

Prerequisites (Debian trixie / aarch64): `build-essential cmake ninja-build
libfreetype-dev`, and Kodi 21.3's dev-kit headers from a source clone at
`~/xbmc` (`KODI_INCLUDE_DIR`; `kodi-addon-dev` is not packaged for trixie).

```bash
cd kodi-addons/screensaver.matrixrain
cmake -B build -G Ninja .          # Release by default
cmake --build build
ctest --test-dir build             # settings.xml / code / strings check
```

Produces `build/screensaver.matrixrain.so.<version>` (~390 KB) and `build/addon.xml`.

Engine tests (CTest, no third-party test library):

```bash
cmake -S matrixrain_core -B matrixrain_core/build -G Ninja -Dmatrixrain_core_BUILD_TESTS=ON
cmake --build matrixrain_core/build && ctest --test-dir matrixrain_core/build
# per-frame CPU cost at given settings (manual tool):
matrixrain_core/build/test/bench_frame kodi-addons/screensaver.matrixrain/resources/fonts/NotoSansMonoCJKjp.otf
```

---

## Package, deploy, release

On madteevee (64-bit ARM, where the add-on is built):

```bash
./scripts/package-addon.sh   # build + all tests, stage dist/stage/screensaver.matrixrain/,
                             # zip dist/screensaver.matrixrain-<version>.zip, print its sha256
./scripts/deploy-kodi.sh     # install the staged add-on into ~/.kodi/addons/ (no restart)
sudo systemctl restart kodi  # only with the owner's OK: a new .so loads only after a restart
```

The staged folder is the one definition of the add-on (addon.xml, the library it names,
`resources/`, `LICENSE.txt`); the deploy script and the zip both come from it.

Release: tag `v<version>`, push to `github.com/mmadalone/screensaver.matrixrain`,
`gh release create v<version> dist/screensaver.matrixrain-<version>.zip`, then pin that
zip URL and sha256 in `PREBUILT_ADDONS` of the PseudoTV fork's `release.py` (see its
FORK_NOTES.md). Kodi installs and updates it from `repository.mmadalone.pseudotv`
(offered to `linux-aarch64` Kodi 21 only).

`kodi-addon-checker --branch omega` reports two false errors for this add-on: its schema
predates Kodi 21's `linux-aarch64` platform tag, and it expects `xbmc.python`, which only
Python screensavers need.

Activate from Kodi UI: `Settings → Player → Screensaver → Matrix Rain`. All
settings live under that addon's *Settings* dialog.

---

## Settings reference

Seven top-level categories visible in the Kodi UI (`Settings → Player →
Screensaver → Matrix Rain → Settings`); rows whose switch is off are hidden:

| Category | Notable settings |
|---|---|
| **Christmas themes** | Use a theme (Off / Always / In season / In season, a different theme each day), theme, what it changes (full look keeping your font size, spacing and density / colours and characters only), Christmas countdown messages; season start and end (day, month). |
| **General → Palette** | Color mode; custom colour (colour picker, shown for mode Custom). |
| **General → Motion** | Speed, density, trail length, direction (8), glow, glow fade, depth glow, invert trail. |
| **General → Gravity** | Auto-rotate, rotation speed, trail bend. |
| **Glyphs** | Charset, font size, fade rate, glyph spacing (30–100). |
| **Effects → Glitch** | Glitch on/off, rate, flash/stutter/reverse/random-color, direction trails (rate, 8 direction switches, fade, speed, length). |
| **Effects → Chaos** | Frequency, intensity, surge, scramble, freeze, square burst (+ size), ripple, screen wipe (+ Wipe speed 50–600 %), scatter (+ rate, length). |
| **Effects → Color layers / Rain layers** | Color layers on, intensity, overlay; Rain layers on. |
| **Random bursts** | On/off, interval (5–300 s), randomize + chance; per effect on/off with its sizes (scatter count/length, spawn count/length, square size, wipe speed). |
| **Messages** | Messages enabled, list (CSV, with `{DD-MM\|text on the day}` countdowns and `ONE/MANY` word pairs), interval (5–120 s), random, direction, flash, pulse. |
| **Messages → Subliminal** | Subliminal on, interval (1–30 s), duration (2–40 ticks), stream/overlay/flash. |

Every slider stops where the engine does (`tools/settings_check.py` keeps
settings.xml, the code's settings table and strings.po in step).

### Notes on knobs that interact

- **Themes.** A theme replaces some settings while it is on (`matrixrain_core/src/Theme.cpp`
  lists them; `settings_check.py` checks each value against settings.xml); the stored settings
  are never changed. The theme is picked when the screensaver starts and stays for the showing;
  at midnight only the messages' countdowns are recounted. In the "colours only" scope the
  greetings are added to your messages, which show only if Messages is on.

- **Trail length × fade rate.** Engine uses `pow(fadeRate, dist)` decay applied
  twice (brightnessMap level + atlas pen color). At `fadeRate=60` only 2 cells
  are visible regardless of trail length. To see longer trails, raise `fadeRate`
  toward 95+. Default `fadeRate=88` shows ~10 cells.

- **Glyph spacing.** Lower values pack columns closer together. Default 100 (a
  small gap between characters at 1920×1080; the remote's fixed spacing is 85). Settings are read at each
  screensaver Start. Up to 1.0.0 a start that loaded the cached glyph images
  ignored the spacing (a grid about half as fine); since 1.1.0 every start uses it.

- **Atlas size cap.** RPi5 V3D reports `GL_MAX_TEXTURE_SIZE=4096`. For rainbow /
  neon at large font sizes the engine reduces brightness levels, and as a last
  resort the cell size; the glyphs are then drawn smaller too, inside their cells.

- **Speed.** One step every 25–300 ms (`50 ms / speed`); the add-on's clock runs
  several steps in a frame when needed, so the top speeds really are faster than
  the display's frame rate.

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
- 2026-12-01 v1.1.0 (remote v1.6.6 catch-up, Random bursts, settings): PLAN.md Appendix H.
- Feature reference of the remote's rain (behaviour a port must match):
  `matrix-screensaver-feature-reference.md`; the 1.0.0-vs-remote comparison:
  `port_vs_uc_core.md`.
- Reference impl (read-only): `UC-Remote-UI-v1.6.6-wip/src/ui/matrixrain*` (v1.6.6),
  `UC-Remote-UI/` (v1.4.43 baseline, git history to v1.6.5).
- Kodi 21 SDK reference, screensaver lifecycle: PLAN.md Appendix A.
- UCR3 carve-out audit: PLAN.md Appendix B.

---

## License

The add-on as shipped (`LICENSE.txt`) is GPL-3.0-or-later: the engine core is
GPL-3.0-or-later (from the remote-ui firmware it was carved out of), and the Kodi glue,
GPL-2.0-or-later, is combined with it. The bundled
font is a subset of Noto Sans Mono CJK JP under the SIL Open Font License
(`resources/fonts/NotoSansMonoCJKjp-LICENSE.txt`).
