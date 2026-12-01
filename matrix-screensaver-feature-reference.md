# Matrix screensaver: feature reference for a Kodi port

Nov 28, 2026

## What this covers

This lists every feature of the Matrix rain screensaver in the custom UI for the Unfolded Circle Remote 3, as the code stands in the coming v1.6.6 (test build 1.6.5-autorotate1, not released yet). It is written so that a Kodi screensaver can copy the same look and behaviour.

- **In scope:** the Matrix theme, and the parts of the screensaver around it that Matrix uses: overlays, input, opening and closing. The four other themes (Starfield, Minimal, Analog, TV Static) are left out.
- **Settings** are listed with their range, their default and what they do. Quoted names are the labels in Settings → Screensaver.
- **Numbers** (rates, chances, timings) come from the code, so a port can reproduce the look and not only the idea.
- **Paths** such as `src/ui/rainsimulation.cpp` are relative to the remote-ui fork's repository, which is GPL-3.0.

## How the rain is drawn

The rain is a grid of characters. Streams are heads that walk across the grid, and each frame draws grid characters at one of a few brightness levels. Everything else in this document is a variation on these rules.

### The grid

- A cell is a square of `int(font size × 0.85)` pixels. Columns = width / cell, rows = height / cell. On the remote the rain fills 480 × 800 px (its own log of 2026-11-28; the desktop simulator has 480 × 850), so font size 16 gives cells of 13 px and a grid of 36 × 61.
- Characters are placed every width / columns and height / rows pixels, so the pixels left over are spread evenly (13.33 × 13.11 px on the remote).
- Each character is drawn centred in a square as tall as a line of the font, and at least the font size. That square starts at the cell's top-left corner and is larger than the cell, so neighbours overlap.
- Every cell holds one random character of the chosen set. The whole grid is filled when the rain starts.
- A cell is drawn only while a stream's trail covers it, or while it still glows after a head has passed.

### Streams

| Rule | Value |
| --- | --- |
| How many | max(columns, rows) × density. Diagonal rain: (columns + rows) × density. Never more than 3 × max(columns, rows). |
| Trail length of one stream | Random between half of the Trail length value and the full value, at least 4 cells. |
| One tick | The head moves one cell in its direction, writes a new random character into that cell and marks it fresh. |
| End of a run | When the whole trail has left the grid, the stream waits 2 to 15 / speed ticks, then enters again. |
| Re-entry | Up, down, left, right: at the entry edge, up to half a screen-length before it. Diagonals: at a random cell of the two entry edges, up to half of that cell's diagonal run across the screen before it. |
| At the start | Heads are spread from two screen-lengths before the entry edge to one screen-length past it, so the rain does not begin as one line. |
| Lanes | For up, down, left and right rain each stream owns a column or a row. Lanes are given out in golden-ratio order, so the screen fills evenly. With fewer streams than lanes, each re-entry takes the next lane, so every column and row rains over time. |
| Speed | One cell per tick. Fixed diagonal rain moves one column and one row per tick, which is about 1.4 cell lengths. |

### Brightness

- **Levels:** 16 per colour for the single colours, 8 for Rainbow, 6 for Rainbow+ and Neon. Level `b` is the base colour × `fade^b`.
- **Fade:** `fade = 0.76 + 0.002 × Trail fade`, so 0.80 to 0.96, and 0.88 at the default of 60.
- **Along a trail:** a cell at distance `d` from the head uses level `round((1 − fade^d) × (levels − 1))`. The head is always at full brightness.
- **Invert trail:** the distance is counted from the tail end, so the tail is the bright end.
- **Afterglow:** each cell has an age, in ticks since a head last wrote it. A cell under no trail is drawn at the level for `d = age` while `age < 128 × Glow fade / 100` (at least 4). At the default of 50 that is 64 ticks, about 3 seconds. Glow fade 0 switches the afterglow off.
- **Afterglow colour:** a cell does not remember which stream passed. In Rainbow, Rainbow+ and Neon the afterglow is drawn in the first hue of the set, a red, whatever the stream's hue was. With Color layers on it is drawn in the plain base colour, without the stream's tint.

### Timing and drawing

- **Tick interval:** `50 ms / speed`, kept between 25 and 300 ms. `speed = Animation speed / 50`, so 250 ms at 10, 50 ms at the default of 50 and 25 ms at 100.
- **One step per tick.** The simulation runs on a timer, and the screen is redrawn after each step.
- **Drawing:** every character is rendered once into a texture atlas, one image per character, brightness level and colour. A frame is one draw call of textured squares. No text is laid out while the rain runs.
- **In the dark:** the timer stops while the display is off, and nothing is drawn.

## Appearance settings

Ten settings shape the basic rain. All of them apply at once, while the rain runs. Color, Characters, Font size and Trail fade rebuild the glyph images, and these four and Column density start the streams over. Animation speed, Trail length, Invert trail, Head glow and Glow fade change the running rain without a restart.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Color" | 9 swatches | Green | Six single colours and three multi-hue modes, listed below. |
| "Characters" | Kana, ABC, 01, 123 | ABC | Kana: 46 katakana plus 0–9. ABC: A–Z plus 0–9. 01: binary. 123: 0–9. |
| "Font size" | 10–60 (1) | 16 | Character size in pixels. The cell is `int(size × 0.85)`. |
| "Animation speed" | 10–100 (5) | 50 | `speed = value / 50`, so 0.2 to 2.0. Sets the tick interval. |
| "Column density" | 20–500 (5) | 70 | `density = value / 100`. Sets the number of streams, not the grid spacing. |
| "Trail length" | 5–100 (5) | 50 | Longest trail in cells: `round(5 + 175 × (value − 10) / 90)`, at least 5. That is 5 cells at 10, 83 at 50 and 180 at 100. |
| "Trail fade" | 20–100 (5) | 60 | `fade = 0.76 + 0.002 × value`. Higher keeps more of the trail bright. |
| "Invert trail" | switch | off | Bright tail and dim head. |
| "Head glow" | switch | on | No visible effect: the head is drawn at full brightness either way. A port can leave it out. |
| "Glow fade" | 0–100 (5) | 50 | How long a cell keeps glowing after the trail has passed. 0 is no afterglow. |

