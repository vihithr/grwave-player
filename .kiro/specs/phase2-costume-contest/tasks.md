# Tasks — Phase 2: Costume Contest

Status: **blocked until the design is approved.** Ownership is per workstream; contract = `design.md`.

## V1 — Core foundation  (core/src/render, core/src/dynamics/activation*, grwave.h/cpp, tests)

- [ ] 1.1 Draw list v1.1: POLYGON, DOTS, CLIP_RECT, CLIP_RESET; capacity 128 k; tests
- [ ] 1.2 `render/shapes`, `render/pixel_font`, `render/glyph` (trace / matrix / scan); tests
- [ ] 1.3 `dynamics/activation` + `ActivationParams`; synthetic-signal tests (R2.*)
- [ ] 1.4 ABI v2: `grwave_set_archetype`, `grwave_activation`, `grwave_stage`, contest params

## V2 — Chassis + modules  (core/src/layouts/**)

- [ ] 2.1 Module split: chassis, spectrum, dial, scope, emblem, hud; `telemetry.cpp` replaces `console.cpp`
- [ ] 2.2 Neutral LAB look in `DORMANT` (no rounded shapes, pixel-font HUD)
- [ ] 2.3 Parity test: bar tops / caps / levels / scope match Phase 1 mapping

## V3 — Archetypes  (core/src/costumes/**)

- [ ] 3.1 Data model + shared form routines
- [ ] 3.2 C-01 WITCHING HOUR (first, ships alone if time runs out)
- [ ] 3.3 C-02 CALAVERA
- [ ] 3.4 C-03 TALISMAN
- [ ] 3.5 C-04 HYAKKI
- [ ] 3.6 Cultural integrity checklist signed off per archetype (visual-design §4)

## V4 — Contest Director  (core/src/costumes/contest*)

- [ ] 4.1 Manual + contest rotation, phrase alignment, wipe; independence test (R4.3)

## V5 — Web host  (web/**)

- [ ] 5.1 Painter v1.1 opcodes, miter/butt, DOTS batching; `palettes.js` base + accent blocks
- [ ] 5.2 Deck restyle: chamfered, no screws, no radial gradients; `data-state` / accent CSS vars
- [ ] 5.3 Archetype picker, keys `1`–`4`, `C` contest; HUD aria-live text
- [ ] 5.4 Mock core stays valid v1.0

## V6 — Acceptance  (lead)

- [ ] 6.1 Design §9 criteria 1–10
- [ ] 6.2 16 screenshots (4 archetypes × 4 states), README update, `check-baseline` green
