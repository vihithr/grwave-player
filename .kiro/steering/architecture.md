---
inclusion: always
---

# Architecture Principles

## Shape

```
            ┌──────────────── Host (per platform) ────────────────┐
 audio file │ decode → play → tap PCM │ input/UI │ draw-list painter │
            └────────────┬──────────────────────────────▲──────────┘
                         │ PCM window (L/R float32)      │ draw list (float32 buffer)
                         ▼                               │
            ┌──────────────────── Core (C++) ────────────┴─────────┐
            │ FFT → 43 bands │ levels │ waveform │ dynamics │ layout │
            │ activation (state machine) │ contest director │ archetypes│
            └──────────────────────────────────────────────────────┘
```

- **Activation** and **Contest Director** are separate core modules. Activation reads analysis
  output only; the Director picks the archetype and never touches activation. Layout modules
  read both through `Frame`. Archetypes are data tables drawn by shared routines.

- **Core never touches audio devices, files, DOM, Win32, or the clock.** It is a pure
  function of (PCM window, dt, params, viewport) → draw list. This makes it testable natively.
- **Host owns everything platform-specific**: decoding, playback, timing, input, painting.

## Repository layout (target)

```
core/            C++ library, no platform headers
  include/grwave/  public API (C ABI facade in grwave.h)
  src/             analysis/, dynamics/ (incl. activation), costumes/, layouts/, render/
  tests/           native unit tests (no Emscripten needed)
web/             browser host (vanilla JS/TS + Canvas 2D, Vite or plain static)
  src/audio/       Web Audio graph, file import, demo track synthesis
  src/render/      draw-list → Canvas painter
  src/ui/          transport, playlist, theme/layout pickers
  public/          static assets (original/CC0 only)
platform/
  wasm/            Emscripten bindings + build glue
  win32/           (Phase 3) native host
scripts/         dev checks and build helpers
```

## Web audio path (single-threaded, static-host friendly)

- Playback: Web Audio `AudioContext` → `GainNode` (volume) → `ChannelSplitterNode` →
  two `AnalyserNode`s (L, R) → destination. Analysers tap the *same* graph the user hears, so sync is free.
- Each `requestAnimationFrame`: copy time-domain float data from both analysers into a WASM
  heap buffer, call `grwave_frame(dt)`, paint the returned draw list.
- FFT runs in the **C++ core**, not `AnalyserNode.getFloatFrequencyData`, so native and web match.
- **No pthreads, no SharedArrayBuffer, no COOP/COEP headers.** Must run from any static host
  (GitHub Pages, Netlify) and from `file://`-adjacent local servers.
- Mono files: duplicate to both channels in the host, core always sees stereo.

## Core ↔ host protocol

- **C ABI only** at the boundary (`extern "C"`, POD types). No embind, no STL across the boundary.
- Host writes PCM into core-owned buffers obtained via `grwave_input_buffer(channel)`; zero-copy.
- Core emits a **draw list**: a flat `float32` buffer of `[opcode, argc, args…]` records plus a
  separate UTF-8 string table for text. Versioned with `GRWAVE_DRAWLIST_VERSION`.
- Opcodes v1.0: `CLEAR, SET_COLOR, SET_GLOW, RECT, RECT_STROKE, ROUND_RECT, LINE, POLYLINE, ARC,
  TEXT, LINEAR_GRADIENT_RECT`. v1.1 (Phase 2) adds `POLYGON, DOTS, CLIP_RECT, CLIP_RESET`.
  Colors are palette slot indices, not RGB — the host resolves them: base slots are shared by all
  archetypes, each archetype owns a block of accent slots.
- Adding an opcode = bump minor version; changing an opcode's args = bump major version.
- Unknown opcodes are skipped using `argc`, never crash the painter.

## Analysis defaults (tunable, keep in `core/src/analysis/params.h`)

- FFT size 2048, Hann window, sample rate from host.
- 43 bands, log-spaced 30 Hz → 16 kHz, band value = RMS of bins in band, mapped to dB, clamped −72…0 dB.
- Dynamics: asymmetric attack/release (attack ~10 ms, release ~300 ms), peak-hold 400 ms then
  gravity fall. All time constants are expressed in seconds and integrated with real `dt`,
  so behaviour is frame-rate independent.
- Levels: per-channel RMS + peak, VU-style ballistics (~300 ms integration).
- On pause: input is silence, dynamics release naturally. On stop/track change: `grwave_reset()`.

## Performance rules

- No heap allocation inside the frame loop (core and host). Preallocate at init / resize.
- Draw list capacity is fixed; overflow is truncated with a debug counter, never a crash.
- Canvas: batch by style; use a single `Path2D` per bar group; avoid `shadowBlur` per primitive —
  render glow as one blurred offscreen layer.
- Budget per frame: core ≤ 2 ms, paint ≤ 6 ms on a mid-range laptop.

## Portability rules

- C++17, CMake as the single build entry for native + Emscripten.
- Platform code lives only in `platform/` and `web/`. A `#include <emscripten...>` or
  `<windows.h>` inside `core/` is a bug.
- Core tests compile and run natively without Emscripten.