### Colours

| Mode | Colour |
| --- | --- |
| Green | `#00ff41` |
| Blue | `#00b4d8` |
| Red | `#ff0040` |
| Amber | `#ffbf00` |
| White | `#ffffff` |
| Purple | `#bf00ff` |
| Rainbow | 12 hues evenly round the colour wheel, full saturation, lightness 0.5 |
| Rainbow+ | 24 hues evenly round the wheel, same saturation and lightness |
| Neon | 24 picked hues at lightness 0.75 (yellows 0.85), skipping the brown range: 0, 15, 55, 60, 75, 90, 110, 130, 150, 170, 180, 195, 210, 225, 240, 255, 270, 285, 300, 315, 330, 340, 350 and 355 degrees |

In the three multi-hue modes each stream has one hue for its whole trail. For up, down, left and right rain the hue comes from the stream's lane; for diagonal and turning rain it comes from the stream's number in the list. Either way the golden ratio spreads the hues, so neighbours differ.

### Fonts

Kana needs a font with katakana. The remote ships a 23 KB subset of Noto Sans Mono CJK JP for this (SIL Open Font License). The subset holds 0–9, A–Z and the katakana from U+30A0 to U+30EF, so two of the set's 46 katakana, ヲ and ン, are not in it; what is drawn in their place was not checked. The other three sets use the system's monospace font. Hidden messages are always drawn with A–Z, 0–9 and space, whatever the rain's character set is.

## Direction, Auto-rotate and steering

The rain falls in one of eight directions, can turn through the full circle on its own, and can be steered by hand while it shows. A direction taken by hand does not restart the rain: each stream turns gradually, which draws curved trails.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Direction" | Down, Up, Left, Right and the four diagonals | Down | The fixed direction. Greyed out while Auto-rotate is on. Changing it starts the streams over. |
| "Auto-rotate" | switch | off | The direction turns continuously through 360°. |
| "Rotation speed" | 10–100 % (5) | 30 % | Angle added every 50 ms: `0.01 + (value − 10) × 0.001` radians. A full turn takes 31 s at 10 %, 10.5 s at 30 % and 3.1 s at 100 %. |
| "Trail bend" | 5–100 % (1) | 13 % | How fast each stream turns to the new direction: `0.02 + (value − 5) × 0.00768` per tick. That is 0.08 at 13 %, 0.37 at 50 % and 0.75 at 100 %. Higher gives tighter curves. |
| "DPAD interactive" | switch | on | The remote's buttons steer the rain (see Buttons, touch and the touch slider). |
| "Remember direction" | switch | on | The last direction steered by hand is stored and used at the next opening, while Auto-rotate is off. |

### How turning works

- **Two modes.** With a fixed direction every stream shares one direction and enters at the opposite edge. In turning mode each stream has its own direction, which chases a common target.
- **The turning rule,** once per tick and per stream: `direction += (target − direction) × bend`, then scale the direction back to length 1 and move the head by it. The head's cell is its position rounded.
- **Speed while turning.** A stream moves one cell length per tick in its own direction, so at 45° about 0.7 of a column and 0.7 of a row. Fixed diagonal rain is faster: a full column and row per tick.
- **Curved trails.** A trail is the list of cells the head has visited, up to 180 of them, so it keeps the curve the head took.
- **Re-entry while turning** depends on where the rain is heading at that moment. Within about 17° of straight up, down, left or right, a stream re-enters at a cell anywhere on the grid, so it appears in the middle of the screen. Those cells are taken in golden-ratio steps, and the step shares no divisor with the number of cells, so every cell gets its turn. At the angles in between, about 61 % of a full turn, a stream re-enters at a random cell of the two edges the rain comes from, as fixed diagonal rain does.
- **Auto-rotate.** The target is `(sin a, cos a)`. The angle `a` starts at 0, straight down, and grows by the rotation rate every 50 ms: down, right, up, left.
- **Rain layers** follow the same target, all three of them.

### Steering by hand

- A direction taken by hand (a button or a touch zone) switches to turning mode with that direction as a fixed target. The rotation stops and every stream bends to the new direction.
- It holds until OK is pressed twice or the screensaver closes.
- After OK twice: with Auto-rotate on, the rotation goes on from the angle where it stopped. With Auto-rotate off, the rain returns to the Direction setting and the streams start over.
- With Auto-rotate on, the screensaver always opens rotating. A remembered direction is used at the opening only while Auto-rotate is off; OK twice forgets it.

## Rain layers, Color layers and depth glow

Three separate effects give the rain depth. All are off by default, and they can be combined. Changing Rain layers, Color layers, Intensity or Overlay mode starts the streams over.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Rain layers" | switch | off | Three rain grids at different character sizes, drawn over each other. |
| "Color layers" | switch | off | Each stream gets its own depth: a colour tint, a speed and a trail length. |
| "Intensity" (Color layers) | 10–100 (5) | 50 | How far the streams' depths spread. |
| "Overlay mode" (Color layers) | switch | off | Only about 30 % of the streams get a depth; the rest stay normal. |
| "Depth glow" | switch | off | Afterglow characters shrink as they fade. No effect while Rain layers is on. |
| "Min size" (Depth glow) | 10–90 % (5) | 40 % | The size a character has shrunk to when its glow ends. |

### Rain layers

Each layer is a complete rain of its own, with its own grid and streams. All three advance one cell per tick, so the far layer moves fewer pixels per second and the near layer more.

| Layer | Character size | Streams | Trail length | Pause between runs | Brightness |
| --- | --- | --- | --- | --- | --- |
| Far | 65 % | 35 % of the density | 50 % | twice as long | 30 % |
| Mid | 100 % | the set density | 100 % | normal | 100 % |
| Near | 135 % | 25 % of the density | 120 % | two thirds | 100 % |

