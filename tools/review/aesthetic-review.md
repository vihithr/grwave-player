# GRʷAVE Player: final aesthetic review (2026-12-04)

Live site https://vihithr.github.io/grwave-player/, headless Chrome 1280x720 (and 390x844 @2x), real-time playback.
The `browser` tool was unavailable (Kiro's Chromium not installed), so the shots come from `F:\GRʷAVE Player\tools\review\shoot.mjs` driving the live URL over CDP. State per shot is in `shots\log.json` and `shots\log-possessed.json`. Read-only review: no product code changed.

Coverage: all 10 scenes, all 4 archetypes, DORMANT (00, 05), AWAKE (01-04, 06, 11-13), MANIFEST (07-10, 14, 15). POSSESSED was not reached (see item 2).

| Rank | Scene / area | What is wrong | Suggested fix (likely file) | Effort | Safe < 15 min | Screenshot |
|---|---|---|---|---|---|---|
| 1 | Face: PLAY TIME | Lit and ghost segments are nearly the same brightness, so the time reads as `0?:?2` / `0?:0?` | Drop ghost-segment alpha to ~0.15 and draw lit segments in `kSlotHud` (`core\src\layouts\face.cpp`, play-time painter) | S | yes | 05, 06, 09 |
| 2 | Show: POSSESSED | Two clean runs of Possession Protocol stayed MANIFEST through the 1:17-1:36 climax (81, 84, 86, 90, 91, 96 s) | Check in a real browser first; if it repeats, check that the songmap finishes before the climax (`web\src\audio\songmap.js`, activation gate from 9df79b8) | M | no (verify first) | 07-10, 14, 15 |
| 3 | Landing (S-01, idle) | The `STANDBY // SUMMON A TRACK` box covers the CH2 label, the first thing a judge sees | Move the box down into the empty space between the CH1 and CH2 traces, or into the X/Y square (`core\src\layouts\stage.cpp:269`) | S | yes | 00 |
| 4 | Header HUD | The `// TRADITION` note disappears once the BAR readout shows (C-01, C-02), so the cultural context line is missing for most of play | Keep the tradition and drop `LU` first in the width fallback (`core\src\layouts\face.cpp:145-156`) | S | yes | 05, 08, 09, 10, 11 |
| 5 | Face: meter labels | The LO / MD / HI / COR / PAN / CLP labels are stacked so tightly that COR and PAN touch | Use 1 px more row pitch, or 3-letter labels on the meter rows only (`core\src\layouts\face.cpp`, meter block) | S | yes | all (e.g. 01) |
| 6 | S-08 SPECTRAL RECORD | The white beat-tick lines run through the bar labels 046 / 045 / 044 | Start the ticks right of the label column, or put a screen-colour plate under the labels (`core\src\scenes\spectral_record.cpp`) | S | yes | 08 |
| 7 | S-04 POLYGRAPH | On entry the left ~60 % of the paper is empty; the value under each pen label (`0.55`) runs into the next label; the `003` stamp sits on the onset trace | Pre-fill the strip on entry, as PROCESSION does; add 2 px between label rows; offset the stamp above the trace (`core\src\scenes\polygraph.cpp`) | M | label spacing only | 04 |
| 8 | Global: C-04 wings | In MANIFEST the solid vermilion shide zigzags fill both wings edge to edge. They are the heaviest mass on screen and look pegged at full | Draw the unlit rows as outlines and fill only up to the level (`core\src\costumes\forms_wing.cpp`) | S | yes (alpha/outline) | 07 |
| 9 | S-03 PROCESSION (C-03) | Marchers are plain rectangles with square heads and read as placeholders. The band below the horizon and the top 30 % are empty | Opus redesign of the marcher silhouettes for each archetype, with the horizon lowered toward ~60 % (`core\src\scenes\procession.cpp`) | L | no | 03 |
| 10 | Mobile 390x844 | The DOM control rail covers track row 05 of the canvas list. Scene sub-labels (`STEREO SHUTTER`, `L LO … HI`) render at ~5 CSS px and are unreadable | Reserve the rail height in the portrait layout and floor scene label px at 2 (`web\styles\console.css`, portrait list geometry in `core\src\layouts\face.cpp`) | M | no | 13 |
| 11 | S-02 CANDLE CIRCLE (AWAKE) | Candles are grey slabs with hairline flames, and at the ellipse ends (x≈330, x≈940) candles bunch and overlap | Thin the candle bodies and space them by arc length in screen space, not by angle (`core\src\scenes\candle_circle.cpp`) | M | no | 02 (15 for MANIFEST, which is fine) |
| 12 | C-03 cap glyph | The square seal caps sit in rounded/octagonal badges, which reads as the "rounded panel" look the chassis forbids | Square or 45°-chamfered stamp outline (`core\src\costumes\glyphs_c03.cpp`) | S | yes | 06 |

Safe small fixes (< 15 min each): 1, 3, 4, 5, 6, 8, 12, and the label-spacing part of 7.

Holding up well (no action): S-05 EMF SWEEP, S-06 GATE (C-03 paifang and C-04 torii), S-07 EVP RECORDER, S-09 CROSSING, S-10 SHUTTER papel picado, S-02 in MANIFEST, the playlist drawer. I saw no cultural-integrity breaks: the C-02 calavera is friendly, the C-03 plaque carries no characters, and the C-04 torii has no crest.

Not checked: the contest wipe (shot 11 missed the transition), flash rate, reduced motion, other tracks. Item 2 may be a headless timing artifact.
