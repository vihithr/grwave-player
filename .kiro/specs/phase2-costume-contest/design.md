# Design — Phase 2: Costume Contest

Status: **draft, awaiting approval.** Contract between workstreams once approved.

## 0. What exists today (inspected 2026-12-02)

| Part | File | Notes |
|------|------|-------|
| Console layout | `core/src/layouts/console.cpp` (614 lines) | one monolithic layout: bezel, screws, brushed metal, rounded screens, candle caps |
| Frame inputs | `core/src/layouts/frame.h` | bands, peaks, levels, scope traces, ghosts, energy, signal |
| Draw list | `core/src/render/drawlist.*` | v1.0, 11 opcodes incl. `ROUND_RECT` |
| Slots | `core/src/render/theme_slots.h`, `web/src/render/themes.js` | 11 slots, one theme (Phosphor Crypt) |
| Painter | `web/src/render/painter.js` | round joins/caps, glow layer, batching |
| Deck CSS | `web/styles/console.css`, `web/index.html` | rounded chassis, CSS screws, radial gradients |
| Scope | `core/src/analysis/scope.*` | **256** points per channel, 3-frame trail |
| Layouts | — | only Console exists; the other 14 are roadmap |

Kept unchanged: FFT, bands, ballistics, levels, scope capture, afterimage, engine, playlist, demo track.

## 1. Architecture changes

```
grwave_frame
  ├─ analysis + ballistics            (unchanged)
  ├─ Activation::step(signals, dt)    NEW  core/src/dynamics/activation.*
  ├─ ContestDirector::step(dt, onset) NEW  core/src/costumes/contest.*
  ├─ Frame { …, const ActivationOut* act, const Stage* stage }
  └─ layout::build(dl, frame, vp)
        uses modules  NEW core/src/layouts/modules/*  (chassis, spectrum, dial, scope, emblem, hud)
        modules ask   NEW core/src/costumes/archetype.h  (const Archetype& by id)
        modules draw  NEW core/src/render/glyph.*, pixel_font.*, shapes.* (chamfer, ticks)
```

- `console.cpp` is replaced by `layouts/telemetry.cpp` (layout 0) that only arranges modules.
- Modules never branch on archetype id. They read form ids and glyph tables from `Archetype`.
- `Stage` = `{ archetype_id, prev_archetype_id, transition_t 0..1, mode, turn_elapsed_s }`.

### New C ABI (additive, `GRWAVE_ABI_VERSION` 1 → 2)

```c
void         grwave_set_archetype(grwave_ctx*, int id);            /* 0..3, manual pick */
/* params: 7 contest_mode (0 manual, 1 contest), 8 contest_period_s */
const float* grwave_activation(grwave_ctx*);  /* [state, reveal, surge, drive, energy, onset, hi_density, width] */
const float* grwave_stage(grwave_ctx*);       /* [archetype, prev, transition_t, mode, turn_elapsed_s] */
```

The host reads `grwave_activation` / `grwave_stage` to tint the DOM deck and update aria-live text.

## 2. Activation (state machine)

Signals per frame, from existing ballistics output (no new FFT work):

| Signal | Source | Meaning |
|--------|--------|---------|
| `energy` | mean VU RMS (0..1) | loudness |
| `onset` | positive flux of bands 0–7, divided by its 4 s running mean | kick / low transient |
| `hi_density` | share of bands 30–42 above 0.35 | brightness / busyness |
| `width` | \|L−R\| / (L+R) on RMS | stereo motion |

`drive = clamp(0.55·energy_n + 0.20·hi_density + 0.15·min(onset/3,1) + 0.10·width)`.
`energy_n` blends absolute loudness with loudness relative to a slow 10 s peak follower
(50 / 50), so quiet masters still transform but real quiet passages rest.

`A` = asymmetric follower of `drive`: rise τ 0.6 s, fall τ 2.0 s (frame-rate independent, `1-exp(-dt/τ)`).

```
            A > 0.20            A > 0.48             surge / climax
 DORMANT ───────────► AWAKE ───────────► MANIFEST ─────────────────► POSSESSED
         ◄─────────── A < 0.12 ◄────────── A < 0.36  ◄── burst ends ──┘
   min dwell 1.2 s per state           surge   = onset > 2.5 AND A > 0.62
                                       climax  = A > 0.78 held for 2 s
                                       burst   = 0.15 s rise, 1.6 s hold, 1.2 s fall (≈3 s)
                                       cooldown 10 s after burst; re-entry blocked
```

