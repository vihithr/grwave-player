# S3 — SongMapBuilder part 2: segmentation, labels, plan, ceiling, synthetic tests, golden compare

Read `brief-common.md` first. S1 (contracts) and S2 (frames, tempo, beats, bars, bar features, intensity, rate trend) are finished:
read `core/src/analysis/songmap.h`, `songmap_internal.h`, `songmap.cpp` and skim the S2 files (small chunks) to see the work state and
the `finalize_sections()` hook S2 left for you. S2's report is in `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\sub\s2-report.md`
(read it; tolerances and the compare script are described there).

Port from `songmap.py` (read in chunks of <= 150 lines): `novelty` (banded: only |i-j| < 16 of the self-similarity matrix is
needed, no full matrix), `segment`, `slope`, `label_sections` (**all routes**: peak / crescendo / drop / soft, the **peak
guarantee**, **margins**, build detection with the acceleration term `acc_r * acc`, OUTRO with `outro_max_s`, INTRO, BREAK, LIFT,
VERSE, merging consecutive BUILD pieces), `plan_states` (entry on the phrase downbeat, fading tail, soft climax, minimum hold in
bars and seconds, merge gap, **35 % safety ceiling**), plus the final `SongMap` fill (bar_t, bar_i = Is, bar_state, bar_anticip,
sections with their bar ranges, regions, `climax_count`, `share`, `valid = true` only when the map is usable: >= 20 s audible,
>= 8 bars, not all silent; otherwise `valid = false`, state `done`).
- Same resumable-step discipline as S2 (novelty per bar in slices, labels/plan are cheap enough for one unit).
- No heap allocation after `begin()`; the section/bar working arrays come from S2's preallocated store or are fixed-size locals
  (kSongMapMaxBars / kSongMapMaxSections).
- Preserve the exact order and thresholds of the prototype; comments should name the rule (peak / crescendo / drop / soft /
  guarantee) and say why, like the Python comments do.

Also: S2 added `SongMapBuilder::set_params()` but `grwave_ctx` / `grwave_songmap_begin` does not call it yet: make
`grwave_songmap_begin` pass `ctx->params.songmap` (small edit in `core/src/grwave.cpp`, only that call). S4 (activation v2) is done and
reads the map you fill (`bar_state`, `bar_i`, `bar_anticip`, `regions`, `sections`); keep the field semantics S1 documented in `songmap.h`.
S4 and S5 are finished; the WASM in `web/wasm/` currently has the stub builder.

Verification (required):
1. Extend `core/tools/songmap_cli.cpp` to print sections (`secs`, `labels`, `S`), `thr`, `states`, `antic`, `possessed`,
   `possessed_s` with the golden JSON's key names and shapes. Extend `sub\compare_stage.py` (S2's) to compare: section count within +-2
   (state any difference), every section boundary within 1 bar, labels identical for CLIMAX / BUILD (others reported, not failed),
   POSSESSED starts within 1 bar and durations within 2 bars, share within 3 points, state array equal on >= 90 % of bars.
   Run all 12 golden names and put the table in your report. The tolerance you pass with is stated in the report.
2. Native tests (`core/tests/test_songmap_sections.cpp`, registered) with synthetic signals GENERATED IN THE TEST (the generators in
   `synth.py`: kick, tone, `bars()` with its options, `trance_one`, `flat`, `two_climaxes`, `crescendo`, `one_peak`, `accelerando`;
   noise from a small deterministic LCG/xorshift, so the numbers differ slightly from numpy: assert design-level expectations with
   the tolerances below, not exact numbers):
   - riser -> drop (128 BPM, build 16 + 8 bars): BPM 128 +- 1.5 %, locked; one CLIMAX starting within 1 bar of 60 s; a BUILD section
     ending at the climax start; POSSESSED from the drop downbeat (+- 1 bar) for >= 8 bars; share <= 35 %.
   - flat (64 identical bars): no CLIMAX, no POSSESSED, no state change after the intro.
   - two climaxes: two CLIMAX sections and two POSSESSED regions, share <= 35 %.
   - classical crescendo: a CLIMAX in the last 30 s by the crescendo route; locked or unlocked both fine.
   - one peak (flat track with one 4 dB louder section): POSSESSED once at that section (+-1 bar), proving the peak guarantee
     (also assert it with `peak_on = 0` in a second `Params` copy: write down whether the peak rule or another route made it, in the
     test comment).
   - accelerando (steady, then 60 s of rising tempo, then held): a BUILD that overlaps the acceleration followed by a CLIMAX.
   - section lengths <= 16 bars; sections cover all bars exactly; POSSESSED regions never overlap and the 35 % ceiling is enforced
     (a synthetic signal that would otherwise be > 35 % possessed); `bar_state` consistent with `regions`; deterministic (two runs of
     the same input give identical maps); chunk-size invariance of the final map.
3. Native-vs-Python agreement on the golden tracks (the six bundled tracks): POSSESSED starts within 1 bar, section counts +-2.
4. Master/opus pair check inside the compare tooling is NOT yours (I1 does it with real decodes).
5. Timing: log feed + finalize wall time (native-in-Node) for `mm3-possession-protocol` and `pd-chopin-funeral-march-xenopoulos`;
   and the per-step slice times (max over the run of one `step(6)` call) so the host's 4 ms budget can be judged.

Build dir tag: `s3-test`.
