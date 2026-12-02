---
inclusion: always
---

# Product: GRʷAVE Player — A Haunted Retro Audio Console

GRʷAVE (Grave + Wave) is a local music player dressed as a haunted analog audio console.
Listening should feel like watching a piece of possessed hardware breathe with the sound,
not like a generic web player with a skin.

Built for **Kiroween 2026 — Costume Contest** track. Submission window: 2026-10-30 → 2026-12-04.

## Users and promise

- **Judges** open a public link and hear + see something within 5 seconds, with zero setup.
  The bundled demo track must autoplay-on-first-click (browsers block true autoplay).
- **Listeners** drop in their own local files and get a playlist that just works.

## Feature scope

| Area | Must have (MVP) | Later |
|------|-----------------|-------|
| Playback | play / pause / stop, seek, volume, playlist, prev/next, now-playing title | gapless, shuffle/repeat modes, persisted playlist |
| Input | local file picker + drag & drop, bundled synthesized demo track | folder import, M3U |
| Visuals | 43-band spectrum, L/R level meters, live waveform | 15 layouts total |
| Themes | 1 polished theme | 5 haunted retro themes |
| i18n | English default | zh-CN toggle |
| Platforms | Browser (WASM, static hosting) | Native Windows desktop |

## Quality bar for "done"

- Visuals stay in sync with what is heard (target ≤ 1 frame of extra latency over the audio graph).
- Pause → meters fall to rest naturally (release curve), not freeze or snap to zero.
- Stop / track change / end of track → all visual state resets cleanly, no stale peaks.
- 60 fps on a mid-range laptop; never block the main thread on decode.
- Keyboard usable: Space play/pause, ←/→ seek, ↑/↓ volume, N/P next/prev.

## Phasing

1. **Phase 1 — First playable (priority):** browser build, 1 theme, 1 layout, full MVP playback + 3 visual primitives, demo track, deploy to static host.
2. **Phase 2 — Costume:** more layouts and themes, theme switcher, zh-CN toggle, demo video.
3. **Phase 3 — Native:** Windows desktop host reusing the same C++ core.

When time is short, cut breadth (layouts/themes), never cut sync quality or clean state transitions.

## Glossary

- **Core** — platform-agnostic C++ library: analysis, dynamics, layout → draw commands.
- **Host** — platform shell that owns audio I/O, input, and rendering of draw commands (Web host, later Win32 host).
- **Frame** — one render tick: host pushes PCM window in, core returns a draw list.
- **Layout** — arrangement of visual modules (spectrum, meters, scope…) on the console face.
- **Theme** — palette + materials + glow/noise parameters applied to any layout.
