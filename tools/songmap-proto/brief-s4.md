# S4 — Activation v2 (tasks.md T2) + Frame / debug exposure

Read `brief-common.md` first. S1 (contracts) is finished: `SongMap`, `SongMapParams`, the new `ActivationOut` fields,
`Activation::set_songmap(const SongMap*)` (stub) and the ABI wrappers exist. S2/S3 (the builder that produces real maps)
run in parallel: **you test with hand-made `SongMap` structs** (write a small test helper that builds a SongMap from a
description: bar length, sections, plan states, regions), not with the builder. Never edit `core/src/analysis/songmap*.cpp`.

You own: `core/src/dynamics/activation.{h,cpp}`, `core/src/layouts/frame.h`, `core/src/grwave.cpp` (frame wiring and
`grwave_debug_features`, not the songmap_* wrappers S1 wrote unless you must fix a bug there, then say so),
`core/src/context.h` (debug array), new tests `core/tests/test_activation_v2.cpp`. Existing tests must stay green and unchanged
(`core/tests/test_dynamics.cpp` activation tests, `test_lifecycle.cpp`): without a map the machine behaves exactly as today.

Behaviour (design.md section 7.2 and 7.3; the design is authoritative except where this brief says otherwise):
- `Activation::set_songmap(const SongMap*)`: the pointer is owned by the context (survives `reset()`); `step()` uses the map
  only if `map->valid` and the host duration is within 1 % or 0.5 s of `map->duration_s` (same rule as the overview profile);
  otherwise today's machine, untouched (including its profile route). A map that arrives mid-play takes over at the next
  bar edge, with reveals easing from their current values (no snap).
- Plan lookup by `position_s` with `SongMap::bar_at`. The plan state of the bar sets the target state. Quantised transitions:
  the plan only changes at bar edges. `reveal` starts easing `reveal_lead_beats` (0.5 beat) before the bar edge (the map knows
  what is next); beat = 60 / `bpm` (unlocked map: beat = 0.5 s). Tempo-aware speed: reveal rise tau = 1 beat, fall tau = 2 beats;
  POSSESSED surge rises over 1 beat with the flash on the climax downbeat, falls over `surge_fall_bars` (2) bars;
  POSSESSED -> MANIFEST decays over 1 bar. All integrated with real dt (frame-rate independent, tested at 60 and 144 fps).
- Live modulation inside a state: `drive = plan_mix * plan_level + (1 - plan_mix) * live_drive`; `plan_level` maps the bar's
  `bar_i` into the state's band (DORMANT 0-0.2, AWAKE 0.2-0.48, MANIFEST 0.48-0.7, POSSESSED 0.7-1). Onsets, flash and surge
  jitter still come from the live signals. The STATE itself comes from the plan only.
- POSSESSED hold: the plan already contains the minimum hold, you only follow it. Flash only on the climax downbeat entry (and
  nothing for a seek, see below); keep `<= 3 flashes / s` (the existing rule and test) and the existing flash duration.
- Seek (position jumps by more than ~0.5 s or backwards): instant lookup, reveal snaps to the target over 0.15 s, no flash unless
  the seek lands within 1/4 beat after a climax downbeat.
- Pause: releases naturally as today (drive forced to 0, state falls). Stop / track change / `reset()`: snap to DORMANT (existing
  behaviour; `set_songmap` pointer is kept, the host clears the map itself).
- Reduced motion: max state MANIFEST, no flashes, never POSSESSED (existing rule), annotations/outputs still published.
- New `ActivationOut` outputs (fields S1 added): `section`, `section_t` (0..1 position inside the section), `bars_to_climax`
  (-1 when none ahead within 32 bars), `anticip` (the plan's per-bar anticipation, smoothed), `map_conf` (0 = fallback, else
  `min(1, conf_of_map...)`, 1 for a locked map and 0.5 for unlocked), `bpm_map`, `climax_index` (1-based while in or after a
  climax), `climax_count`, `hold_bars_left` (-1 outside POSSESSED).
- Expose to the face: add `const SongMap* songmap` (nullable) to `Frame` (`layouts/frame.h`) filled by `grwave_frame`.
  Do not change any layout/face/scene drawing.
- `grwave_debug_features` (`core/src/grwave.cpp`, `debug_abi[]` in `context.h`) grows from 10 to **20 floats** with this exact layout
  (the web side is being written against it right now): `[0..9]` unchanged, `[10] map_conf, [11] section (label id or -1),
  [12] section_t, [13] bars_to_climax, [14] anticip, [15] bpm_map, [16] climax_index, [17] climax_count, [18] hold_bars_left,
  [19] songmap builder state (0 none, 1 feeding, 2 finalizing, 3 done, 4 failed)`. Document it in the header comment of
  `grwave_debug_features` in `core/include/grwave/grwave.h`. Keep `grwave_activation()` (8 floats) unchanged.
- `grwave_frame` hands the current map (`ctx->songmap.result()` when state done and valid, else nullptr) to the activation
  every frame; no allocation, no copies of the SongMap (pointer only).

Tests (`test_activation_v2.cpp`, registered like the others): plan-driven state at given positions for a 4-section hand map
(INTRO / BUILD / CLIMAX / OUTRO); BUILD gives AWAKE then MANIFEST with `anticip` rising to 1; POSSESSED starts on the climax
downbeat +- one frame with exactly one flash and is held across a plan dip inside the region (the plan holds, the live drive dips);
quiet live input does not leave POSSESSED while the plan says POSSESSED; seek into a climax (no flash) and seek out of it;
duration mismatch falls back to the old machine (compare against an Activation without a map on identical input: identical
output); no map = identical to an Activation that never saw `set_songmap`; reduced motion never POSSESSED and never flashes;
<= 3 flashes / s with two climaxes 1 bar apart; pause releases; reset snaps to DORMANT and keeps the map;
frame-rate independence 60 vs 144 fps (state timeline equal within one frame); NaN safety; `bars_to_climax` countdown values.

Done when: native tests pass (give counts before / after) and a short per-frame timing of `Activation::step` with a map is logged
(must be far below 0.05 ms). Build dir tag: `s4-test`.
