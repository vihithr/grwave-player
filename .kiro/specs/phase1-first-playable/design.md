# Design — Phase 1: First Playable

This file is the **contract** between parallel workstreams. Change it before changing an interface.

## 1. Repository layout

```
CMakeLists.txt                 root; options GRWAVE_BUILD_TESTS (ON), targets below
core/
  include/grwave/grwave.h      C ABI (only public header)
  src/analysis/                fft.cpp, bands.cpp, levels.cpp, params.h
  src/dynamics/                ballistics.cpp (attack/release, peak hold + gravity)
  src/render/                  drawlist.cpp/.h (writer), theme_slots.h
  src/layouts/                 console.cpp (Phase 1 layout)
  src/grwave.cpp               ABI implementation, owns grwave_ctx
  tests/                       test_*.cpp + minimal test main (no external framework)
platform/wasm/
  CMakeLists.txt               grwave_wasm target → web/wasm/grwave.js + grwave.wasm
web/                           static site root (deployed as-is)
  index.html
  styles/console.css
  src/main.js                  bootstraps everything
  src/core/wasm-core.js        loads grwave.js, wraps the C ABI
  src/core/mock-core.js        pure-JS stand-in with the SAME interface (dev + fallback)
  src/audio/engine.js          AudioContext graph, transport, analysers
  src/audio/playlist.js        playlist model + file import
  src/audio/demo-track.js      synthesizes the demo AudioBuffer (OfflineAudioContext)
  src/render/painter.js        draw list → Canvas 2D
  src/render/themes.js         theme slot → color tables
  src/ui/controls.js           transport, volume, progress, playlist DOM, keyboard
  wasm/                        build output (gitignored except .gitkeep)
scripts/
  build-wasm.ps1 / build-wasm.sh   configure + build + copy into web/wasm
  serve.mjs                    zero-dep static server, binds 127.0.0.1
.github/workflows/pages.yml    build WASM + deploy web/ to Pages
```

Builds are run with `emcmake cmake -G Ninja -S . -B build-wasm && cmake --build build-wasm`.
Tests: `emcmake cmake -G Ninja -S . -B build-test -DGRWAVE_BUILD_TESTS=ON`, `cmake --build build-test`,
`ctest --test-dir build-test` (tests run under Node via `CMAKE_CROSSCOMPILING_EMULATOR`).
The core also compiles with any native C++17 compiler.

## 2. C ABI (`core/include/grwave/grwave.h`)

```c
#define GRWAVE_ABI_VERSION      1
#define GRWAVE_DRAWLIST_VERSION 0x00010000   /* major << 16 | minor */
#define GRWAVE_BAND_COUNT       43

typedef struct grwave_ctx grwave_ctx;

grwave_ctx* grwave_create(int sample_rate, int window_size);  /* window_size: 2048 */
void        grwave_destroy(grwave_ctx*);

/* Host writes window_size float32 samples (-1..1) per channel before each frame. 0 = L, 1 = R. */
float*      grwave_input_buffer(grwave_ctx*, int channel);

void        grwave_set_viewport(grwave_ctx*, float css_width, float css_height, float dpr);
void        grwave_set_layout(grwave_ctx*, int layout_id);          /* 0 = Console */
void        grwave_set_param(grwave_ctx*, int param_id, float value);
void        grwave_set_track_info(grwave_ctx*, const char* utf8_title, float position_s, float duration_s);
void        grwave_reset(grwave_ctx*);                              /* stop / track change / end */

/* state: 0 = stopped, 1 = playing, 2 = paused. When not playing, core treats input as silence. */
void        grwave_frame(grwave_ctx*, float dt_seconds, int state);

const float* grwave_drawlist_data(grwave_ctx*);
int          grwave_drawlist_length(grwave_ctx*);                   /* in floats */
const char*  grwave_strings_data(grwave_ctx*);
int          grwave_strings_length(grwave_ctx*);                    /* in bytes */

const float* grwave_bands(grwave_ctx*);      /* 43 smoothed values, 0..1 */
const float* grwave_band_peaks(grwave_ctx*); /* 43 peak-cap values, 0..1 */
const float* grwave_levels(grwave_ctx*);     /* [rmsL, rmsR, peakL, peakR], 0..1 */
```