- **Continuous blend:** each state has `reveal_k` that eases toward 1 when state ≥ k (τ 0.35 s) and
  toward 0 otherwise. Modules use `reveal_k`, so nothing pops.
- **Surge envelope** `surge` 0..1 drives the burst effects; the one allowed flash is at its rise.
- **Silence / pause:** `drive` = 0 → A falls → states step down by thresholds (~3–5 s to `DORMANT`).
- **Reset / stop / track change:** state, A, reveal, surge, cooldown, followers = 0 immediately.
- **Missing data:** non-finite or absent → treated as silence. Mock core reports `DORMANT`.
- **Reduced motion:** `POSSESSED` disabled (surge ignored), reveal τ unchanged, no flash.
- Parameters live in `params.h` (`ActivationParams`), all in seconds.

## 3. Archetype data model

```cpp
struct Glyph {                 // authored in a 32×32 unit grid
    const int8_t* strokes;     // polyline list: [n, x0,y0 … ] … terminated by 0
    const uint32_t* matrix;    // 24 rows × 24-bit mask for dot-matrix mode (may be null)
    bool mirror_x;             // store left half only
};
enum BarForm  { kBarSegments, kBarRibs, kBarPetals, kBarStrips, kBarWisps };
enum CapForm  { kCapTick, kCapGlyph };
enum DialForm { kDialRing, kDialEye, kDialCompass, kDialSlitEye };
enum RailForm { kRailTicks, kRailBones, kRailPapelPicado, kRailTrigrams, kRailShide };
enum ScopeForm{ kScopeLine, kScopeSpikes, kScopeDotted, kScopeBrush, kScopeWisp };
enum FieldForm{ kFieldGrid, kFieldAlchemy, kFieldSunburst, kFieldLuopan, kFieldTorii };

struct Archetype {
    const char* code; const char* name; const char* tradition; const char* note;
    int accent_slot_base;                 // 16 + 8·id
    Glyph emblem, cap, corner;
    BarForm bar; DialForm dial; RailForm rail; ScopeForm scope; FieldForm field;
    float sway, jitter, burst_spread;     // small per-archetype motion tuning
};
```

- Tables in `core/src/costumes/archetypes.cpp`, glyph data in `costumes/glyphs_*.cpp`
  (hand-authored coordinates, original work).
- Each form is one shared routine: e.g. `draw_bar(form, rect, value, reveal)`. `kBarSegments` is the
  neutral chassis form; at `reveal_2` the bar morphs into the archetype form with the **same top edge**.
- **Glyph renderer** has three modes, all allocation-free:
  - `trace(p)` — strokes drawn up to path-length fraction `p` (draw-on effect; AWAKE outline).
  - `matrix(fill)` — dot cells lit where mask = 1 and a band value maps above the cell's row (POSSESSED).
  - `scan(y)` — only rows above a moving scanline (transition wipe).

### Mount-point timeline per state

| Mount point | DORMANT | AWAKE | MANIFEST | POSSESSED |
|-------------|---------|-------|----------|-----------|
| field | grid | archetype field at 0.06 α | 0.14 α | 0.22 α + pulse on surge |
| corner | plain chamfer + ticks | corner glyph traced 0→100 % | lit in accent | lit + glow |
| rail | ticks | pattern fades in | pattern sways with mid bands | pattern reacts per band |
| emblem | hidden | outline trace | full stroke, accent | dot-matrix lit by spectrum |
| bars | segments, base color | segments, accent tint at peaks | archetype bar form | form + glow + burst spread |
| caps | thin tick | tick | cap glyph | cap glyph, enlarged ×1.4 |
| dial | ring gauge | ring + etched marks | eye / compass form | pupil/needle reacts to peaks |
| scope | line | line, accent | archetype scope form | form + afterglow |

## 4. Contest Director

- Mode manual: archetype = user pick. Mode contest: after `period` (default 32 s), arm a switch;
  take it on the first `onset > 2.0` or a 0.5 s quiet gap, or at `period + 4 s` regardless.
- Reads the shared `onset` / `energy` signals only (read-only). Never reads or writes Activation.
- Transition 0.35 s: horizontal slice wipe (old archetype above the scanline, new below, via
  `CLIP_RECT`), a 1-row static band at the line, HUD frequency readout sweeps `TUNING 13.70 → 66.60`.
