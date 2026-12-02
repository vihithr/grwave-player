# Demo video script (target 2:45, limit 3:00)

Language: English narration and English on-screen captions (contest rule). Output: 1920 × 1080,
60 fps, system audio recorded together with the screen. Upload as public, link it in the submission.

## Before recording

- Build the WASM core and run `node scripts/serve.mjs`, or use the live Pages link. Open the page at
  1920 × 1080 in a fresh tab. The first click on the page is needed for audio; that is the real
  first-run experience, so show it.
- Playlist: the bundled four tracks only, plus one extra file prepared for the "drop your own"
  shot. That file must be self-made or CC0 (for example a short loop you render yourself). Do not
  put a copyrighted song on screen.
- Do not enable reduced motion in the OS for the main take. Record the reduced-motion part of
  shot 9 as a separate take and cut it in.
- Keep the mouse parked off the canvas except where a shot says "click". The control rail fades
  after 2.5 s of no input, which gives a clean face for free.
- Add caption overlays in the edit (key names, state names). Do not show the browser's dev tools.
- Cue points below come from the structure of the bundled demo track *Moth Hymn for a Dying Valve*
  (70 s, 88 BPM): intro 0:00, build 0:11 (arpeggio is left-only, then right-only), full 0:22, peak
  0:33, breakdown 0:44, finale 0:55. The state changes follow the audio, so rehearse once and note
  the real times of AWAKE, MANIFEST and POSSESSED on your machine. If POSSESSED does not fire in the
  take, use the finale at 0:55, or record the same section of *In the Hall of the Mountain King*.

## Shot list and narration

Times are positions in the final video. "Track" gives the position in the demo track for the
screen capture; stitch segments in the edit, the track does not have to play continuously.

| Time | Shot | On screen | Narration | Action |
|------|------|-----------|-----------|--------|
| 0:00 to 0:10 | 1. Open | Browser opens the public link. The face loads in `DORMANT`: cold lab look, empty spectrum, track list with four cells, `STOP` in the header. | "This is GRʷAVE Player. It is a real music player that wears a Halloween costume. Right now it is asleep: a cold telemetry instrument." | Show the URL bar, then the page. |
| 0:10 to 0:20 | 2. Play | Press `Space`. `CALIBRATING` then `SIGNAL LOCKED` boot text in the stage window. The demo track starts (track 0:00). | "One click, no setup. The bundled demo track is synthesized in code, and the whole show is one canvas drawn by a C++ core compiled to WebAssembly." | Press `Space`. |
| 0:20 to 0:40 | 3. The player face | Track 0:11 to 0:22. Point at: left and right wings, 43-band spectrum with frequency axis, overview bar with the lit played part, `TRK` and play time, the track cells, `BPM` and `BAR` in the header, `LU`. The arpeggio is left-only, then right-only: only the matching wing moves. | "It is a player first. Wings show the left and right channel separately. Here the music plays left only, and only the left wing moves. Spectrum, whole-track overview, a track list on the canvas, a measured BPM and bar counter, and loudness." | Cursor circles each part for one second. Caption: `LEFT ONLY`, then `RIGHT ONLY`. |
| 0:40 to 1:05 | 4. Costume states | Track 0:22 to 0:40 (full, then peak). Header `STATE` bars climb: `DORMANT`, `AWAKE`, `MANIFEST`, then a short `POSSESSED` burst on the surge. Emblem fills, glow rises, one flash. | "The costume is driven by the music, not by a timer. Quiet: dormant. Something stirs: awake. The band comes in: manifest. And on a surge or a drop, for a few seconds only, it is possessed. Then it settles and cools down." | Do nothing. Optional caption per state as it appears. |
| 1:05 to 1:30 | 5. Four archetypes | Press `1`, `2`, `3`, `4` about 5 s apart while the track plays (peak section, track 0:33 to 0:55 or the finale). Each press changes emblem, wings, rails and palette. | "Four contestants, each a complete symbol language drawn by code. C-01 Witching Hour: Western Halloween and EMF ghost hunting. C-02 Calavera: Día de los Muertos, a Mexican festival honouring the dead, so joyful, never gory. C-03 Talisman: Chinese folk ghost lore, in an invented stroke grammar. C-04 Hyakki: the Japanese yokai night parade." | Press `1`, `2`, `3`, `4`. Caption each code and name. |
| 1:30 to 1:45 | 6. Contest mode | Press `C`. The `MANUAL` label becomes `CONTEST`, the turn timer runs, a switch plays the tuning wipe, the next archetype takes over while the activation state keeps going. Speed this segment up 4x in the edit if the real 32 s turn is too long. | "Contest mode: the archetypes take turns on the same instrument, switching near a phrase boundary. The activation state carries on untouched. Costume and party, in one player." | Press `C`. Caption: `CONTEST MODE`. |
| 1:45 to 2:15 | 7. Scenes | Open the `SCN` dropdown, then show five scenes for about 5 s each: S-02 CANDLE CIRCLE (flames duck and flare on the downbeat), S-05 EMF SWEEP (one revolution per bar), S-08 SPECTRAL RECORD (six seconds of spectrum printed with beat ticks), S-06 GATE (left and right streams merge as the mix turns mono), S-09 CROSSING (each gate replays an earlier waveform). End by pressing `S` once to show the next-scene key. The face (wings, spectrum, overview, track list) stays in place in every scene. | "Ten scenes live in the stage window. Candles that flare on the downbeat. A radar that sweeps once per bar. A record of the last six seconds that you can read back. A gate where left and right flow together. A corridor of echoes. The face never leaves: it stays a player." | Use the dropdown for jumps, `S` for the last one. Caption the scene code and name. |
| 2:15 to 2:30 | 8. Your own music | Drag the prepared file onto the page. The drop overlay says "Release to summon". The new cell appears in the track list. Click the new cell, then click the overview to seek. | "Drop your own file anywhere. It decodes in your browser and nothing is uploaded. Click a track on the canvas to play it, click the overview to seek." | Drag and drop, click cell, click overview. |
| 2:30 to 2:42 | 9. Keyboard and access | Quick keys: `←` `→` seek, `↑` `↓` volume, `N` `P`, `M`, `L` opens the playlist drawer and `Esc` closes it. Cut in the reduced-motion take: states stop at `MANIFEST`, no flashes. | "Everything works from the keyboard. With reduced motion on, the costume never goes past manifest and nothing flashes. Flashes are capped at three per second." | Show the key caption strip. |
| 2:42 to 2:50 | 10. Close | Title card: `GRʷAVE Player`, the public URL, the repo URL, "Built with Kiro". Under it in small text: "Some modules adapted from the author's earlier MIT player. See README Provenance." | "Built with Kiro, spec first, with parallel agents and steering files. Some modules are adapted from my own earlier open-source player, listed in the README. Open the link and press play." | Static card, music from the track fades out. |

Word count of narration: about 400 words at roughly 150 words per minute, so it fits 2:50 without
rushing. Trim shot 7 narration first if the cut runs over three minutes.

## Capture checklist

- [ ] Audio and video in sync; no system notification sounds.
- [ ] Public URL visible in shot 1 and in the closing card.
- [ ] All on-screen text and narration in English.
- [ ] No other project's name or screen on camera. The README Provenance section is the only place that names the earlier project.
- [ ] Every track shown is the bundled demo, one of the three bundled public-domain or CC0 recordings, or a self-made file.
- [ ] Final length under 3:00.