- **Character size:** the font size times the layer's percentage, rounded, and never under 8 px.
- **Hiding:** a near character hides the mid and far characters behind it, and a mid character hides the far ones, while it is brighter than 30 % of a head. That is about the first 10 cells of a trail at the default fade; fainter tails stay see-through. A character counts as behind when its centre lies inside the nearer character's ink: 0.85 × 0.85 of the font size for kana, 0.55 × 0.85 for letters and digits.
- **Only the mid layer** shows glitches, Chaos events, messages, subliminal messages, tap effects and the OK button's burst. Its glitch trails, messages, squares and rings are drawn last, in front of the near layer.
- **Afterglow** exists on the mid layer only. The far and near layers show their trails and nothing after them.
- **Direction** is shared: all three layers fall, turn and are steered together.

### Color layers

Each stream gets a depth factor when it enters: a random number from `1 − r` to `1 + r`, with `r = Intensity / 100 × 0.4`. At the default Intensity of 50 that is 0.8 to 1.2.

| The depth factor changes | How |
| --- | --- |
| Speed | The head moves `factor` cells per tick, so streams drift past each other. |
| Trail length | Multiplied by the factor. |
| Colour | Below 1 the colour shifts towards dim teal (0, 0.55, 0.65) and darkens. Above 1 it shifts towards bright chartreuse (0.5, 1.0, 0) and brightens slightly. At 1 it is the base colour. |
| Far streams (factor below 0.93) | Drawn 0.35 of a column to the right, never at their brightest levels, and with a gentler fade. |
| Near streams (factor above 1.07) | A steeper fade. |
| Overlap | Streams fall into three bands: far (factor below 0.93), normal, and near (above 1.07). Where two streams share a cell, the one in the nearer band is drawn on top. Within one band the farther stream keeps the cell and the other is not drawn there. |

The shift towards teal or chartreuse grows with Intensity: none at 10, full at 100. In the multi-hue colour modes each stream picks a random hue every time it enters, shifted with its depth by up to a quarter of the colour wheel at full Intensity: far streams one way, near streams the other.

The trail is the head's cells over its last ticks, one per tick. A stream with a factor below 1 sometimes stays on a cell for two ticks, so its trail covers fewer cells than its length. One above 1 sometimes skips a cell and leaves a gap. The fade along the trail counts ticks, not cells.

### Depth glow

A glowing cell is drawn smaller the older it is: from full size when fresh down to "Min size" when its glow ends, centred in its cell.

## Glitch and Chaos effects

Glitches are small random faults in single streams, on by default. Chaos events are rare, screen-wide bursts, off by default. Switching "Glitch effect" off stops both.

### Glitches

"Glitch effect" (on) with "Glitch intensity" from 5 to 80 in steps of 5, default 30. Below, `rate` is that value. Chances are per stream and per tick, unless the row says otherwise.

| Glitch | Own switch | Chance | What happens |
| --- | --- | --- | --- |
| Character swap | no | 2 tries per tick, each `rate` % | One random cell of the stream's trail gets a new random character. |
| Brightness flicker | no | `rate / 3` % per trail cell and frame | The cell is drawn half the brightness range brighter for that frame. |
| Reverse glow | "Reverse glow" (on) | `rate / 4` % per trail cell and frame | The same for cells more than 2 cells behind the head, with up to 2 levels more. |
| Column flash | "Column flash" (on) | `rate / 300` | The whole stream is drawn at full brightness for 1 or 2 ticks. |
| Column stutter | "Column stutter" (on) | `rate / 200` | The stream stands still for 2 to 5 ticks. |
| Direction change | "Direction change" (on) | `frequency / 400` | A glitch trail shoots off from a random cell of the stream's trail. |

### Glitch trails

A glitch trail is a short streak at full brightness that moves through the rain in a straight line and puts a new random character into every cell it enters. It appears at once at its full length, reaching back from its start cell, and vanishes at once when its life ends. Direction change, Scatter and the tap's Scatter burst all make them. Direction change and Scatter add none while 200 exist; the tap's Scatter burst and the screen wipes fill the list up to 300.

| Setting (Direction change) | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Frequency" | 5–80 (5) | 30 | How often streams send one off. |
| "Trail length" | 3–30 (1) | 5 | Length in cells: half of it (at least 3) plus a random part up to the full value. |
| "Glitch directions" | 8 switches | all on | Which of the eight directions a trail may take. At least one stays on. |
| "Trail fade" | 0–100 (5) | 20 | Extra life: a trail lives its length plus `value / 5` ticks, counted from the moment it appears, whether it moves or not. |
| "Trail speed" | 10–100 (5) | 50 | A trail moves one cell every `100 / value` ticks, rounded down: every 10th tick at 10, every 3rd at 30, every 2nd from 35 to 50, and every tick from 55 to 100. |
| "Random color" | switch | off | In the multi-hue colour modes a trail takes a random hue. Otherwise it keeps its stream's hue. |

Every glitch trail moves on this one Trail speed clock: Scatter's and the tap's too, and also while Direction change is off. Only screen-wipe streaks have a speed of their own. At the defaults a Direction change trail is 3 to 7 cells long, lives 7 to 11 ticks and moves 3 to 6 cells in that time.

### Chaos events

"Chaos events" (off) shows only while Glitch effect is on. One timer starts a random enabled event; no new one starts while one plays. With a 15 % chance a second type is drawn from the enabled ones and plays at the same time. It can be the same type again, so two different types play together about 12 % of the time with the default five.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Frequency" | 5–100 (5) | 50 | Ticks between events: `2400 − (value − 1) × 2350 / 99`, give or take an eighth. About 62 s at 50 and 2.5 s at 100, at the default speed. |
| "Intensity" | 5–100 (5) | 50 | `scale = value / 50`. Multiplies the durations and counts below. |

