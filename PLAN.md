# Matrix Screensaver — Kodi 21.3 Port Plan

> **PROJECT SCOPE — single ship target: Kodi-on-RPi5 (madteevee).**
> UCR3 is the *reference* implementation — we're porting *from* it, not *to* it.
> The UCR3 firmware tree (`src/ui/{rainsimulation,glitchengine,messageengine,gravitydirection,glyphatlas,layerpipeline,…}.{h,cpp}` plus its Qt 5.15 wrapper at `matrixrain.{h,cpp}` + bindinghelper + inputhandler) **stays untouched** — the existing UCR3 firmware build keeps using it as-is.
> `matrixrain_core/` is a parallel, additive Qt-free static library that exists **only for the Kodi addon to link against**. There is no plan to retarget UCR3 to consume it, no parallel-maintained shipping pipeline, no version-sync between platforms.

**Status:** Phase 1 + 2 + 3 **closed 2026-05-23.** Screensaver works fully on madteevee across all color modes, motion modes, depth, layers, messages, chaos. P3 visual gate **passes**. **Phase 4 dropped as architecturally infeasible** — Kodi 21's `WakeUpScreenSaver` unconditionally dismisses binary screensaver addons on any input; the `AlwaysProcess` whitelist only controls whether the key's action is also dispatched after the dismiss, it does not keep the screensaver alive. Appendix G documents the closeout session and the Phase 4 verdict; Appendix F is the prior debugging snapshot kept for archaeological reference. **Next session (if any): read Appendix G first.**
**Date created:** 2026-05-10
**Last revised:** 2026-05-23 (P3 closed; P4 dropped; see Appendix G)
**Reference repo:** `~/_Claude_projects/matrix_screensaver/UC-Remote-UI/` on madteevee — checkout of the UCR3 firmware fork. Used as source-of-truth for the engine port; never modified.
**Target host:** madteevee (RPi5, Kodi 21.3.0 on Debian trixie aarch64, kernel 6.12.75+rpt-rpi-2712). Build, test, deploy all happen on this single machine.
**Target deploy path:** `~/.kodi/addons/` (on-device, no SMB, no remote roundtrip).
**Architecture:** Option B — clean Kodi binary screensaver addon, backed by `matrixrain_core/` (Qt-free C++17 static lib carved out of the UCR3 reference impl).

---

## Quick-resume checklist

If you're picking this up cold:

1. Read the **PROJECT SCOPE** marker at the top — single ship target is Kodi-on-RPi5.
2. Read §0 for context (architectural decisions in order; later decisions supersede earlier ones — see decision 10 superseding decision 3).
3. Read §1–§14 for the actual plan (architecture → sequencing).
4. **Phase 1 is complete (2026-05-10)** — see Appendix E. Start at **§14 Phase 2** (FreeType atlas + AtlasBuilder + LayerPipeline ports into `matrixrain_core/`).
5. Appendix A (Kodi SDK research) and Appendix B (UCR3 carve-out audit) are reference material — don't read top-to-bottom, jump in when a plan section needs grounding.

---

## §0 — Context: how we got here

The user maintains a custom UCR3 (Unfolded Circle Remote 3) firmware fork at `mmadalone/Madalones-Defolded-Circle-3` that ships a GPU-accelerated matrix-rain screensaver as one of several themes. The screensaver is C++/Qt5/QML, hardware-tested on UCR3 (480×850 IPS, ARM64 1.8 GHz). It has ~80 user-tunable settings, multiple visual modes (gravity, color layers, glitch effects, chaos bursts, message injection, subliminal injection), 8-direction movement, runtime DPAD steering.

**Goal:** Port the same screensaver engine to Kodi running on madteevee (RPi5) so the user has the matrix-rain screensaver available while watching TV. The UCR3 firmware project is unaffected — it is the *source* of the engine, not a co-maintained ship target. Same look, same settings, same configurability — but only on Kodi-on-RPi5.

### Architectural decisions made (in order)

1. **Carve out a shared engine core** — extract the Qt-free pure-logic portions of UCR3's matrix-rain code into a parallel `matrixrain_core/` static lib that the Kodi addon can wrap. UCR3's existing Qt-bound source tree stays untouched and continues to build the UCR3 firmware unchanged. The carve-out is purely additive on disk; UCR3 ignores `matrixrain_core/`'s existence. (Earlier draft considered keeping UCR3 in lockstep with the carve, but that was descoped — UCR3 is reference-only.)
2. **Option B chosen** — clean binary screensaver addon for Kodi, runtime control reduces to Vol+/- + Mute. The "full DPAD interactivity" goal collides with Kodi 21's hardcoded `WakeUpScreenSaver()` policy: any input not in a small whitelist (Vol+/-, Mute, RunScript/RunAddon/RunPlugin, System.Exec, power actions) dismisses the screensaver. There is no clean Kodi-native path to keep DPAD/Channel/Enter intercepted. The two non-clean alternatives (Option A "visualization-as-screensaver hack" with silent audio + RunScript bridges, Option C "out-of-Kodi standalone binary") were both ruled out: Option A violates the explicit "no hacks" rule, Option C breaks the Kodi-addon framing.
3. **(SUPERSEDED by decision 10)** Initial draft was: single `screensaver.matrixrain` binary addon + tiny `script.matrixrain.launch` Python helper, no service addon. This was revised after the best-practices review (decision 10) discovered Kodi 21.3 doesn't auto-load addon-bundled keymaps. Final layout is the three-addon split in decision 10.
4. **Pre-baked atlases ruled out.** Audit found atlas content depends on 7 inputs combinatorially — pre-baking 800+ variants is wasteful. Runtime cache to `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/` covers real usage at near-zero cost. First-launch atlas build is ~50–200 ms via FreeType.
5. **FreeType for atlas rendering in core** (replacing UCR3's `QPainter::drawText` + `QFontDatabase`). The Kodi addon links the system `libfreetype.so.6` (Kodi already depends on it for its GUI text engine). UCR3's existing Qt+QPainter atlas pipeline is unchanged — we just don't reuse it.
6. **Settings live in Kodi's addon settings store only.** UCR3's QSettings store stays where it is (used by the UCR3 firmware build); the Kodi addon writes to `~/.kodi/userdata/addon_data/screensaver.matrixrain/settings.xml` independently. No sync mechanism between the two — they're physically different machines/displays/use cases.
7. **Per the user's spec:** one master toggle "Enable DPAD direction" — when ON, DPAD direction is settings-set (Kodi addon settings dropdown using the same `direction` enum UCR3 uses in its QML), runtime Vol+/- belong to Kodi system volume. When OFF, runtime Vol+/- → density up/down, Mute → chaos toggle.
8. **Chan+/- → speed at runtime IS DELIVERABLE** via the same JSON-RPC bridge as Vol/Mute. Kodi's `WakeUpScreenSaver()` policy filters on the dispatched **action**, not on the source key. `keymaps/screensaver.xml` remaps `chanup`/`chandown` → `NotifyAll(screensaver.matrixrain, speed_up|speed_down)`; the dispatched action is `JSONRPC.NotifyAll`, which IS in the whitelist (Appendix A §Q3), so the screensaver does not dismiss. Latency is ~20–50 ms per keypress (decision 11). The settings slider remains as the offline adjustment path.
9. **Two-tier versioning** (revised 2026-05-10 after scope narrowing): `matrixrain_core` carries its own `vX.Y.Z` (engine internals — bump on interface change between core and the addon). The Kodi addon ships as `screensaver.matrixrain vX.Y.Z` per Kodi major (initial `v1.0.0` for Omega; `v2.0.0-Piers` when Kodi 22 ABI lands), and bundles the matching core static lib at build time. Single coordinated release pipeline.
10. **Three-addon split on the Kodi side** (decided 2026-05-10 after best-practices review). Originally the plan had two addons (binary screensaver + Python launcher). The review pass discovered that **Kodi 21.3 does not auto-load addon-bundled `keymaps/` directories** — `CButtonTranslator::Load()` (`~/xbmc/xbmc/input/keymaps/ButtonTranslator.cpp:69-127`) only scans `special://xbmc/system/keymaps/`, `special://masterprofile/keymaps/`, and `special://profile/keymaps/`. The Kodi-idiomatic fix (forum tid=217401, well-precedented) is a third addon `service.matrixrain` (`xbmc.service` extension type) that runs at Kodi startup, copies `99-screensaver.matrixrain.xml` from its own `resources/keymaps/` to `special://profile/keymaps/`, and calls `Action(reloadkeymaps)` (action ID 203 — `~/xbmc/xbmc/input/actions/ActionTranslator.cpp:130`). The `99-` filename prefix mitigates skin keymap-collision risk (`LoadKeymaps` sorts ascending; later wins — forum tid=297894). Final layout: `screensaver.matrixrain` (binary), `service.matrixrain` (Python service — keymap install + JSON-RPC bridge listener), `script.matrixrain.launch` (Python script — manual launch via `ActivateScreensaver` builtin only).
11. **Vol/Mute/Chan runtime bridge: NotifyAll + xbmc.Monitor pattern** (decided 2026-05-10). The original RunScript bridge would spawn a Python sub-interpreter (`Py_NewInterpreter` — `~/xbmc/xbmc/interfaces/python/PythonInvoker.cpp:166`) per keypress, with measured latency 100–400 ms on RPi-class hardware (osmc forum tid 35424; not 50–100 ms as the earlier draft estimated). The faster idiomatic pattern (forum tid=379733): `service.matrixrain` subclasses `xbmc.Monitor` and overrides `onNotification(sender, method, data)`; the screensaver keymap maps Vol/Mute/Chan to `NotifyAll(screensaver.matrixrain, density_up|density_down|chaos_toggle|speed_up|speed_down)` instead of `RunScript`. Round-trip ~20–50 ms because the service interpreter is already loaded. NOT a hack — `xbmc.Monitor.onNotification` is officially documented (`~/xbmc/xbmc/interfaces/legacy/Monitor.h:235-250`). `NotifyAll` survives the screensaver dismiss whitelist for the same reason `RunScript` does — it dispatches via `JSONRPC.NotifyAll`, which is not on the dismiss-triggering action list.
12. **`addon.xml.in` `<requires>` mechanism: `@ADDON_DEPENDS@` template** (decided 2026-05-10). What `screensaver.shadertoy` and most binary addons use. Kodi's CMake `build_addon()` macro (in `kodi-addon-dev`'s `KodiAddon.cmake`) substitutes the correct `<import addon="kodi.binary.instance.screensaver" version="..."/>` line at addon-build time from the installed kodi-addon-dev package. The canonical Omega version is **`2.2.0`** (`~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159`), but we never write it manually — we let CMake substitute. One source of truth (the package version), no manual maintenance on Piers (Kodi 22) port either.

### What was checked / verified before writing this plan

- **Kodi 21.3-Omega screensaver SDK reality** — read `xbmc/addons/ScreenSaver.h`, `xbmc/application/ApplicationPowerHandling.cpp`, `xbmc/input/InputManager.cpp`, `xbmc/music/windows/GUIWindowVisualisation.cpp` at the v21.3-Omega tag. Reference impl: `screensaver.shadertoy`. See Appendix A.
- **UCR3 codebase carve-out** — file-by-file Qt-dep map of all 22 matrixrain source files (6,158 LOC), enumeration of all ~80 Q_PROPERTYs, identification of all 6 build files needing updates, test fixture analysis, atlas pre-bake feasibility. See Appendix B.
- **Upstream activity check** — UCR3's upstream (`unfoldedcircle/remote-ui`) is dormant since v0.72.0 (2026-04-14). UI 0.73.2 source not public yet but binary running fine on user's 2.9.2-beta firmware. No upstream changes affect this work.

---

## §1 — Architecture overview

```
         (REFERENCE — not modified by this work)
         ┌──────────────────────┐
         │  UCR3 firmware       │
         │  src/ui/matrixrain.* │   carved-from
         │  RainSimulation,     │ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─┐
         │  GlitchEngine, …     │  (one-shot port,      │
         │  GlyphAtlas, etc.    │   Qt → std types)     │
         │  (Qt 5.15)           │                       │
         └──────────────────────┘                       ▼
                                  ┌──────────────────────────────────┐
                                  │   matrixrain_core/  (Qt-free)    │
                                  │   C++17 static lib               │
                                  │                                   │
                                  │   AtlasView POD                  │
                                  │   IConfigSource (interface)      │
                                  │   matrixrain::RainSimulation, …  │
                                  └─────────────────┬────────────────┘
                                                    │ links
                                                    ▼
                                  ┌────────────────────────────────────┐
                                  │  Kodi binary addon                 │
                                  │  screensaver.matrixrain            │
                                  │  KodiGLRendererBackend (GLES 3.0)  │
                                  │  KodiConfigSource (settings.xml)   │
                                  └─────────────────┬──────────────────┘
                                                    │ JSON-RPC NotifyAll
                                                    │ + setSetting writes
                                                    ▼
                                  ┌──────────────────────────────────┐
                                  │  service.matrixrain (Python)     │
                                  │  ~80 LOC                         │
                                  │  • xbmc.service: keymap install  │
                                  │    on Kodi startup → userdata    │
                                  │  • xbmc.Monitor: listens for     │
                                  │    NotifyAll(density_up etc),    │
                                  │    writes settings, ~20-50 ms    │
                                  └──────────────────────────────────┘
                                                    ▲
                                                    │ keymap entries
                                                    │ NotifyAll(...)
                                  ┌──────────────────────────────────┐
                                  │  script.matrixrain.launch (Py)   │
                                  │  ~20 LOC, menu shortcut          │
                                  │  → xbmc.executebuiltin(          │
                                  │      'ActivateScreensaver')      │
                                  └──────────────────────────────────┘
```

`matrixrain_core/` is the Qt-free engine carved out of UCR3's reference impl. The Kodi side ships as **three addons** (decision 10 in §0): the binary screensaver itself, a `xbmc.service` Python addon for keymap install + low-latency JSON-RPC bridge, and a tiny `xbmc.python.script` for the menu-shortcut launcher. UCR3 is shown for context only — its source tree is the *origin* of the engine, never modified by this project.

---

## §2 — Repository layout

