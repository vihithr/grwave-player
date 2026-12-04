# Phase 2e: SongMap v2.1 — short tasks

Source: `source-spec.md` (owner's improvement spec, line numbers refer to another checkout:
always find the code by function name, not by line).
Goal (owner, 2026-12-04): switching between climax and the other parts must feel natural while
listening. Not a contest deliverable.

Rules for every task:
- Branch `phase2e-songmap-v21`. One task = one commit. No push.
- Build and test natively only: `scripts\test-native.cmd` (MSVC). No WASM build, no browser.
- Acceptance = new synthetic-signal unit tests + all existing core tests green.
  No per-track reruns, no plots. Do not change the C ABI or the draw list.
- No heap allocation in feed/step/frame. New tunables go in `core/src/analysis/params.h`.
- Time cap 45 min per task. On overrun or a failing test you cannot fix in 2 tries: stop and report.

| # | Task | Spec part | Status |
|---|------|-----------|--------|
| T1 | `plan_states`: extend before merge, no overlap or double count, short-track cap keeps the climax, sections/regions/climax counter in sync, one statistic for MANIFEST | A.1 (B1-B4) | done |
| T2 | Runtime: seek threshold tolerant of main-thread stalls; low sample-rate high band; ±50 ms accent window; remove dead features | A.2 (B5, B6) | todo |
| T3 | Boundary-preserving smoothing so the drop's first bar is not diluted | B.3 (A2) | todo |
| T4 | Runtime transition feel: review how `reveal` ramps into and out of POSSESSED; enter on the drop downbeat, leave on a phrase end with a release curve | owner goal | todo |
| T5 | 3/4 vs 4/4 meter detection | B.4 (A3) | todo |
| T6 | Whole-song bar recurrence score | C | todo |
| T7 | Segmental HSMM decoder replacing the threshold routes | D | todo, decide after T6 |
| T8 | WASM build + web tests + compliance, then publish | — | after owner listens |