| Event | Switch default | What happens |
| --- | --- | --- |
| "Surge (flash)" | on | Every stream is drawn at full brightness for 8 to 15 ticks × scale. |
| "Scramble (mutate)" | on | Every character on the screen changes on every tick for 10 to 17 ticks × scale. The streams flash for the first ticks so it shows. |
| "Freeze (stutter)" | on | Every stream stands still for 15 to 30 ticks × scale. |
| "Square burst" | on | `1 + 2 × scale` squares at random places. Each is a square outline around its centre that moves out one cell per tick, until its distance from the centre is "Square size" (2–10, default 5) plus a random 0 to size − 1 cells. At the default that is a square 11 to 19 cells wide. Cells on the outline light up for two ticks and change character. |
| "Ripple" | on | The same number of rings, each growing to a radius of 6 to 13 cells. |
| "Screen wipe" | off | Short horizontal streaks, 3 to 7 cells long, on about three rows in four, cross the screen from a random side, edge to edge. "Wipe speed" 50–600 % (25), default 100 %: at 100 % a streak moves one cell every second tick. |
| "Scatter (burst)" | on | 50 to 100 glitch trails start at random cells. Each takes any of the eight directions (Glitch directions does not apply), is half the "Scatter trail length" (at least 3) plus a random part up to the full value long, lives that many ticks plus 8, and has a random hue in the multi-hue modes. It has a timer of its own: "Scatter frequency" 5–100 (5), default 50, with the same formula as Frequency. "Scatter trail length" 3–40 (1), default 8. |

Outline cells of squares and rings are drawn at full brightness. In the multi-hue modes they take the first hue of the set, not a hue of their own.

## Messages and subliminal messages

The rain can spell out words that the user typed. Hidden messages appear bright and stay readable for two seconds; subliminal messages are brief and easy to miss. Both use the same list of words.

### Hidden messages

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Hidden messages" | switch | on | Turns the timed messages on and off. Nothing shows until the text box has text, and the text box shows only while this switch is on. Subliminal messages and the tap effect "Show message" use the same text and keep working while it is off. |
| Text box | words separated by commas | empty | Each entry is one message. Letters are shown in capitals; only A–Z, 0–9 and space are drawn. |
| "Message interval" | 5–60 s (5) | 10 s | Time between two messages. |
| "Random order" | switch | on | A random message each time. Off: in the order typed. |
| "Message direction" | H →, ← H, V ↓, ↑ V, Rain | H → | Left to right, right to left, top to bottom, bottom to top, or along the rain. |
| "Surrounding flash" | switch | on | The eight cells around each letter brighten for 13 ticks, in the first hue of the set in the multi-hue modes. |
| "Brightness pulse" | switch | on | The letters alternate: two ticks at full brightness, two ticks at brightness level 2 (0.77 of full at the default fade). |

- **Placement:** centred along its own direction, on a random row (or column for vertical messages).
- **Spacing:** horizontal messages use a tighter letter step than the grid, `font size × 0.55`, so words read as words. Vertical messages use the grid's row step.
- **Duration:** 40 ticks at full brightness, which is 2 s at the default speed. The rain does not overwrite those cells meanwhile.
- **Rain direction:** horizontal when the rain runs left or right, vertical otherwise, and always in reading order. ← H and ↑ V place the letters in reverse order; letters are never mirrored.
- **Colour:** in the multi-hue modes a message gets one random hue.

### Subliminal messages

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Subliminal messages" | switch | off | Uses the Hidden messages text. |
| "In-stream injection" | switch | on | One message is written into the trail of one stream, a letter per cell, starting two cells behind its head. |
| "Overlay spanning" | switch | on | One message is laid across the screen horizontally, centred on a random cell of a random stream's trail. |
| "Flash mode" | switch | off | In-stream letters are drawn at full brightness. An overlay stays 40 ticks. |
| "Interval" | 1–30 s (1) | 5 s | Time between two subliminal messages. |
| "Duration" | 2–40 ticks (1) | 8 | How long in-stream letters stay. An overlay stays half as long, at least 3 ticks. |

- With both kinds on, each message uses one of the two at random.
- In-stream needs a stream whose trail is at least two cells longer than the message. Without Flash mode the letters have the trail's own brightness, which is what makes them subliminal.
- When an in-stream message ends, its cells get random characters again.
- The Subliminal rows appear on the settings page once the text box has text, whether Hidden messages is on or off.

## Tap effects

A tap on the rain plays up to eight effects at the tapped cell. "Enable tap effects" (on by default) is the master switch; each effect has its own switch below it. Kodi has nothing that could trigger them (see What is specific to the remote).

| Effect | Default | Settings (range, default) | What happens |
| --- | --- | --- | --- |
| "Scatter burst" | on | "Trail count" 10–50 (25), "Trail length" 2–15 (6) | Glitch trails explode from the tap in random directions: three quarters of the count plus a random part up to half of it. Each lives its length plus 6 ticks. |
| "Flash shockwave" | on | none | Streams whose head is near the tap flash at full brightness, longer the closer they are: 10 ticks at the tap, fewer further out. |
| "Character scramble" | on | none | The cells around the tap get new random characters. |
| "Stream spawn" | on | "Spawn count" 2–12 (6), "Spawn length" 3–20 (10) | Short streams fly out of the tapped cell in up to eight directions. A tap starts 5 to 8 of them at the defaults, with trails of 5 to 14 cells. |
| "Show message" | on | none | One of the hidden messages appears centred on the tap, on the tapped row, for 40 ticks. Nothing until a message has been typed. |
| "Square burst" | on | "Square size" 2–10 (5) | A square outline grows from the tap, sized as under Chaos events. |
| "Ripple" | on | none | A ring grows from the tap to a radius of 6 to 13 cells. |
| "Screen wipe" | off | "Wipe speed" 50–600 % (100 %) | Streaks sweep from the edge on the tapped side to the other edge. |
| "Randomize" | off | "Chance" 10–90 % (50 %) | Each enabled effect plays only with that chance. At least one always plays. |

