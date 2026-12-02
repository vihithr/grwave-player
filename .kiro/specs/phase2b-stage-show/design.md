# Phase 2b — The Stage Show

Status: **proposed, waiting for owner approval.** Binding visual rules: `.kiro/steering/visual-design.md` §0 and §8.

## Goal

Turn GRʷAVE from "a page with a visualizer" into one continuous performance on a single canvas:
a fixed-resolution stage, a show director that shapes the session, and six full-stage scenes,
each with its own visual idea driven by named audio features. Keep everything Phase 2 built:
activation, Contest Director, archetype data and shared forms.

## What changes

| Area | Now | Phase 2b |
|------|-----|----------|
| Page | canvas + 5 DOM panels below | full-viewport stage + slim control rail + playlist drawer |
| Resolution | canvas follows window size | logical 960×540, scaled to fit, letterboxed |
| HUD | mixed DOM + canvas text | all on canvas, pixel type, header/footer grammar |
| Composition | one layout | six scenes, own style each, Show mode rotation |
| Session | static | boot → states reshape the stage → scene cuts → `SIGNAL LOST` |

## Architecture

```
PCM ─► analysis ─► Features (once per frame) ─► Activation ─┐
                                                            ├─► Show Director ─► Scene[i].draw(stage, frame)
user / timer ─► Contest Director (archetype) ───────────────┘          │
                                                                       └─► Stage frame + HUD (shared)
```

- **Features** (`core/src/analysis/features.{h,cpp}`): `band[43]`, `rms/peak L/R`, `crest`,
  `low/mid/high`, `onset`, `flux`, `centroid`, `corr`, `width`, `pan`. Pure, frame-rate independent,
  tested against synthetic signals.
- **Stage** (`core/src/layouts/stage.{h,cpp}`): 960×540 logical space, header and footer strips,
  corner/rail mount points, state readout. Scenes draw only inside the stage body.
- **Show Director** (`core/src/show/director.{h,cpp}`): boot sequence, `SIGNAL LOST` outro,
  per-state stage framing (DORMANT inset and clinical → POSSESSED full bleed with HUD at the
  edges), scene cuts (manual pick, or Show mode on phrase boundaries using `onset` + quiet
  detection, min 24 s per scene). Never reads or writes activation; reads it only.
- **Scene interface** (`core/src/scenes/scene.h`): `struct Scene { const char* code; const char* name;
  void (*draw)(DrawList&, const StageRect&, const Frame&); }` plus a registry. One `.cpp` per scene.
  `Frame` carries features, activation, archetype, transition t.
- **C ABI**: `grwave_set_scene(int)`, `grwave_scene_count()`, `grwave_scene_name(int)`, param for
  Show mode. Draw list stays v1.1 unless a scene needs a new opcode (then minor bump).
- **Web host**: stage canvas fills the viewport (`object-fit` style letterbox in the painter),
  control rail (existing transport, volume, archetype, scene, contest/show toggles) with idle fade,
  playlist drawer on `L`, keys `S` next scene, `1`–`4` archetype, `C` contest, `L` playlist.

## Scenes (first six)

| Scene | Composition | Feature → visual mapping | Own style |
|-------|-------------|--------------------------|-----------|
| TELEMETRY | lab bench, refined: fewer boxes, more air | band → bars, rms/peak → dials, scope → traces | clinical bench, ticks and readouts |
| CANDLE CIRCLE | 43 candles in a séance circle around the emblem | band → flame height, rms history → wax melt, pan → smoke drift | ritual circle, sparse, symmetric |
| PROCESSION | horizon line, spirits walk across | onset → spawn, crest → size, flux → walking speed, high → lantern glow | shadow-play silhouettes, flat layers |
| POLYGRAPH | four pens scratch a scrolling paper strip | low/mid/high/onset → pens, flux spikes → `ANOMALY` stamps, centroid → readout | cold lab paper chart, monochrome + accent stamps |
| EMF SWEEP | radar disc, rotating sweep | band → blip angle, energy → distance, rms → sweep speed, onset → ping rings | phosphor CRT, afterglow |
| GATE | archetype structure frames the stage, mirrored spectrum flows through | band → mirrored bars, low → depth breathing, width → gate opening | architectural, strong symmetry |

All six use the archetype's forms (bar, cap, emblem, rail, corner, field) and respond to all four states.
Data still never lies: wherever a band value is shown as length, length = value.

## Fixes carried in

- Pixel font: draw `ʷ` (superscript w) so the name renders as `GRʷAVE`.
- C-01 POSSESSED: thin out pumpkin caps (cap only on held peaks, not every bar).
- C-03 emblem: redraw the stroke column so it reads as no script at all (no Latin letters, no CJK).
- Activation: orchestral recordings (Danse macabre) must reach MANIFEST in loud passages.
- Contest Mode verified in the browser.

## Acceptance

- Opening the page shows only the stage and a faded rail; no stacked panels.
- 960×540 stage stays crisp at 1280×720, 1920×1080, 2560×1440 and a 390×844 phone (letterboxed).
- Pressing Play on the demo: boot sequence, then at least DORMANT → MANIFEST → one POSSESSED, `SIGNAL LOST` at end.
- With Show mode on, one demo play shows ≥ 2 scenes and ≥ 2 archetypes, cuts land within 3 s of a phrase boundary.
- Each scene screenshot is recognizably different from the others at thumbnail size.
- All existing core and web tests pass; new tests: features on synthetic signals, director cut timing, scene registry, draw-list capacity per scene at POSSESSED.
- 60 fps on a mid-range laptop; core ≤ 2 ms, paint ≤ 6 ms per frame.
- `node scripts/check-baseline.mjs` passes.

## Risks

- **Time (deadline 2026-12-04).** Cut order if late: Show mode → EMF SWEEP → GATE. Never cut the stage,
  TELEMETRY refinement, or clean state transitions.
- **Parallel writers.** Scene files are independent; the registry, `Frame` and ABI are owned by one agent.
- **Accessibility.** Faded rail must stay keyboard reachable; focus cancels the fade.