- Reduced motion: 0.2 s crossfade, no static band.
- Track change does **not** reset the Director (the contest keeps going); `grwave_reset` resets only
  `turn_elapsed_s` pause logic, not the pick.

## 5. Draw list v1.1 (minor bump, additive)

| Op | Name | Args | Why |
|----|------|------|-----|
| 11 | POLYGON | n, x0, y0, … (filled, even-odd) | chamfered panels, glyph fills |
| 12 | DOTS | size, n, x0, y0, … | dot-matrix emblem and fields in one batched record |
| 13 | CLIP_RECT | x, y, w, h | protected zones, wipe |
| 14 | CLIP_RESET | — | |

- `ROUND_RECT` stays in the protocol for compatibility; the new layout does not emit it.
- Capacity 64 k → 128 k floats (matrix + patterns); overflow counter unchanged.
- Painter: `lineJoin = 'miter'`, `lineCap = 'butt'`; DOTS batched as one path of squares.

### Palette slots

| Range | Use |
|-------|-----|
| 0–10 | base LAB slots (names unchanged, values from visual-design §7) |
| 11–15 | reserved base (hud, hud_dim, flash, field, void) |
| 16 + 8·id + k | archetype accents: k = 0 accent, 1 accent2, 2 accent3, 3 hot, 4 glow, 5 field, 6 ink, 7 spare |

`themes.js` becomes `palettes.js`: one base table + four accent blocks, all resolved every frame.
The deck CSS reads `--accent*` from the current archetype and `data-state` from activation.

## 6. Readability guard

- Layer order and alpha caps from visual-design §5 are enforced by the modules (field module clamps α).
- HUD and readout are drawn last, inside `CLIP_RECT` zones the field never enters.
- Flash: only at surge rise, ≤ 0.12 s, area ≤ face, and a 0.34 s minimum gap (≤ 3/s).

## 7. Reusable components (new)

| Component | Used by |
|-----------|---------|
| `render/shapes` — chamfer rect, tick scale, bracket, hairline grid | all modules |
| `render/pixel_font` — 5×7 glyph table, `draw_text(dl, x, y, px, str)` | HUD, headings, serial |
| `render/glyph` — trace / matrix / scan | emblem, caps, corners |
| `dynamics/activation` | every module, host HUD |
| `costumes/archetype` + tables | every module |
| `layouts/modules/*` | every future layout |

## 8. Migration risks

| Risk | Mitigation |
|------|------------|
| Rewrite breaks Phase 1 behaviour | keep analysis untouched; Phase 1 tests stay; add parity test: bar tops equal band values |
| Draw list overflow in `POSSESSED` | DOTS opcode, 128 k capacity, test at 2560×1440 asserts overflow = 0 |
| Paint budget blown by glyph work | glyph geometry pre-scaled at viewport change; one glow blur per frame |
| State flicker on real music | simulation tests with synthetic envelopes (ramp, pulse train, silence) + demo track run |
| Cultural missteps | integrity checklist in tasks, review each archetype against visual-design §4 before merge |
| Photosensitivity | flash limiter test (count flashes over 10 s of pulse train) |
| Mock core / old painter mismatch | mock stays v1.0; painter supports v1.0 and v1.1 |
| Deadline (2026-12-04) | order of work in `tasks.md`: chassis + activation + C-01 first, ship, then C-02…C-04 |

## 9. Acceptance criteria

1. Silent load: face looks like a neutral lab instrument, no motif, state `DORMANT`.
2. Demo track: reaches `AWAKE` in the intro, `MANIFEST` in the full section, `POSSESSED` 1–3 times
   at the climax, each ≤ 4 s, never two within 10 s.
3. Pause during `MANIFEST`: steps down to `DORMANT` in ≤ 5 s, no flash. Stop: `DORMANT` same frame.
4. Synthetic tests: steady pink noise holds one state with 0 transitions after settling;
   60 vs 144 Hz state timelines match ±1 frame; NaN input → `DORMANT`.
5. Every archetype renders every state (16 screenshots) with no overflow and no console errors.
6. Bar top, cap, meter and scope values equal Phase 1 mapping (parity test).
7. Contest Mode rotates all four; activation timeline is identical with Contest on or off.
8. Reduced motion: never `POSSESSED`, no wipes, no flashes.
9. 60 fps at 1920×1080 in `POSSESSED` in Chrome on this machine; core ≤ 2 ms, paint ≤ 6 ms.
10. Phase 1 checklist still passes; `node scripts/check-baseline.mjs` passes.