### Details a port needs

- **Reach:** "near the tap" is `max(3, min(columns, rows) / 6)` cells in each direction. The scramble uses half of that, at least 2.
- **Stream spawn** streams keep their own direction while the rain turns, flash for their first 3 ticks, and are never re-used: each ends when its trail has left the screen. At most 15 fly at a time. A safety limit ends one after `columns + rows + trail length` moves.
- **Scatter burst** trails start at the tapped cell and move on the Trail speed clock of Direction change (see Glitch trails).
- **Colour:** in the multi-hue modes each effect of a tap picks one random hue for all its trails or streams, so the effects of one tap usually differ. Squares and rings are drawn in the first hue of the set.
- **Rain layers:** tap effects play on the mid layer only.
- **Limits:** at most 300 glitch trails and 10 squares or rings exist at once; extra ones are dropped.

### When a tap plays them

- With "Double-tap to close" on (the default) and "Touch directions" off, a single tap plays the effects after 0.3 s, once it is clear that no second tap follows. A double tap closes the screensaver.
- With "Touch directions" on, every edge-zone tap and the first two centre taps play them at once.
- With both off, a single tap closes the screensaver, so no effect plays.

## Buttons, touch and the touch slider

The Matrix rain is interactive: nine buttons steer it, taps play effects, and a slide changes its speed. Every other button closes the screensaver. None of this section can be mirrored on Kodi, where every key ends the screensaver (see What is specific to the remote).

### Buttons

These work while "DPAD interactive" is on (the default). With it off, all nine close the screensaver like any other button.

| Button | What it does |
| --- | --- |
| D-pad up, down, left, right | Holds the rain in that direction. |
| VOLUME + / VOLUME − | Up-left / down-left. |
| CHANNEL + / CHANNEL − | Up-right / down-right. |
| OK, one press | A burst, 0.3 s after the press, once it is clear that no second press follows: a Chaos event when Chaos events is on, otherwise every stream flashes at full brightness for 8 ticks. Nothing while Glitch effect is off. |
| OK, two presses within 0.3 s | Restore: back to Auto-rotate, or to the Direction setting. It also forgets the remembered direction. |
| OK, held | After 0.3 s the one-press burst plays. After 0.5 s the rain runs at a third of its speed until the button is let go. |
| Any other button | Closes the screensaver when the button is let go. |

### Touch

| Gesture | Needs | What it does |
| --- | --- | --- |
| Single tap | "Double-tap to close" on (default), "Touch directions" off | Plays the tap effects after 0.3 s. |
| Double tap | "Double-tap to close" on, "Touch directions" off | Closes the screensaver. |
| Single tap | "Double-tap to close" off, "Touch directions" off | Closes the screensaver. |
| Tap on an edge zone | "Touch directions" on (off by default) | The screen is a 3 × 3 grid. Each of the eight outer zones turns the rain towards it and plays the tap effects. |
| Taps on the centre zone | "Touch directions" on | Counted while each follows the last within 0.4 s. Taps 1 and 2 play the tap effects at once and act as an OK press: a lone one gives the OK burst 0.3 s later, and two within 0.3 s count as OK twice and restore the direction. Tap 3 restores the direction. Tap 4 closes the screensaver. |
| Swipe up or down | "Touch directions" and "Swipe speed" on | Changes Animation speed by 1 per 10 px of swipe, within 10 to 100. Up is faster. |
| Finger held still | no setting | After 0.5 s the rain runs three times slower; after 1.5 s it stops. Lifting the finger resumes it. |

A finger that moves more than 30 px in any direction makes a swipe; less makes a tap.

### Touch slider

With the remote's own "Touch slider" setting on, and with "DPAD interactive" and "Touchbar speed" on (both defaults), a slide along the touch slider changes Animation speed: one unit for every 3 units of the slider's own scale, within 10 to 100. A slide towards the VOLUME − end makes the rain faster. A red "Speed: NN" label near the bottom shows the new value for 1.2 s. The rain keeps moving while the speed changes.

## Overlays: clock, date and battery

Two overlays can sit on top of the rain: a clock with an optional date, and the battery level. They are drawn over the rain and take no part in it.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Show clock" | switch | off | Shows the time over the rain. |
| "Charging only" (clock) | switch | off | Shows the clock only while the remote is on its charger. |
| "Font" | Poppins, Space Mono | Poppins | The clock's font. |
| "Color" | 7 solid colours and 3 rainbow gradients | white | The clock's colour. |
| "Size" | 24–96 (4) | 48 | The clock's size in pixels. |
| "24-hour clock" | switch | on | 24-hour or 12-hour time. |
| "Show date" | switch | off | Adds the date to the clock. |
| "Date size" | 12–40 (2) | 20 | The date's size. |
| "Date color" | 7 solid colours and 3 rainbow gradients | light grey | The date's colour. |
| "Position" | Top, Center, Bottom | Top | Where the clock sits. Top and Bottom are 15 % of the screen's height from the edge. |
| "Show battery" | switch | on | Shows the battery level at the bottom, centred, 40 px from the edge. |
| "Charging only" (battery) | switch | on | Shows it only while the remote is on its charger. |
| "Text size" | 16–48 (2) | 24 | The battery text's size. |

The battery text reads "NN% - Charging" while charging, "100% - Fully charged" once full, and "NN%" otherwise. Its colour follows the level: green, light green below 86 %, yellow below 61 %, orange below 31 %, red below 16 %. A lightning-bolt icon stands in front of the text, 2.5 times the text size, in the same colour.

The date reads like "Sunday, Jan 5", in English, and sits 12 px above the time. The time always has two-digit hours, as in "09:05". In 12-hour mode "AM" or "PM" stands below the time at a quarter of the clock's size and half opacity.

