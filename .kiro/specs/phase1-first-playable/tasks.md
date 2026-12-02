# Tasks — Phase 1: First Playable

Each workstream owns its paths. Do not edit files outside your ownership; if the contract in
`design.md` must change, stop and report instead.

## W1 — C++ core + WASM build  (owner paths: `CMakeLists.txt`, `core/**`, `platform/**`, `scripts/build-wasm.*`)

- [x] 1.1 Root + `platform/wasm` CMake, test target running under Node via ctest
- [x] 1.2 `grwave.h` exactly as design §2; `grwave.cpp` context, buffers, viewport, params
- [x] 1.3 FFT + Hann + 43 log bands (design §4)
- [x] 1.4 Ballistics: attack/release, peak hold + gravity, VU levels; reset
- [x] 1.5 Draw list writer with capacity + overflow counter (design §3)
- [x] 1.6 Console layout (design §5) incl. haunt effects and narrow-viewport variant
- [x] 1.7 Unit tests from design §8, all green
- [x] 1.8 `scripts/build-wasm.ps1` + `.sh` → `web/wasm/grwave.js|.wasm`

## W2 — Web host  (owner paths: `web/**` except `web/src/audio/demo-track.js`)

- [x] 2.1 `index.html`, control deck markup, `console.css` hardware styling
- [x] 2.2 `engine.js` graph + transport (play/pause/stop/seek/volume/mute, natural end)
- [x] 2.3 `playlist.js` picker + drag & drop + errors + selection/removal/prev/next
- [x] 2.4 `painter.js` full opcode table + glow layer + HiDPI; `themes.js` Phosphor Crypt
- [x] 2.5 `mock-core.js` + `wasm-core.js` with identical interface; `main.js` selection + rAF loop
- [x] 2.6 Keyboard map, aria labels, reduced motion, responsive layout

## W3 — Demo track  (owner path: `web/src/audio/demo-track.js`)

- [x] 3.1 `export async function renderDemoTrack(sampleRate = 44100): Promise<{ buffer: AudioBuffer, title: string }>` per design §6

## W4 — Dev server + deploy  (owner paths: `scripts/serve.mjs`, `.github/**`, `web/wasm/.gitkeep`)

- [x] 4.1 `scripts/serve.mjs` (127.0.0.1:5173, wasm MIME, no deps)
- [x] 4.2 `.github/workflows/pages.yml` (design §7)

## W5 — Integration + acceptance  (lead)

- [ ] 5.1 Wire WASM core into the host, remove mismatches
- [ ] 5.2 Visual polish pass on Console + Phosphor Crypt
- [ ] 5.3 Acceptance checklist below, `check-baseline` green, README run instructions

### Acceptance checklist

- [ ] Fresh load → one click → demo plays and console reacts (R1.1, R3.*)
- [ ] Pause → meters fall to rest within ~1 s; Stop / Next / end → clean reset (R3.5, R3.6)
- [ ] Drop 3 local files incl. one invalid → 2 added, 1 inline error (R2.*)
- [ ] All keyboard shortcuts work (R4.3)
- [ ] Same motion feel at 60 Hz and 144 Hz (R3.8)
- [ ] 360 px and 2560 px widths look intentional (R4.6)
- [ ] First load < 1.5 MB, no console errors (R5.3)
