# S1 — Contracts and ABI v5 stubs (tasks.md T0 + the ABI half of T3)

Read `brief-common.md` in this folder first. You are sub-task S1 of I1. Goal: everything other tasks need to compile
against, with a working-but-trivial implementation, so S2/S3 (the builder), S4 (activation) and S5 (web) can run in
parallel afterwards.

Deliver:
1. `core/src/analysis/params.h`: `SongMapParams` holding EVERY tunable of the Python `P` dict in songmap.py
   (same names, same default values, grouped with comments; arrays as small `float[]`/`int[]`, e.g. floors, weights,
   `seg_k`, `build_lens`) plus the runtime values from design.md section 14 (`rise_beats 1`, `fall_beats 2`,
   `surge_fall_bars 2`, `plan_mix 0.6`, `reveal_lead_beats 0.5`). Add `SongMapParams songmap;` to `Params`.
2. `core/src/analysis/songmap.h` (+ `songmap.cpp` as a stub that compiles and is already in `GRWAVE_CORE_SOURCES`):
   - fixed capacities: `kSongMapMaxBars = 1024`, `kSongMapMaxSections = 128`, `kSongMapMaxRegions = 32`,
     `kSongMapChunk = 16384` frames, `kSongMapMaxFrames = 32768` (analysis frames; longer tracks: the builder doubles
     the hop, see design 10).
   - `enum SectionLabel { INTRO, VERSE, LIFT, BUILD, CLIMAX, BREAK, OUTRO }` (the same order as `LABELS` in songmap.py).
   - `struct SongMapSection { float t0, t1; int label; float score; int bar0, bar1; };`
   - `struct SongMap` (POD, no pointers to heap, copyable): `valid`, `duration_s`, `sample_rate`, `bpm`, `conf`,
     `locked`, `n_bars`, `bar_t[kSongMapMaxBars + 1]`, `bar_i[]` (smoothed intensity Is), `bar_state[]` (uint8),
     `bar_anticip[]`, `n_sections`, `sections[]`, `n_regions`, `regions[]` ({bar0, bar1}), `climax_count`, `phrase`,
     `share` (POSSESSED share of audible time), plus `bool silent_bar[]` if the plan needs it. Keep it under ~60 KB.
     Helper methods (header-inline, no allocation): `int bar_at(float t) const` (binary search), `int section_at(float t)`,
     `int next_climax_bar(int bar) const`.
   - `class SongMapBuilder`: `begin(int sample_rate, float duration_s)` (returns 0 ok, <0 too long / bad args;
     allocates every work buffer here, with `std::vector::assign`), `float* buffer(int channel)` (core-owned,
     `kSongMapChunk` floats per channel), `void feed(int frames)`, `int step(int work_units)` (after the last feed;
     returns >0 = call again, 0 = done, <0 = failed), `void clear()`, `const SongMap& result() const`,
     `state()` (idle / feeding / finalizing / done / failed). **Stub behaviour for now**: `feed` accepts frames,
     `step` returns 0 immediately and the result stays `valid = false`. S2/S3 replace the stub.
3. `core/src/dynamics/activation.h`: append to `ActivationOut` (at the END of the struct) the fields `section` (int, label id,
   -1 none), `section_t` (0..1), `bars_to_climax` (int, -1 none within 32 bars), `anticip` (0..1), `map_conf`
   (0 = fallback / no map), `bpm_map`, `climax_index` (1-based, 0 none), `climax_count`, `hold_bars_left` (-1 none).
   Declare (do not implement; S4 does) `void set_songmap(const SongMap*)` on `Activation` (a stub that stores the
   pointer is fine, `step()` stays unchanged).
4. ABI v5 (design.md section 9) in `core/include/grwave/grwave.h` and `core/src/grwave.cpp`: bump the ABI version
   constant / doc comment, add `grwave_songmap_begin / _buffer / _feed / _step / _clear / _info / _sections`
   as thin wrappers over a `SongMapBuilder` that the context owns (`grwave_ctx` in `core/src/context.h`; allocate the builder
   lazily or as a `std::unique_ptr` so a context without a song map costs nothing). `_info` returns
   `[state, bpm, conf, locked, bars, sections, climaxes, share, duration_s]` (9 floats); `_sections` returns
   `n_sections x [t0, t1, label, score, bars]` in a context-owned float array (cap kSongMapMaxSections).
   The map and its builder **survive `grwave_reset()`** and are cleared by `_begin` / `_clear` (and by the host on a
   duration mismatch: that part is S4's). `grwave_set_track_info` and the existing overview functions keep working.
   Add the exports to `platform/wasm/CMakeLists.txt` (`GRWAVE_EXPORTS`). **WASM memory: `-sALLOW_MEMORY_GROWTH=0`
   with `INITIAL_MEMORY=16MB`.** Estimate the builder's work buffers (design 10: ~3.4 MB) plus the existing context and
   raise `INITIAL_MEMORY` only as far as needed (say what you chose and why).
5. `web/src/core/mock-core.js`: no-op / benign implementations of the same functions (look at how the overview ones
   are mocked) so the mock core keeps working. Do NOT touch `wasm-core.js` / `player.js` / `engine.js` (S5 owns them).
6. Tests (`core/tests/test_songmap.cpp`, registered like the others): the POD/helpers (`bar_at` / `section_at`
   on a hand-made map), builder state machine with the stub (begin -> feed -> step -> done, `begin` with duration
   > capacity fails, buffer pointers stable), ABI wrappers round trip, and "map survives grwave_reset()".
   Existing tests must stay green.

Done when: a WASM build and the native test build both succeed warning-free, `ctest` passes (give the count before and
after), and the header comments describe each field's meaning and unit. Do not implement analysis or activation logic.
Build dir tag: `s1`.
