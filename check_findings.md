# Check of matrix-screensaver-feature-reference.md against the working tree (2026-11-28)

Scope: the sections from "How the rain is drawn" up to and including "Overlays: clock, date and battery".
Read-only check; every finding quotes the code that settles it. Paths are relative to the repository.

## Wrong

### W1. Messages and subliminal messages — "Hidden messages" is not a master switch

- Document (Hidden messages table): `| "Hidden messages" | switch | on | Master switch. Nothing shows until the text box has text. |`
- Code: the switch gates only the timed hidden messages. Subliminal messages and the tap's "Show message" read the same text whether the switch is on or off, and the Subliminal rows stay visible while it is off.
  - `src/ui/messageengine.cpp:251` `if (m_messagesEnabled && !m_messageList.isEmpty()) {` (timed messages only)
  - `src/ui/messageengine.cpp:264` `if (m_subliminal && !m_messageList.isEmpty() && (m_subliminalStream || m_subliminalOverlay)) {` (no `m_messagesEnabled`)
  - `src/ui/rainsimulation.cpp:743` `if (m_message.messageList().isEmpty()) return;` (tapMessage: no `m_messagesEnabled`)
  - `src/qml/settings/settings/chargingscreen/MessageSection.qml:31` `visible: ScreensaverConfig.messages !== ""` (the Subliminal messages row; the text box itself, line 170, shows only while Hidden messages is on)
- Corrected: "Turns the timed hidden messages on and off. Nothing shows until the text box has text. Subliminal messages and the tap effect "Show message" use the same text and keep working when this switch is off."

### W2. Glitch trails — "Trail fade" is not extra life after the trail has run its length

- Document (Glitch trails table): `| "Trail fade" | 0–100 (5) | 20 | Extra life after the trail has run its length: \`value / 5\` ticks. |`
- Code: a glitch trail's whole life is counted in ticks from the moment it starts: its length plus Trail fade / 5, whatever its speed. A trail only moves on the ticks the Trail speed clock allows, so at the default Trail speed of 50 it moves every second tick and dies after covering about half its length plus a cell or two; it never "runs its length" first.
  - `src/ui/glitchengine.cpp:86-87` `int extraFrames = m_glitchDirFade * 20 / 100;` / `gt.framesLeft = gt.length + extraFrames;`
  - `src/ui/glitchengine.cpp:169` `if (advancePositions) stepOnce(gt);` and `:179-180` `gt.framesLeft--;` / `if (gt.framesLeft <= 0) {` (the life counts down every tick, moving or not)
  - The same rule holds for the tap's Scatter burst (`src/ui/rainsimulation.cpp:633` `gt.framesLeft = gt.length + 6;`) and for Scatter (`src/ui/glitchengine.cpp:128` `gt.framesLeft = gt.length + CHAOS_SCATTER_FRAMES;`, 8).
- Corrected: "A glitch trail lives for its length plus `value / 5` ticks, counted from the moment it starts. It moves only on the ticks Trail speed allows, so at the default Trail speed it covers about half its length before it goes out."

## Imprecise

### I1. Direction — "Re-entry while turning" holds only while the rain's direction is near up, down, left or right

- Document (How turning works): "**Re-entry while turning.** No single edge fits a rain that turns, so streams re-enter at grid positions walked in golden-ratio steps. The step shares no divisor with the number of cells, so every cell gets its turn."
- Code: in turning mode the rain's direction is rounded to one of the eight directions with a 0.3 threshold per axis. The golden-ratio walk runs only when that rounded direction is up, down, left or right; when both parts exceed 0.3 (every angle from about 17° to 73° past each of down, right, up, left: about 61 % of a full Auto-rotate turn, and every diagonal steered by hand) a stream re-enters at a random cell of the two entry edges, as fixed diagonal rain does. The golden walk itself puts the new head on any cell of the grid, so those streams start in the middle of the screen, not at an edge.
  - `src/ui/rainsimulation.cpp:596-597` `m_dx = (m_dxF > 0.3f) ? 1 : (m_dxF < -0.3f) ? -1 : 0;` / `m_dy = ...` (setGravityDirection)
  - `src/ui/rainsimulation.cpp:91` `if (!isDiagonal()) {` … `:108-114` `if (m_gravityMode) { ... s.headCol = m_gravitySpawnRow % cols; s.headRow = (m_gravitySpawnRow / cols) % rows;`
  - `src/ui/rainsimulation.cpp:137-141` `} else { // Diagonal: ... int pos = m_rng() % qMax(1, edgeLen);`
