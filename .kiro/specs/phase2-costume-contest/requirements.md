# Requirements — Phase 2: Costume Contest

Status: **draft, awaiting approval.** No rendering code changes until approved.
Visual rules: `.kiro/steering/visual-design.md`.

## R1 Chassis (hard telemetry look)

- R1.1 The canvas face and the DOM control deck SHALL use right angles or 45° chamfers only;
  no rounded panels, faux screws, brushed metal, soft drop shadows or emoji.
- R1.2 Strokes SHALL use miter joins and butt caps; hairlines SHALL be one device pixel.
- R1.3 Headings and HUD codes SHALL use a pixel font drawn by the core from an in-repo glyph table.
- R1.4 In `DORMANT` the face SHALL show no cultural motif.

## R2 Activation state machine

- R2.1 The core SHALL compute one activation result per frame, shared by all modules:
  state (`DORMANT, AWAKE, MANIFEST, POSSESSED`), continuous `reveal` 0..1 per state, `surge` 0..1.
- R2.2 Transitions SHALL use separate enter/leave thresholds and a minimum dwell time.
- R2.3 `POSSESSED` SHALL be entered only on a surge or sustained climax, SHALL end by itself
  within 4 s, and SHALL NOT re-enter during a cooldown of at least 8 s.
- R2.4 WHEN paused or silent THEN state SHALL release step by step to `DORMANT` within 5 s
  without flashes.
- R2.5 WHEN stopped, track changed, or `grwave_reset` called THEN state SHALL be `DORMANT`
  with all envelopes and cooldowns cleared, in the same frame.
- R2.6 Non-finite input or missing analysis SHALL be treated as silence.
- R2.7 Behaviour SHALL be frame-rate independent (30 / 60 / 144 Hz give the same state timeline ±1 frame).
- R2.8 WITH reduced motion THEN the max state SHALL be `MANIFEST` and no flashes or wipes SHALL play.

## R3 Archetypes

- R3.1 Four archetypes SHALL exist: `C-01 WITCHING HOUR`, `C-02 CALAVERA`, `C-03 TALISMAN`, `C-04 HYAKKI`.
- R3.2 Each archetype SHALL be data (glyphs, form ids, parameters, accent palette) consumed by
  shared drawing routines; adding an archetype SHALL NOT require editing module code.
- R3.3 Each archetype SHALL fill every mount point in every state (visual-design §4 table).
- R3.4 Archetype shapes SHALL NOT change value mapping: bar top, cap height, meter level and scope
  amplitude match the Phase 1 mapping exactly.
- R3.5 Cultural integrity rules in visual-design §4 SHALL hold; each archetype ships an English context note.

## R4 Contest Mode

- R4.1 The user SHALL be able to pick an archetype manually (UI control + keys `1`–`4`).
- R4.2 Contest Mode (key `C`) SHALL rotate archetypes on a period, aligned to a phrase boundary when one occurs.
- R4.3 Contest Mode SHALL NOT read or change activation state.
- R4.4 Switching SHALL use a ≤ 0.4 s wipe; activation SHALL continue unchanged across it.
- R4.5 The HUD SHALL show archetype code, name, tradition, activation state and mode.

## R5 Compatibility and quality

- R5.1 43-band spectrum, L/R levels with peaks, and the 256-point dual scope SHALL keep working with
  Phase 1 values and ballistics.
- R5.2 All Phase 1 requirements (transport, keyboard, reset behaviour, responsive 360–2560 px) SHALL still pass.
- R5.3 Draw list protocol SHALL become v1.1 (minor bump); the painter SHALL still skip unknown opcodes.
- R5.4 Frame budget: core ≤ 2 ms, paint ≤ 6 ms at 1920×1080 in `POSSESSED`; no allocation in the frame loop.
- R5.5 No full-face flash more than 3 times per second.
- R5.6 HUD and readout text contrast ≥ 4.5:1 in every state and archetype.
