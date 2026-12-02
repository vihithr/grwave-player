# Requirements — Phase 1: First Playable (Web / WASM)

Goal: a judge opens one public URL, clicks once, and hears and sees the haunted console
(layout **Console**, theme **Phosphor Crypt**) reacting to a synthesized demo track.
Then they can drop in their own files.

## R1 Playback

- R1.1 WHEN the user clicks Play on a fresh page THEN the bundled demo track SHALL start within 1 s.
- R1.2 The player SHALL support play, pause, stop, seek (click/drag on a progress bar), volume (0–100 %) and mute.
- R1.3 Stop SHALL return position to 0 and leave the track selected.
- R1.4 The current track title and elapsed / total time SHALL always be visible.
- R1.5 WHEN a track ends THEN the next playlist item SHALL start; after the last item playback SHALL stop.

## R2 Playlist and import

- R2.1 Users SHALL add local files via a file picker (multi-select) and via drag & drop onto the page.
- R2.2 Accepted: any format the browser's `decodeAudioData` supports. Unsupported files SHALL show a short inline error and be skipped, not break the list.
- R2.3 The playlist SHALL show title (file name without extension), duration, and highlight the current item.
- R2.4 Users SHALL select an item to play it, remove an item, and use previous / next.
- R2.5 The demo track SHALL always be item 1 and labelled "GRʷAVE Demo — <title> (synthesized)".
- R2.6 Decoding SHALL NOT freeze the UI for longer than one frame per file (decode is async).

## R3 Visualization

- R3.1 A 43-band spectrum SHALL be drawn with falling peak caps.
- R3.2 Left and right level meters SHALL be drawn independently (RMS bar + peak marker).
- R3.3 A live waveform (oscilloscope) SHALL be drawn for the current audio window.
- R3.4 Visuals SHALL use audio tapped from the same graph the user hears (no separate decode for analysis).
- R3.5 WHEN paused THEN all meters SHALL decay to rest using the release curve within ~1 s and stay still.
- R3.6 WHEN stopped, track changes, or a track ends THEN all visual state (peaks, holds, trails) SHALL reset.
- R3.7 Silence SHALL produce a calm idle console (no random motion besides subtle ambient effects).
- R3.8 Motion SHALL be frame-rate independent (same look at 30, 60 and 144 Hz).

## R4 Console UI

- R4.1 The whole UI SHALL read as one piece of retro hardware (see visual-direction steering).
- R4.2 Controls SHALL be real `<button>`/`<input>` elements with `aria-label`s, styled as hardware.
- R4.3 Keyboard: Space play/pause, ←/→ seek ±5 s, ↑/↓ volume ±5 %, N next, P previous, S stop, M mute.
- R4.4 The canvas SHALL be crisp on HiDPI (devicePixelRatio aware) and resize with the window.
- R4.5 `prefers-reduced-motion` SHALL disable flicker and scanline roll; meters still move.
- R4.6 Layout SHALL work from 360 px wide (stacked) to 4K (centered console, max width).

## R5 Architecture and delivery

- R5.1 All analysis (FFT, bands, levels, dynamics) and console face drawing SHALL come from the C++ core compiled to WASM.
- R5.2 The site SHALL be fully static: no server code, no COOP/COEP, no SharedArrayBuffer, no threads.
- R5.3 Total first-load transfer SHALL stay under 1.5 MB (no audio file is downloaded for the demo).
- R5.4 A GitHub Actions workflow SHALL build the WASM and publish `web/` to GitHub Pages.
- R5.5 Core unit tests SHALL run headless (`ctest`) without a browser.
- R5.6 `node scripts/check-baseline.mjs` SHALL pass.

## Out of scope for Phase 1

Other layouts and themes, theme switcher, zh-CN UI, shuffle/repeat, persisted playlist, native desktop host.