One more switch is left out of this document: "Atlas profiling overlay" (off by default), a developer aid that prints the build timings of the glyph images in small green text at the top of the rain.

## When it opens and closes, and the screen-off animations

On the remote the screensaver is tied to the charger and to the display's power states. These rules belong to the remote more than to the rain, but they shape how the rain is seen.

### Opening

| Trigger | Setting (range, default) | What happens |
| --- | --- | --- |
| Put on the charger | none | The screensaver opens, with a dock chime. |
| No input, off the charger | "Idle screensaver" (off), "Idle timeout" 15–55 s (45 s) | Opens after that long without a button, a touch or the touch slider. |
| Closed while on the charger | "Run after dismissal while docked" 5–120 s (60 s) | Comes back that long after it was closed. |

### Closing

- A double tap or a button closes it (see Buttons, touch and the touch slider).
- "Close on wake" decides whether it also closes by itself: **Never** (the default) keeps it until the user closes it, **Undocked** closes it soon after the remote is lifted off its charger, **Always** closes it on every wake.

### Display off and wake

- While the display is off the rain's timer is stopped, so the rain uses no processor time.
- At a wake from display-off the rain starts fresh: every cell gets a new random character and every stream enters again.
- A screensaver that opens while the display is off stays still until the display comes on.

### Screen-off animations

A short animation plays on the screensaver just before the display switches off. It is timed to end 250 ms before the switch-off, and a wake cancels it.

| Setting | Range (step) | Default | What it does |
| --- | --- | --- | --- |
| "Screen off animations" | switch | on | The whole feature. |
| "Fire when undocked" | switch | off | Also plays when the remote is off its charger. |
| "Style" | nine styles | Theme | See below. With "Theme", Matrix draws nothing: it has no effect of its own. |
| "Animation length" | 300–4500 ms | 800 ms | How long the drawn styles play. |

| Style | What it draws |
| --- | --- |
| Fade | A plain fade to black. |
| Flash | A white flash in the first 40 %, then a fade to black, like an old TV switching off. |
| Iris | An oval black mask closes from the edges to the centre, with a soft edge. |
| Wipe | A black rectangle sweeps from top to bottom. |
| Wave | A soft cyan wave travels from top to bottom and dims everything behind it. |
| Genie | The picture shrinks towards the middle of the bottom edge and fades out. |
| Pixels | The picture breaks into bigger and bigger blocks, from 0.5 % to 8 % of the screen's width, then fades to black. |
| Dissolve | The picture turns into noise, then the noise fades to black. |
| Theme | The theme's own effect. Only two other themes have one. |

Fade, Flash, Iris, Wipe and Wave are drawn over the rain. Genie, Pixels and Dissolve work on a captured image of the rain.

## What is specific to the remote, and what a Kodi version has to decide

The rain itself carries over as it is: the grid, the streams, brightness, directions, layers, glitches, Chaos events and messages are plain arithmetic with no tie to the remote. What does not carry over is everything the user does while it shows: on Kodi the first key press ends the screensaver.

This section was checked on 2026-11-28 against Kodi's own source code, version 21.3, the version on the Kodi box. The development branch for Kodi 22 behaves the same on every point below.

### What Kodi gives a screensaver

- **Three calls, nothing else.** Kodi tells the add-on to start, calls it once per frame to draw, and tells it to stop. The add-on can ask for the screen's position, size and pixel ratio. No call hands it a key press, a mouse click or a touch, and there is no warning before the stop.
- **Every key ends it.** Kodi ends the screensaver first and then drops the key, so the add-on never sees it and the menu behind does not act on it either. The same goes for mouse movement and for remote-control commands sent over the network.
- **A few keys end it and still act:** keys mapped to volume up, volume down, mute, the power and shutdown functions, or to starting an add-on or script.
- **Kodi decides when it starts:** after "Wait time" (1 to 60 minutes, default 3) without input. Not while a video plays. Not while audio plays, with "Disable screensaver when playing audio" on (the default). While a video is paused, Kodi's own Dim takes its place, with "Use dim if paused during video playback" on (the default).
- **Kodi decides when it stops:** on any input, when a video starts playing, and when "Put display to sleep when idle" runs out (off by default). In that last case the display sleeps first and the screensaver is stopped right after.
- **Every showing starts from scratch.** Kodi creates the screensaver anew each time, and the add-on reads its settings then. Nobody can change a setting while it shows, because opening the settings ends it.

### Feature by feature

| Feature on the remote | On Kodi | Why, or what replaces it |
| --- | --- | --- |
| The rain: grid, streams, brightness, afterglow, colours, characters | Carries over | The add-on draws it itself with the graphics card. |
| Direction, Auto-rotate, Rotation speed, Trail bend | Carries over | As settings. |
| Rain layers, Color layers, Depth glow | Carries over | As settings. |
| Glitches, glitch trails, Chaos events | Carries over | They run on timers and chance, with no input. |
| Hidden and subliminal messages | Carries over | The text is typed in the add-on's settings. |
| Steering with the d-pad, VOLUME and CHANNEL; "DPAD interactive"; "Remember direction" | Not possible | The key ends the screensaver. |
| OK button: burst, OK twice, hold to slow | Not possible | The same. |
| Tap effects | No trigger | A key or a mouse click ends the screensaver. To decide: leave them out, or let them fire by themselves at random spots. |
| Touch zones, swipe, finger hold, touch slider | Not possible | No touch screen, and any input ends it. |
| A button closes it when let go | Kodi's rule | Every key closes it, at the press. |
| Clock and date overlay | Only if the add-on draws it | Kodi's add-on kit has no text drawing for a screensaver. The existing add-on has font code of its own for the rain's characters, but draws no clock. |
| Battery overlay | No counterpart | |
| Opening on the charger, Idle screensaver, Run after dismissal, dock chime | Replaced | Kodi's "Wait time" and its video and audio rules. |
| Close on wake, Undock delay | No counterpart | |
| Screen-off animations, display-off handling | Not possible | The stop comes without warning, and nothing is drawn after it. |
| Settings pages | Replaced | The add-on's own settings dialog, opened with "Settings" under "Screensaver mode". "Preview" there shows the result. |