Param ids (all optional, defaults in `params.h`): 0 attack_s, 1 release_s, 2 peak_hold_s,
3 peak_gravity (units/s²), 4 db_floor, 5 reduced_motion (0/1), 6 time_s (ambient clock).

WASM export rules: `-sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createGrwave -sALLOW_MEMORY_GROWTH=0
-sINITIAL_MEMORY=16MB -sENVIRONMENT=web -sFILESYSTEM=0 -O3`, `--no-entry`, export all `grwave_*`
plus `_malloc`, `_free`, runtime methods `HEAPF32`, `HEAPU8`, `UTF8ToString`, `stringToUTF8`, `lengthBytesUTF8`.
No memory growth means heap views never detach; JS may cache typed-array views.

## 3. Draw list protocol v1.0

Flat `float32` stream. Header: `[GRWAVE_DRAWLIST_VERSION, record_count]`.
Then records: `[opcode, argc, arg0 … arg(argc-1)]`. Coordinates are CSS pixels, origin top-left.
The painter MUST skip unknown opcodes using `argc`.

| Op | Name | Args |
|----|------|------|
| 0 | CLEAR | slot |
| 1 | SET_COLOR | slot, alpha (0..1) |
| 2 | SET_GLOW | amount (0..1) — following primitives also go to the glow layer |
| 3 | RECT | x, y, w, h |
| 4 | RECT_STROKE | x, y, w, h, line_width |
| 5 | ROUND_RECT | x, y, w, h, radius, line_width (0 = fill) |
| 6 | LINE | x1, y1, x2, y2, line_width |
| 7 | POLYLINE | line_width, n, x0, y0, … x(n-1), y(n-1) |
| 8 | ARC | cx, cy, r, a0, a1, line_width (0 = filled sector) — radians |
| 9 | TEXT | x, y, size_px, align (0 L, 1 C, 2 R), font (0 mono, 1 display), str_offset, str_len |
| 10 | LINEAR_GRADIENT_RECT | x, y, w, h, slot_top, slot_bottom, alpha |

`str_offset`/`str_len` index into the UTF-8 string table (bytes). TEXT `y` is the **alphabetic baseline**
(painter keeps `ctx.textBaseline = 'alphabetic'`). Capacity: 64 k floats, 8 kB strings;
overflow is truncated and counted.

### Theme slots

| Slot | Name | Phosphor Crypt |
|------|------|----------------|
| 0 | bg | `#070a08` |
| 1 | panel | `#111813` |
| 2 | bezel | `#1c2720` |
| 3 | ink | `#c9f5d6` |
| 4 | ink_dim | `#4f6e5a` |
| 5 | primary | `#39ff88` |
| 6 | secondary | `#a8ff3e` |
| 7 | warn | `#ff5c39` |
| 8 | glow | `#b6ffcf` |
| 9 | grid | `#1f3328` |
| 10 | screen | `#030604` |

The painter resolves slots from `themes.js`; the core never knows RGB.

### Glow

Painter keeps an offscreen glow canvas at ¼ resolution. Primitives drawn while glow > 0 are also
drawn there with `globalAlpha = glow`. After the frame, the glow canvas is composited over the main
canvas with `filter: blur(6px)` and `globalCompositeOperation = 'lighter'`. One blur per frame.

## 4. Analysis (core)

- Window 2048 samples, Hann, radix-2 iterative FFT (own implementation, precomputed twiddles).
- Magnitudes from L+R mono sum. Band edges: 44 log-spaced edges (43 bands) from 30 Hz to 16 kHz
  (top edge clipped to 98 % of Nyquist);
  low bands narrower than one bin interpolate from neighbouring bins so no band is empty or duplicated.
- Band dB = 20·log10(rms_bin_mag · norm). Map `[db_floor(-72) .. 0] → [0 .. 1]`, with a gentle
  per-band tilt (+3 dB/oct above 1 kHz) so highs are visible.
- Ballistics per band: target ≥ current → `cur += (t - cur) · (1 - exp(-dt / attack))`;
  else same with `release`. Defaults: attack 0.012 s, release 0.28 s.