- Corrected: "**Re-entry while turning.** While the rain's direction is within about 17° of up, down, left or right, a stream re-enters at a cell anywhere on the grid, taken in golden-ratio steps whose step shares no divisor with the number of cells, so every cell gets its turn; such streams appear in the middle of the screen. At the angles between (more than half of a turn), a stream re-enters at a random cell of the two edges the rain comes from, as fixed diagonal rain does."

### I2. Glitch trails — "Trail speed" is a whole number of ticks; everything from 55 up is the same

- Document: `| "Trail speed" | 10–100 (5) | 50 | A trail moves one cell every \`100 / value\` ticks: every tick at 100, every second tick at 50. |`
- Code: the division is in whole numbers, so the step is 10, 6, 5, 4, 3, 2, 2, 2, 2 ticks for 10 … 50, and one tick for every value from 55 to 100.
  - `src/ui/glitchengine.cpp:143` `int tickSkip = qMax(1, 100 / m_glitchDirSpeed);`
- Corrected: "A trail moves one cell every `100 / value` ticks, the division rounded down: every 10th tick at 10, every 3rd at 30, every 2nd from 35 to 50, and every tick from 55 to 100."

### I3. Glitch trails — the 200 limit applies only to Direction change and Scatter

- Document (Glitch trails): "At most 200 exist at a time." (and Tap effects, "Limits": "at most 300 glitch trails")
- Code: Direction change and Scatter stop adding trails once 200 exist; the tap's Scatter burst and every screen wipe (tap or Chaos) add trails up to 300.
  - `src/ui/glitchengine.cpp:90` `if (m_glitchTrails.size() < 200)` and `:120` `... && m_glitchTrails.size() < 200; ++i)`
  - `src/ui/glitchengine.h:173` `bool appendTrail(const GlitchTrail &trail, int cap = 300)`; `src/ui/rainsimulation.cpp:627` `... && m_glitch.trailCount() < 300; ++i)`; `src/ui/glitchengine.cpp:32` `WIPE_TRAIL_CAP = 300`
- Corrected: "Direction change and Scatter add no trail while 200 exist; the tap's Scatter burst and screen wipes fill the list up to 300."

### I4. Chaos events / Tap effects — "Square size" is the distance from the centre to the outline

