# Phase 2d — Song Map tasks

Design: `design.md` in this folder. Reference prototype:
`C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\songmap.py` (port it, do not import it).
Tasks T1–T4 can start in parallel once T0 is merged; T5 needs T1–T4.

## T0 — Contracts (small, first)
Owner:
- `params.h`: `SongMapParams` with every value in design §14; `Params::songmap`.
- `core/src/analysis/songmap.h`: `SongMap` POD result (bar edges, bar I, sections `[t0, t1, label, score, bars]`,
  plan per bar, `anticip` per bar, POSSESSED regions, bpm / conf / locked, duration) and `SongMapBuilder` interface
  (`begin`, `feed`, `step`, `result`).
- `ActivationOut` additions at the end (design §7.2). `grwave.h` ABI v5 prototypes (design §9).
- Done when: core builds with stubs; ABI version bumped; mock-core no-ops added.

## T1 — Core analysis: SongMapBuilder
Owner:
- Frame stage (design §2): halfband decimation, STFT N 2048 / hop 512 reusing `analysis/fft.*`, frame
  features incl. tonal peaks, chroma, peak count; fixed-size stores (design §10), no heap after create.
- Finalize stage, resumable in work units: onset envelope, tempo autocorrelation with octave fold, DP beats,
  downbeat, bars, bar features, robust floored z, intensity, banded SSM novelty, segmentation, labels, plan,
  35 % ceiling.
- Tests: design §11 items 1–5 (synthetic signals generated in the test), chunk-size invariance.
- Done when: the four synthetic tests pass with the bracketed results within 1 bar, and a 5 min track runs in
  ≤ 1.5 s total natively at -O2 (log the time).

## T2 — Activation v2
Owner:
- `Activation::set_songmap(const SongMap*)`; step() uses the plan when present and the duration matches,
  else the current machine unchanged (keep its tests green).
- Bar lookup, transitions at bar edges with ½-beat lead, tempo-aware reveal / surge timing, minimum hold,
  live modulation `plan_mix`, seek lookup, stop / reset snap, reduced motion cap, new outputs.
- Tests: plan-driven state at given positions, min hold across a dip, seek into a climax (no flash),
  duration mismatch falls back, reduced motion never POSSESSED.
- Done when: native tests pass and the old activation tests are unchanged.

## T3 — C ABI + web host feeding
Owner:
- `grwave.cpp`: ABI v5 functions (design §9), map kept across `grwave_reset()`, cleared on begin / mismatch.
- `web/src/audio/songmap.js`: idle-time job like `overview.js` (≤ 4 ms slices, cancel on track token,
  cache per playlist item); `wasm-core.js` wrappers with feature detection; `player.js` starts the job after
  decode, after the overview job.
- Tests: node test of the job slicing with a fake core (budget respected, cancel works); manual: main thread
  never blocks > 4 ms (Performance panel).
- Done when: the map is ready within ~2 s of decode for a 5 min track on the dev laptop and fallback runs until then.

## T4 — Face annotations (visual: assign to Opus)
Owner:
- Section strip under the overview, header readouts (`SEC`, `BUILD ▸ N BARS`, `DROP 01/02`, `HOLD`),
  BUILD anticipation on the corner brackets, `MAP --` while pending (design §8). Palette slots only, 1 px
  hairlines, no new opcodes.
- Done when: screenshots of possession-protocol at 1:45 (BUILD countdown), 2:10 (DROP + HOLD) and of a track in
  fallback are reviewed.

## T5 — Golden runs and tuning
Owner:
- Native CLI or test that prints the design §12 table for the bundled tracks; compare with the prototype
  (section count ±2, POSSESSED start within 1 bar).
- Add the master-vs-opus pair check (design §13 item 1) and the decision-margin rule if the pair still differs.
- Done when: the table is committed to this folder as `results.md` and the owner has listened to the 6 bundled
  tracks with the new plan.