### The Kodi add-on that already exists

A Kodi version of this rain is already installed on the Kodi box and selected as its screensaver: "Matrix Rain" (`screensaver.matrixrain`, version 1.0.0, built on 2026-05-23).

- **What it is.** The remote's own rain engine as it stood at v1.4.43 (May 2026), rewritten without Qt and wrapped in a compiled Kodi add-on that draws with OpenGL ES. Its project folder is on the Kodi box: `_Claude_projects/matrix_screensaver`.
- **Characters.** It has font code of its own and ships the same katakana font file as the remote, so it needs no ready-made character texture.
- **Settings.** About 60, read each time the screensaver starts.
- **Time.** Kodi passes no time to the draw call. The add-on keeps its own clock and makes at most one rain step per drawn frame.
- **State on 2026-11-28.** It started twice that day at 1920 × 1080 and ran about 40 minutes each time. Kodi's log shows five error lines at every start, for five tap settings the add-on still asks for and Kodi no longer knows. They do no harm.

### How the Kodi add-on compares with the remote today

The Kodi add-on has not followed the remote since v1.4.43. This compares it, on 2026-11-28, with the remote's code for v1.6.6.

**The same on both:** the streams and their trails, brightness and afterglow, the nine colour modes, the eight directions, the Auto-rotate turning rule, Rain layers, Color layers, Depth glow, the glitches, the Chaos events except Screen wipe, and hidden and subliminal messages. The oddities noted in this document, such as the afterglow's colour in the rainbow modes, are the same too, because it is the same code.

**On the remote, not on Kodi:**

| What | On the remote | On the Kodi add-on |
| --- | --- | --- |
| Rain in every column (v1.6.2) | With fewer streams than columns, each re-entry takes the next column, so every column rains over time. | A stream keeps its column for the whole showing. With "Density" under 100, and always on the far and near Rain layers, the same columns stay empty. At Density 100 the far layer rains in about one column in three and the near layer in one in four. |
| Rain layers hide what is behind (v1.6.2) | A lit nearer character hides the characters behind it. | All three layers are drawn through each other. |
| Screen wipe (v1.6.2) | Streaks sweep the screen from edge to edge. "Wipe speed" sets their pace. | Streaks start at a random column, cover at most the middle 40 rows and vanish after a few cells. No "Wipe speed". |
| Glitch trails and messages (v1.6.2) | A glitch trail leaves message letters alone. | A glitch trail that crosses a message replaces its letters with random characters. |
| Character sets | Kana, ABC, 01, 123. | Katakana, ASCII and Binary. "CJK (full)" draws the same as Katakana, and there is no digits-only set. |
| Clock and date overlay | Yes. | No. |
| Tap effects, steering, the OK button, touch, touch slider, screen-off animations | Yes. | Not possible on Kodi (see above). |

**Same feature, different result:**

| What | On the remote | On the Kodi add-on |
| --- | --- | --- |
| Slowest speed | 250 ms per step. | 150 ms per step: every "Speed" under about 17 looks the same. |
| Fastest speed | 25 ms per step, 40 steps a second. | At most one step per frame: on a 60 Hz screen 30 steps a second, so every "Speed" above about 75 looks the same. |
| Auto-rotate | Turns on its own 50 ms clock, whatever the Animation speed. | Turns once per rain step, so it turns faster or slower with "Speed". It matches the remote only at Speed 50. |
| Trail bend default | 13 %. | 30 %: curves about 2.6 times tighter. |
| Character spacing | Fixed at 85 % of the font size. | "Glyph spacing" 30–100 %, default 65 %. |
| Font for ABC, 01 and message letters | The system's monospace font. | The katakana font file, which also holds A–Z and 0–9. |
| Column density | 20–500 %. | "Density" 0–100 %. |
| Trail length | 5–180 cells, default 83. | 5–120 cells, default 25. |
| Trail fade | 0.80–0.96, default 0.88. | "Fade rate" 0.50–0.99, default 0.88. |
| Defaults | Glitch on, Screen wipe off, font size 16. | Glitch off, Screen wipe on, font size 28. |

**Only on Kodi:**

- "Glyph spacing", added because the remote's fixed spacing looked sparse at 1920 × 1080.
- A guard for the graphics card's largest texture, 4096 px on the Kodi box. At font size 28 it cuts Rainbow+ and Neon from 6 brightness steps to 4 so that the character image still fits.
- The character images are also saved on disk.

**Small faults in the Kodi add-on's settings:**

- "CJK (full)" is the same as Katakana.
- "Custom colour (hex ARGB)" has no effect: every colour mode in the list has its own colour.
- Some sliders go further than the engine accepts, and the extra range does nothing: "Direction trail speed" below 10, "Direction trail length" outside 3–30, "Square burst size" outside 2–10, the message "Interval" above 120 s and the subliminal "Interval" above 30 s.
- "Direction trail mask" is a number from 0 to 255 where the remote has eight switches.
- Three settings of a dropped plan for button control are still stored on the box, without effect.

### Screen size

The remote draws on 480 × 800 px in portrait; a television is landscape and far larger. Three things follow:

- **Cell count.** At font size 16 the remote has 36 × 61 cells. A 1920 × 1080 screen has 147 × 83 at the same size, between five and six times as many.
- **The 16,383 limit.** The remote can draw at most 16,383 characters in one frame, all layers together, because its draw call numbers the corners with 16-bit values. A grid with more cells than that gets fewer columns or rows, spread wider. The Kodi add-on carries the same limit, because it kept the remote's drawing code. With the Kodi box's settings (font size 28, Glyph spacing 64 %) only the far layer of Rain layers reaches it: it would have 17,052 cells and gets 167 columns where 174 would fit.
- **Defaults.** Font size, density and the tap and burst sizes were tuned for a small screen held in the hand. The Kodi add-on already uses defaults of its own for a television.