- Document: `"Square burst" | on | \`1 + 2 × scale\` squares at random places. Each is an outline that grows one cell per tick, up to "Square size" (2–10, default 5) plus a random part.` (the tap's "Square burst" uses the same setting name)
- Code: the size is the half-width of the square (its outline runs from centre − size to centre + size), and the final size is Square size plus 0 to Square size − 1. At the default 5 the square ends 11 to 19 cells wide.
  - `src/ui/glitchengine.cpp:267-268` `int cMin = p.centerCol - sz, cMax = p.centerCol + sz;` / `int rMin = p.centerRow - sz, rMax = p.centerRow + sz;`
  - `src/ui/glitchengine.cpp:380` `p.maxSize = maxSz + static_cast<int>(ctx.rng() % qMax(1, maxSz));` (tap: `src/ui/rainsimulation.cpp:646`)
- Corrected: "Each is a square outline around its centre that moves out one cell per tick until its distance from the centre is "Square size" plus 0 to Square size − 1 cells: at the default 5, a square 11 to 19 cells wide."

### I5. Chaos events — the 15 % second type can be the same type

- Document: "With a 15 % chance a second type plays at the same time."
- Code: the second type is drawn from all enabled types, the first included, so a second, different type plays with 15 % × (n − 1) / n (12 % with the five types on by default), and only with at least two types enabled.
  - `src/ui/glitchengine.cpp:335-337` `if (enabled.size() >= 2 && ... < CHAOS_COMBINE_CHANCE) { int second = enabled[ctx.rng() % enabled.size()]; m_chaosActiveType |= second; }`
- Corrected: "With a 15 % chance a second type is drawn from the enabled ones and plays at the same time; it can be the first type again, so two different types play together about 12 % of the time with the default types."

### I6. Rain layers — the near layer also hides the mid layer

- Document: "**Hiding:** a mid or near character hides the far characters behind it while it is brighter than 30 % of a head."
- Code: a lit near character also hides mid characters (trails and the mid layer's afterglow) behind it. "Behind it" means the centre of the farther character falls inside the nearer character's ink box (0.85 × 0.85 of the font size for kana, 0.55 × 0.85 for letters and digits).
  - `src/ui/matrixrain/layerocclusion.h:14-17` "A far or mid character is hidden when the centre of its ink lies inside the ink box of an occluder of a strictly nearer layer. Mid residual glow can be hidden but never hides"
  - `src/ui/matrixrain/layerpipeline.cpp:606` `const bool canBeHidden = layerIdx < LAYER_COUNT - 1 && m_occlusion.active();`
  - `src/ui/glyphatlas.cpp:337-338` `m_inkSizeFull = QSizeF(fontSize * GRID_STEP_RATIO, ...); m_inkSizeHalf = QSizeF(fontSize * MESSAGE_STEP_RATIO, fontSize * GRID_STEP_RATIO);`
- Corrected: "**Hiding:** a near character hides the mid and far characters behind it, and a mid character hides the far ones, while it is brighter than 30 % of a head (about the first 10 cells of a trail at the default fade). A character counts as behind when its centre lies inside the nearer character's ink: 0.85 × 0.85 of the font size for kana, 0.55 × 0.85 for letters and digits. Fainter tails stay see-through."

### I7. Rain layers — character size has a floor of 8 px

- Document: `| Far | 65 % | ...`
- Code: each layer's font size is the rounded product, but never under 8 px (at font size 10 the far layer is 8 px, not 6.5).
  - `src/ui/matrixrain/layerpipeline.cpp:184` `int layerFontSize = qMax(8, qRound(inputs.fontSize * m_layers[i].fontScale));`
- Corrected (cell): "65 %, rounded, at least 8 px" (and the same note for 135 %).

### I8. Color layers — a nearer stream wins a shared cell only if it is in a nearer band

- Document: `| Overlap | Streams are drawn far first, and a nearer stream wins a cell that two share. |`
- Code: streams are sorted far first, but a cell is claimed by priority band: far (factor below 0.93), normal, near (above 1.07). A stream only takes a cell from one in a farther band; between two streams of the same band the farther one, drawn first, keeps the cell.
  - `src/ui/matrixrain/layerpipeline.h:95-99` `if (depthFactor < 0.93f) return 1; if (depthFactor > 1.07f) return 3; return 2;`
  - `src/ui/matrixrain/singlelayerrenderer.cpp:173` `if (cellDrawn[cellIdx] >= prio) continue;`
- Corrected: "Streams fall into three bands, far (below 0.93), normal and near (above 1.07). Where two streams share a cell, the one in the nearer band wins; within one band the first drawn, the farther one, keeps it."

### I9. Appearance settings — more settings than colour, characters and font size restart the streams

- Document: "Colour, characters and font size rebuild the glyph images, and the streams start over."
- Code: Trail fade also rebuilds the glyph images (the fade is baked into them) and restarts the streams; Column density and Direction restart the streams; Color layers and its Intensity rebuild and restart; Overlay mode restarts; Rain layers rebuilds and restarts. Any rebuild ends in a restart.
  - `src/ui/matrixrain.cpp:537` `setFadeRate`: `m_needsAtlasRebuild = true; m_needsReinit = true;`
  - `src/ui/matrixrain.cpp:610` `setDensity`: `m_needsReinit = true;` and `:616` `setDirection`: `m_needsReinit = true;`
  - `src/ui/matrixrain.h:347-349` `setDepthEnabled` / `setDepthIntensity`: `m_needsAtlasRebuild = true; m_needsReinit = true;`, `setDepthOverlay`: `m_needsReinit = true;`
  - `src/ui/matrixrain.cpp:350` (updatePolish, after every atlas build) `m_needsReinit = true;`
- Corrected: "Colour, characters, font size and Trail fade rebuild the glyph images; these, Column density and Direction start the streams over. Animation speed, Trail length, Invert trail, Head glow and Glow fade change the running rain without a restart."

### I10. The grid — the cell size sets the counts, the screen sets the spacing; a character is drawn larger than its cell

- Document: "A cell is a square of `int(font size × 0.85)` pixels. Columns = width / cell, rows = height / cell."
- Code: the counts come from the cell size, but characters are placed at width / columns and height / rows (13.33 × 13.08 px at 480 × 850 and font 16, so the leftover pixels are spread out). Each character is drawn from its cell's top-left corner in a square as large as the font's line height (at least the font size), so neighbouring characters overlap.
  - `src/ui/matrixrain/singlelayerrenderer.cpp:100-103` `float colSp = (gridCols > 1) ? width / gridCols ...; float rowSp = ... height / gridRows`
  - `src/ui/glyphatlas.cpp:101-102` `m_glyphH = qMax(fm.height(), fontSize);` / `m_glyphW = m_glyphH;`
  - `src/ui/matrixrain/singlelayerrenderer.cpp:195,221` `float cx = c * colSp, cy = r * rowSp;` … `cx, cy, gw, gh,`
- Corrected: add "Characters are placed every width / columns and height / rows pixels. Each is drawn, centred, in a square the height of a line of the font, starting at its cell's top-left corner, so it is larger than its cell and neighbours overlap."

### I11. Streams — diagonal re-entry is along both entry edges, not half a screen-length

- Document: `| Re-entry | At the entry edge for the direction, up to half a screen-length before the edge. |`
- Code: true for up, down, left and right. For diagonal rain the entry is a random cell along the two entry edges, and the head starts at most half of that cell's on-screen diagonal run before the edge (very little near a corner).
  - `src/ui/rainsimulation.cpp:140-141` `int edgeLen = m_gridCols + m_gridRows; int pos = m_rng() % qMax(1, edgeLen);`
  - `src/ui/rainsimulation.cpp:159-162` `int onScreenTravel = qMin(stepsCol, stepsRow); offset = static_cast<int>(m_rng() % qMax(1, onScreenTravel / 2));`
- Corrected: "Up, down, left, right: at the entry edge, up to half a screen-length before it. Diagonals: at a random cell of the two entry edges, up to half of that cell's diagonal run across the screen before it."

### I12. Colours — the hue comes from the lane only for a fixed up, down, left or right direction

- Document: "The hue comes from the stream's lane, spread by the golden ratio, so neighbouring columns differ."
- Code: for diagonal rain and in turning mode there are no lanes; each stream keeps the golden-ratio hue of its number in the stream list. With Color layers on, the hue is instead drawn at random at every entry (the document says that later).
  - `src/ui/rainsimulation.cpp:256-257` `if (!m_depthEnabled && atlas.colorVariants() > 1) s.colorVariant = goldenHue(i, atlas.colorVariants());`
  - `src/ui/rainsimulation.cpp:134-135` (only in the cardinal, non-turning branch) `s.colorVariant = goldenHue(hueKey, m_atlasColorVariants);`
- Corrected: "For up, down, left and right rain the hue comes from the stream's lane; for diagonal and turning rain from the stream's number. Either way the golden ratio spreads them, so neighbours differ."

### I13. Tap effects — one random hue per effect, not per tap; squares and rings ignore theirs

- Document ("Details a port needs"): "**Colour:** in the multi-hue modes all trails of one tap share one random hue."
- Code: each effect draws its own random hue (the Scatter burst's trails share one, the spawned streams share another, the wipe another, the message another). Squares and rings draw a hue too but it is never used: their outline cells are drawn in the colour stored for that cell, normally the first hue (see M3).
  - `src/ui/rainsimulation.cpp:624-625`, `:670-671`, `:702-703`, `:745-746` (one `randomInt(colorVariants)` per effect)
  - `src/ui/glitchengine.cpp:244-251` `highlightCell` writes `messageBright[idx] = 3;` and a glyph, never `p.colorVariant`
- Corrected: "**Colour:** in the multi-hue modes each effect of a tap picks one random hue for all its trails or streams; different effects of the same tap usually differ. Squares and rings are drawn in the first hue."

### I14. Buttons — holding OK also plays the burst

- Document: `| OK, held for 0.5 s | The rain runs at a third of its speed until the button is let go. |`
- Code: the press starts both the 0.3 s single-press timer and the 0.5 s hold timer; the single-press timer fires first while the button is still down, so a held OK plays the burst at 0.3 s and slows the rain at 0.5 s.
  - `src/ui/matrixrain/inputhandler.cpp:226-228` `m_enterHoldTimer.start(); m_enterDoubleTapTimer.start();`
  - `src/ui/matrixrain/inputhandler.cpp:24-27` (300 ms timeout) `emit enterAction(QStringLiteral("enter"));`
  - `src/ui/matrixrain/inputhandler.cpp:28-33` (500 ms) `m_enterState = EnterHeld; m_enterDoubleTapTimer.stop(); emit enterAction(QStringLiteral("slow:hold"));`
- Corrected: "OK, held: after 0.3 s it plays the one-press burst, after 0.5 s the rain runs at a third of its speed until the button is let go."

### I15. Touch — the double-tap rows apply only while "Touch directions" is off

- Document (Touch table): `| Single tap | "Double-tap to close" on (default) | Plays the tap effects after 0.3 s. |` and `| Double tap | "Double-tap to close" on | Closes the screensaver. |`
- Code: with Touch directions on, every tap goes to the zone rules and "Double-tap to close" is not looked at; a quick double tap on an edge zone steers twice, and in the centre zone it does not close (the fourth tap does).
  - `src/qml/components/ChargingScreen.qml:578` `if (chargingScreenRoot.isInteractiveTheme && ScreensaverConfig.tapDirection) {` … `:612` `} else {` (normal mode, where tapToClose is read at `:622`)
- Corrected: add "and "Touch directions" off" to the Needs cell of both rows.

### I16. Touch — two centre taps within 0.3 s act as OK pressed twice

- Document: `| Taps on the centre zone | "Touch directions" on | ... Taps 1 and 2 play the tap effects and act as OK. Tap 3 restores the direction. Tap 4 closes the screensaver. |`
- Code: each centre tap presses and releases OK at once. A second centre tap within 0.3 s of the first is OK's double press: it restores the direction (and forgets the remembered one) instead of a second burst, and the first tap's burst never plays. Taps 0.3 to 0.4 s apart give a burst each.
  - `src/qml/components/ChargingScreen.qml:595-598` `matrixRainRef.enterPressed(); matrixRainRef.enterReleased();`
  - `src/ui/matrixrain/inputhandler.cpp:219-224` `if (m_enterDoubleTapTimer.isActive()) { ... emit enterAction(QStringLiteral("restore")); }`
- Corrected: "Taps 1 and 2 play the tap effects at once and act as OK: a lone one plays the OK burst 0.3 s later, but two within 0.3 s are OK pressed twice and restore the direction."

### I17. Touch slider — direction of the slide, and the remote's own Touch slider switch

- Document: "With "DPAD interactive" and "Touchbar speed" both on (the defaults), a slide along the remote's touch slider changes Animation speed: one unit for every 3 units of the slider's own scale."
- Code: a slide towards the VOLUME − end makes it faster, the other way slower; the value stays between 10 and 100; and it also needs the remote's global "Touch slider" setting on.
  - `src/ui/screensaverTouchbar.h:32-33` "travel is signed: the previous slider position minus the new one, so a slide toward the volume-down end is positive" and `:28` `int steps; // whole steps; positive = faster`
  - `src/qml/components/ChargingScreen.qml:744-745` `!chargingScreenRoot.isClosing && Config.touchSliderEnabled && ( (ScreensaverConfig.matrixLoaded && ScreensaverConfig.dpadTouchbarSpeed && ScreensaverConfig.dpadEnabled)`
- Corrected: add "A slide towards the VOLUME − end makes the rain faster, the other way slower, within 10 to 100."

## Missing

### M1. Afterglow colour: the first hue in multi-hue modes, the plain colour with Color layers (section "Brightness")

- `src/ui/matrixrain/singlelayerrenderer.cpp:260-261` `int baseCV = atlas.hasDepthVariants() ? atlas.depthVariantBase() : 0;` / `int uvIdx = ... + baseCV * blevels + bright;` and `:281` `baseVertexColor` (also `src/ui/matrixrain/layerpipeline.cpp:724`). `depthVariantBase` is always 0 (`src/ui/glyphatlas.cpp:146`), so afterglow always uses colour 0.
- Add: "Afterglow ignores the stream's colour. In Rainbow, Rainbow+ and Neon it is drawn in the first hue of the set (red), and with Color layers on in the plain base colour, without the stream's tint."

### M2. Rain layers: only the mid layer has afterglow, and its effects are drawn over the near layer (section "Rain layers")

- `src/ui/matrixrain/layerpipeline.cpp:565-568` `if (m_layers[li].isInteractive) renderLayerResidualCells(...)`; `:572` `renderMidInteractiveOverlays(...)` runs after the near layer's trails.
- Add: "The far and near layers have no afterglow; only the mid layer keeps cells glowing. The mid layer's glitch trails, messages, squares and rings are drawn last, in front of the near layer."

### M3. Squares, rings and the messages' surrounding flash: colour and timing (sections "Chaos events" and "Hidden messages")

- `src/ui/glitchengine.cpp:248-250` `messageBright[idx] = 3;` and a new glyph per outline cell; they are drawn by `src/ui/matrixrain/singlelayerrenderer.cpp:338-340` `int cv = ... messageColor[idx] ...; int bright = (simMessagePulse && (messageBright[idx] % 4 < 2)) ? qMin(2, ...) : 0;`. `messageColor` is only ever written for in-stream subliminal letters in Flash mode (`src/ui/messageengine.cpp:170`).
- Add: "An outline cell of a square or ring, and a cell lit by a message's surrounding flash, is drawn at full brightness in the colour stored for that cell (normally the first hue in the multi-hue modes) and stays lit for two ticks, the one in which the outline reaches it and the next (it is set to 3 and counted down once in the same tick, `src/ui/rainsimulation.cpp:440,448`). With "Brightness pulse" on, these cells pulse like message letters."

### M4. All glitch trails move on one clock: Direction change's "Trail speed" (section "Glitch trails")

- `src/ui/glitchengine.cpp:142-146` (one shared counter for every trail) and `:168-169` `if (gt.pace <= 0) { if (advancePositions) stepOnce(gt); }`; only wipe streaks (pace > 0) have their own speed.
- Add: "Every glitch trail (Direction change, Scatter and the tap's Scatter burst) moves at Direction change's "Trail speed", even while Direction change is off; only screen-wipe streaks have a speed of their own."

### M5. Scatter trails: life, colour and directions (section "Chaos events")

- `src/ui/glitchengine.cpp:124` `const auto &d = s_allDirs[ctx.rng() % 8];`, `:126-128` `gt.length = qMax(3, len / 2) + rng % len; gt.framesLeft = gt.length + CHAOS_SCATTER_FRAMES;` (8), `:129` `gt.colorVariant = (colorVariants > 1) ? ... rng % colorVariants : 0;`
- Add: "A Scatter trail is half the Scatter trail length (at least 3) plus up to the full length long, lives that many ticks plus 8, takes any of the eight directions (Glitch directions does not apply) and, in the multi-hue modes, a random hue each."

### M6. OK's flash: 8 ticks (section "Buttons")

- `src/ui/rainsimulation.cpp:608-611` `if (s.active) s.flashFrames = 8;`
- Add to the one-press row: "... otherwise every stream flashes at full brightness for 8 ticks."

### M7. Fixed diagonal rain moves faster than turning rain at the same angle (section "Streams" or "How turning works")

- `src/ui/rainsimulation.cpp:514-517` `m_dxF = static_cast<float>(m_dx); m_dyF = static_cast<float>(m_dy);` (±1, ±1 for a diagonal), against `:371-372` the turning streams scaled to length 1.
- Add: "A fixed diagonal moves one column and one row per tick (about 1.4 cells along the diagonal). In turning mode a stream always moves one cell's length per tick, so a diagonal there moves about 0.7 of a column and 0.7 of a row."

### M8. Color layers: a trail is the cells of its last ticks, so slow streams repeat cells and fast ones skip some (section "Color layers")

- `src/ui/rainsimulation.cpp:392-398` `float speedScale = s.depthFactor; s.headColF += s.dxF * speedScale; ... s.headCol = qRound(s.headColF); ... s.pushHistory();` (one history entry per tick); the trail is drawn from that history (`src/ui/matrixrain/singlelayerrenderer.cpp:168-170`).
- Add: "The trail is the head's cells over its last ticks, one per tick. A stream with a factor below 1 sometimes stays on a cell for two ticks, so its trail covers fewer cells than its length; one above 1 sometimes skips a cell, leaving a gap in its trail. The fade is counted in ticks, not cells."

### M9. Battery overlay icon and clock layout (section "Overlays")

- `src/qml/components/overlays/BatteryOverlay.qml:21-27` `Components.Icon { icon: "uc:bolt"; color: root.batteryColor; ... size: ScreensaverConfig.batteryTextSize * 2.5 }`, text to its right with a 10 px gap (`:41`).
- `src/qml/components/overlays/ClockOverlay.qml:32` `days[d.getDay()] + ", " + months[d.getMonth()] + " " + d.getDate()`; `:47-53` the date sits 12 px above the time; `:76` hours with two digits; `:82-96` AM/PM under the time in 12-hour mode, a quarter of the clock size, at half opacity.
- Add: "The battery text has a lightning-bolt icon in front of it, 2.5 times the text size, in the same colour. The date reads like "Sunday, Jan 5" (English) and sits above the time; the time shows two-digit hours; in 12-hour mode "AM" or "PM" appears below it at a quarter of the clock's size and half opacity."

### M10. "Atlas profiling overlay" (General behaviour, Matrix only)

- `src/qml/settings/settings/chargingscreen/GeneralBehavior.qml:331` `title: qsTr("Atlas profiling overlay")` (default off, `src/ui/screensaverconfig.h:310`); `src/qml/components/themes/MatrixTheme.qml:112-133` draws a green 9 px timing strip at the top.
- Add (to the settings list, or a note that it is left out): ""Atlas profiling overlay" (off): a developer switch that shows the glyph-image build timings at the top of the screen. A port can leave it out."

Completeness of the settings list: every Matrix setting in `src/ui/screensaverconfig.h` that has a row on a settings page appears in the document except "Atlas profiling overlay" (M10). `charging/matrixColor` has no settings row (it is only a fallback colour for an unknown colour mode, `src/ui/glyphatlas.cpp:142`) and `charging/matrixLastDirection` is the stored remembered direction; neither needs a row in the document.

## Could not verify

- Fonts: that the 23 KB Noto subset holds all 46 katakana and the digits. The file is binary (`deploy/config/NotoSansMonoCJKjp.otf`, 23,640 bytes; its licence file names the SIL Open Font License, both checked); the glyph coverage cannot be read with text tools. If the font fails to load, the code falls back to the system monospace font (`src/ui/glyphatlas.cpp:65-66`).
- "slightly dimmer" (Brightness pulse) and "a little brighter still" (Reverse glow): the code values are fixed (level 2 of the fade, i.e. `fade²` = 0.77 at the default fade; reverse glow 0 to 2 levels brighter than the flicker, `src/ui/glitchengine.cpp:304`), but whether the wording fits is a judgement, not a fact.

## Checked and correct

Counts of claims (a table cell with a range, step, default and effect counts as one claim per fact checked) found to match the code, per section:

- How the rain is drawn: 21
- Appearance settings (incl. Colours, Fonts): 24
- Direction, Auto-rotate and steering: 15
- Rain layers, Color layers and depth glow: 32
- Glitch and Chaos effects: 24
- Messages and subliminal messages: 22
- Tap effects: 17
- Buttons, touch and the touch slider: 14
- Overlays: clock, date and battery: 16

All worked examples were recomputed and match: grid 36 × 65 at font 16; fade 0.80–0.96 and 0.88 at 60; afterglow 64 ticks (3.2 s) at Glow fade 50; tick 250 / 50 / 25 ms; Trail length 5 / 83 / 180; Rotation speed full turn 31.4 s / 10.5 s / 3.1 s; Trail bend 0.08 / 0.37 / 0.75; Color layers 0.8–1.2 at Intensity 50; Chaos 1,237 ticks (61.9 s) at 50 and 50 ticks (2.5 s) at 100; Stream spawn 5–8 streams of 5–14 cells at the defaults; hiding threshold level 10 of 16 = the first 10 cells at the default fade. The code-comment trap named in the brief ("slow to 25%", `ChargingScreen.qml:636`) is not repeated in the document: it says three times slower, which matches `src/ui/matrixrain/inputhandler.cpp:104` `m_item->startTimerAt(m_item->speedIntervalMs() * 3);`.