The new artifacts live as **peer subtrees alongside** the existing `UC-Remote-UI/` checkout (the UCR3 firmware fork's git working tree, treated read-only). Nothing under `UC-Remote-UI/src/ui/` is modified — UCR3's existing engine sources continue to compile UCR3 unchanged. `matrixrain_core/`, `kodi-addons/`, and `scripts/` are peers of `UC-Remote-UI/` at the project root; UCR3's `remote-ui.pro` doesn't reference them.

```
matrix_screensaver/                           (project root on madteevee — ~/_Claude_projects/matrix_screensaver/)
  PLAN.md
  UC-Remote-UI/                               (existing UCR3 checkout — UNCHANGED, peer)
    src/ui/{rainsimulation,glitchengine,…}.{h,cpp}   reference impl, untouched
    src/ui/matrixrain.{h,cpp}                 untouched
    src/ui/matrixrain/{bindinghelper,inputhandler,layerpipeline,…}.{h,cpp}   untouched
    remote-ui.pro                             untouched (still builds UCR3 firmware)

  matrixrain_core/                            NEW — Qt-free static lib (Phase 1 ✅), peer of UC-Remote-UI/
    include/matrixrain/
      Charsets.h                              std::u32string charset tables + utf8 helpers
      GlitchEngine.h
      GlyphAtlas.h                            (Phase 2: FreeType-backed)
      GravityDirection.h
      IConfigSource.h                         ~80 typed getters
      MessageEngine.h
      RainSimulation.h
      SimContext.h
      SingleLayerRenderer.h
      Types.h                                 Color, UVRect, Image, AtlasView, resolveColor
      Vertex.h                                MatrixRainVertex, packColor, emitQuad, depthColor
    src/                                      .cpp implementations
    test/                                     GoogleTest + standalone smoke binary
    CMakeLists.txt                            standalone CMake (no Qt, no Kodi)

  kodi-addons/                                NEW (Phase 3 + 4), peer of UC-Remote-UI/
    screensaver.matrixrain/                   binary screensaver addon
      addon.xml.in                            manifest template; uses <requires>@ADDON_DEPENDS@</requires>
      CMakeLists.txt                          find_package(Kodi REQUIRED) + find_package(Freetype REQUIRED)
      src/                                    KodiGLRendererBackend, KodiConfigSource, addon shim
      resources/
        settings.xml                          ~80 settings + 3 Kodi-specific (kodiVolDensity, kodiMuteChaos, kodiChanSpeed)
        language/resource.language.en_gb/strings.po
        fonts/BrailleFont.ttf                 copied from UC-Remote-UI/deploy/config/
        fonts/NotoSansMonoCJKjp.otf           copied from UC-Remote-UI/deploy/config/
        icon.png                              512×512
        fanart.jpg                            1280×720
        # NOTE: NO keymaps/ directory here — Kodi does not auto-load addon-bundled keymaps.
        # The keymap file lives in service.matrixrain/resources/keymaps/ instead and is
        # copied to userdata at Kodi startup by the service addon.
    service.matrixrain/                       NEW — Python service addon (keymap install + JSON-RPC bridge)
      addon.xml                               declares <extension point="xbmc.service" library="resources/lib/service.py"/>
      resources/
        lib/service.py                        ~80 LOC — see §7b
        keymaps/99-screensaver.matrixrain.xml shipped as source; copied to userdata at startup
        icon.png
    script.matrixrain.launch/                 manual-launch helper only
      addon.xml                               declares <extension point="xbmc.python.script" library="resources/lib/launcher.py"/>
      resources/lib/launcher.py               ~20 LOC — calls xbmc.executebuiltin('ActivateScreensaver')
      resources/icon.png

  scripts/                                    NEW, peer of UC-Remote-UI/
    deploy-kodi.sh                            local rsync to ~/.kodi/addons/ (madteevee)
    bake-atlases.py                           pre-warm runtime cache (optional, deferred)
```

---

## §3 — Carve-out plan: `matrixrain_core/`

Per Appendix B Section 1, the 22 files split into 5 carve scopes. Concrete sequencing:

### Phase 1 — Pure / near-pure files (low risk)

| File | Action | Effort |
|---|---|---|
| `rainsimulation.{h,cpp}` | Move to core. Replace `QString`→`std::string`, `QVector`→`std::vector`, `QMap`→`std::unordered_map`, `qreal`→`float`, `QtMath`→`<cmath>`. | M |
| `glitchengine.{h,cpp}` | Move to core. Same swaps. | S |
| `messageengine.{h,cpp}` | Move to core. `QSet`→`std::unordered_set`, `QStringList`→`std::vector<std::string>`. | M |
| `gravitydirection.{h,cpp}` | Move to core. Drop QObject + QTimer; expose `tick(dt_ms)` for platform tick callback. | S |
| `singlelayerrenderer.{h,cpp}` | Move to core. `QColor`→struct, vertex emission stays POD. | M |

### Phase 2 — Atlas + layer pipeline (medium risk)

| File | Action | Effort |
|---|---|---|
| `glyphatlas.{h,cpp}` | **Replace QFont/QPainter/QFontDatabase with FreeType.** Public API rewritten in terms of POD types + `(width, height, std::vector<uint8_t> ARGB premul)` instead of `QImage`. See §9 for FreeType decision. | L |
| `atlasbuilder.{h,cpp}` | Move to core. Replace `QCryptographicHash` (SHA1) with a small inline **FNV-1a 64-bit** hash in `matrixrain_core/AtlasCacheKey.cpp` (~30 LOC, deterministic, no third-party dep). SHA1 was overkill — our cache key space is ~hundred unique settings combinations in real use, FNV-1a 64-bit collision risk is negligible. | S |
| `layerpipeline.{h,cpp}` | Move to core. Replace `QPainter::drawImage` blit with raw memcpy/alpha-blend (Appendix B Section 5: source + dest both ARGB32 premul, can lift directly). `QImage`→`Image` POD. | L |

### Phase 3 — Engine facade (architecture)

This phase is now folded into the §14 Phase 2 deliverable. After Phase 2 lands `GlyphAtlas` + `AtlasBuilder` + `LayerPipeline` in core, the engine surface is complete: callers (the Kodi binary) instantiate `matrixrain::RainSimulation`, `matrixrain::SingleLayerRenderer` (or `LayerPipeline` for multi-layer), and `matrixrain::GlyphAtlas` directly. No `MatrixRainEngine` facade class needed — the existing public APIs are clean enough.

The only remaining core-side header is **`IConfigSource.h`** (already shipped in Phase 1) — pure-getter interface, ~80 typed getters mirroring the audit's settings table. Kodi binary's `KodiConfigSource : IConfigSource` reads via `kodi::addon::CAddonBase::GetSetting<T>()` (§6); engine calls these getters at the top of `Render()` when the dirty flag is set.

The `IRendererBackend` and `IInputAdapter` interfaces from earlier drafts are dropped (per §4 — single-target Kodi doesn't need the indirection).

### Phase 4 — REMOVED (UCR3 wrapper not retargeted)

Originally this phase rewrote UCR3's `bindinghelper.{h,cpp}` / `inputhandler.{h,cpp}` / `matrixrain.{h,cpp}` to consume `matrixrain_core/`. Per the §0 scope, UCR3's wrapper layer is left untouched — the original Phase 4 work is not on the critical path. UCR3 keeps its existing engine source unchanged.

### Phase 5 — REMOVED (no UCR3 build-file changes)

Originally this phase updated 6 UCR3 build files (`remote-ui.pro`, test `.pro` files, CMakeLists, tidy workflow) to drop the moved engine paths and link `matrixrain_core/`. Per the §0 scope, none of those edits happen — UCR3's `remote-ui.pro` keeps compiling its own copy of the engine files. The only new build file is `matrixrain_core/CMakeLists.txt` (already shipped in Phase 1) plus the Kodi addon's `kodi-addons/screensaver.matrixrain/CMakeLists.txt` arriving in §14 Phase 4.

---

## §4 — Engine boundary (just IConfigSource)

Earlier drafts proposed three abstraction interfaces (`IRendererBackend`, `IInputAdapter`, `IConfigSource`) so both UCR3 and Kodi could plug in. With UCR3 dropped from the ship target, the engine boundary collapses to a much simpler shape:

- **No `IRendererBackend`.** The engine produces a `std::vector<MatrixRainVertex>` + index buffer directly via `SingleLayerRenderer::renderAll(verts, ixBuf, ...)` (already shipped Phase 1). The Kodi binary calls that, then uploads the buffers via Kodi's GLES helpers. No virtual interface needed for one consumer.
- **No `IInputAdapter`.** Kodi's input model doesn't fit the "dispatch InputAction" abstraction. The flow on Kodi side is:
  ```
  keymap entry  →  NotifyAll(screensaver.matrixrain, density_up)
                →  service.matrixrain.onNotification fires (Python)
                →  xbmcaddon.Addon().setSettingInt('matrixDensity', cur+5)
                →  Kodi fires SetSetting() callback into the binary addon
                →  binary stages the change behind an atomic dirty flag
                →  next Render() reads it, calls m_engine->setDensity(newVal)
  ```
  The "input action" concept never enters the binary. Vol/Mute/Chan ARE settings writes, full stop. The engine's existing public setters (`m_sim.setDensity`, `m_sim.triggerChaosBurst`, etc.) are the interface.
- **`IConfigSource` is the only abstraction worth keeping** — it lets the engine read its ~80 settings without knowing they came from `kodi::addon::CAddonBase::GetSetting<T>()`. Already shipped in Phase 1 at `matrixrain_core/include/matrixrain/IConfigSource.h`. The Kodi binary writes a `KodiConfigSource : IConfigSource` (§6) and hands it to the engine.

```cpp
// IConfigSource.h — the only abstraction that survived
class IConfigSource {
public:
    virtual ~IConfigSource() = default;
    // ~80 getters, one per setting. Already implemented; see Phase 1's IConfigSource.h.
    virtual std::string colorMode() const = 0;
    virtual int density() const = 0;
    virtual float speed() const = 0;
    virtual bool glow() const = 0;
    // ...
    virtual void onChanged(std::function<void()> cb) = 0;   // platform notifies on any change
};
```

---

## §5 — UCR3 reference impl (untouched)

UCR3's existing `MatrixRainItem` Qt wrapper, `bindinghelper`, `inputhandler`, and `LayerPipeline` continue to live in `src/ui/` and `src/ui/matrixrain/` — UNTOUCHED by this work. They keep using the existing Qt-bound `RainSimulation` / `GlitchEngine` / `MessageEngine` / `GravityDirection` / `GlyphAtlas` / `LayerPipeline` / `SingleLayerRenderer` files in the same locations. The UCR3 firmware build path is preserved verbatim.

`matrixrain_core/` is a *parallel* tree at `matrix_screensaver/matrixrain_core/` (peer of `UC-Remote-UI/`, NOT inside it). Its files are byte-distinct from UCR3's (different namespace, different types, different compile units). UCR3's `remote-ui.pro` and test `.pro` files don't reference `matrixrain_core/` at all. The carve is purely additive on disk.

This section is preserved as a reminder: **don't edit UCR3's `src/ui/` engine files** (`rainsimulation.{h,cpp}`, `glitchengine.{h,cpp}`, `messageengine.{h,cpp}`, `gravitydirection.{h,cpp}`, `glyphatlas.{h,cpp}`, `singlelayerrenderer.{h,cpp}`, `layerpipeline.{h,cpp}`, `atlasbuilder.{h,cpp}`). All engine evolution lands in `matrixrain_core/`. UCR3 reads from its own copy.

---

## §6 — Kodi binary addon: `screensaver.matrixrain`

Standard Kodi 21.3 binary screensaver, modeled on `screensaver.shadertoy` (the canonical reference; see Appendix A §Q8).

### Manifest — `addon.xml.in`

Use the `@ADDON_DEPENDS@` template (decision §0/12) — Kodi's CMake `build_addon()` macro substitutes the correct `<import addon="kodi.binary.instance.screensaver" version="2.2.0"/>` line at addon-build time from the installed `kodi-addon-dev` package. We never hand-write the version.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<addon
  id="screensaver.matrixrain"
  version="1.0.0"
  name="Matrix Rain"
  provider-name="mmadalone">
  <requires>@ADDON_DEPENDS@</requires>
  <extension
    point="xbmc.ui.screensaver"
    library_@PLATFORM@="@LIBRARY_FILENAME@"/>
  <extension point="xbmc.addon.metadata">
    <summary lang="en_GB">Matrix Rain Screensaver</summary>
    <description lang="en_GB">GPU-accelerated matrix-rain screensaver, ported from the UCR3 firmware fork; ~80 user-tunable visual settings with multiple modes (gravity, color layers, glitch effects, chaos bursts, message injection).</description>
    <platform>@PLATFORM@</platform>
    <license>GPL-2.0-or-later</license>
    <source>https://github.com/mmadalone/screensaver.matrixrain</source>
    <assets><icon>resources/icon.png</icon><fanart>resources/fanart.jpg</fanart></assets>
  </extension>
</addon>
```

### Class skeleton

```cpp
// src/main.cpp
class CMatrixRainScreensaver : public kodi::addon::CAddonBase,
                                public kodi::addon::CInstanceScreensaver {
public:
    ADDON_STATUS Create() override;
    bool Start() override;          // GL context up, atlas build + upload, init streams
    void Render() override;         // applies dirty-flag updates, advance sim, render quads
    void Stop() override;           // any-key dismiss; defensive — never throws, always releases GL

    // Kodi calls these on the MAIN thread when a setting changes from the GUI
    // OR when service.matrixrain writes via xbmcaddon.Addon().setSettingX().
    // Render() runs on the screensaver thread — must marshal updates safely.
    ADDON_STATUS SetSetting(const std::string& settingName,
                            const kodi::CSettingValue& settingValue) override;
private:
    // Engine state — owned by binary, accessed on render thread.
    matrixrain::RainSimulation       m_sim;
    matrixrain::GlyphAtlas           m_atlas;          // FreeType-backed (Phase 2)
    matrixrain::SingleLayerRenderer  m_renderer;
    matrixrain::LayerPipeline        m_layerPipeline;  // for layersEnabled mode (Phase 2)

    // Per-frame scratch buffers, reused across calls.
    std::vector<matrixrain::MatrixRainVertex> m_verts;
    std::vector<uint16_t>                     m_indices;
    std::vector<uint8_t>                      m_cellDrawn;
    std::vector<int>                          m_sortOrder;
    std::vector<uint32_t>                     m_streamColors;

    // GL resources (Kodi binary side — see KodiGLRenderer below).
    GLuint m_shaderProg{0};
    GLuint m_vbo{0};
    GLuint m_ibo{0};
    GLuint m_atlasTex{0};

    // Settings handoff (cross-thread).
    std::unique_ptr<KodiConfigSource> m_config;       // snapshot, refreshed under m_settingsMutex
    std::mutex                        m_settingsMutex;
    std::atomic<bool>                 m_settingsDirty{false};

    // Simulation tick gate (see Render() pattern below).
    std::chrono::steady_clock::time_point m_lastTickTime{};
};
```

### `KodiGLRenderer` (concrete GL plumbing — not an interface)

The Kodi binary owns the GL resources directly (no `IRendererBackend` indirection — single consumer, no virtual call cost). On `Start()` it:
1. Builds shaders via `kodi::gui::gl::Shader` (vertex + fragment, both with explicit `precision highp float;` per gotcha #6 — GLES 3.0 on RPi5's VideoCore VII).
2. Calls `m_atlas.build(config)` (FreeType) → uploads `m_atlas.image()` (a `matrixrain::Image`) to `m_atlasTex` via `glTexImage2D(GL_RGBA, ...)`.
3. Calls `m_sim.initStreams(width, height, m_atlas.toAtlasView())`.

On `Render()`:
1. Re-reads `m_config` if `m_settingsDirty` (between-frame, mutex-guarded — see below).
2. `m_sim.advanceSimulation(m_atlas.toAtlasView());` (engine tick).
3. `int n = m_renderer.countVisibleQuads(m_sim, atlasView, m_cellDrawn, m_sortOrder, glowFade);` — resize `m_verts`/`m_indices` if needed.
4. `m_renderer.renderAll(m_verts.data(), m_indices.data(), vi, ii, m_sim, atlasView, ..., colorMode);`
5. `glBufferData(GL_ARRAY_BUFFER, ...)` + `glBufferData(GL_ELEMENT_ARRAY_BUFFER, ...)` + `glDrawElements(GL_TRIANGLES, ii, GL_UNSIGNED_SHORT, 0)`.

Single-draw-call pipeline matching UCR3's `QSGGeometryNode` semantics. Per Appendix A §gotcha 6, all shaders must declare explicit precision qualifiers — UCR3's ES 2.0 implicit defaults don't carry to GLES 3.0.

### `KodiConfigSource`

Implements `IConfigSource` reading `kodi::addon::CAddonBase::GetSetting<T>()` for each of the ~80 settings. Per Appendix A §Q7 + the best-practices review (§17), settings.xml v2 supports all our types natively. Settings that trigger atlas rebuild (font, charset, color, fadeRate, depthEnabled, depthIntensity) declare `<dependency type="update">` so Kodi re-fires `SetSetting` on dependents — see §8.

### Cross-thread settings handoff (CRITICAL — review-pass finding)

`SetSetting` fires synchronously on Kodi's main/JSON-RPC thread per `CAddonDll::TransferSettings` (`~/xbmc/xbmc/addons/binary-addons/AddonDll.cpp:358-435`). `Render()` runs on the screensaver render thread. **Mid-frame state tear is the failure mode.** Pattern:

```cpp
ADDON_STATUS CMatrixRainScreensaver::SetSetting(const std::string& name,
                                                 const kodi::CSettingValue& v) {
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    m_config->stage(name, v);             // record into pending snapshot, no engine touch
    m_settingsDirty.store(true, std::memory_order_release);
    return ADDON_STATUS_OK;                // NEVER ADDON_STATUS_NEED_RESTART for runtime tweaks
                                           // (gotcha #5; restart-required dialog is wrong UX here)
}

void CMatrixRainScreensaver::Render() {
    // 1. Apply staged settings between frames.
    if (m_settingsDirty.exchange(false, std::memory_order_acq_rel)) {
        std::lock_guard<std::mutex> lock(m_settingsMutex);
        applyConfig(*m_config);            // walks m_config getters → m_sim.setX() / m_layerPipeline.X()
        // Atlas-affecting settings trigger m_atlas.build() + re-upload here
    }

    // 2. Throttle simulation tick to match UCR3's variable cadence.
    //    UCR3's tick interval is clamp(50 / speed, 25, 150) ms (rainsimulation.cpp:
    //    TICK_BASE_MS=50, TICK_MIN_MS=25, TICK_MAX_MS=150). Kodi's Render() is
    //    called by the host at display vsync (~60 Hz on RPi5/TV). Without this
    //    gate, the rain would advance 3× faster than UCR3's design pacing.
    auto now = std::chrono::steady_clock::now();
    int tickIntervalMs = std::clamp(static_cast<int>(50.0f / m_sim.speed()), 25, 150);
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now - m_lastTickTime).count();
    if (elapsedMs >= tickIntervalMs) {
        m_sim.advanceSimulation(m_atlas.toAtlasView());
        m_lastTickTime = now;
    }

    // 3. Render the current sim state every frame. The renderer is read-only
    //    against m_sim and re-emits quads from current state. Re-rendering at
    //    vsync between sim ticks is cheap (single draw call) and the visual is
    //    intentionally 20 Hz judder-y at default speed — same as UCR3.
    int n = m_renderer.countVisibleQuads(m_sim, m_atlas.toAtlasView(),
                                          m_cellDrawn, m_sortOrder, glowFade);
    // resize m_verts/m_indices if needed; then renderAll(...) → glBufferData → glDrawElements
}
```

**Initialize `m_lastTickTime` in `Start()`** so the first tick fires immediately:
```cpp
bool CMatrixRainScreensaver::Start() {
    // ... atlas build, GL setup, initStreams ...
    m_lastTickTime = std::chrono::steady_clock::now() - std::chrono::milliseconds(150);
    return true;
}
```

### Runtime input on Kodi (per §4 — no input adapter)

Vol/Mute/Chan from the active screensaver flow keymap → `NotifyAll(screensaver.matrixrain, density_up)` → `service.matrixrain.onNotification` (Python) → `xbmcaddon.Addon('screensaver.matrixrain').setSettingInt('matrixDensity', cur+5)` → Kodi calls `CMatrixRainScreensaver::SetSetting` on the binary's main thread → atomic dirty flag → next `Render()` picks it up. The binary doesn't run a separate input pump and has no `KodiInputAdapter`.

### Atlas cache path (C++ side)

`kodi::addon::GetUserPath('atlas_cache/' + sha + '.atlas')` — free function at `~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/AddonBase.h:954`, returns a real OS path under `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/`. No `special://` translation needed; this is the v19+ recommended C++ API. (Python side never writes the cache — only the binary does.)

### Defensive Stop()/dtor (review-pass finding — gotcha #4)

Binary-addon crashes on RPi can leave Kodi in a half-frozen state (referenced GitHub issue 16385 + linked threads). `Stop()` and the dtor must be defensive:
- Wrap GL teardown in try/catch; never propagate exceptions.
- Release `m_backend` (which owns GL resources) before `m_engine` (which holds atlas upload state).
- If `Start()` failed partway, `Stop()` may be called with partial state — null-check everything.

---

## §7 — Kodi Python script addon: `script.matrixrain.launch`

Tiny manual-launch helper. **Single role** (the bridge moved to the service addon per decisions §0/10 + §0/11): provide a Kodi menu shortcut that dispatches `xbmc.executebuiltin('ActivateScreensaver')`.

```python
# resources/lib/launcher.py
import xbmc

# RunAddon(script.matrixrain.launch) → main() → triggers screensaver immediately.
# Argv parsing intentionally absent — the runtime input bridge is now in service.matrixrain
# via xbmc.Monitor.onNotification (decision §0/11). This script exists ONLY so the user
# can pin "Matrix Rain" to a menu/home shortcut without diving into Settings.

def main():
    xbmc.executebuiltin('ActivateScreensaver')

main()
```

~10 LOC. Stays stdlib-only forever (sub-interpreter spawn cost stays predictable per §17 gotcha #7).

**`addon.xml`** declares `<extension point="xbmc.python.script" library="resources/lib/launcher.py"/>` and `<requires><import addon="xbmc.python" version="3.0.0"/></requires>` (Python 3 baseline; Kodi 19+).

### Idle-launch user prerequisite (review-pass finding — Item 9)

Kodi auto-launches binary screensavers on idle, but only when `screensaver.matrixrain` is the **selected** screensaver. Default `screensaver.mode` is `dim` (broken on Kodi 21.3 packaging — see the simple-memory note this work was born from). User must:

1. Settings → Interface → Screensaver → **Mode = "Matrix Rain"**.
2. Settings → Interface → Screensaver → **Wait time** = e.g. 1 min for testing.
3. Verify Settings → System → Power saving → **Put display to sleep** is either OFF or longer than the screensaver timeout (else DPMS fires first and there's no screensaver to see).

Phase 5 user-acceptance gate explicitly walks this. Document in `service.matrixrain/README.md`.

---

## §7b — Kodi Python service addon: `service.matrixrain` (NEW per decision §0/10)

**Two roles:** (1) install the keymap to userdata at Kodi startup, (2) bridge runtime Vol/Mute/Chan input via `xbmc.Monitor.onNotification` (the fast pattern per decision §0/11).

### `addon.xml`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<addon
  id="service.matrixrain"
  version="1.0.0"
  name="Matrix Rain Service"
  provider-name="mmadalone">
  <requires>
    <import addon="xbmc.python" version="3.0.0"/>
  </requires>
  <extension point="xbmc.service" library="resources/lib/service.py"/>
  <extension point="xbmc.addon.metadata">
    <summary lang="en_GB">Background helper for Matrix Rain screensaver — keymap install + low-latency input bridge.</summary>
    <platform>all</platform>
    <license>GPL-2.0-or-later</license>
    <assets><icon>resources/icon.png</icon></assets>
  </extension>
</addon>
```

### `service.py` skeleton (~80 LOC)

```python
# resources/lib/service.py
import hashlib, os, shutil, xbmc, xbmcaddon, xbmcvfs

ADDON       = xbmcaddon.Addon()
ADDON_ID    = ADDON.getAddonInfo('id')                       # 'service.matrixrain'
SS_ADDON_ID = 'screensaver.matrixrain'                       # the binary addon we control

ADDON_PATH        = xbmcvfs.translatePath(ADDON.getAddonInfo('path'))
SOURCE_KEYMAP     = os.path.join(ADDON_PATH, 'resources', 'keymaps', '99-screensaver.matrixrain.xml')
PROFILE_KEYMAP    = xbmcvfs.translatePath(
    'special://profile/keymaps/99-screensaver.matrixrain.xml')

# ---- Role 1: keymap install on every Kodi startup (idempotent) -----------

def _file_sha1(path):
    if not xbmcvfs.exists(path):
        return None
    h = hashlib.sha1()
    with xbmcvfs.File(path, 'r') as f:
        h.update(f.readBytes())
    return h.hexdigest()

def install_keymap():
    src_hash = _file_sha1(SOURCE_KEYMAP)
    dst_hash = _file_sha1(PROFILE_KEYMAP)
    if src_hash is None:
        xbmc.log(f'[{ADDON_ID}] source keymap missing: {SOURCE_KEYMAP}', xbmc.LOGERROR)
        return
    if src_hash == dst_hash:
        return                                                # already up to date
    xbmcvfs.mkdirs(os.path.dirname(PROFILE_KEYMAP))
    xbmcvfs.copy(SOURCE_KEYMAP, PROFILE_KEYMAP)
    xbmc.executebuiltin('Action(reloadkeymaps)')              # action ID 203
    xbmc.log(f'[{ADDON_ID}] installed keymap → {PROFILE_KEYMAP}', xbmc.LOGINFO)

# ---- Role 2: JSON-RPC NotifyAll bridge for Vol/Mute/Chan -----------------

class MatrixRainBridge(xbmc.Monitor):
    """Listens for NotifyAll(screensaver.matrixrain, <action>) from the
       userdata keymap. Round-trip ~20-50 ms because the addon interpreter
       is already loaded — no Py_NewInterpreter per keypress (gotcha #7)."""

    SETTINGS_BUMP = {
        'density_up':   ('matrixDensity', +5,  0, 100),
        'density_down': ('matrixDensity', -5,  0, 100),
        'speed_up':     ('matrixSpeed',   +5,  0, 100),
        'speed_down':   ('matrixSpeed',   -5,  0, 100),
    }

    def onNotification(self, sender, method, data):
        # method arrives as 'Other.<action>' when sent via NotifyAll(sender, action)
        if sender != SS_ADDON_ID:
            return
        action = method.split('.', 1)[1] if '.' in method else method
        ss = xbmcaddon.Addon(SS_ADDON_ID)
        if action == 'chaos_toggle':
            ss.setSettingBool('glitchChaos', not ss.getSettingBool('glitchChaos'))
            return
        if action in self.SETTINGS_BUMP:
            key, delta, lo, hi = self.SETTINGS_BUMP[action]
            cur = ss.getSettingInt(key)
            ss.setSettingInt(key, max(lo, min(hi, cur + delta)))

# ---- main entry ---------------------------------------------------------

def main():
    install_keymap()
    bridge = MatrixRainBridge()
    while not bridge.abortRequested():
        if bridge.waitForAbort(60):                           # idle wait, woken by onNotification
            break

main()
```

### Bundled keymap — `resources/keymaps/99-screensaver.matrixrain.xml`

```xml
<keymap>
  <screensaver>
    <keyboard>
      <volumeup mod="" >NotifyAll(screensaver.matrixrain,density_up)</volumeup>
      <volumedown mod="" >NotifyAll(screensaver.matrixrain,density_down)</volumedown>
      <volumemute mod="" >NotifyAll(screensaver.matrixrain,chaos_toggle)</volumemute>
      <pageup mod="" >NotifyAll(screensaver.matrixrain,speed_up)</pageup>
      <pagedown mod="" >NotifyAll(screensaver.matrixrain,speed_down)</pagedown>
    </keyboard>
    <remote>
      <volumeplus>NotifyAll(screensaver.matrixrain,density_up)</volumeplus>
      <volumeminus>NotifyAll(screensaver.matrixrain,density_down)</volumeminus>
      <mute>NotifyAll(screensaver.matrixrain,chaos_toggle)</mute>
      <channelup>NotifyAll(screensaver.matrixrain,speed_up)</channelup>
      <channeldown>NotifyAll(screensaver.matrixrain,speed_down)</channeldown>
    </remote>
  </screensaver>
</keymap>
```

The `<screensaver>` window context is recognized by Kodi's keymap loader (`~/xbmc/xbmc/input/WindowTranslator.cpp:153` maps `"screensaver"` → `WINDOW_SCREENSAVER`). `NotifyAll` survives the dismiss whitelist (Appendix A §Q3) for the same structural reason `RunScript` does: the dispatched action is a Kodi-internal event, not a UI-input action.

The `99-` filename prefix loads after any skin-shipped keymap because Kodi sorts `DIRS_TO_CHECK` files ascending and "later wins" (review-pass gotcha #1; forum tid=297894).

### Settings-toggle gating

The keymap fires `NotifyAll` unconditionally on every Vol/Mute/Chan press (whenever the screensaver is active). The decision of whether the action does anything lives in the binary screensaver's `kodiVolDensity` / `kodiMuteChaos` / `kodiChanSpeed` toggles — when those are OFF, the binary's `SetSetting` change is a no-op (the bridge wrote a value but the binary ignores it). This avoids needing the Python service to read settings from the binary on every keypress.

**Alternative considered:** check the toggles inside `onNotification` before writing. Rejected because the toggles can change between Kodi launches and the service addon's view would need refresh logic. Cleaner to centralize toggle gating in the binary.

### Cleanup on uninstall

Kodi addon lifecycle does NOT fire a synchronous "on-uninstall" hook for `xbmc.service` addons. The userdata-installed keymap will outlive the addon if the user uninstalls. Mitigation: document this in `service.matrixrain/README.md`, and ship a separate `uninstall.py` script the user can RunScript before uninstalling. NOT a v1 blocker — the orphaned keymap is inert (its `NotifyAll(screensaver.matrixrain, ...)` calls into a non-existent listener and silently no-op).

---

## §8 — Settings.xml schema + Kodi-specific additions

All ~80 UCR3 settings (Appendix B Section 2) mirror 1:1 to `resources/settings.xml` v2 format. **Defaults differ from UCR3** — UCR3's defaults are calibrated for a 480×850 portrait IPS at arm's length; the Kodi addon runs on a 1080p/4K TV at room distance (~3 m). Visual-sizing settings need TV-tuned defaults so the screensaver isn't unreadably small out-of-the-box:

| Setting | UCR3 default | Kodi default | Reason |
|---|---|---|---|
| `fontSize` | 16 | **28** | UCR3's 16 px on a 480-wide portrait reads as ~1.1° of arc at arm's length. Same value on a 1920-wide TV at 3 m reads as ~0.36° — well below comfortable text-recognition threshold. 28 px on a 1080p TV at 3 m gives ~0.6°, comparable to UCR3's perceptual size. (At 4K, the user can bump to 40+.) |
| `glowFade` | 50 | **65** | Larger TV = more visible empty cells between rain streams. Stronger residual glow fills the visual field. |
| `trailLength` | 25 | 25 | Cell-relative, not pixel-relative — TV gets a larger grid so absolute trail length scales naturally. No change. |
| `density` | 70 | 70 | Same — engine computes stream count from grid dimensions × density, so it self-scales. |
| `matrixSpeed` | 50 | 50 | Tick-rate scalar, not sizing. No change. |
| All other ~75 settings | (UCR3 defaults) | (UCR3 defaults) | No display-size dependency. |

The setting clamps + ranges are UCR3-derived (Appendix B §2) and unchanged — only defaults move. Power users can tune fontSize back down to 16 if they want the dense-rain look, or up to 40+ on a 4K display.

Categories mirror UCR3's 5 sub-pages:

```xml
<settings version="1">
  <section id="screensaver.matrixrain">
    <category id="general" label="30000">      <!-- General -->
      <group id="palette"><setting id="colorMode" type="string">...</setting></group>
      <group id="motion"><setting id="matrixSpeed" type="integer">...</setting></group>
      ...
    </category>
    <category id="glyphs" label="30100">
      <setting id="charset" type="string">...</setting>
      <setting id="fontSize" type="integer">...</setting>
    </category>
    <category id="effects" label="30200">     <!-- glow, glitch, chaos, depth -->
    </category>
    <category id="messages" label="30300">    <!-- messages + subliminal -->
    </category>
    <category id="kodi-input" label="30400">  <!-- KODI-SPECIFIC, NEW -->
      <setting id="kodiVolDensity" type="boolean" label="30401">
        <default>false</default>
        <control type="toggle"/>
      </setting>
      <setting id="kodiMuteChaos" type="boolean" label="30402">
        <default>false</default>
        <control type="toggle"/>
      </setting>
      <setting id="kodiChanSpeed" type="boolean" label="30403">
        <default>false</default>
        <control type="toggle"/>
      </setting>
    </category>
  </section>
</settings>
```

**Per the spec** ("one toggle to enable DPAD direction, when off Vol+/- = density / Chan+/- = speed"):
- The UCR3 `direction` enum + `gravityMode` + `autoRotateSpeed` + `autoRotateBend` settings carry over directly — that's the "DPAD direction control" via the settings dropdown.
- `kodiVolDensity` toggle (default OFF for safety, per the "leave Vol untouched" requirement) — when ON, runtime Vol+/- → density up/down. When OFF, Kodi handles Vol+/- as system volume.
- `kodiMuteChaos` toggle (default OFF) — when ON, runtime Mute → chaos toggle.
- `kodiChanSpeed` toggle (default OFF) — when ON, runtime Chan+/- → speed up/down via the RunScript bridge (same pattern as Vol/Mute). When OFF, Chan+/- dismisses the screensaver (Kodi default). Settings slider remains as the offline adjustment path either way. *(Correction 2026-05-10: earlier draft said this was "not deliverable" — see §0 decision 8.)*

---

## §9 — Atlas pipeline (FreeType-based, runtime cache)

**Audit finding (Appendix B Section 5):** atlas content is direction-independent and depends only on `(font, charset, fontSize, color, colorMode, fadeRate, depthEnabled, depthIntensity)` — 7 inputs. Pre-baking 800+ variants is wasteful; runtime cache is the right pattern.

**Recommendation: FreeType backend in `matrixrain_core/`** (Phase 2 work). The Kodi addon links against the system `libfreetype.so.6` on madteevee — same library Kodi already uses for its GUI text. Pixel parity is measured against a one-shot reference render harvested from the running UCR3 binary (since UCR3 is the source of truth for "what the screensaver should look like"); we do not maintain a Qt+FreeType pipeline ourselves.

**Color variant generation must be ported byte-faithfully (must-spec for Phase 2).** UCR3's `GlyphAtlas::build()` produces a different number of color variants and a different hue palette depending on `colorMode`. The new FreeType implementation must reproduce this exactly — port the HSL→RGB code 1:1 from `src/ui/glyphatlas.cpp:109-153`, do not reinvent. Algorithm summary (constants from the same file):
- `colorMode == "rainbow"` → `colorVariants = RAINBOW_HUES (12)`, `brightnessLevels = RAINBOW_BRIGHTNESS (8)`. Generate 12 colors via `QColor::fromHslF(i/12.0, 1.0, 0.5)` for i in [0, 12). Replace `QColor::fromHslF` with a small inline HSL→RGB helper in core (any standard formula — Wikipedia "HSL and HSV" reference impl, ~15 LOC).
- `colorMode == "rainbow_gradient"` → `colorVariants = RAINBOW_PLUS_HUES (24)`, `brightnessLevels = RAINBOW_PLUS_BRIGHTNESS (6)`. Same HSL formula but with i/24.0.
- `colorMode == "neon"` → `colorVariants = 24`, `brightnessLevels = 6`. **Uses a curated 24-entry hue table, NOT a uniform sweep:** `{0, 15, 55, 60, 75, 90, 110, 130, 150, 170, 180, 195, 210, 225, 240, 255, 270, 285, 300, 315, 330, 340, 350, 355}` (degrees) — explicitly skips the 20-50° "brown zone" and emphasizes bright yellows. Lightness is `0.85` when `hue ∈ [50, 80]` (extra-bright yellows) else `0.75`. Saturation always `1.0`. Copy this table verbatim into core.
- All other `colorMode` values (`green`, `blue`, `red`, `amber`, `white`, `purple` per `Palette.cpp`) → `colorVariants = 1`, `brightnessLevels = SINGLE_BRIGHTNESS (= 16, see UCR3 source for the constant)`. The single color comes from `resolveColor(colorMode, fallback)` (already in core, `Palette.cpp`). When `depthEnabled = true` in this branch, the atlas is rendered **white** (so per-vertex color tinting via `depthColor()` provides all hue), and `hasDepthVariants = true`, `depthVariantBase = 0`, `colorVariants` stays `1` (the depth variation lives in vertex color, not atlas variants).

Visual divergence from a missed port here is the worst class of bug — monochrome modes look fine, then someone flips to rainbow and gets garbled colors. The fix is straightforward: line-by-line port from UCR3 with QColor → matrixrain::Color and `QColor::fromHslF(h, s, l)` → a 15-LOC HSL→RGB helper. Validate by dumping a fontSize=28 atlas with `colorMode=rainbow` in the Phase 2 visual gate and confirming 12 distinct hues are visible.

**GlyphAtlas API surface preservation (must-spec for Phase 2).** The new core `matrixrain::GlyphAtlas` must preserve two UCR3-specific behaviors that engine code already depends on — easy to overlook when porting the Qt impl to FreeType:

1. **`messageGlyphOffset` (secondary ASCII glyph block).** When `charset` is `"katakana"` or `"cjk"`, the atlas reserves a trailing block of glyphs for the ASCII message-character set (`CHARS_MESSAGE = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 "` — 37 chars). `MessageEngine::injectMessage` reads `atlas.messageGlyphOffset` to find this block when looking up an ASCII char that's not in the primary charset. Algorithm:
   ```
   if (charset == "katakana" || charset == "cjk") {
       // Render the katakana primary block: glyphs [0 .. katakanaCount-1]
       // Then render CHARS_MESSAGE: glyphs [katakanaCount .. katakanaCount+36]
       atlasView.glyphCount = katakanaCount + CHARS_MESSAGE.size();
       atlasView.messageGlyphOffset = katakanaCount;
   } else {
       // Primary charset already contains the ASCII range we'd need.
       atlasView.glyphCount = primaryCount;
       atlasView.messageGlyphOffset = 0;
   }
   ```
   Reference: src/ui/glyphatlas.cpp:158-163 in the UCR3 source. Without this, ASCII messages on a katakana atlas render as missing glyphs.

2. **`remapUVs(yPixelOffset, combinedWidth, combinedHeight)` method.** Used by `LayerPipeline` to rebase a single layer's per-glyph UV rectangles after three layer atlases are composed vertically into one combined GPU texture. Each layer's atlas has UVs in its own coordinate space; after compose, every UV must be shifted by `yPixelOffset` and renormalized against the combined dimensions. The method modifies the layer's `m_glyphUVs` (or its core equivalent) in place. Reference: src/ui/glyphatlas.cpp's `remapUVs` (audit Section 1, layerpipeline.cpp:127, 134 callers). Without this, multi-layer mode (`layersEnabled = true`, decision §0/3 / §16) produces broken texture sampling on the far + near layers. Phase 2's `LayerPipeline` port must call `remapUVs` after compose, same as UCR3.

The `AtlasView` POD already has the `messageGlyphOffset` field (Phase 1, `Types.h:73`). The Phase 2 port just has to populate it. `remapUVs` is a method on `GlyphAtlas` itself (mutating internal UV state), not on `AtlasView` — `AtlasView` is rebuilt fresh after each `remapUVs` call.

**Cache strategy:**
- Cache key: FNV-1a 64-bit hash of canonical `"<colorhex>|<colormode>|<fontSize>|<charset>|<fadeRate>|<depthEnabled>"` UTF-8 byte sequence — 6 inputs, matching UCR3's `atlasbuilder.cpp` exactly. (`depthIntensity` was in an earlier draft but UCR3's `GlyphAtlas::build` `Q_UNUSED`s it — atlas content is invariant, so hashing it would cause spurious cache misses.) `colorhex` is `#aarrggbb` lowercase; `fadeRate` formatted via `std::to_chars` with `chars_format::general` precision 10 (locale-independent, matches `QByteArray::number(double, 'g', 10)`); `depthEnabled` is `0` or `1`. Implementation in `matrixrain_core/src/AtlasBuilder.cpp`. The 8-byte hash is rendered as a 16-char hex string (lowercase) for the filename.
- Cache location: `{addon_data}/atlas_cache/<hex>.atlas`. The `.atlas` file is a binary sidecar (no PNG — faster load, no viewer needed). Format spec:
  ```
  Header (64 bytes, fixed):
    char     magic[4]              // "MRAT" = {0x4D,0x52,0x41,0x54}
    uint32_t version               // = 1
    uint32_t atlasW                // pixel width
    uint32_t atlasH                // pixel height
    uint32_t glyphCount
    uint32_t brightnessLevels      // typically 16
    uint32_t colorVariants
    uint8_t  hasDepthVariants      // 0 or 1
    uint8_t  reserved0[3]
    int32_t  depthVariantBase
    int32_t  messageGlyphOffset
    uint32_t brightnessMapSize     // count of int32 entries
    uint32_t glyphUVsCount         // count of UVRect entries
    uint32_t pixelByteCount        // = atlasW * atlasH * 4
    uint8_t  reserved1[12]         // pad to 64 bytes (7×4 + 1 + 3 + 2×4 + 3×4 + 12 = 64)
  Payload (in order):
    int32_t  brightnessMap[brightnessMapSize]
    UVRect   glyphUVs[glyphUVsCount]              // (float x, y, w, h) = 16 bytes each
    uint8_t  pixels[pixelByteCount]               // ARGB premul, little-endian byte order [B,G,R,A]
  ```
  Loader rejects on mismatched magic, unsupported version, or any size field that disagrees with the others.
- Path resolution: `kodi::addon::GetUserPath('atlas_cache/' + hex + '.atlas')` from C++ in the binary. Returns the real OS path under `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/` directly (no `special://` translation needed). The Python service/launcher addons never touch the cache — only the binary does.
- First-run cost: ~50–200 ms per atlas variant (FreeType raster + brightness LUT). Acceptable for first launch; instant on subsequent launches with same settings.

**Optional pre-warm:** ship `scripts/bake-atlases.py` that pre-populates common combos at addon-install time. Not required for v1.

**Font shipping.** Bundle the fonts in `kodi-addons/screensaver.matrixrain/resources/fonts/` (standard Kodi pattern — Estuary skin's `addons/skin.estuary/fonts/` is the in-tree precedent). UCR3's existing `pyftsubset` workflow produces a 23 KB CJK katakana subset of NotoSansMonoCJKjp; reuse that. Also bundle a known-good monospace (DejaVu Sans Mono Regular or similar, ~700 KB) so we don't depend on system fontconfig defaults — fixes "looks different on a different distro" failure modes. Total resources/fonts/ size ~750 KB — well under the unwritten "addons should stay under a few MB" guideline.

**TV-pixel-size verification (Phase 2 sub-task).** UCR3's pyftsubset workflow was tuned for `fontSize=16`. The Kodi addon's TV-tuned default is `fontSize=28` (per §8). Verify the existing CJK subset still rasterizes cleanly at 28-32 px before committing it as the shipped font. FreeType's bytecode hinter handles different sizes from the same outlines fine in principle, but pyftsubset can strip hinting tables — if it did, large-size renders may look noisy. Test on madteevee in Phase 2 by dumping a reference atlas at fontSize=32 with charset=katakana and eyeballing it. If the subset is hint-stripped and looks bad, regenerate via `pyftsubset NotoSansMonoCJKjp.otf --unicodes="U+30A0-30FF,U+0030-0039" --output-file=NotoSansMonoCJKjp.otf --hinting` (preserves hinting). Reference: UCR3's `BUILD.md` for the existing pyftsubset invocation.

**CJK font watch (Phase 2 sub-focus).** `NotoSansMonoCJKjp.otf` is the trickiest glyph source — Qt's `QFontDatabase` + `QPainter::drawText` (UCR3's path) may differ from raw FreeType most visibly on CJK glyphs at fontSize=16. **Verification gate is a visual sanity check on madteevee** — run the screensaver in Kodi, eyeball the katakana rain at room distance, confirm "looks like the matrix." If something looks off, capture a one-shot frame for inspection and tune FreeType render flags. The earlier draft proposed a strict pixel-parity gate (≤1% delta vs harvested UCR3 reference) — dropped as gold-plating. Sub-pixel divergence between Qt's font path and raw FreeType is invisible at TV-viewing distance, and harvesting a UCR3 reference render is non-trivial (no built-in PNG dump; would need VNC capture from the Windows-side preview Docker). If parity fails the eyeball test, the FreeType render flags to tune are: `FT_LOAD_TARGET_LIGHT` + `FT_RENDER_MODE_LCD` with `LCD_LIGHT` filter (review-pass risk #1).

---

## §10 — Build pipeline

### Kodi addon (RPi5 / Debian on madteevee)

Standalone CMake against `find_package(Kodi REQUIRED)` per Appendix A §Q8. **Decided 2026-05-10: on-device build on madteevee.** Claude is running directly on madteevee (kernel `6.12.75+rpt-rpi-2712`, aarch64), so build / test / deploy iterates entirely on the target machine — no SMB roundtrip, no cross-compile toolchain.

Setup (one-time, to be run during Phase 4 setup):
```bash
sudo apt install kodi-addon-dev libgl1-mesa-dev libegl1-mesa-dev \
                 libfreetype-dev libgles2-mesa-dev cmake ninja-build pkg-config
```

**`kodi-addon-dev` is NOT in the Debian trixie / RPi Foundation repo** (verified 2026-05-10 on madteevee — `apt-cache search kodi.*dev` returns nothing). The package is Ubuntu-PPA-only on most distros. Workaround: use the `~/xbmc` Omega clone directly. All required files are present:
- Headers: `~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/**` (= what `/usr/include/kodi/` would hold)
- CMake macros: `~/xbmc/cmake/scripts/common/AddonHelpers.cmake` (`build_addon()` macro)
- KodiConfig.cmake.in template: `~/xbmc/cmake/KodiConfig.cmake.in`

To make `find_package(Kodi REQUIRED)` work, the `KodiConfig.cmake.in` template must be substituted into a concrete `KodiConfig.cmake` in a known directory. Two paths:

**(a) Run xbmc's CMake configure** to generate it via xbmc's own build system:
```bash
cd ~/xbmc && cmake -B kodi-build -DCMAKE_BUILD_TYPE=Release
# Produces ~/xbmc/kodi-build/lib/kodi/KodiConfig.cmake (and CMakeHelpers, etc.)
# Then build addon with: cmake -DKodi_DIR=~/xbmc/kodi-build/lib/kodi -B build kodi-addons/screensaver.matrixrain
```
Heavyweight: xbmc's configure pulls many system-dep checks. If that fails, fall back to (b). (Build dir is `kodi-build/` per Kodi's own docs convention; an existing partial build already lives at `~/xbmc/kodi-build/` on madteevee but lacks the install step that emits `KodiConfig.cmake` — see verification section.)

**(b) Hand-author KodiConfig.cmake** by walking `~/xbmc/cmake/KodiConfig.cmake.in` and filling the `@VAR@` placeholders. ~20 lines. **Verified substitution values for Kodi 21.3** (from `~/xbmc/version.txt` + `~/xbmc/cmake/scripts/common/Macros.cmake`):
- `@APP_NAME@` → `Kodi`, `@APP_NAME_LC@` → `kodi`, `@APP_NAME_UC@` → `KODI`
- `@APP_PACKAGE@` → `org.xbmc.kodi`
- `@APP_VERSION_MAJOR@` → `21`, `@APP_VERSION_MINOR@` → `3`
- `@APP_VERSION_CODE@` → **`21.3.0`** (the dotted-string form from `version.txt`'s `VERSION_CODE 21.3.0` line — NOT a numeric like `21300`. xbmc's CMake validates against regex `^\d+\.\d{1,2}\.\d{1,3}$`).
- `@APP_PREFIX@` → `/usr` (where the running kodi 21.3 was packaged on madteevee)
- `@APP_INCLUDE_DIR@` → `~/xbmc/xbmc/addons/kodi-dev-kit/include` (resolve `~` to absolute path before substitution)
- `@APP_LIB_DIR@` → `~/xbmc/cmake/scripts/common` (where `AddonHelpers.cmake` lives — KodiConfig.cmake's `include(AddonHelpers)` resolves it via `CMAKE_MODULE_PATH`)
- `@APP_DATA_DIR@` → `~/xbmc/addons`
- `@APP_RENDER_SYSTEM@` → `gles`
- `@CORE_SYSTEM_NAME@` → `linux`, `@PLATFORM_TAG@` → `linux`
- `@CMAKE_CXX_STANDARD@` → `17`, `@CMAKE_CXX_STANDARD_REQUIRED@` → `ON`, `@CMAKE_CXX_EXTENSIONS@` → `OFF`
- `@ARCH_DEFINES@` → `-DTARGET_LINUX -DTARGET_POSIX`

Place the result at e.g. `~/xbmc/kodi-build/lib/kodi/KodiConfig.cmake` and pass `-DKodi_DIR=$HOME/xbmc/kodi-build/lib/kodi` to the addon's CMake invocation.

**Pre-build verification still applies** — Kodi version on madteevee is `3:21.3+dfsg-1+rpt2`. Whichever path produces `KodiConfig.cmake`, the `@APP_VERSION_*@` values above must match. Substituting the wrong version causes a silent runtime ABI break inside `Start()` because `@ADDON_DEPENDS@` flows the wrong version string into `addon.xml`. The `@ADDON_INSTANCE_VERSION_SCREENSAVER@` value (canonical Omega `2.2.0`) lives in `~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159` and is substituted by `build_addon()`, not by us.

Per-build (run from `kodi-addons/screensaver.matrixrain/`):
```bash
cmake -B build -G Ninja -DAPP_RENDER_SYSTEM=gles
cmake --build build
```

CMake details:
- `find_package(Kodi REQUIRED)` brings in the addon SDK + `build_addon()` macro.
- `find_package(Freetype REQUIRED)` (note **lowercase-rest** spelling — stock CMake bundled module). Link via `target_link_libraries(${PROJECT_NAME} Freetype::Freetype)`. FreeType is dynamically linked against madteevee's system `libfreetype.so.6` — NOT vendored. (Risk #11 in §15 covers ABI drift if we ever ship beyond madteevee.)
- `build_addon(${PROJECT_NAME} SOURCES DEPLIBS)` — Kodi macro that handles `addon.xml.in` substitution + library packaging.

Cross-compile from a non-madteevee dev box stays as a fallback if the on-device build ever runs into Pi-side memory pressure during heavy template instantiation; not the v1 path.

### CI

No CI in v1 — the project is local-only on madteevee. If a future ship-to-`repo-binary-addons` pass happens (§17), we'll add a `kodi-addon-build` GitHub Action then. UCR3's existing CI under the UC-Remote-UI repo (`.github/workflows/build.yml`, `tidy.yml`) is unaffected by this work and runs only against UCR3's own source tree.

---

## §11 — Test strategy

| Layer | Framework | Coverage |
|---|---|---|
| `matrixrain_core/` | GoogleTest (no Qt) | Lift the audit's pure-engine tests from UCR3's `test/matrixrain/test_matrixrain.cpp` (~86 tests; many are Qt-bound and stay there — the pure-engine subset is what we port). Retarget from `friend class MatrixRainTest` to engine public API. New tests: cache key determinism (FNV-1a stability), atlas binary file format roundtrip (write → read → byte-equal), Phase-1 algorithm regression (advance 100 ticks, count quads, compare against committed snapshot). Standalone `matrixrain_core_smoke` binary (already shipped in Phase 1) provides the no-GTest-dep fallback. |
| Kodi addon | Manual + integration script | `kodi-addons/test/smoke.py` drives Kodi via JSON-RPC: launch screensaver, verify FPS via render counter, fire NotifyAll bridge events, verify settings-write callback path, dismiss, verify cleanup. Runs locally on madteevee. |
| Visual sanity (Phase 2 + Phase 3 gates) | Eyeball | Phase 2: standalone harness dumps atlas PNG at the TV-tuned default `fontSize=28` (per §8); eyeball glyph quality at 100% zoom. Phase 3: install addon on madteevee, pick "Matrix Rain" screensaver, idle 1 min, **watch it render on the actual TV at the actual viewing distance** (sitting on the couch, not standing 30 cm from the screen). Pass = "looks like the matrix from the couch — glyphs are legible, brightness ramp is visible, rain feels intentional not too-fast/too-slow." No automated pixel-diff harness. |

---

## §12 — Deploy pipeline

We're on madteevee — no SMB hop needed. All paths local.

```bash
# scripts/deploy-kodi.sh — sync three addons + (dev-only) keymap shortcut
set -euo pipefail
KODI_ADDONS="$HOME/.kodi/addons"
KODI_USERKEYMAP="$HOME/.kodi/userdata/keymaps"
SRC="$(cd "$(dirname "$0")/../kodi-addons" && pwd)"

rsync -a --delete "$SRC/screensaver.matrixrain/"        "$KODI_ADDONS/screensaver.matrixrain/"
rsync -a --delete "$SRC/service.matrixrain/"            "$KODI_ADDONS/service.matrixrain/"
rsync -a --delete "$SRC/script.matrixrain.launch/"      "$KODI_ADDONS/script.matrixrain.launch/"

# DEV ITERATION SHORTCUT: copy keymap directly so we don't have to wait for the
# service addon to fire on next Kodi startup. Service addon does this same copy
# (+ hash check) on every startup — this is just for fast inner-loop testing.
mkdir -p "$KODI_USERKEYMAP"
cp "$SRC/service.matrixrain/resources/keymaps/99-screensaver.matrixrain.xml" "$KODI_USERKEYMAP/"

# Tell Kodi to reload addons + keymaps without restart, where possible
kodi-send -a 'UpdateLocalAddons'
kodi-send -a 'Action(reloadkeymaps)'
```

**Restart vs reload semantics:**
- Binary screensaver `.so` changes → **Kodi must restart** (the .so is loaded at addon registration; `UpdateLocalAddons` won't reload it). On madteevee: `systemctl --user restart kodi` (or whatever launches Kodi on this rig). ~3s downtime on RPi5.
- `settings.xml` changes → `UpdateLocalAddons` is enough.
- Keymap file changes → `Action(reloadkeymaps)` is enough.
- Python service/script addon changes → reload the addon via Kodi's addon manager, or restart Kodi (cheaper than splitting).

Iteration loop: edit → `cmake --build build` (on-device, ~5 min for binary changes / ~5 sec for Python-only changes) → `./deploy-kodi.sh` → test.

---

## §13 — Code-breaking changes (flagged per planning directive)

**No breaking changes anywhere.** UCR3's source tree is untouched (per §0 scope), so all UCR3 Q_PROPERTY contracts, QML signatures, and `MatrixTheme.qml` consumer code keep working unchanged. The Kodi addon is brand-new and has no prior shipping version to break.

The only new artifact on disk is `matrixrain_core/` (additive — UCR3's `remote-ui.pro` doesn't reference it) and the `kodi-addons/` tree (additive — UCR3 has no concept of a Kodi addon directory).

**Inert engine APIs on Kodi** (ported but never called by the Kodi addon — kept for parity with the UCR3 source):
- `RainSimulation::setDrainMode(int)`, `setDrainSpeedMultiplier(float)`, `setDrainPauseTicks(int)`, `setDrainWaveSpeed(int)`, `setSpawnSuppress(bool)` — UCR3's "Cascade" + "Drain" screen-off animations triggered by docking. Kodi's screensaver lifecycle is different (idle-show → any-key-dismiss → exit), no analogous animation hook. The settings.xml in §8 omits these. Engine code is harmless dead weight; not worth the regression risk of removing from `matrixrain_core/RainSimulation.{h,cpp}`.
- `RainSimulation::resetAfterScreenOff(...)` — UCR3 calls this when the display wakes from a power-saving cycle. Kodi handles screen-off via DPMS at the OS level; the screensaver doesn't see it as a reset event. Inert.
- The 7 UCR3 `Q_INVOKABLE` methods (Appendix D) — `interactiveInput`, `enterPressed/Released`, `resetEnterState`, `resetAfterScreenOff`, `pauseTicks/resumeTicks` — are QML-callback wrappers. Their underlying engine methods (e.g. `setRunning(false)` from `pauseTicks`) ARE callable from the Kodi binary if a future need arises, but are not wired into the v1 addon. Kodi has no DPAD/Tap/Enter on the screensaver context (per §0 decision 2).

---

## §14 — Sequencing (4 phases)

| Phase | Deliverable | Effort | Gate |
|---|---|---|---|
| **P1: Core extraction (low-risk files)** ✅ DONE 2026-05-10 | `rainsimulation`, `glitchengine`, `messageengine`, `gravitydirection`, `singlelayerrenderer`, plus `simcontext`, ported to `matrixrain_core/` (Qt-free C++17). `IConfigSource` defined. Standalone build verified on madteevee + smoke binary passes. UCR3 source tree untouched. | 1 session | Standalone matrixrain_core build green + smoke pass (achieved) |
| **P2: FreeType atlas + atlasbuilder + layerpipeline** | Port `glyphatlas` to `matrixrain_core/` using FreeType (Qt-free); port `atlasbuilder` (FNV-1a 64-bit hash cache key); port `layerpipeline`. Cache key + on-disk cache implemented per §9 binary format. | 2 weeks | Visual sanity check on madteevee: build a standalone harness that exercises GlyphAtlas at fontSize=16 with charset=katakana, dump atlas to PNG, eyeball the glyphs. Pass = "katakana looks like katakana, brightness ramp is smooth." No strict pixel-parity vs UCR3 (gold-plating, dropped). |
| **P3: Kodi binary screensaver + service addon stub** | `kodi-addons/screensaver.matrixrain/` builds + installs + auto-launches on Kodi idle on madteevee. The deliverable is a five-file cluster (3a–3e below) plus the C++ binary itself. `service.matrixrain` ships with keymap-install role only (no JSON-RPC bridge yet — that's P4). | 2 weeks | Visual sanity check on madteevee (per §11): pick "Matrix Rain" screensaver, idle 1 min, watch it render. Pass = "looks like the matrix." Service addon successfully installs `99-screensaver.matrixrain.xml` to `~/.kodi/userdata/keymaps/` on Kodi startup. |
| **P4: JSON-RPC bridge + manual launcher + polish** | `service.matrixrain` adds `xbmc.Monitor.onNotification` listener; bundled keymap binds Vol/Mute/Chan to `NotifyAll` calls; `script.matrixrain.launch` ships as menu shortcut. End-to-end runtime input works (~20–50 ms latency). Deploy script + on-device smoke. | 1 week | User-acceptance test on madteevee: pick screensaver mode, idle 1 min, screensaver fires, Vol+/- adjusts density live, Mute toggles chaos, Chan+/- adjusts speed, any other key dismisses |

**Total: ~5 weeks remaining** (Phase 1 complete). Estimate range 4–7 weeks depending on FreeType atlas pixel-parity work (Phase 2 is the open-ended risk).

### Phase 3 sub-tasks (must-ship for the addon to load)

Each Kodi binary addon needs more than just the `.so` — Kodi rejects manifests that miss any of these. None are conceptually hard; flagged here so they don't get forgotten and trigger a re-loop late in P3.

- **3a. Full `resources/settings.xml`** — expand the Appendix B §2 CSV (~80 settings) into `settings.xml` v2 form. Schema sketched in §8 with 5 categories (`general`, `glyphs`, `effects`, `messages`, `kodi-input`). Mechanical translation; ~2 hrs of careful work. **Use the TV-tuned defaults from §8's table** — NOT UCR3's defaults verbatim. Specifically: `fontSize` default `28` (not 16), `glowFade` default `65` (not 50). All other ~75 settings keep UCR3's defaults. Atlas-rebuild-triggering settings (`color`, `colorMode`, `fontSize`, `charset`, `fadeRate`, `depthEnabled`, `depthIntensity`) declare `<dependency type="update">` so Kodi re-fires `SetSetting` on dependents (per §17 row 4). The 3 Kodi-specific toggles (`kodiVolDensity`, `kodiMuteChaos`, `kodiChanSpeed`) live in the new `kodi-input` category.
- **3b. `resources/language/resource.language.en_gb/strings.po`** — Kodi mandates this for every category/setting/option label referenced by ID in `settings.xml` (the `30000`, `30100`, etc. label IDs in §8). Format: standard gettext `.po`, `msgctxt "#30000"` / `msgid ""` / `msgstr "General"` per entry. Approx ~80 entries (one per setting label) + ~20 enum-option labels (color modes, charsets, message directions). `screensaver.shadertoy`'s `resources/language/resource.language.en_gb/strings.po` in its GitHub repo is the canonical reference for shape.
- **3c. `resources/icon.png` (512×512) + `resources/fanart.jpg` (1280×720)** — Kodi rejects addons missing these. **Look in the UCR3 source tree first** for reusable assets:
  - `UC-Remote-UI/resources/qrc/` — search for any 512+ matrix art used by the existing screensaver.
  - `UC-Remote-UI/deploy/config/` — bundled assets shipped to the device.
  - If nothing reusable, generate simple placeholders: 512×512 PNG of a single katakana glyph in green-on-black for `icon.png`; 1280×720 dump of an actual rain frame for `fanart.jpg` (capture from running Kodi addon during Phase 3 dev iteration once it renders).
- **3d. Deploy script source path** — §12 shows the rsync target (`~/.kodi/addons/screensaver.matrixrain/`). The **source** path depends on what `build_addon()` outputs; verify on the first build by inspecting `kodi-addons/screensaver.matrixrain/build/` — likely `build/screensaver.matrixrain/` or `build/addons/screensaver.matrixrain/` (matches the `<id>` of the addon). Update `scripts/deploy-kodi.sh` once verified. Same pattern applies to `service.matrixrain` and `script.matrixrain.launch` (Python addons — no `.so`, just rsync the source tree directly).
- **3e. First-install dance on madteevee** — for the very first install, either rsync the addon dir to `~/.kodi/addons/<id>/` and restart Kodi (`systemctl --user restart kodi` or whatever launches it on this rig), OR enable Settings → System → Add-ons → "Unknown sources" once, then `kodi-send -a 'UpdateLocalAddons'`. After that, P3's iteration loop (`cmake --build && ./deploy-kodi.sh`) handles updates with just a Kodi restart for `.so` changes (per §12).

---

## §15 — Risks (concrete, not generic)

1. **FreeType render quality (Phase 2).** UCR3's `QPainter::drawText` uses Qt's font hinting layer atop FreeType; raw FreeType defaults can look slightly different (especially CJK at small sizes). Mitigation: visual sanity check on madteevee (per §11). Render flags to start with: `FT_LOAD_TARGET_LIGHT` + `FT_RENDER_MODE_LCD` with `LCD_LIGHT` filter. Tune if the eyeball test fails. (Earlier draft proposed strict pixel-parity vs harvested UCR3 reference; dropped as gold-plating — sub-pixel differences are invisible at TV-viewing distance, and harvest infrastructure is non-trivial.)
2. **Kodi GL context.** Kodi 21.3 on RPi5 runs GLES 3.0 (VideoCore VII). The shaders we'll write must declare explicit `precision highp float;` qualifiers — GLES 2.0 implicit defaults are no longer guaranteed. Mitigation: explicit precision qualifiers in all shaders; review-pass gotcha #6.
3. **Kodi 21 → 22 (Piers) ABI break (medium-term).** Appendix A §Q10 + review-pass confirmed ABI breaks per major. **Mechanism:** we use `<requires>@ADDON_DEPENDS@</requires>` and the `kodi-addon-dev` package version pins the ABI implicitly. The Piers port is: install Kodi 22 + matching `kodi-addon-dev`, rebuild, ship a v2.0.0 addon release. Estimate: 1–2 days, not weeks.
4. **Atlas cache key determinism.** FNV-1a 64-bit hash over the canonical 7-input string. The single core-side cache-key composer (in `matrixrain_core/AtlasCacheKey.cpp`) ensures byte-deterministic output across builds. No platform variance to worry about — there's only one platform.
5. **Vol/Mute/Chan bridge latency.** Original RunScript estimate was 50–100 ms; osmc forum tid 35424 reports 100–400 ms reality on RPi-class hardware. **Mitigation locked in (decision §0/11):** use `xbmc.Monitor.onNotification` + `NotifyAll` instead of RunScript. Service addon's interpreter is already loaded, no `Py_NewInterpreter` per keypress, ~20–50 ms (forum tid=379733). RunScript stays as the manual-launch path only (`script.matrixrain.launch`), where one-time spawn cost doesn't matter.
6. **Cross-thread settings update race.** `SetSetting` fires on Kodi's main/JSON-RPC thread; `Render()` runs on the screensaver render thread. Mid-frame engine state mutation can tear visuals or crash. Mitigation in §6: atomic dirty-flag + mutex-guarded snapshot; `Render()` reads pending changes ONLY between frames at the top of the function. NEVER return `ADDON_STATUS_NEED_RESTART` from `SetSetting` for runtime tweaks (review-pass gotcha #5 — wrong UX).
7. **`kodi-addon-dev` version mismatch.** If the installed `kodi-addon-dev` doesn't match the running Kodi version, `@ADDON_DEPENDS@` substitutes the wrong ABI version into `addon.xml`, and the binary silently mismatches at `Start()`. Mitigation in §10: `dpkg -l | grep kodi-addon-dev` check before each build.
8. **Skin keymap collision.** Some Kodi skins ship `<screensaver>` context bindings that override ours. Kodi's `LoadKeymaps` sorts ascending and "later wins" (`~/xbmc/xbmc/input/keymaps/ButtonTranslator.cpp:88`). Mitigation: ship as `99-screensaver.matrixrain.xml` so we sort last (forum tid=297894).
9. **FreeType ABI drift across deploys (future concern).** FreeType is dynamic-linked against madteevee's `libfreetype.so.6`. If we ever ship the addon zip beyond madteevee, target hosts may have a different `libfreetype.so.6` ABI. Not a v1 concern — relevant only when/if we submit to `repo-binary-addons` Omega branch.

---

## §16 — Resolved decisions (2026-05-10)

Final decisions (with rationale, so a cold reader can audit the choice):

1. **Atlas raster: FreeType.** Kodi already links FreeType for its own GUI text engine (`xbmc/guilib/GUIFontTTF*` use FreeType — see local clone at `~/xbmc`). The Kodi addon links the system `libfreetype.so.6` directly. Pixel parity vs the UCR3 reference render is measured by the Phase 2 gate (CJK sub-gate at ≤1% per-glyph delta).
2. **Build location: on-device on madteevee.** Claude is operating from the madteevee Linux shell (kernel `6.12.75+rpt-rpi-2712`, aarch64). All build / test / deploy iterates locally. See §10 for the concrete setup + per-build commands.
3. **Atlas pre-warming: NO in v1.** Runtime cache only. `scripts/bake-atlases.py` deferred indefinitely. First-launch ~50–200 ms per variant is acceptable.
4. **Settings: Kodi addon settings store only.** UCR3's QSettings store is unaffected by this work. The Kodi addon writes `~/.kodi/userdata/addon_data/screensaver.matrixrain/settings.xml`. No sync — they're physically different machines, different displays, different use cases.
5. **Versioning: two tiers, coordinated.** `matrixrain_core` carries its own `vX.Y.Z` (engine API contract). The Kodi addon ships as `screensaver.matrixrain vX.Y.Z` per Kodi major; initial `v1.0.0` for Omega; `v2.0.0-Piers` when Kodi 22 ABI lands. Single coordinated release.
6. **Chan+/- → speed: deliverable via NotifyAll bridge.** Adds `kodiChanSpeed` toggle to `settings.xml` (default OFF), `chanup`/`chandown` entries in `keymaps/screensaver.xml` mapping to `NotifyAll(screensaver.matrixrain, speed_up|speed_down)`, and corresponding handlers in `service.matrixrain`. ~20–50 ms latency profile (same as Vol/Mute via the Monitor pattern). Full reasoning in §0 decision 8.

---

## §17 — Best-practices review log (2026-05-10)

Pass against local Kodi 21.3-Omega source at `~/xbmc` (tag `21.3-Omega-3-g8d8341a79c`) + Kodi forum / wiki / dev-kit docs. Two parallel agents + direct local source spot-checks. Findings forced three architectural changes (decisions §0/10, §0/11, §0/12) and a series of implementation refinements. NO HACKY workarounds — every change uses a Kodi-community-documented pattern with a primary source citation.

### Findings ledger

| Item | Verdict | Plan delta |
|---|---|---|
| Addon-bundled `keymaps/` directory | **NEEDS CORRECTION — silently broken.** `CButtonTranslator::Load()` (`~/xbmc/xbmc/input/keymaps/ButtonTranslator.cpp:69-127`) hardcodes `DIRS_TO_CHECK` to exactly `system/keymaps/`, `masterprofile/keymaps/`, `profile/keymaps/`. Addons aren't scanned. | Added `service.matrixrain` (decision §0/10). Service copies `99-screensaver.matrixrain.xml` to `special://profile/keymaps/` at every Kodi startup (idempotent SHA-1 check), then calls `Action(reloadkeymaps)` (action ID 203 — `~/xbmc/xbmc/input/actions/ActionTranslator.cpp:130`). `99-` prefix avoids skin-keymap collisions (forum tid=297894). Pattern reference: forum tid=217401. |
| RunScript bridge latency | **NEEDS CORRECTION — earlier estimate optimistic.** Each `RunScript` call invokes `Py_NewInterpreter` (`~/xbmc/xbmc/interfaces/python/PythonInvoker.cpp:166`); osmc forum tid 35424 reports 100–400 ms on RPi-class hardware (not 50–100 ms). | Switched to `xbmc.Monitor.onNotification` + `JSONRPC.NotifyAll` pattern (decision §0/11). Service interpreter is already loaded; round-trip ~20–50 ms per forum tid=379733. Documented at `~/xbmc/xbmc/interfaces/legacy/Monitor.h:235-250`. RunScript stays only as the manual-launch path (one-time spawn cost is fine). |
| `OnSettingChanged` for binary addons mid-render | **VALIDATED — but plan understated the threading.** `CAddonDll::TransferSettings` (`~/xbmc/xbmc/addons/binary-addons/AddonDll.cpp:358-435`) dispatches typed `setting_change_*` C-API calls into the loaded `.so` synchronously from Kodi's main thread. `Render()` runs on the screensaver thread. Cross-thread state tear is the failure mode. | §6 now mandates: override `CAddonBase::SetSetting`, atomic dirty-flag + mutex-guarded snapshot, apply only at frame top in `Render()`. Risk #8 added in §15. Always return `ADDON_STATUS_OK` for runtime tweaks (gotcha #5 — `NEED_RESTART` triggers a wrong-UX restart dialog). |
| `settings.xml` v2 dependency syntax for Omega | **VALIDATED.** Operators per `~/xbmc/xbmc/settings/lib/SettingDependency.cpp:219-260`: `is`, `lt`/`lessthan`, `gt`/`greaterthan`, `contains`, all negatable with `!` prefix. Types: `enable`, `update`, `visible`. | §8 schema unchanged. Added note: use `<dependency type="update">` for atlas-rebuild settings (font/charset/color/fadeRate/depthEnabled/depthIntensity) so Kodi re-fires `SetSetting` for dependents. |
| ABI pinning in `addon.xml.in` | **NEEDS CORRECTION.** Canonical ABI version is **`2.2.0`** (`~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159`); addon ID `kodi.binary.instance.screensaver` does exist in Kodi's tree (`~/xbmc/addons/kodi.binary.instance.screensaver/addon.xml.in`). Recommended pattern (matches shadertoy): `<requires>@ADDON_DEPENDS@</requires>` and let CMake's `build_addon()` macro substitute. | Decision §0/12 locks in the `@ADDON_DEPENDS@` template. Risk #4 in §15 corrected. Appendix A Q10 updated. |
| `find_package(Freetype REQUIRED)` in addon CMake | **NO PUBLIC INFO** but mechanism is standard. CMake's bundled `FindFreetype.cmake` exports `Freetype::Freetype` target (note **lowercase-rest** spelling, not Kodi's internal `FindFreeType.cmake`). | §10 build pipeline updated with the linkage line + spelling note. Risk #11 added: FreeType is dynamic-linked vs system lib, ABI drift at submission stage. |
| Python launcher argv parsing | **VALIDATED.** `RunScript` passes args positionally as comma-separated; `sys.argv[1..n]` are raw strings. `dict(arg.split('=', 1))` works for our `key=value` convention. | §7 launcher now does NOT parse argv — it only calls `ActivateScreensaver` (the bridge moved to service.matrixrain). Inline comment explains. |
| Atlas cache path API | **VALIDATED.** C++: `kodi::addon::GetUserPath()` (`~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/AddonBase.h:954`) returns real OS path. Python: `xbmcvfs.translatePath(xbmcaddon.Addon().getAddonInfo('profile'))` (xbmc.translatePath deprecated since v19). | §9 updated — drop the Python angle (binary writes its own cache). |
| Auto-launch on idle | **NEEDS CORRECTION — user prerequisite missing.** `CApplicationPowerHandling::CheckScreenSaverAndDPMS()` early-returns if mode is `dim`/`black`/empty. Default is `dim`. DPMS timeout < screensaver timeout means display sleeps before screensaver fires. | §7 + §14 Phase 5 UAT updated to walk the user setup: Mode = Matrix Rain, Wait = 1 min, DPMS off or > screensaver wait. |
| Distribution to `repo-binary-addons` | **NEEDS CORRECTION.** Repo is descriptor-only: 2 text files per addon (`<id>.txt` with `<id> <git_url> <branch>` + `platforms.txt`). Kodi's CI clones the addon's named branch, builds binaries per arch. NO zip submitted. | §12 v1 path unchanged (rsync to madteevee). Future submission path documented in §17 (this section): publish addon source on GitHub at `mmadalone/screensaver.matrixrain` with `Omega` branch, PR a 2-file descriptor against `xbmc/repo-binary-addons:Omega`. Reference: PR #158 in xbmc/repo-binary-addons (2-file diff). |

### Community gotchas now folded in

| # | Source | Mitigation in plan |
|---|---|---|
| 1 | Skin keymap collision (forum tid=297894) — `LoadKeymaps` sorts ascending, "later wins" | `99-` filename prefix (§7b keymap; §15 risk #10) |
| 2 | `special://profile/keymaps/` is per-profile, not per-installation | Documented in §7b cleanup section |
| 3 | `Action(reloadkeymaps)` clears overrides — ship as standalone file, never merge | §7b ships standalone `99-screensaver.matrixrain.xml` |
| 4 | Binary screensaver crashes leave Kodi half-frozen on RPi (xbmc/xbmc#16385) | §6 defensive `Stop()` + dtor pattern |
| 5 | `ADDON_STATUS_NEED_RESTART` from `SetSetting` triggers a "restart required" dialog | §6 always returns `ADDON_STATUS_OK` for runtime tweaks |
| 6 | RunAppleScript whitelist (macOS-only) | Already in Appendix A §Q3; no plan impact |
| 7 | `Py_NewInterpreter` sub-interpreter caveats with C extensions | §7 launcher.py kept stdlib-only forever (rule documented) |
| 8 | `kodi-addon-dev` version mismatch → silent ABI break on `Start()` | §10 mandates `dpkg -l | grep kodi-addon-dev` check before each build; §15 risk #9 |

### Source citations bundle

- Local Kodi 21.3-Omega source: `/home/madalone/xbmc` (tag `21.3-Omega-3-g8d8341a79c`)
- Pre-existing research cache: `/home/madalone/_Claude_projects/matrix_screensaver/UC-Remote-UI/logs/kodi-research/` (19 base64-encoded JSON files; decoded by review pass)
- Forum: forum.kodi.tv tid=217401 (keymap install pattern), tid=297894 (filename ordering), tid=379733 (NotifyAll/Monitor latency)
- OSMC: discourse.osmc.tv/t/35424 (RPi RunScript latency)
- Wiki: kodi.wiki/view/Submitting_Add-ons, kodi.wiki/view/Add-on_settings
- GitHub: xbmc/repo-binary-addons PR #158 (descriptor-only submission example), xbmc/screensaver.shadertoy (canonical reference impl)

---

# Appendix A — Kodi 21.3 SDK research findings

Source: research agent run 2026-05-10 against `xbmc/xbmc` at tag `21.3-Omega`, Kodi wiki, dev-kit docs, screensaver.shadertoy reference impl.

## Recommendation: Binary screensaver addon (Option B chosen)

The plain "binary screensaver" path is a hard no for full input requirements (DPAD/Channel/Enter all dismiss), and the visualization path has its own caveats. Option B accepts the limitation: only Vol+/-/Mute survive runtime. See gotchas.

## Q1 — Addon Type Matrix (Kodi 21.3-Omega)

| Type | Raw GL/GLES | Intercept input | Auto-launch idle | Stays running across input |
|---|---|---|---|---|
| **Binary Screensaver** (`xbmc.ui.screensaver`) | YES (C++) | **NO** | YES | **NO — any input dismisses** |
| **Binary Visualization** (`xbmc.player.musicviz`) | YES (C++) | Indirect via `WINDOW_VISUALISATION` keymap context | NO directly; needs trick | YES |
| **Python `xbmcgui.WindowXML`** | NO (skin controls only) | YES | NO directly | YES |
| **Service addon** (`xbmc.service`) | NO | NO | N/A | YES (always-on) |
| **Skin/Plugin** | NO | NO | NO | N/A |

Source — `xbmc/addons/ScreenSaver.h` + `.cpp` at tag `21.3-Omega`: only `Start() / Stop() / Render() / GetProperties()`. No input plumbing exists.
- https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/addons/ScreenSaver.h
- https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/addons/ScreenSaver.cpp
- Dev-kit class doc: https://xbmc.github.io/docs.kodi.tv/master/kodi-dev-kit/group__cpp__kodi__addon__screensaver.html

## Q2 — `CInstanceScreensaver` input hooks: NONE

`xbmc/addons/kodi-dev-kit/include/kodi/addon-instance/Screensaver.h` (Omega tag) declares only `Start()`, `Render()`, `Stop()` as virtuals. No `HandleEvent`, `OnAction`, `OnKeyPress`. Reference impl `screensaver.shadertoy` confirms: only those 3 are overridden. https://github.com/xbmc/screensaver.shadertoy/blob/master/src/main.cpp

## Q3 — keymap.xml `<screensaver>` context: dismiss is hardcoded except for tiny built-in whitelist

`xbmc/input/InputManager.cpp` (Omega) does `appPower->WakeUpScreenSaverAndDPMS(processKey)` on every key, where `processKey = AlwaysProcess(action)`. Whitelist is exactly: `powerdown, reboot, restart, restartapp, suspend, hibernate, quit, shutdown, volumeup, volumedown, mute, RunAppleScript, RunAddon, RunPlugin, RunScript, System.Exec, System.ExecWait`. Anything else → screensaver dismissed.
- https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/input/InputManager.cpp
- *Volume +/- and Mute survive natively. Channel +/-, DPAD, Enter do NOT. `RunScript`/`RunAddon` survive only as built-ins, NOT mapped to a binary screensaver.*

## Q4 — Visualization-as-screensaver "hack": this IS the idiomatic path

The `m_screensaverIdInUse == "visualization"` branch is intentional — it's how Kodi itself routes to `WINDOW_VISUALISATION`, which has full `OnAction()`. Reference visualizers: `xbmc/visualization.shadertoy` (GL/GLES), `xbmc/visualization.projectm`, `xbmc/visualization.spectrum`. **Rejected for our use case** because it requires active music playback (silent-loop trick = hacky).

## Q5 — Python window + raw GL: NO

`xbmcgui.WindowXML` and `WindowXMLDialog` only support skin controls. No documented path for raw GL surface from Python. Confirmed by Kodi GUI binary helper docs (`kodi/gui/gl/Shader.h`) being C++-only.

## Q6 — Idle-launch service: not needed for Option B

Binary screensavers auto-launch on Kodi idle natively. Service addon would only be needed if we shipped a non-screensaver-classed addon.

For reference (manual launch from menu uses the same `RunAddon` mechanism):
- https://github.com/gnoling/kodi.addons/blob/master/service.attractmode/default.py
- Wiki: https://kodi.wiki/view/Service_add-ons

## Q7 — settings.xml v2 supports everything we need

Confirmed via `screensaver.shadertoy/resources/settings.xml`:
- `<setting type="boolean">` with `<control type="toggle"/>`
- `<setting type="integer">` with `<constraints><minimum/><maximum/><step/></constraints>` and `<control type="slider" format="integer">`
- `<setting type="number">` (float) with `format="number"`
- `<setting type="integer">` with `<options>` enum and `<control type="list" format="string">`
- `<category>` (5 OK) and `<group>` (sub-grouping inside category)
- `<dependencies><dependency type="enable" setting="X" operator="is">val</dependency></dependencies>` for conditional visibility
- Full file: https://github.com/xbmc/screensaver.shadertoy/blob/master/screensaver.shadertoy/resources/settings.xml
- Wiki: https://kodi.wiki/view/Add-on_settings

## Q8 — Build pipeline: standalone CMake against `find_package(Kodi REQUIRED)`

`screensaver.shadertoy/CMakeLists.txt` is the template:
```cmake
cmake_minimum_required(VERSION 3.5)
project(screensaver.matrixrain)
find_package(Kodi REQUIRED)
if(APP_RENDER_SYSTEM STREQUAL "gl") find_package(OpenGl REQUIRED) else() find_package(OpenGLES REQUIRED) endif()
build_addon(screensaver.matrixrain MAIN DEPLIBS)
```
RPi5 path: install `kodi-addon-dev` headers, then standalone CMake.
- https://github.com/xbmc/screensaver.shadertoy/blob/master/CMakeLists.txt
- https://xbmc.github.io/docs.kodi.tv/master/kodi-dev-kit/group__cpp__cmake.html

## Q9 — Distribution: zip via Add-on Browser, no signing

Kodi addon zips are not cryptographically signed. Users enable "Unknown Sources" once (Settings → System → Add-ons), then "Install from zip file". For our case: SMB-copy directly to `~/.kodi/addons/`, restart Kodi.
- https://kodi.wiki/view/Add-on_repositories
- https://github.com/xbmc/repo-binary-addons (official binary repo — has branches per major: Jarvis, Krypton, Leia, Matrix, Nexus, Omega, Piers, master)

## Q10 — ABI stability: breaks per major release

shadertoy ships separate releases tagged `19.0.0-Matrix`, `20.0.0-Nexus`, `22.0.1-Piers`. `repo-binary-addons` has one branch per Kodi major (Omega, Piers per `~/xbmc/cmake/addons/bootstrap/repositories/binary-addons.txt`). The dev-kit `Screensaver.h` is bumped between majors (signature changes silently). **Mechanism corrected 2026-05-10:** the canonical screensaver ABI version for Omega is `2.2.0` (`~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159`). Pinning is implicit via the installed `kodi-addon-dev` package version + `<requires>@ADDON_DEPENDS@</requires>` template substituted at build time by CMake's `build_addon()` macro. We do NOT hand-write `<import addon="kodi.binary.instance.screensaver" version="..."/>`. The Piers port path: install Kodi 22 + matching `kodi-addon-dev`, rebuild — the template substitutes the new ABI version automatically. Then ship as `screensaver.matrixrain v2.0.0-Piers` on a `Piers` branch in our addon's GitHub repo.
- https://github.com/xbmc/screensaver.shadertoy/releases
- https://github.com/xbmc/repo-binary-addons/branches
- Local: `~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159`

## Hard-Requirement Flags vs. Option B (Binary Screensaver)

| # | Requirement | Status |
|---|---|---|
| 1 | Raw GL/GLES custom shaders | GREEN |
| 2 | Intercept arrows / Vol / Chan / Enter | YELLOW (only Vol/Mute survive; arrows/chan/enter dismiss; user accepted this) |
| 3 | Other keys dismiss | GREEN (default behavior) |
| 4 | Auto-launch on idle | GREEN |
| 5 | Manual launch | GREEN (via `RunAddon` to companion Python script calling `ActivateScreensaver`) |
| 6 | ~30 v2 settings | GREEN (settings.xml v2 supports all our types) |

## Gotchas captured during research

1. **`WakeUpScreenSaver()` policy is hardcoded.** No way to override from addon side.
2. **`RunScript`/`RunAddon` survive the dismiss whitelist** but ONLY as built-ins from `keymaps/screensaver.xml`. They do NOT route into the binary screensaver — they fire a separate Python process that can write addon settings, which the binary re-reads.
3. **Binary ABI breaks per Kodi major.** Plan for Piers port now: use `<requires>@ADDON_DEPENDS@</requires>` template in `addon.xml.in` (CMake's `build_addon()` substitutes the correct line from `kodi-addon-dev` package; current Omega value is `2.2.0`). Do NOT hand-write the import — keeps the Piers bump to "install new kodi-addon-dev + rebuild." See §17 for full mechanism.
4. **OS-image variance**: vanilla Kodi-on-Raspbian (madteevee's case) needs `kodi-addon-dev` from apt matching the installed Kodi version. Mismatched headers → silent crash on `Start()`.
5. **CEC remote button mapping is a separate sublayer** — Kodi maps CEC → action via `keymaps/remote.xml`. Test on actual CEC hardware, not just keyboard.
6. **GLES 3.0 on RPi5** — VideoCore VII supports it. UCR3 ES 2.0 shaders should compile fine but explicit `precision` qualifiers needed.

---

# Appendix B — UCR3 codebase carve-out audit

Source: audit agent run 2026-05-10 against `C:\Users\mique\_Claude Projects\UC-Remote-UI`.

## Section 1 — File-level Qt dependency map

| File | Qt includes (count + which) | LOC | Carve scope | Effort | Notes |
|---|---|---|---|---|---|
| `src/ui/matrixrain.h` | 5: `QElapsedTimer`, `QQuickItem`, `QQuickWindow`, `QSGGeometry`, `QTimer` | 603 | **TOP-LEVEL** | L | QQuickItem subclass, ~80 Q_PROPERTY, signals/slots, friend `InputHandler`/`MatrixRainTest`. Splits into engine facade (core) + Qt wrapper (UCR3). |
| `src/ui/matrixrain.cpp` | 9: `QOpenGLShaderProgram`, `QPainter`, `QQuickWindow`, `QSGGeometry`, `QSGGeometryNode`, `QSGMaterial`, `QSGTexture`, `QSignalBlocker`, `QtMath` | 746 | **GLUE-QSG** | L | Owns `MatrixRainMaterial`/`MatrixRainShader`/`MatrixRainNode`. `updatePaintNode` does QSG geometry alloc + texture upload. **All QSG stays in UCR3 wrapper.** Tick logic + `bindToScreensaverConfig` orchestrator + phase-timing publishBuildSummary are core-callable but currently entangled. |
| `src/ui/matrixrain/atlasbuilder.h` | 3: `QByteArray`, `QColor`, `QString` | 65 | **CORE-REFACTOR** | S | `AtlasInputs` struct uses `QColor`+`QString`+`qreal`. `cacheKey` returns `QByteArray`. Replace with `std::string`/`uint8_t[20]`. Static cache pattern is fine. |
| `src/ui/matrixrain/atlasbuilder.cpp` | 2: `QCryptographicHash`, `QElapsedTimer` | 47 | **CORE-REFACTOR** | S | SHA-1 needs replacement (e.g. FNV-1a 64-bit hash single-header or std::hash composite). Timer easy to swap to `std::chrono`. |
| `src/ui/matrixrain/bindinghelper.h` | 0 (forward decls only) | 38 | **GLUE-CONFIG** | M | Drop entirely from core. Each platform writes its own settings adapter (UCR3: ScreensaverConfig signals; Kodi: settings.xml + `OnSettingChanged` callbacks). |
| `src/ui/matrixrain/bindinghelper.cpp` | 1: `QObject` | 199 | **GLUE-CONFIG** | M | Pure `QObject::connect` boilerplate, ~80 lambdas. Becomes platform-specific code. |
| `src/ui/matrixrain/inputhandler.h` | 3: `QObject`, `QString`, `QTimer` | 74 | **GLUE-INPUT** | M | `QObject` + `QTimer` x2 for double-tap/hold detection. Abstract behind input adapter interface. State machine logic is portable; timer plumbing needs `std::chrono` + per-platform tick callback. |
| `src/ui/matrixrain/inputhandler.cpp` | (uses `QString`/`QLatin1String`/`QStringLiteral`) | 254 | **GLUE-INPUT** | M | Action strings + tap-param parsing are pure logic. Reaches into `m_item->m_sim`/`m_layerPipeline`/`m_gravity`/etc. via friend access — **friend-class coupling is the main carve-out friction here**. |
| `src/ui/matrixrain/layerpipeline.h` | 5: `QByteArray`, `QColor`, `QImage`, `QString`, `QVector` | 244 | **CORE-REFACTOR** | M | Defines `MatrixRainVertex` (POD, fine), `emitQuad` (pure). `m_combinedAtlasImage` (`QImage`) is composed atlas — replace with `std::vector<uint8_t>` + width/height. `BuildTimings`/`AtlasInputs` shared with single-layer path. |
| `src/ui/matrixrain/layerpipeline.cpp` | 2: `QElapsedTimer`, `QPainter` | 661 | **CORE-REFACTOR** | L | `QPainter::drawImage` for atlas compositing — replace with manual blit (raw pixel copy, since both source + dest are ARGB32_Premultiplied). `qCWarning(lcScreensaver)` logging. ~600 LOC of render math is portable. |
| `src/ui/matrixrain/singlelayerrenderer.h` | 3: `QColor`, `QString`, `QVector` | 87 | **CORE-REFACTOR** | S | Stateless. Const methods take all state by parameter. |
| `src/ui/matrixrain/singlelayerrenderer.cpp` | (uses `QColor`/`qreal`/`QString`) | 379 | **CORE-REFACTOR** | M | All vertex emission via `emitQuad` (pure). Replace `QColor`→struct, `qreal`→float, `QString`→string_view in colorMode comparison. |
| `src/ui/glyphatlas.h` | 5: `QColor`, `QImage`, `QMap`, `QRectF`, `QString`, `QVector` | 100 | **CORE-REFACTOR** | M | Public API uses `QColor`/`QString`/`QImage`/`QRectF`. Replace with structs. The `QImage` return is the actual pixel buffer that goes to GPU upload — needs to become a `(width, height, std::vector<uint8_t>)` triple. |
| `src/ui/glyphatlas.cpp` | 6: `QCoreApplication`, `QFont`, `QFontDatabase`, `QFontMetrics`, `QPainter`, `QtMath` | 341 | **CORE-REFACTOR** | L | **The hardest file.** 341 LOC of `QPainter::drawText` + `QFont` + `QFontMetrics` + `QFontDatabase::addApplicationFont` are deeply Qt. Carve-out path: replace with FreeType. |
| `src/ui/rainsimulation.h` | 3: `QMap`, `QString`, `QVector` | 419 | **CORE-REFACTOR** | M | No QObject, no signals. `QString`/`QVector`/`qreal`/`QMap` swap to `std::string`/`std::vector`/`float` is mechanical. ~95% pure logic. |
| `src/ui/rainsimulation.cpp` | 1: `QtMath` | 706 | **CORE** | S | Algorithm-only, only Qt usage is `QtMath` helpers (`qBound`, `qFuzzyCompare`, `qRound`). Drop in `<algorithm>`/`<cmath>`. |
| `src/ui/gravitydirection.h` | 2: `QObject`, `QTimer` | 50 | **GLUE-INPUT** | S | QObject + QTimer-driven. Auto-rotation tick is trivial — `std::chrono` + per-platform tick callback. Algorithm body is `std::sin`/`std::cos` already. |
| `src/ui/gravitydirection.cpp` | 0 (uses `<cmath>`) | 28 | **GLUE-INPUT** | S | 28 lines, only Qt is `QObject`/`QTimer`/`emit`. Trivial port. |
| `src/ui/glitchengine.h` | 1: `QVector` | 197 | **CORE-REFACTOR** | S | Replace `QVector` with `std::vector`. No QObject. |
| `src/ui/glitchengine.cpp` | 0 listed | 394 | **CORE** | S | Pure algorithm. Uses `qreal` (alias for `double`) once. |
| `src/ui/messageengine.h` | 4: `QSet`, `QString`, `QStringList`, `QVector` | 168 | **CORE-REFACTOR** | M | `QSet<int>` for O(1) subliminal lookup → `std::unordered_set<int>`. `QStringList` → `std::vector<std::string>`. `QString` everywhere → `std::string`. |
| `src/ui/messageengine.cpp` | 1: `QtMath` | 358 | **CORE-REFACTOR** | M | Algorithm-only. `QString` literal comparisons in `setMessageDirection` validation. |
| **Totals** | | **6,158 LOC** | | | |

**Headline ratios:** ~1,800 LOC pure CORE/CORE-REFACTOR engine code is portable with effort. ~1,400 LOC is GLUE (qsg/config/input). ~700 LOC is `glyphatlas.cpp` font work — biggest single carve-out task.

## Section 2 — ScreensaverConfig matrix-rain settings (CSV-ready)

```csv
Name,Type,Default,Range,QSettings key,Description
matrixColor,QString,"#00ff41",hex string,charging/matrixColor,base color (legacy hex)
matrixSpeed,int,50,0..100,charging/matrixSpeed,UI slider mapped to speed
matrixDensity,int,70,0..100,charging/matrixDensity,UI slider mapped to density
matrixFade,int,60,0..100,charging/matrixFade,UI slider mapped to fadeRate
matrixTrail,int,50,0..100,charging/matrixTrail,UI slider mapped to trailLength
colorMode,QString,"green",enum (green/blue/red/amber/white/purple/rainbow/rainbowPlus/neon),charging/matrixColorMode,palette/mode selector
fontSize,int,16,8..32,charging/matrixFontSize,glyph point size
charset,QString,"ascii",enum (ascii/katakana/cjk/binary/custom),charging/matrixCharset,glyph set
glow,bool,true,-,charging/matrixGlow,enable residual cell glow
glowFade,int,50,0..100,charging/matrixGlowFade,residual glow persistence
depthGlow,bool,false,-,charging/matrixDepthGlow,glow cells shrink with age
depthGlowMin,int,40,10..90,charging/matrixDepthGlowMin,min size at oldest age
invertTrail,bool,false,-,charging/matrixInvertTrail,reverse trail brightness
glitch,bool,true,-,charging/matrixGlitch,master glitch toggle
glitchRate,int,30,1..100,charging/matrixGlitchRate,per-stream glitch frequency
glitchFlash,bool,true,-,charging/matrixGlitchFlash,flash glitch enable
glitchStutter,bool,true,-,charging/matrixGlitchStutter,stutter glitch enable
glitchReverse,bool,true,-,charging/matrixGlitchReverse,reverse glitch enable
glitchDirection,bool,true,-,charging/matrixGlitchDirection,direction trail glitch enable
glitchDirRate,int,30,1..100,charging/matrixGlitchDirRate,direction glitch frequency
glitchDirMask,int,255,1..255,charging/matrixGlitchDirMask,8-bit direction enable bitmask
glitchDirFade,int,20,0..100,charging/matrixGlitchDirFade,glitch trail extra lifetime
glitchDirSpeed,int,50,10..100,charging/matrixGlitchDirSpeed,glitch trail anim speed
glitchDirLength,int,5,3..30,charging/matrixGlitchDirLength,glitch trail length
glitchRandomColor,bool,false,-,charging/matrixGlitchRandomColor,random color per glitch trail
glitchChaos,bool,false,-,charging/matrixGlitchChaos,master chaos toggle
glitchChaosFrequency,int,50,1..100,charging/matrixGlitchChaosFrequency,chaos burst frequency
glitchChaosSurge,bool,true,-,charging/matrixGlitchChaosSurge,surge effect enable
glitchChaosScramble,bool,true,-,charging/matrixGlitchChaosScramble,scramble effect enable
glitchChaosFreeze,bool,true,-,charging/matrixGlitchChaosFreeze,freeze effect enable
glitchChaosScatter,bool,true,-,charging/matrixGlitchChaosScatter,scatter effect enable
glitchChaosSquareBurst,bool,true,-,charging/matrixGlitchChaosSquareBurst,square burst enable
glitchChaosSquareBurstSize,int,5,2..10,charging/matrixGlitchChaosSquareBurstSize,square burst size
glitchChaosRipple,bool,true,-,charging/matrixGlitchChaosRipple,ripple enable
glitchChaosWipe,bool,false,-,charging/matrixGlitchChaosWipe,wipe enable
glitchChaosIntensity,int,50,1..100,charging/matrixGlitchChaosIntensity,chaos intensity scale
glitchChaosScatterRate,int,50,(setter-clamped),charging/matrixGlitchChaosScatterRate,scatter rate
glitchChaosScatterLength,int,8,3..40,charging/matrixGlitchChaosScatterLength,scatter trail length
direction,QString,"down",enum (down/up/right/left + 4 diagonals),charging/matrixDirection,base movement direction
gravityMode,bool,false,-,charging/matrixGravity,enable gravity-based direction lerp
autoRotateSpeed,int,50,10..100,charging/matrixAutoRotateSpeed,rotation rad/tick
autoRotateBend,int,50,5..100,charging/matrixAutoRotateBend,stream lerp rate
messages,QString,"",csv,charging/matrixMessages,message list
messagesEnabled,bool,true,-,charging/matrixMessagesEnabled,enable message injection
messageInterval,int,10,(setter-clamped),charging/matrixMessageInterval,seconds between msgs
messageRandom,bool,true,-,charging/matrixMessageRandom,random vs sequential pick
messageDirection,QString,"horizontal-lr",enum (horizontal-lr/rl/vertical-tb/bt/stream),charging/matrixMessageDirection,msg orientation
messageFlash,bool,true,-,charging/matrixMessageFlash,flash effect on msg
messagePulse,bool,true,-,charging/matrixMessagePulse,pulse effect on msg
subliminal,bool,false,-,charging/matrixSubliminal,subliminal injection master
subliminalInterval,int,5,(setter-clamped),charging/matrixSubliminalInterval,seconds between subliminals
subliminalDuration,int,8,(setter-clamped),charging/matrixSubliminalDuration,frames per subliminal
subliminalStream,bool,true,-,charging/matrixSubliminalStream,inject into stream cells
subliminalOverlay,bool,true,-,charging/matrixSubliminalOverlay,inject as overlay
subliminalFlash,bool,false,-,charging/matrixSubliminalFlash,flash subliminal cells
tapEnabled,bool,true,-,charging/matrixTapEnabled,master tap toggle
tapBurst,bool,true,-,charging/matrixTapBurst,burst on tap
tapBurstCount,int,25,10..50,charging/matrixTapBurstCount,burst trail count
tapBurstLength,int,6,2..15,charging/matrixTapBurstLength,burst trail length
tapFlash,bool,true,-,charging/matrixTapFlash,flash on tap
tapScramble,bool,true,-,charging/matrixTapScramble,scramble on tap
tapSpawn,bool,true,-,charging/matrixTapSpawn,spawn on tap
tapSpawnCount,int,6,2..12,charging/matrixTapSpawnCount,spawn count
tapSpawnLength,int,10,3..20,charging/matrixTapSpawnLength,spawn trail length
tapMessage,bool,true,-,charging/matrixTapMessage,message on tap
tapSquareBurst,bool,true,-,charging/matrixTapSquareBurst,square burst on tap
tapSquareBurstSize,int,5,2..10,charging/matrixTapSquareBurstSize,square burst size
tapRipple,bool,true,-,charging/matrixTapRipple,ripple on tap
tapWipe,bool,false,-,charging/matrixTapWipe,wipe on tap
tapRandomize,bool,false,-,charging/matrixTapRandomize,randomize tap effect
tapRandomizeChance,int,50,0..100,charging/matrixTapRandomizeChance,randomize probability
dpadEnabled,bool,true,-,charging/matrixDpadEnabled,DPAD interaction
dpadPersist,bool,true,-,charging/matrixDpadPersist,persist last DPAD direction
dpadTouchbarSpeed,bool,true,-,charging/matrixDpadTouchbarSpeed,touchbar speed gesture
tapDirection,bool,false,-,charging/matrixTapDirection,tap-direction enable
tapSwipeSpeed,bool,true,-,charging/matrixTapSwipeSpeed,swipe-speed enable
lastDirection,QString,"",enum or empty,charging/matrixLastDirection,DPAD persistence
depthEnabled,bool,false,-,charging/matrixDepthEnabled,per-vertex depth tinting
depthIntensity,int,50,10..100,charging/matrixDepthIntensity,depth tint intensity
depthOverlay,bool,false,-,charging/matrixDepthOverlay,depth as overlay
layersEnabled,bool,false,-,charging/matrixLayersEnabled,multi-grid 3-plane mode
```

**~80 properties.** Numeric ranges in Q_PROPERTY-macro form are NOT in the macro itself — they live in (a) per-property setter `qBound(...)` calls in the `RainSimulation`/`GlitchEngine`/`MessageEngine` classes, and (b) QML slider `from:`/`to:`/`stepSize:` declarations in the settings pages. For the Kodi `settings.xml` mirror, harvest from the QML pages (where the user-facing UI bounds actually live) cross-checked against the C++ setters.

## Section 3 — Build-file footprint

Six build files reference matrixrain files today; **all 6 must be updated when carving:**

1. **`remote-ui.pro`** — lines 154-166 (HEADERS), 230-241 (SOURCES). 11 headers + 11 sources for matrixrain. Also line 151 (`src/ui/simcontext.h`) is a shared header that lives outside `matrixrain/` but is consumed by glitch/message engines.
2. **`test/matrixrain/matrixrain_test.pro`** — lines 14-26 (SOURCES) + 28-40 (HEADERS). Mirrors `remote-ui.pro` with relative paths.
3. **`test/matrixrain/CMakeLists.txt`** — lines 26-37. Same source list, CMake form.
4. **`test/integration/matrixrain_integration_test.pro`** — lines 16-27 (SOURCES) + 29-40 (HEADERS).
5. **`.github/workflows/tidy.yml`** — lines 127-138. clang-tidy file list, all .cpp paths.
6. **`resources/qrc/main.qrc`** — line 39 (`MatrixTheme.qml`). Only the QML wrapper; no engine .cpp/.h referenced.

`test/qml/matrixrain_qml_test.pro` references `main.qrc` (line 24) but does NOT directly list any matrixrain sources — it uses the binary's compiled type registration.

## Section 4 — Test-fixture coverage

**Coverage today** (`test/matrixrain/test_matrixrain.cpp`, ~2,180 LOC, ~60 test methods): trail bounds in 8 directions, brightness map / fade-rate math, distribution params, property triggers, vertex cap (16383 quad limit), timer interval mapping, direction switching, off-screen detection, glitch+chaos+scatter event chains, message injection + decay + direction validation, subliminal stream/overlay candidate selection + lookup + decay, gravity mode/threshold/auto-rotate/lerp, interactive input dispatch (DPAD direction, chaos, slow-hold, diagonal), tap randomize statistical distribution, R-flag parsing, `updatePolish_buildsAtlas` / `updatePolish_skipsZeroGeometry`, `countVisibleQuads` overlay UV bounds.

**Gaps:** no QSG render output verification (test never reaches `updatePaintNode` — it can't, no GL context). No integration tests for color-layer depth tinting math. No coverage of the layered-pipeline render path (only single-layer).

**Tests that will need refactor/relocation during carve-out:**
- `updatePolish_*` (lines 1891-1922) — call `MatrixRainItem::updatePolish()` (protected override). Refactor to test engine's atlas-build entry point directly.
- `countVisibleQuads` tests (lines 2048, 2150, 2157-2169) — already extractable; rewrite to call `SingleLayerRenderer` directly.
- `m_running = true` bypasses (5 occurrences) — touch private state via `friend class MatrixRainTest`. Engine carve-out replaces this with public `setRunning()` so friend access is no longer needed.
- All tests use `friend class MatrixRainTest` to reach `m_atlas`, `m_sim` directly. Post-carve-out the engine exposes these as public members or via accessors.

**Headless capability:** `QGuiApplication app(argc, argv)` at line 2175. Runs without a display via `QT_QPA_PLATFORM=offscreen` (Qt 5.15 standard). Post-carve-out, `matrixrain_core/` tests can be a pure-C++ binary with GoogleTest — no Qt at all.

## Section 5 — Atlas pre-bake feasibility

- **No save-to-disk path exists today.** Caching today is in-memory only — `s_singleCacheKey`/`s_singleCacheAtlas` (file-static `GlyphAtlas` copy by value, since `QImage` is COW) and `s_cacheImage`/`s_cacheAtlases` in `LayerPipeline::build`.
- **PNG via stb_image_write is the right choice for a CLI bake tool.** Atlas pixel format is `Format_ARGB32_Premultiplied`. UV/metric data needs sidecar JSON or packed binary header.
- **Atlas is direction-independent.** Direction/gravity/auto-rotate is per-stream `dxF`/`dyF` and per-vertex math at render time — atlas itself is a static 2D texture. **One canonical atlas per (font, charset, fontSize, color, colorMode, fadeRate, depthEnabled, depthIntensity) combo is enough.** That's the cache key today (see `AtlasBuilder::cacheKey`, atlasbuilder.cpp:13-22) — 7 inputs, no rotation. `remapUVs` is for layer compositing only, not direction.
- **Atlas content depends only on font + charset + colorMode + fadeRate + depthIntensity + fontSize.** Glow strength, glitch settings, layer-enable, and runtime properties do NOT affect atlas pixels — they're consumed at render time. So pre-baking is feasible as a build-time step. ~810 atlas variants worst case combinatorially. Realistically users pick ~5-10 combos in practice; rasterize-on-first-use (the current behavior) and cache to `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/` would cover real usage at zero pre-bake cost.

## Section 6 — Risks/surprises

1. **`glyphatlas.cpp` is the carve-out hotspot.** 341 LOC of `QPainter::drawText` + `QFontDatabase::addApplicationFont` + `QFontMetrics`. Replacing with FreeType is the single largest engineering item, easily 60-70% of total carve effort. The CJK font is loaded via `QFontDatabase::addApplicationFont` from `:/fonts/NotoSansMonoCJKjp.otf` (`qrc` path) — needs a filesystem path on Kodi.
2. **`bindToScreensaverConfig` orchestrator on `MatrixRainItem`.** Calls 8 `BindingHelper::bindX` statics inside a `QSignalBlocker` scope, manages `m_batchingUpdates`, then triggers `polish()` + `update()`. **The batching contract spans MatrixRainItem private state + Qt signal blocker + Q_PROPERTY notification.** Carve-out: engine exposes a `beginBatch()`/`endBatch()` pair; platform glue calls `engine.setX(...)` between them; `endBatch()` triggers atlas rebuild + repaint.
3. **`InputHandler` is heavily friend-coupled** to MatrixRainItem private state. Reaches into `m_sim`, `m_layerPipeline`, `m_gravity`, `m_atlas`, `m_running`, `m_interactiveOverride`, `m_autoRotateWasActive`, `m_slowOverride`, plus calls private timer helpers. The `friend class InputHandler` declaration on MatrixRainItem (matrixrain.h:598) makes this work today. **Post-carve-out the engine needs a clean input-action API** so InputHandler doesn't need friend access.
4. **`QString::toUtf8()` SHA-1 hash key (atlasbuilder.cpp:13-22).** Cache key uses `QByteArray` chained `addData`. Direct `std::string` hash needs to produce **byte-identical** output to keep on-disk caches valid across Qt and non-Qt builds. Plan: define the hash composition explicitly (e.g. `"<colorhex>|<colormode>|<fontSize>|..."` UTF-8 bytes through FNV-1a 64-bit hash) so both backends agree.
5. **`qreal` is `double` on UCR3** (Qt5 default). `RainSimulation::speed/density` are `qreal`. The engine math uses `static_cast<float>(qreal)` in places (rainsimulation.h:234) — there's a quiet narrowing happening today. Post-carve `qreal`→`float` is the right call (60 Hz animation doesn't need double precision), but the public engine API needs to choose `float` or `double` consistently and audit narrowing sites.
6. **`QImage::Format_ARGB32_Premultiplied` is the GPU upload format** (glyphatlas.cpp:180, layerpipeline.cpp:127, 134). UCR3's `QSGTexture` accepts this directly; Kodi's addon GL upload will need raw `(width, height, 4-byte ARGB premultiplied bytes)` and `glTexImage2D(GL_RGBA, ...)`. Alpha-premultiplied is the right choice for both — but premul math has to be applied correctly when the renderer is recreated outside Qt's `QPainter::CompositionMode_SourceOver` path.
7. **`MatrixTheme.qml` not in the audit set** but is the QML consumer of `MatrixRainItem`. Calls `Q_INVOKABLE interactiveInput`, `enterPressed`, `enterReleased`, `resetEnterState`, `resetAfterScreenOff`, `pauseTicks`, `resumeTicks`, plus reads ~80 Q_PROPERTYs. **The QML contract is the de-facto "frontend API" of the engine.** Carve-out should preserve this exact surface as the engine's public C++ API, then layer the Qt wrapper on top with thin Q_INVOKABLE/Q_PROPERTY bindings that just forward to the engine.
8. **`InputHandler` is the only QObject in the matrixrain/ subdirectory** (`bindinghelper.h` is intentionally non-QObject; `atlasbuilder.h`/`layerpipeline.h`/`singlelayerrenderer.h` already pure C++). One clean QObject seam to deal with.
9. **No `Q_DECLARE_METATYPE` / `Q_ENUM` / `Q_GADGET` in any pure-engine file.** `qRegisterMetaType` not used anywhere in engine code. Clean from that angle.
10. **`QMap<QString, ...>` lookups in hot paths.** `s_colorPresets` (glyphatlas.cpp:40), `s_dirTable` (rainsimulation.cpp:37). These run once at config sync, not per-frame. `std::unordered_map` swap is mechanical; perf neutral.

---

# Appendix C — Reference: source repo + relevant memory

## Source repo

- **Location:** `C:\Users\mique\_Claude Projects\UC-Remote-UI` (Windows dev box, `mmadalone/Madalones-Defolded-Circle-3` on GitHub)
- **Branch:** `main`
- **Latest release at plan time:** v1.4.43
- **Upstream:** `unfoldedcircle/remote-ui` at v0.72.0 (already merged in v1.4.0)
- **Git remotes:** `origin` (mmadalone fork) + `upstream` (UC official)

## Build commands reference

Kodi addon on-device build (on madteevee, after Phase 2 + 3 land):
```bash
sudo apt install kodi-addon-dev libgl1-mesa-dev libegl1-mesa-dev \
                 libfreetype-dev libgles2-mesa-dev cmake ninja-build pkg-config
cd ~/_Claude_projects/matrix_screensaver/kodi-addons/screensaver.matrixrain
cmake -B build -G Ninja -DAPP_RENDER_SYSTEM=gles
cmake --build build
```

Standalone matrixrain_core verification (Phase 1 — already passing):
```bash
cd ~/_Claude_projects/matrix_screensaver/matrixrain_core
cmake -B build -G Ninja -Dmatrixrain_core_BUILD_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_GTest=ON
cmake --build build
./build/test/matrixrain_core_smoke
```

## Resume context summary

If resuming cold, the most important state to load:
1. **Project scope is Kodi-only** — see the marker at the top of PLAN.md. UCR3 is reference impl; its source tree never changes.
2. **The architectural decisions in §0** — three-addon split on the Kodi side (binary screensaver + xbmc.service for keymap install/JSON-RPC bridge + xbmc.python.script for menu launch); `JSONRPC.NotifyAll` for Vol/Mute/Chan runtime input (~20–50 ms); `@ADDON_DEPENDS@` ABI template.
3. **The Kodi 21 input whitelist** (Vol+/-, Mute, RunScript/RunAddon, NotifyAll, System.Exec, power) — drives input-handling. Anything else dismisses the screensaver.
4. **§17 best-practices review log** — single source for "why the plan looks the way it does" (3 corrections folded in: keymap install, RunScript latency, OnSettingChanged threading; 8 community gotchas; 9 risks).
5. **FreeType replaces QPainter** for atlas rendering in core. CJK sub-gate against UCR3 reference render is the riskiest sub-area (§11 Phase 2).
6. **We are working ON madteevee** — kernel `6.12.75+rpt-rpi-2712`, aarch64, Debian trixie. Kodi 21.3 already running. `kodi-addon-dev` apt package needed at Phase 3 kickoff.
7. **Phase 1 status (2026-05-10):** `matrixrain_core/` Qt-free static lib builds + smoke passes. Next is Phase 2 (FreeType GlyphAtlas + AtlasBuilder + LayerPipeline ports).

---

# Appendix D — Q_PROPERTY + Q_INVOKABLE enumeration (per user choice 2026-05-10)

The QML-facing surface of `MatrixRainItem` (in `src/ui/matrixrain.h`). Carve-out preserves all of these verbatim — see §13 for the breaking-changes ledger (none for end users / QML consumers; only internal `friend class` access changes).

### Q_PROPERTY count: 73 (`grep -c Q_PROPERTY src/ui/matrixrain.h` on commit at audit time)

Grouped by source-file region (line numbers in `src/ui/matrixrain.h`):

| Group | Source lines | Count | Properties (RW unless noted) |
|---|---|---|---|
| Palette + glyph | 33–37 | 5 | `color`, `colorMode`, `fontSize`, `charset`, `fadeRate` |
| Motion + visual | 42–50 | 9 | `speed`, `density`, `trailLength`, `glow`, `glowFade`, `depthGlow`, `depthGlowMin`, `direction`, `invertTrail` |
| Gravity / auto-rotate | 55–58 | 4 | `gravityMode`, `gravityAvailable` (CONSTANT), `autoRotateSpeed`, `autoRotateBend` |
| Glitch core | 63–74 | 12 | `glitch`, `glitchRate`, `glitchFlash`, `glitchStutter`, `glitchReverse`, `glitchDirection`, `glitchDirRate`, `glitchDirMask`, `glitchDirFade`, `glitchDirSpeed`, `glitchDirLength`, `glitchRandomColor` |
| Glitch chaos | 79–91 | 13 | `glitchChaos`, `glitchChaosFrequency`, `glitchChaosIntensity`, `glitchChaosSurge`, `glitchChaosScramble`, `glitchChaosFreeze`, `glitchChaosSquareBurst`, `glitchChaosSquareBurstSize`, `glitchChaosRipple`, `glitchChaosWipe`, `glitchChaosScatter`, `glitchChaosScatterRate`, `glitchChaosScatterLength` |
| Tap effects | 96–100 | 5 | `tapBurstCount`, `tapBurstLength`, `tapSpawnCount`, `tapSpawnLength`, `tapSquareBurstSize` |
| Messages + subliminal | 105–117 | 13 | `messagesEnabled`, `messages`, `messageInterval`, `messageRandom`, `messageDirection`, `messageFlash`, `messagePulse`, `subliminal`, `subliminalInterval`, `subliminalDuration`, `subliminalStream`, `subliminalOverlay`, `subliminalFlash` |
| Depth | 122–124 | 3 | `depthEnabled`, `depthIntensity`, `depthOverlay` |
| Multi-layer | 129 | 1 | `layersEnabled` |
| Lifecycle | 134–135 | 2 | `running`, `displayOff` |
| Debug overlay | 139 | 1 | `lastBuildSummary` (READ-only, NOTIFY) |
| Drain mode (private suite) | 150–152 | 3 | `spawnSuppress`, `drainSpeedMultiplier`, `drainMode` |
| **Subtotal** | | **71** | |
| Tap-burst extras (in source but counted separately for Appendix B Section 2 cross-ref) | scattered | 2 | (audit's CSV at Appendix B §2 has 80 settings vs this header's 73 Q_PROPERTYs — the delta is ~7 settings exposed via QML signal+ScreensaverConfig only, not as Q_PROPERTYs on `MatrixRainItem`. Verify per-property in Phase 1.) | |

**Carve-out preservation rule:** every property in this list MUST exist on the post-carve `MatrixRainItem` Qt wrapper with identical name + type + READ/WRITE/NOTIFY signature, forwarding to the engine via the engine's public API. The `bindings.cpp` generator (§15 risk #2 mitigation) reads from this list as its source-of-truth.

### Q_INVOKABLE methods: 7 (`src/ui/matrixrain.h:262-265, 372, 377-378`)

| Method | Source line | Notes |
|---|---|---|
| `interactiveInput(const QString &action)` | 262 | The runtime input dispatcher. Forwards to `InputHandler`. Post-carve: forwards to `engine.handleInput(InputAction::FromString(action))`. |
| `enterPressed()` | 263 | Forwards to InputHandler enter-state machine. |
| `enterReleased()` | 264 | Pair with enterPressed. |
| `resetEnterState()` | 265 | Used by QML to clear stale state on screensaver re-entry. |
| `resetAfterScreenOff()` | 372 | Called when display wakes; resyncs sim state. |
| `pauseTicks()` | 377 | QML-callable timer pause (used during transitions). |
| `resumeTicks()` | 378 | Timer resume. |

All 7 must be preserved on the post-carve wrapper (or have an equivalently-named forwarder added if InputHandler ownership changes).

---

# Appendix E — Phase 1 execution log (2026-05-10)

Phase 1 (§14 P1) executed on madteevee in a single session. The carve-out is purely additive — UCR3's existing source tree is untouched.

## Phase 1 result

`matrix_screensaver/matrixrain_core/` is a fresh, Qt-free C++17 static library that builds standalone on madteevee with cmake/ninja and GCC 14.2. Static archive: ~1 MB, 8 translation units, no `Q*` symbols, no Qt include paths in compile commands. `nm -C build/libmatrixrain_core.a` shows every export under `matrixrain::` namespace. Smoke binary `build/test/matrixrain_core_smoke` runs 100 sim ticks + tap effects + gravity transitions + message injection + a render pass and exits 0. (Initially created at `UC-Remote-UI/matrixrain_core/` during Phase 1; relocated to project root 2026-05-10 — peer of `UC-Remote-UI/`.)

### Files added

```
matrixrain_core/
  CMakeLists.txt                       # C++17, -Wall -Wextra -Wpedantic, no Qt
  include/matrixrain/
    Charsets.h                         # std::u32string charset tables + utf8/u32 helpers
    GlitchEngine.h
    GravityDirection.h                 # no QObject, callback-based active flag
    IConfigSource.h                    # ~80 typed getters mirroring Q_PROPERTY surface
    MessageEngine.h
    RainSimulation.h
    SimContext.h
    SingleLayerRenderer.h
    Types.h                            # Color, UVRect, Image, AtlasView, resolveColor
    Vertex.h                           # MatrixRainVertex, packColor, depthPriority,
                                       #   depthColor decl, emitQuad, MAX_EMIT_VERTICES
  src/
    Charsets.cpp                       # CHARS_KATAKANA / ASCII / BINARY / DIGITS / MESSAGE
    GlitchEngine.cpp
    GravityDirection.cpp
    MessageEngine.cpp
    Palette.cpp                        # resolveColor + 6-preset table
    RainSimulation.cpp
    SingleLayerRenderer.cpp
    Vertex.cpp                         # depthColor body
  test/
    CMakeLists.txt
    smoke_main.cpp                     # standalone runner, no GTest dep
```

### Drift from §3 Phase-1 spec (intentional — additive only)

1. **`AtlasView` POD introduced in `Types.h`.** `§3 Phase 1` says the engines move with their `const GlyphAtlas &` parameters intact. In practice that pulls `glyphatlas.h` (Qt-bound: `QColor`, `QImage`, `QFont…`) into every engine .cpp — which kills the standalone-build verification on madteevee (no Qt5 dev headers installed). `AtlasView` is a read-only POD struct with the 12 small ints + 2 const-pointer arrays the engines actually read from `GlyphAtlas`; the wrapper layer constructs one per build/upload from the live `GlyphAtlas`. Phase 2 (FreeType `GlyphAtlas` rewrite) will produce `AtlasView` directly from its new pure-C++ implementation, so the contract carries forward unchanged.
2. **`Vertex.h` lifted from `layerpipeline.h`.** `MatrixRainVertex` + `packColor` + `emitQuad` + `depthPriority` + `depthColor` were previously inline in `layerpipeline.h` — Phase 2's territory. Single-layer renderer needs them in Phase 1, so the POD vertex format + helpers were extracted into a dedicated core header now. Phase 2's `LayerPipeline` port `#include`s this same header.
3. **`Charsets.h` + `Palette.cpp` introduced.** `MessageEngine` and `SingleLayerRenderer` reference `GlyphAtlas::charsetString(name)` and `GlyphAtlas::resolveColor(mode, fallback)` — both static lookups (no rendering capability). Ported them to core verbatim as `matrixrain::charsetString(string_view) → const std::u32string&` and `matrixrain::resolveColor(string_view, Color) → Color`, with the same six color presets and four charset tables. Phase 2's `GlyphAtlas` rewrite delegates to these helpers instead of redefining them.
4. **Strings: `std::u32string` for content, `std::string` for names.** Engine code-point indexing (e.g. `currentChars.indexOf(ch)` in `injectMessage`) requires per-code-point granularity. UTF-8 byte iteration would break for katakana (3 bytes/code point). The engine now uses `std::u32string` for messages + charset glyph lists; setting names (`"horizontal-lr"`, `"green"`, `"down"`) stay as `std::string` since they're ASCII-only. `Charsets.cpp` includes `utf8ToU32` / `u32ToUtf8` / `splitCsvU32` helpers for the wrapper seam. `qreal` (double) → `float` per §3 Phase-1 spec; `QString` setters now take `string_view` or `const std::u32string&` as appropriate.
5. **`GravityDirection` keeps `start/stop/isAutoRotating` API but drops QObject/QTimer.** Used `setOnActiveChanged(std::function<void(bool)>)` callback so the wrapper layer (which still owns timers) can drive a `QTimer` in lockstep with the flag toggle without the engine knowing about Qt. `tick()` is no-args — caller drives at the legacy 50 ms cadence preserved as `AUTO_ROTATE_MS`.

### Build / verification on madteevee

```bash
cd ~/_Claude_projects/matrix_screensaver/matrixrain_core
cmake -B build -G Ninja -Dmatrixrain_core_BUILD_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_GTest=ON
cmake --build build           # 8 .cpp + 1 smoke binary, ~5 s on RPi5
./build/test/matrixrain_core_smoke
# → matrixrain_core smoke: 100 ticks, ~60–120 quads emitted (varies — see latent non-determinism note), 42 active streams
# → matrixrain_core smoke: PASS
```

`grep -rn "QString\|QVector\|QMap\|QColor\|QObject\|Q_PROPERTY\|Q_OBJECT\|QtMath\|qreal\|QImage\|QRectF" matrixrain_core/{include,src}/` returns ONLY hits in comments (lines that explicitly note "replaces Qt type X"). Zero Qt symbols in code.

## Next-session direction

The work that matters now lives in §14 Phase 2 → Phase 3 → Phase 4. To kick off Phase 2 cleanly:

1. **Phase 2 dep:** `sudo apt install libfreetype-dev` on madteevee. (cmake/ninja-build/pkg-config already present from Phase 1; FreeType is the only new dep Phase 2 introduces. Phase 3's Kodi-SDK + GL/GLES deps are deferred — `kodi-addon-dev` is **NOT** in the Debian trixie repo, see §10 for the `~/xbmc` workaround when Phase 3 starts.)
2. Verify: `pkg-config --modversion freetype2` returns a version (Debian trixie ships `26.2.20`, equivalent to FreeType 2.13.3 — fine). UCR3 reference files exist at `UC-Remote-UI/src/ui/glyphatlas.{h,cpp}`, `UC-Remote-UI/src/ui/matrixrain/atlasbuilder.{h,cpp}`, `UC-Remote-UI/src/ui/matrixrain/layerpipeline.{h,cpp}`.
3. **Phase 2 work is in `matrix_screensaver/matrixrain_core/`** (peer of `UC-Remote-UI/`):
   - Port `UC-Remote-UI/src/ui/glyphatlas.cpp` → `matrixrain_core/src/GlyphAtlas.cpp` with FreeType replacing QFont/QPainter/QFontDatabase. Public API hands out `matrixrain::Image` (CPU pixels) + populates the `matrixrain::AtlasView` fields directly from internal `std::vector<UVRect>` + `std::vector<int>` brightness map (no QVector intermediary).
   - Port `UC-Remote-UI/src/ui/matrixrain/atlasbuilder.cpp` → `matrixrain_core/src/AtlasBuilder.cpp` using FNV-1a 64-bit hash (single-header MIT) instead of QCryptographicHash. Cache-key composer is the single source of truth for the canonical 7-input string.
   - Port `UC-Remote-UI/src/ui/matrixrain/layerpipeline.cpp` → `matrixrain_core/src/LayerPipeline.cpp` using std containers + AtlasView. The legacy `BuildTimings` struct uses `qint64`; swap to `int64_t`.
   - Reference UCR3 source for the original algorithm — DON'T modify those files; they keep building UCR3.
   - **Gate is visual sanity** per §14 P2 row: standalone harness exercises GlyphAtlas at `fontSize=16` with `charset=katakana`, dump atlas to PNG, eyeball glyph quality. Pass = "katakana looks like katakana, brightness ramp is smooth." Strict pixel-parity vs UCR3 was dropped as gold-plating (see §9 + §15 risk #1) — sub-pixel divergence is invisible at TV-viewing distance.
4. **Phase 3 then writes `kodi-addons/screensaver.matrixrain/`** per §6 wrapping the now-complete core. Build with `cmake -B build -G Ninja -DAPP_RENDER_SYSTEM=gles && cmake --build build` per §10.
5. **Phase 4 adds `service.matrixrain`** (Python `xbmc.service`) per §7b and `script.matrixrain.launch` per §7.

UAT on madteevee = pick "Matrix Rain" in Kodi screensaver picker (Settings → Interface → Screensaver → Mode), idle 1 min (Wait time), screensaver fires, Vol+/- adjusts density live (after enabling `kodiVolDensity` in addon settings), Mute toggles chaos, Chan+/- adjusts speed, any other key dismisses.

End of plan.

---

# Appendix F — Phase 3 execution log (2026-05-10)

Two passes shipped same day. Pass 1 ("v1.0.0 initial") → user feedback: 7 broken behaviours. Pass 2 ("v1.0.0 fix-up") → user feedback: "pretty much the same as before". Session closed without a passing visual gate.

## What is on disk and confirmed-working

```
matrix_screensaver/
  kodi-addons/
    screensaver.matrixrain/                  # binary addon
      addon.xml.in                           # @PROJECT_VERSION@ + @SCREENSAVER_INSTANCE_VERSION@ subst
      CMakeLists.txt                         # find_package(Freetype REQUIRED), add_subdirectory matrixrain_core
      src/main.cpp                           # CMatrixRainScreensaver — Start/Render/Stop/SetSetting
      src/KodiConfigSource.{h,cpp}           # IConfigSource backed by kodi::addon::GetSettingX
      resources/
        settings.xml                         # 67 settings (tap removed pass 2) + 3 kodi-input toggles
        language/resource.language.en_gb/strings.po   # ~115 entries
        fonts/{NotoSansMonoCJKjp.otf, BrailleFont.ttf}    # copied from UC-Remote-UI
        icon.png  fanart.jpg                 # PIL-generated placeholders
    service.matrixrain/                      # Python xbmc.service (P3 keymap-install role only)
      addon.xml  resources/lib/service.py
      resources/keymaps/99-screensaver.matrixrain.xml   # Vol/Mute/Chan → NotifyAll bridge keys (P4 listener)
      resources/icon.png
  scripts/deploy-kodi.sh                     # rsync to ~/.kodi/addons/, optional kodi-send (not installed)

~/xbmc/kodi-build/lib/kodi/KodiConfig.cmake  # hand-authored substitution per PLAN §10 path (b)
                                             # Substituted values for Kodi 21.3.0 / aarch64 / linux / gles
```

Confirmed working at log/build level:
- `kodi.binary.instance.screensaver` ABI version 2.2.0 matches our `<requires>`.
- `cmake --build` is green; `screensaver.matrixrain.so.1.0.0` ~966 KB, `ldd` resolves cleanly.
- `CAddonMgr::FindAddons: screensaver.matrixrain v1.0.0 installed` appears in `~/.kodi/temp/kodi.log` after `sudo systemctl restart kodi`.
- Same for `service.matrixrain v1.0.0`. Service reads `99-screensaver.matrixrain.xml` from `special://profile/keymaps/`.
- Atlas cache at `~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/` populates after first run.
- User-level settings persist in `~/.kodi/userdata/addon_data/screensaver.matrixrain/settings.xml`.
- The screensaver renders SOMETHING when triggered — the addon loads, GL context works, atlas uploads, streams emit quads.

## What still fails (post pass 2)

User-reported as of 2026-05-10 EOS:
1. **Rainbow / Neon colour modes don't work.** User had `colorMode=neon` saved; output is not visibly multi-hued.
2. **Gravity doesn't auto-rotate.** Even though pass 2 added `matrixrain::GravityDirection` ticking + `setGravityDirection(dxF, dyF)` push + lerp/speed mappings.
3. **"Glitches enable but rain stops."** When `glitch=true`, the streaming rain becomes invisible / static. Glitch effects themselves are visible.
4. **Depth doesn't show 3D parallax.**
5. **Layers don't show 3 depth planes.** Even though pass 2 instantiated `matrixrain::LayerPipeline` and gated render path on `layersEnabled`.
6. **Messages don't appear.** Default `messageInterval` lowered to 10 s in pass 2 (was 60). User has saved settings — own value may still be active.
7. **Chaos doesn't trigger.**
8. (Phase 4 territory, not blocking) **Vol/Mute/Chan input bridge** never tested — `service.matrixrain` ships only the keymap-install role; the `xbmc.Monitor.onNotification` bridge is P4.

## What was tried this session and the deltas

Pass 1 (initial) — see git history of this commit if any. Key code snapshots:
- `src/main.cpp` had `m_sim`, `m_atlas`, `m_renderer`. **No `LayerPipeline`, no `GravityDirection`** instances at all. `applyConfigToEngine` called sim setters but never plumbed `autoRotateSpeed` / `autoRotateBend` formulas. `baseVertex = packColor(resolveColor(mode, color))` always (wrong: should be `0xFFFFFFFF` when depth-off).
- Pass 1 settings.xml included a Tap-effects category — invalid for Kodi (no touch input on a TV remote).

Pass 2 (fix-up) deltas in the same files:
- Removed Tap settings group from `resources/settings.xml` + matching strings.po entries (`30260`–`30265`). Engine code keeps `setTapBurstX` setters, called with default values (PLAN §13 dead-weight rule).
- Added `matrixrain::GravityDirection m_gravity` + `matrixrain::LayerPipeline m_layerPipeline` members.
- New static mappers `autoRotateSpeedRadPerTick(int)` / `autoRotateBendLerp(int)` with the UCR3 `matrixrain.cpp:603-613` formulas.
- New `m_layersToggleDirty` atomic + `m_lastLayersEnabled` bool to detect runtime layers-toggle and rebuild the right pipeline.
- New `Render()` branch: gravity tick → if layers enabled, `syncLayerConfig + advanceTick`, `m_layerPipeline.countVisibleQuads + renderAll`; else single-layer path.
- New `rebuildAtlas()` branch: when layers enabled, calls `m_layerPipeline.build(inputs, timings, cacheDir)` + uploads `combinedAtlasImage()`. Also keeps single-layer `m_atlas` in sync (UCR3 does this — primary sim's `AtlasView` is the char-grid + brightness-map source).
- `baseVertex = depthEnabled ? packColor(...) : 0xFFFFFFFFu;` per UCR3 `matrixrain.cpp:415-417`.
- Diagnostic logging: `kodi::Log(ADDON_LOG_DEBUG, "matrixrain: SetSetting %s -> dirty", name)` + atlas build metrics.
- Lowered `messageInterval` default 60 → 10 s.
- Atlas cache cleared via `rm ~/.kodi/userdata/addon_data/screensaver.matrixrain/atlas_cache/*.atlas`.
- `sudo systemctl restart kodi` between passes; FindAddons confirmed v1.0.0 each time.

User verdict after pass 2: **"pretty much the same as before"** — fixes did not move the needle on the open-bug list.

## Hypotheses for next session (NOT validated, attack in this order)

The fact that pass 2's wrapper-orchestration fixes had near-zero observable effect on items 2/4/5/6/7 strongly suggests one of these root causes:

1. **`SetSetting` is not firing on runtime changes.** If Kodi only delivers `SetSetting` on initial load (or only when the screensaver is restarted via Stop/Start), the dirty flag never sets and `applyConfigToEngine` is never re-invoked from `Render`. `Start()` already pulls `m_config->refreshFromKodi()` once, so initial values DO reach the engine — but mid-session toggles may not. **Verify first** by adding the diagnostic logging that's already in place and tailing `grep "matrixrain: SetSetting"` while the user toggles a setting from Kodi's screensaver-running settings dialog. If those log lines never appear, every "doesn't work mid-session" bug collapses into this single root cause and fix path.
   - Possible mitigation: poll `KodiConfigSource::refreshFromKodi()` from a frame timer (e.g., every 60 frames ≈ 1 s) so runtime changes propagate even without `SetSetting` callbacks. This is a hack but works around the limitation.
   - Better: investigate if Kodi's binary screensaver lifecycle requires Stop/Start for setting changes. Some screensaver SDK implementations work that way.

2. **The screensaver settings dialog is shown ONLY when the screensaver is NOT running.** If you have to dismiss the screensaver to get to the addon settings page in Kodi UI, then on next screensaver invocation `Start()` runs and pulls fresh values. In that flow `SetSetting` is essentially unused — `refreshFromKodi()` in `Start()` is enough. Then the bugs reduce to: are `applyConfigToEngine()` calls in `Start()` fully wiring the engine? And are atlas variants generated correctly? Verify by reading the `matrixrain: atlas built (mode=... variants=N)` log line — N should be 12 for rainbow, 24 for neon/rainbow_gradient, 1 for mono.

3. **`LayerPipeline.build` may have a Phase 2 latent bug** that wasn't caught by the Phase 2 visual gate (the gate only tested single-layer atlas dump). The combined image upload path in `rebuildAtlas` may not be feeding correct UV remapping. Test: with `layersEnabled=on` enable a verbose log + dump `m_layerPipeline.combinedAtlasImage()` to PPM at `Start()` for comparison against single-layer atlas.

4. **Cross-thread settings race despite the mutex.** The `applyConfigToEngine` order matters: `setGravityMode(true)` BEFORE `setGravityLerpRate(...)` is fine. But `setMessages(u32)` calls before `setMessagesEnabled(true)` parses the CSV list while messages are gated off — should still work because the parse populates `m_messageList`. Less likely than (1)/(2).

5. **Specifically for "glitches kill rain":** `m_glitchReverse=true` (which the user has saved) flips brightness via `bright - brightnessLevels/2 - rng%3` clamped to 0 (`GlitchEngine.cpp:241`). At low fadeRate (user has 60), brightness levels 0 are the BRIGHTEST in the ramp (counterintuitively). So the glitch trail makes cells brighter, not dimmer. But rain is reportedly INVISIBLE. Possibility: `glitchRandomColor=true` + low colorVariants (mono mode = 1 variant → `cv = min(s.colorVariant, max(0, atlas.colorVariants - 1)) = 0`) collapses every stream to the same single variant 0 — but that should still be visible. Need a runtime peek at `m_charGrid` to see if it's full of `-1`s when this bug fires.

## Quick-resume commands for next session

```bash
cd /home/madalone/_Claude_projects/matrix_screensaver
# Code lives at:
#   kodi-addons/screensaver.matrixrain/src/main.cpp           # the wrapper
#   kodi-addons/screensaver.matrixrain/src/KodiConfigSource.* # settings → IConfigSource
#   matrixrain_core/                                          # engine (don't touch unless the engine itself is the bug)

# Iterate:
cmake --build kodi-addons/screensaver.matrixrain/build
scripts/deploy-kodi.sh
sudo systemctl restart kodi
sleep 12 && systemctl is-active kodi
tail -f ~/.kodi/temp/kodi.log | grep -E "matrixrain:|matrixrain "

# Reference impl (DO NOT MODIFY — it's the UCR3 firmware tree):
#   UC-Remote-UI/src/ui/matrixrain.cpp     # the Qt+QML wrapper that this addon mirrors
#   UC-Remote-UI/src/ui/matrixrain/layerpipeline.cpp
#   UC-Remote-UI/src/ui/matrixrain/bindinghelper.cpp   # ScreensaverConfig binding pattern
```

Saved user settings to be aware of (`~/.kodi/userdata/addon_data/screensaver.matrixrain/settings.xml`):
`colorMode=neon`, `fadeRate=60`, `glitch=true`, `glitchReverse=true`, `glitchRandomColor=true`, `glitchDirection=true`. Everything else default.

End of Appendix F.

---

# Appendix G — Phase 3 closeout session (2026-05-23)

13-day gap after Appendix F. Reopened cold; user reported every visual bug in the open list. This session resolved them and dropped Phase 4 as architecturally infeasible. Final state: Kodi-on-RPi5 matrix screensaver works as a "normal" Kodi screensaver — atlas/rendering/visual features all functional; any input dismisses (Kodi's screensaver framework allows no alternative).

## Bugs found and fixed

1. **Main rain never rendered (any color mode).** Root cause: `main.cpp Render()` calls `m_renderer.countVisibleQuads(... m_cellDrawn ...)` which fills `m_cellDrawn` with priority bytes for occlusion testing, then calls `renderAll(... m_cellDrawn ...)` against the same array WITHOUT resetting. UCR3 reference at `matrixrain.cpp:467` explicitly does `m_cellDrawn.fill(0);` between the two — with a "load-bearing" comment. Our port skipped that line. Fix: add `std::fill(m_cellDrawn.begin(), m_cellDrawn.end(), uint8_t{0});` before `m_renderer.renderAll(...)` in the single-layer branch (`main.cpp` Render section 4).

2. **Right portion of screen blank.** When `numStreams < gridCols` (1920×1080 at default density → ~39 streams over ~56 cols), `s.headCol = i % gridCols` left cols 39–55 with no streams. Fix in `RainSimulation::initStreams` (`RainSimulation.cpp` ~line 216): conditional spread — `(i * cols) / numStreams` when `numStreams < gridDim`, else plain modulo. Mirror for `s.headRow`.

3. **Rainbow / Neon rendered nothing.** RPi5 V3D reports `GL_MAX_TEXTURE_SIZE=4096` (not 8192 as desktop GL). For rainbow_gradient (24 hues × 6 brightness × ~41 glyphH) the atlas would be ~5904 tall — `glTexImage2D` silently truncates. Fix: thread `maxTextureSize` through `AtlasInputs` → `GlyphAtlas::build()`; cap `m_brightnessLevels` (and as last resort `m_glyphH`) so `atlasW`/`atlasH` ≤ maxTextureSize. Also added validation in `AtlasBuilder::buildSingle` to reject stale oversized cache entries. Excluded `maxTextureSize` from `cacheKey` (GPU property, not content) but **included `glyphSpacingPct`** since it changes `charStepW` stored in atlas metadata.

4. **Direction setting ineffective.** Two compounding bugs: (a) `RainSimulation::setDirection` updated `m_dx/m_dy/m_dxF/m_dyF` globals but didn't push to per-stream `s.dxF/s.dyF`; existing streams kept moving in the prior direction until off-screen respawn. (b) `main.cpp Start()` called `m_sim.initStreams(...)` BEFORE `applyConfigToEngine()`, so streams were created with the default direction and only the global got updated afterwards. Fix: reorder Start() so `applyConfigToEngine()` runs first; also make `setDirection` push to all `m_streams` (when not in gravity mode).

5. **"Trail length doesn't work."** Not a bug — engine math: `pow(fadeRate, dist)` decays so steeply at `fadeRate=60` that only the head + ~1 cell are visible regardless of `trailLength`. At `fadeRate=99` the full 120-cell trail is visible. Matches UCR3 reference behavior verbatim (same code). User adjusts `fadeRate` in `Glyphs → Fade rate` (range 50–99, default 88).

6. **Glyph spacing too wide on 1920×1080.** `GRID_STEP_RATIO = 0.85f` constant ported from UCR3 (480×850 panel) leaves visible gaps at 1920×1080. Added user setting `glyphSpacing` (range 30–100, default 65). Plumbed through `AtlasInputs.glyphSpacingPct` → `GlyphAtlas::build()` (replaces the constant). Label `#30114 "Glyph spacing"` added to `strings.po`. Cache key extended to include the value so changes invalidate prior atlas builds.

7. **Gravity / depth / layers / chaos.** All confirmed working after fixes 1+2+4 landed (these features were never broken on their own — they were masked by the missing-rain bug).

## Phase 4 dropped — root cause and verdict

PLAN decisions #2/#8/#11 collectively assumed that mapping Vol/Mute/Chan via the screensaver keymap to `NotifyAll(screensaver.matrixrain, ...)` (or another whitelisted action) would keep the screensaver alive while routing the action to a Python service. **This assumption was wrong on two layers:**

- `NotifyAll` is NOT in the `AlwaysProcess` whitelist (`xbmc/input/InputManager.cpp:699-726`). The whitelist is exactly `{powerdown, reboot, restart, restartapp, suspend, hibernate, quit, shutdown, volumeup, volumedown, mute, RunAppleScript, RunAddon, RunPlugin, RunScript, System.Exec, System.ExecWait}`.
- **Even whitelisted actions don't keep the screensaver alive.** `xbmc/application/ApplicationPowerHandling.cpp:182` unconditionally sets `m_screensaverActive = false` inside `WakeUpScreenSaver()`. The only exception is `m_screensaverIdInUse == "visualization"` (line 186). `processKey` from the whitelist only controls whether the key's action is ALSO dispatched after the dismiss — Vol+ still dismisses, just also raises the volume.

Verified live 2026-05-23 15:19:26: IR Vol+ → keycode `f10` → action `VolumeUp` (whitelisted) → screensaver still Stop()'d.

**Architectural verdict:** A binary `screensaver`-type addon cannot remain active while processing any user input on Kodi 21. Phase 4 as designed is infeasible. The three real options were:

- **A. Accept as a normal screensaver** (chosen). Vol/Mute work natively via default Kodi keymaps and ALSO dismiss the screensaver — same UX as every other Kodi screensaver. Mid-session DPAD control dropped.
- **B. Migrate to `visualization` addon type.** Survives input but requires audio playback context — wouldn't fit the "matrix rain while watching TV" use case where audio routes to the TV.
- **C. Standalone external KMS/DRM app** (Option C from §0, originally ruled out). Bypasses Kodi screensaver framework entirely. Major architectural change; defeats the "Kodi addon" framing.

User chose **A**. Phase 4 is dropped from scope. `99-screensaver.matrixrain.xml` keymap is now intentionally empty (full explanation in its header).

## Files changed this session

```
matrix_screensaver/
  kodi-addons/screensaver.matrixrain/
    src/main.cpp                                # cellDrawn.fill(0), Start() reorder,
                                                # GL_MAX_TEXTURE_SIZE query, glyphSpacing wire,
                                                # verbose Start ok log line (kept).
    src/KodiConfigSource.{h,cpp}                # m_glyphSpacing + getter + stage() + refresh.
    resources/settings.xml                      # new <setting id="glyphSpacing"> (30-100, default 65).
    resources/language/.../strings.po           # #30114 "Glyph spacing".
  kodi-addons/service.matrixrain/
    resources/keymaps/99-screensaver.matrixrain.xml    # emptied; header explains why.
  matrixrain_core/
    include/matrixrain/AtlasBuilder.h           # AtlasInputs.maxTextureSize, glyphSpacingPct.
    include/matrixrain/GlyphAtlas.h             # build()/buildMetricsOnly() signature += two ints.
    src/AtlasBuilder.cpp                        # forward both inputs; cacheKey += glyphSpacingPct;
                                                # loadFromFile validates against maxTextureSize.
    src/GlyphAtlas.cpp                          # texture-size clamp; effectiveGridStep replaces
                                                # the GRID_STEP_RATIO constant in build paths.
    src/RainSimulation.cpp                      # stream-distribution spread; setDirection pushes
                                                # to existing streams.
  PLAN.md                                       # this appendix.
```

## What "done" looks like

- Screensaver renders correctly across all color modes (green, blue, red, amber, white, purple, rainbow, rainbow_gradient, neon).
- All toggles work: gravity / depth / layers / messages / chaos / glitch family.
- Settings tune-able: trail length, fade rate, density, font size, glyph spacing, charset, direction, depth intensity, glow, layered mode, message timing, glitch direction/chaos, etc.
- Any input dismisses (Kodi standard screensaver behavior) — Vol/Mute also change Kodi system volume on dismiss.
- Atlas cache survives across restarts; respects RPi5's 4096-px texture limit.

## Open items intentionally not addressed

- The five `Interface_Base::get_setting_int - setting 'tapBurstX' is not a integer` errors logged on every Start. PLAN §13 marked these as dead weight (no touch input on Kodi) — settings were removed from settings.xml but the engine still asks via the `IConfigSource` interface. Harmless. Could be cleaned up later by either removing the engine setters or stubbing them in KodiConfigSource to return defaults.

## Decision #10 reverted (same session)

After Phase 4 was dropped, `service.matrixrain` had no purpose left — its sole
runtime job was installing a now-empty keymap. Decision #10's three-addon split
existed *specifically* to land bindings under `<screensaver>` context that the
Phase 4 listener would handle. With no bindings and no listener, the service was
~70 lines of Python copying a comment-only file at every Kodi startup.

**Removed 2026-05-23:**
- `kodi-addons/service.matrixrain/` (entire directory).
- `~/.kodi/addons/service.matrixrain/` (deployed copy).
- `~/.kodi/userdata/keymaps/99-screensaver.matrixrain.xml` (installed keymap).
- The service.matrixrain block in `scripts/deploy-kodi.sh`.
- The dev-keymap-shortcut block in `scripts/deploy-kodi.sh`.

Final addon count: **one** — the binary `screensaver.matrixrain`. If a future
phase brings back keymap needs or migrates to the `visualization` addon type,
the service can be reconstructed from this PLAN's §7b spec plus the deploy
script's git history.

End of Appendix G.

---

# Appendix H — v1.1.0: catch-up with the remote's v1.6.6, Random bursts, settings (2026-12-01)

## Inputs and decisions

Inputs: `port_vs_uc_core.md` (1.0.0 against the remote), `matrix-screensaver-feature-reference.md` (the remote's
rain, v1.6.6), `check_findings.md`; remote source `UC-Remote-UI-v1.6.6-wip/` (v1.6.5 + uncommitted v1.6.6) with the
per-commit history in `UC-Remote-UI/` (tag v1.6.5 fetched); Kodi 21.3 source at `~/xbmc`.

Owner decisions: port **all** engine fixes including the timing ones; the tap effects **fire by themselves**
("Random bursts"); **no clock** overlay; all four settings clean-ups; custom colour with **Kodi's colour picker**.

## What changed (one git commit per step; tag `v1.0.0` = the May build)

| Commit | Step |
| --- | --- |
| `a993699` | 0: git, CTest harness (no third-party library; the core builds without exceptions/RTTI), MockAtlas, `ATTR_DLL_LOCAL`, Kodi headers as SYSTEM |
| `4c08343` | 1: `rainTickIntervalMs` (25–300 ms), `gravityLerpRateForBend`, StreamState defaults, double golden ratio (remote v1.6.6) |
| `302538c` | 2: every column/row rains (remote `98a8597`); the port's own even start spread removed (dead with the lane walk) |
| `5c47913` | 3: Stream spawn has its own pool of 15 (remote v1.6.6; it never started a stream before) |
| `d2a059a` | 4: Rain layers follow the primary rain's direction; Direction set in gravity mode is the one it comes back to (remote v1.6.6) |
| `71754fd` | 5: screen wipe edge to edge, Wipe speed per streak, glitch trails spare message letters (remote `0c5e354`, `84bde8b`, `7c005e6`) |
| `dc3ec91` | 6: atlas cache (port-only code): shared `layout()`; a disk hit takes only pixels after an exact header match (format v2); font fingerprint in the key; per-atlas memory key; texture clamp rasterises smaller glyphs; LRU pruning to 256 MB |
| `8d1a788` | Release build by default (1.0.0 was built without -O); `bench_frame` tool |
| `4ff9682` | 7: Rain-layer occlusion (remote `641f5c6`): LayerOcclusion, ink metrics, trailLook, drawn/hidden stats |
| `e1d0272` | 8: BurstDirector (the remote's tap dispatcher) + BurstScheduler |
| `e91d9ba` | 9–10: StepClock (fixed-step, up to 4 steps/frame, Auto-rotate on its own 50 ms clock), Random bursts wired, settings table, ranges, custom colour, digits, 8 direction switches, Wipe speed, `tools/settings_check.py` |
| `08893b0` | 11: font subset with all 46 katakana (Debian fonts-noto-cjk, fontTools), OFL text |
| (release) | 12: 1.1.0, `<news>`, deploy script copies only the named library and not `tools/`, README, this appendix |

## Found on the way (not in the November docs)

- **Cache lost Glyph spacing.** `.atlas` files kept neither the cell step nor the font size; a hit rebuilt the step
  as 0.85 × cell height. At the owner's settings (font 28, spacing 64, 1080p) every cached start drew a 56 × 31 grid
  instead of 112 × 63; only the first start after a settings change was right. Fixed in step 6.
- **Cache grew without limit**: 40 files, 918 MB on the box. Pruned at Start since 1.1.0.
- **One process-wide in-memory cache key** could let one atlas stand for another's content. Now per atlas.
- **Texture clamp** shrank the cells but rasterised full-size glyphs (spill-over). Fixed.
- **1.0.0 was compiled without optimisation**: 2.07 ms → 0.48 ms mean CPU per frame at the owner's settings.
- **ヲ and ン were blank** (font subset ended at U+30EF); confirmed by a test that fails on the old font.
- **Five log errors per start**: tap settings read but not declared. Gone (declared, used by Random bursts).
- **Glyph spacing read as a boolean** in `SetSetting`. Gone with the settings table.

## Port notes (deviations from the remote, on purpose)

- The remote's hand-built occlusion scene tests are replaced by an independent recomputation of the hiding rule on
  live frames (`layerOcclusionFrameIsOffFrameMinusHidden`) and a mask-consistency check with Color layers and
  glitches on; the remote's unit-level occlusion tests are ported as they are.
- Ink boxes use the raster font size (smaller under the texture clamp) and never exceed the cell.
- Random bursts are timed in milliseconds of rain time (5–300 s, ±1/8 jitter) and pick a spot away from the edges;
  which effects play follows the remote's dispatcher exactly (Randomize draws from the primary rain's generator).
- Kodi-tuned defaults kept (font 28, trail 25, spacing 65, Trail bend 30, glitch off); new settings take the remote's
  defaults; Random bursts are off by default.

## Verification

- Engine: 10 CTest executables, 0 failures (lanes, tap streams, gravity, wipe, atlas, occlusion, bursts, timing,
  streams, smoke), most ported from the remote's `test_matrixrain.cpp`; several checked against the old code first
  (lanes 5 of 7 fail on 1.0.0; the font test fails on glyphs 44–45 with the old font).
- Add-on: `settings_check` (86 settings == table == strings.po). Clean-tree builds of engine and add-on: 0 warnings
  with `-Wall -Wextra -Wpedantic -Wshadow`.
- CPU per frame on the Pi (`bench_frame`, Rain + Color layers, 1080p, font 28, spacing 64, density 100): 0.60 ms
  mean with occlusion.
- On the box (2026-12-01, after `scripts/deploy-kodi.sh` and `sudo systemctl restart kodi`): Kodi lists
  `screensaver.matrixrain v1.1.0 installed`; at the first idle start the 40 old cache files (917 MB, format 1) were
  pruned, the three layer atlases built in 95 ms (font 28, 1920x1080, Rain + Color layers), `Start ok`, and the first
  frame logged drawn/hidden counts per layer. No add-on errors in the log (1.0.0 logged five per start). The owner's
  saved settings were kept. Cache after the start: 3 files, 25 MB. Rollback: `git checkout v1.0.0`, build, deploy
  (a copy of the installed 1.0.0 was also kept in the session scratchpad).

## Open / possible follow-ups

- `resources/fonts/BrailleFont.ttf` is shipped but used by nothing (copied from the remote in May).
- Column density stays 0–100 % (the remote allows up to 500 %).
- Leftover `kodiChanSpeed` / `kodiMuteChaos` / `kodiVolDensity` / `glitchDirMask` values in the owner's settings
  file are ignored by Kodi and harmless.

End of Appendix H.

---

# Appendix I — 1.1.1: rainbow/neon black screen, Kodi repo (2026-12-01)

- **Black screen with rainbow, rainbow+ or neon and Rain layers on** (owner report). LayerPipeline stacked the three
  layer atlases into one texture; each layer fit the GPU's 4096 px limit, the stack did not (neon at font 28:
  4092 x 10848), `glTexImage2D` failed silently. Present since 1.0.0. Fix (`cda64a3`, owner's choice): one texture per
  layer and one draw call per layer range (`LayerPipeline::lastFrameRanges`), upload size and GL errors checked, Rain
  layers fall back to single-layer rain instead of a black screen. Tests: draw ranges, per-layer UVs, every multi-hue
  layer image within 4096 at fonts 16-64.
- **Defaults and packaging**: Glyph spacing default 100 % (owner's choice); screenshots captured from the TV; platform
  `linux-aarch64`; licence GPL-3.0-or-later with `LICENSE.txt`; `scripts/package-addon.sh` builds, tests, stages and zips;
  `deploy-kodi.sh` installs the stage. `BrailleFont.ttf` removed (unused, unknown licence).
- **Published**: source at https://github.com/mmadalone/screensaver.matrixrain (public, tags v1.0.0-v1.1.1), release
  v1.1.1 with the zip (sha256 `a14f0ad0...79b6f`). The PseudoTV fork's `release.py` gained `PREBUILT_ADDONS`
  (`3b17d4c2`); the gh-pages repo lists Matrix Rain 1.1.1 next to the five other add-ons (unchanged).
- **Next versions**: see README "Package, deploy, release" and the PseudoTV FORK_NOTES "Prebuilt add-ons".

End of Appendix I.

---

# Appendix J — 1.2.0: Christmas themes and date countdowns (2026-12-08)

Owner decisions: all five proposed themes; greetings in English, Spanish and Catalan; theme mode Off / Always / In
season / In season rotating, default in season with Snowfall; season dates configurable (default 1 Dec – 6 Jan); scope
full look (default) or colours only; countdowns as a general message feature with a text for the day itself.

- **Engine** (`matrixrain_core`, tested): fixed palettes `snow`, `candy`, `lights` (`fixedPalette`, `isMultiHueMode`,
  10 brightness levels); charset `snow` = the katakana plus four snowflakes (about 1 in 15; owner's choice after the first
  version's pure snowflakes-and-stars rain looked "not matrixy at all"), each character drawn from the font that has
  it (the kana from "cjk", the flakes from a new alias "symbols"; the cache key's font fingerprint covers every font
  used, and is unchanged for charsets drawn from one font); `Countdown` (`{DD-MM|text}`, `ONE/MANY`,
  29-02, malformed tokens shown as written); `Theme` (season window over New Year, daily rotation, each theme's setting
  values with a calm base, EN/ES/CA greetings, Christmas countdown → Christmas → New Year texts).
- **Add-on**: category "Christmas themes" (8 settings); `KodiConfigSource` keeps Kodi's stored values per table row and
  lays the active theme over them (never written back); messages expanded for today; `main.cpp` loads the symbols
  font into both atlases, logs `theme=` at Start, re-expands countdowns on a new day (checked once a minute).
- **Font**: `NotoSansSymbols2-snow.ttf`, a 3-glyph subset (❄ ❅ ❆) of Noto Sans Symbols 2 2.003 (Debian
  fonts-noto-core), SIL OFL 1.1, licence file alongside.
- **Changed from the pitch**: Christmas Lights is multicoloured columns with twinkle flashes and multicoloured
  ripples/squares (the rain and the bursts share one palette), not green rain with coloured bulbs.
- **Tests**: 12 engine suites (new: countdown, themes; atlas: snow glyphs and letters have ink, palettes draw their
  colours, new palettes' layer images fit 4096 at fonts 16-64, cache key covers the symbols font); `settings_check`
  also validates all 66 theme values against settings.xml.
- **Review fixes** (independent review of the 1.2.0 commits, all findings fixed): Christmas Lights' Chaos never ran
  (Chaos needs Glitch; now Glitch on at rate 1 with its stream effects off, and a test checks every theme for such
  prerequisites); Snowfall drew 24 px characters for a 28 px font (cells were sized by the taller snowflake font,
  the atlas then hit the 4096 limit; now sized by the charset's own font); the drawing and rain steps read settings
  without the lock while SetSetting rewrote them all (now a copy taken under the lock in applyConfigToEngine, Start
  holds the lock); an impossible season start day (31-11) started the rotation on the wrong theme; ONE/MANY pairs
  also changed "24/7" and lost a number written next to a pair (now letters-only pairs outside tokens, each following
  the nearest token); a comma in a day text split the message; the atlas cache key now names the palette colours and
  the charset's characters (fmt3, one rebuild of every cached atlas); Candy Cane's glitch effects and Season's
  Greetings' subliminal placement pinned; the empty "Season" heading merged into the Themes group; help for the
  theme scope.
- **Published** (2026-12-20): release v1.2.0 with the zip (sha256 `7cbf812b...9b575f`), in the gh-pages Kodi repo through
  the PseudoTV fork's side branch `matrixrain-1.2.0` (its main work branch held unreleased commits); the other five
  add-ons unchanged.

End of Appendix J.

End of plan.