### Still to decide

- [ ] Bring the Kodi add-on up to the remote's rain? The gaps: rain in every column, layers that hide what is behind, Screen wipe from edge to edge with Wipe speed, glitch trails that spare messages, the slow speeds down to 250 ms, Auto-rotate on its own clock.
- [ ] Tap effects on Kodi: leave them out, or let them fire by themselves at random spots?
- [ ] Clock and date on Kodi: add them, or leave them out?
- [ ] Tidy the Kodi settings: "CJK (full)", "Custom colour", the slider ranges, a digits-only set, eight direction switches?
- [ ] The katakana font lacks ヲ and ン, on the remote and on Kodi: add them to the font file?

### Sources

Kodi 21.3, tag `21.3-Omega` of the repository xbmc/xbmc on GitHub:

- Keys end the screensaver and are dropped: [xbmc/input/InputManager.cpp, lines 573–581](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/input/InputManager.cpp#L573-L581). The keys that still act: [lines 699–721](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/input/InputManager.cpp#L699-L721). The mouse: [lines 134–141](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/input/InputManager.cpp#L134-L141).
- Remote-control commands over the network: [xbmc/interfaces/json-rpc/InputOperations.cpp, lines 30–57](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/interfaces/json-rpc/InputOperations.cpp#L30-L57).
- When it starts and stops: [xbmc/application/ApplicationPowerHandling.cpp, lines 115–223](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/application/ApplicationPowerHandling.cpp#L115-L223) and [lines 249–428](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/application/ApplicationPowerHandling.cpp#L249-L428).
- What a screensaver add-on is given: [the add-on kit's screensaver.h](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/addons/kodi-dev-kit/include/kodi/c-api/addon-instance/screensaver.h#L21-L48), [its documentation page](https://xbmc.github.io/docs.kodi.tv/master/kodi-dev-kit/group__cpp__kodi__addon__screensaver.html) and the screensaver window, [xbmc/windows/GUIWindowScreensaver.cpp](https://github.com/xbmc/xbmc/blob/21.3-Omega/xbmc/windows/GUIWindowScreensaver.cpp#L42-L108).
- The settings and their ranges: [system/settings/settings.xml, lines 4148–4187](https://github.com/xbmc/xbmc/blob/21.3-Omega/system/settings/settings.xml#L4148-L4187) and [lines 3543–3554](https://github.com/xbmc/xbmc/blob/21.3-Omega/system/settings/settings.xml#L3543-L3554).
- Matrix trails: [xbmc/screensaver.matrixtrails, branch Omega](https://github.com/xbmc/screensaver.matrixtrails/tree/Omega).

The Kodi add-on: its project folder on the Kodi box (`_Claude_projects/matrix_screensaver`, with README.md, PLAN.md, `matrixrain_core/` and `kodi-addons/screensaver.matrixrain/`), the installed add-on, its stored settings and Kodi's log of 2026-11-28. A copy of the compared files and the rule-by-rule comparison are in the remote's repository under `logs/kodi-matrix/` (`kodi_port_snapshot_2026-11-28/` and `port_vs_uc_core.md`).

Not checked: touch-screen input on Kodi, Kodi's wiki pages, which refuse automated reading, and how the Kodi add-on looks on the screen. Everything said about it here comes from its code, its settings and Kodi's log.

## Where each feature lives in the code

The rain's logic sits in four classes that know nothing about the remote, its screen or its settings pages, which makes them the natural starting point for a port. They use Qt's basic types (lists, strings, one timer) and take the cell size from the glyph atlas. Paths are relative to the repository.

| Feature | Files |
| --- | --- |
| Grid, streams, tick, directions, turning, tap effects | `src/ui/rainsimulation.h`, `src/ui/rainsimulation.cpp` |
| Glitches, glitch trails, Chaos events, squares, rings, wipes | `src/ui/glitchengine.h`, `src/ui/glitchengine.cpp` |
| Hidden and subliminal messages | `src/ui/messageengine.h`, `src/ui/messageengine.cpp` |
| Auto-rotate's angle and timer | `src/ui/gravitydirection.h`, `src/ui/gravitydirection.cpp` |
| Characters, colours, brightness levels, the texture atlas | `src/ui/glyphatlas.h`, `src/ui/glyphatlas.cpp` |
| Drawing one rain: trails, afterglow, Color layers, Depth glow | `src/ui/matrixrain/singlelayerrenderer.cpp` |
| Rain layers and the hiding rule | `src/ui/matrixrain/layerpipeline.cpp`, `src/ui/matrixrain/layerocclusion.h` |
| The item that ties it together: timer, settings, display off | `src/ui/matrixrain.h`, `src/ui/matrixrain.cpp` |
| Buttons: steering, OK button timings, restore | `src/ui/matrixrain/inputhandler.cpp`, `src/ui/screensaverInputPolicy.h` |
| Taps, zones, swipe, hold, touch slider, opening and closing | `src/qml/components/ChargingScreen.qml` |
| Settings: keys, defaults, value conversions | `src/ui/screensaverconfig.h`, `src/ui/screensaverconfig.cpp` |
| Settings pages: labels, ranges, steps | `src/qml/settings/settings/chargingscreen/` |
| Clock, battery and screen-off overlays | `src/qml/components/overlays/` |

Three more places help a port:

- **`test/matrixrain_preview/`** is a small program that runs only the rain in a window, without the rest of the UI. It shows the least code needed around the rain classes.
- **`test/matrixrain/test_matrixrain.cpp`** holds the rain's tests, about 300 of them. They pin many of the rules in this document and work as a checklist for a second implementation.
- **`SCREENSAVER-README.md`** is the user guide for every setting, and **`SCREENSAVER-IMPLEMENTATION.md`** is the design log with the reasons behind the rules.
