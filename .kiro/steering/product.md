---
inclusion: always
---

# Product: GRʷAVE Player — A Haunted Telemetry Console

GRʷAVE (Grave + Wave) is a local music player built as a paranormal telemetry instrument.
At rest it is a cold, precise lab device; driven by the music it puts on a cultural "costume"
and transforms. Listening should feel like watching an instrument get possessed by the sound,
not like a generic web player with a skin. Visual rules live in `visual-design.md`.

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
| Costumes | 4 activation states, 4 cultural archetypes, manual pick + Contest Mode | more archetypes |
| i18n | English default | zh-CN toggle |
| Platforms | Browser (WASM, static hosting) | Native Windows desktop |

## Quality bar for "done"

- Visuals stay in sync with what is heard (target ≤ 1 frame of extra latency over the audio graph).
- Pause → meters fall to rest naturally (release curve), not freeze or snap to zero.
- Stop / track change / end of track → all visual state resets cleanly, no stale peaks.
- 60 fps on a mid-range laptop; never block the main thread on decode.
- Keyboard usable: Space play/pause, ←/→ seek, ↑/↓ volume, N/P next/prev.
- Costume states never flicker, never stay at peak, and never hide data or controls.

## Phasing

1. **Phase 1 — First playable (done):** browser build, 1 layout, full MVP playback + 3 visual primitives, demo track, deploy workflow.
2. **Phase 2 — Costume Contest:** hard-telemetry chassis, activation state machine, 4 archetypes,
   Contest Mode, demo video. More layouts and zh-CN only after that.
3. **Phase 3 — Native:** Windows desktop host reusing the same C++ core.

When time is short, cut breadth (layouts, extra archetype details), never cut sync quality,
state stability or clean state transitions.

## Glossary

- **Core** — platform-agnostic C++ library: analysis, dynamics, activation, layout → draw commands.
- **Host** — platform shell that owns audio I/O, input, and rendering of draw commands (Web host, later Win32 host).
- **Frame** — one render tick: host pushes PCM window in, core returns a draw list.
- **Layout** — arrangement of visual modules (spectrum, meters, scope, emblem, HUD) on the face.
- **Chassis** — the shared neutral instrument look every archetype is mounted on.
- **Archetype** (costume) — one cultural symbol language: emblem, forms, patterns, accent palette.
- **Activation state** — `DORMANT / AWAKE / MANIFEST / POSSESSED`, how strongly the archetype shows.
- **Contest Mode** — archetypes take turns on the chassis, independent of activation.