- Peak caps: on new max, hold 0.45 s, then fall with gravity 2.2 units/s² (velocity accumulates).
- Levels: RMS per channel (VU, 0.3 s integration) and sample peak with 1.2 s hold + linear fall.
- `state != playing` → input zeroed, so everything releases naturally.
- `grwave_reset` → all bands, peaks, holds, scope trails to 0 immediately.

## 5. Console layout (layout 0)

One hardware face, drawn entirely by the core into the viewport:

```
┌──────────────────────────────────────────────────────────────┐ bezel, 4 corner screws
│  GRʷAVE ·  HAUNTED AUDIO CONSOLE            ◉ PWR  ◉ SIGNAL   │ header strip
│ ┌──────────────────────────────────────────┐ ┌────┐ ┌────┐    │
│ │  43-band spectrum (CRT screen, grid,      │ │ L  │ │ R  │    │ VU columns (segmented LEDs)
│ │  scanlines, peak caps as tiny candles)    │ │    │ │    │    │
│ └──────────────────────────────────────────┘ └────┘ └────┘    │
│ ┌──────────────────────────────────────────────────────────┐  │
│ │  oscilloscope: L and R traces, phosphor trail (3 frames)  │  │
│ └──────────────────────────────────────────────────────────┘  │
│  NOW SUMMONING: <title>                       02:13 / 04:56   │ readout strip
└──────────────────────────────────────────────────────────────┘
```

- Spectrum bars are segmented (LED-like). Peak caps glow brighter than bars.
- Haunt effects (cheap): faint scanlines; screen brightness flickers ±2 % with signal energy;
  a dim "ghost" afterimage of the previous band shape drifts upward and fades (≤ 0.6 s).
  All disabled by `reduced_motion` except meters.
- `SIGNAL` lamp lights when RMS > −40 dB; `PWR` lamp always on.
- Narrow viewports (< 640 px wide): VU columns move under the spectrum, scope height shrinks.

## 6. Web host

- `engine.js` graph: `AudioBufferSourceNode → GainNode(volume) → ChannelSplitter(2)`; each split
  output → `AnalyserNode(fftSize 2048, smoothing 0)`; gain → `destination`. Mono buffers are fed
  through a `ChannelMergerNode` so L = R.
- Transport is position-based (start offset + `ctx.currentTime`), so pause = remember position +
  stop source; resume = new source at offset. Seek same way. `onended` distinguishes natural end vs stop.
- Frame loop (rAF): `getFloatTimeDomainData` from both analysers straight into
  `HEAPF32.subarray(grwave_input_buffer(...))`, then `grwave_set_track_info`, `grwave_frame(dt, state)`,
  then `painter.paint(drawlist, strings)`. `dt` clamped to ≤ 0.1 s.
- `mock-core.js` implements the same JS interface as `wasm-core.js`. Since the WASM core exists, the
  mock only needs to draw a valid v1.0 "CORE OFFLINE" console face (bezel + message + simple level
  bars from RMS) so the app stays usable if WASM fails. `main.js` uses WASM if it loads, otherwise mock + console warning.
- HTML controls live in a "control deck" below the canvas, styled as hardware (CSS only, no images).
- Demo track: 60–75 s, generated in `OfflineAudioContext` at 44.1 kHz stereo on first Play, cached
  for the session. Original composition: minor-key arpeggio, theremin-like lead with vibrato, sub
  drone, soft kick + noise hat, stereo movement so L and R meters differ. Deterministic (seeded PRNG).
  Render time target < 1 s on a laptop.

## 7. Deploy

`pages.yml`: on push to `main` → checkout → `mymindstorm/setup-emsdk` (pinned version) → build →
upload `web/` as Pages artifact → deploy. `scripts/serve.mjs` serves `web/` at `http://127.0.0.1:5173`
with correct `application/wasm` MIME.

## 8. Testing

- Core (ctest under Node): FFT of a 1 kHz sine peaks in the band containing 1 kHz; silence → all
  bands 0; after a full-scale sine stops, band falls below 0.05 within 1.0 s of simulated frames;
  frame-rate independence (60 vs 144 Hz simulation end within 2 %); draw list header valid, every
  record's argc matches its opcode table, no NaN coordinates; reset clears peaks.
- Web: manual checklist in `tasks.md` + `node scripts/check-baseline.mjs`.
