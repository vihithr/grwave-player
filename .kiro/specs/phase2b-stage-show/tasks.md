# Phase 2b — Tasks

All visual work: Opus 5.5. Owners write only their own files; no git commits by agents.

## S-A Stage, features, director (Opus) — owns `core/src/analysis/features.*`, `core/src/layouts/stage.*`, `core/src/show/**`, `core/src/scenes/scene.h` + registry, `core/src/layouts/frame.h`, `core/src/grwave.cpp`, ABI, CMake, `web/src/render/painter.js`, `web/src/core/**`
- [ ] A.1 Features module + tests
- [ ] A.2 960×540 stage, header/footer HUD on canvas, letterbox scaling in painter
- [ ] A.3 Scene interface + registry + ABI (`set_scene`, `scene_count`, `scene_name`, Show mode param)
- [ ] A.4 Show Director: boot, per-state framing, scene cuts, `SIGNAL LOST`; tests
- [ ] A.5 Port TELEMETRY into a scene and refine (fewer boxes, more air); C-01 cap thinning; `ʷ` glyph
- [ ] A.6 Activation retune for orchestral material

## S-B Scenes CANDLE CIRCLE + GATE (Opus) — owns `core/src/scenes/candle_circle.cpp`, `core/src/scenes/gate.cpp`
- [ ] B.1 CANDLE CIRCLE
- [ ] B.2 GATE

## S-C Scenes PROCESSION + POLYGRAPH + EMF SWEEP (Opus) — owns `core/src/scenes/procession.cpp`, `polygraph.cpp`, `emf_sweep.cpp`
- [ ] C.1 PROCESSION
- [ ] C.2 POLYGRAPH
- [ ] C.3 EMF SWEEP

## S-D Web stage shell + C-03 redraw (Opus) — owns `web/index.html`, `web/styles/**`, `web/src/ui/**`, `core/src/costumes/glyphs_c03.cpp`
- [ ] D.1 Full-viewport stage, slim control rail with idle fade, playlist drawer (`L`), scene picker, keys `S` / `L`
- [ ] D.2 C-03 emblem redraw (no script-like strokes)
- [ ] D.3 Contest + Show mode verified in browser

## Lead (Kiro)
- [ ] Contracts first: `scene.h`, `features.h`, `Frame` additions, before S-B/S-C start
- [ ] Integration, screenshots per scene × archetype, acceptance list in design.md
- [ ] README and demo video script
