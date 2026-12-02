---
inclusion: fileMatch
fileMatchPattern: ["web/**", "core/src/layouts/**", "core/src/render/**", "**/theme*"]
---

# Visual Direction

**Retro analog hardware, possessed.** Think 1970s–80s hi-fi rack gear, CRT oscilloscopes,
nixie tubes and VU needles — then let something ghostly live inside it.
Usability first: the costume must never hide the transport controls.

## Principles

1. **Hardware, not webpage.** Bezels, screws, brushed or bakelite panels, labelled knobs.
   No flat card grids, no generic dashboard look.
2. **Light is emitted, not painted.** Glow, phosphor persistence, slight bloom. Dark surfaces.
3. **Motion follows sound.** Nothing idles flashy when silent. Ambient "haunt" effects
   (flicker, drifting fog, a ghost in the scope) are subtle and tied to signal energy.
4. **Readable.** Text contrast ≥ 4.5:1 on controls. Respect `prefers-reduced-motion`
   (disable flicker/scanline roll, keep meters).
5. **Original assets only.** Fonts must be OFL/CC0; textures procedural or self-made.

## 5 themes (palette slots: bg, panel, ink, primary, secondary, warn, glow)

| # | Name | Mood | Key colors |
|---|------|------|------------|
| 1 | **Phosphor Crypt** (default) | green CRT in a mausoleum | #0b0f0c bg, #39ff88 primary, #b6ffcf glow |
| 2 | **Pumpkin Tube** | amber nixie / vacuum tubes | #120a05 bg, #ff8a1f primary, #ffd08a glow |
| 3 | **Ectoplasm Lab** | teal/violet séance lab gear | #0a0b14 bg, #5df2e6 primary, #b48cff secondary |
| 4 | **Blood Moon VU** | red-lit studio at midnight | #100506 bg, #ff3b3b primary, #ffc2a8 glow |
| 5 | **Bone Ivory** | bleached bakelite, sepia ink (light theme) | #e9e1cf bg, #2b2118 ink, #7a1f1f primary |

## 15 layouts (built from the same modules: spectrum, meters, scope, readout)

1. **Console** — classic rack: spectrum top, twin VU, scope strip (Phase 1 default)
2. **Tombstone Bars** — 43 bars shaped as gravestones, peaks are floating candles
3. **Twin Needle VU** — big analog L/R needles, small spectrum below
4. **Séance Circle** — radial spectrum around a ouija-style ring
5. **Oscillo Ghost** — full-screen CRT scope, phosphor trails form a ghost silhouette on transients
6. **Lissajous Spirit** — X/Y L-vs-R scope, stereo width as a writhing shape
7. **Nixie Stack** — levels and dB readouts on nixie digits
8. **Coffin Rack** — vertical rack units stacked in a coffin frame
9. **Cassette Haunt** — tape deck with reels spinning by RMS, spectrum in the window
10. **Spectral Fog** — scrolling spectrogram waterfall rendered as rising mist
11. **Bat Wing Mirror** — mirrored spectrum around center, shaped like wings
12. **Heartbeat Monitor** — ECG-style scrolling waveform with beat flashes
13. **Graveyard Skyline** — spectrum as a silhouette horizon under a moon level meter
14. **Radio Dial** — old radio face, tuning needle sweeps with spectral centroid
15. **Minimal Wraith** — clean low-distraction view for long listening

Phase 1 ships **Console + Phosphor Crypt** only. Each new layout must work with all themes.

## Copy tone

English default, playful but short: "Summon a track", "Exorcise playlist". Controls keep plain
labels in tooltips/aria ("Play", "Next track") for accessibility.
