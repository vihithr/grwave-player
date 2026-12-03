# S2 — SongMapBuilder part 1: frame stage, tempo, beats, bars, bar features, intensity, rate trend

Read `brief-common.md` first. S1 (contracts) is finished: `core/src/analysis/songmap.h`, `SongMapParams` in `params.h`,
the ABI wrappers and a stub `songmap.cpp` exist. Read them (small chunks). You replace the stub with the real analysis
for the FIRST HALF of `songmap.py::analyze`; S3 (started after you finish) does segmentation, labels and the plan.

Port, function by function, from `songmap.py` (read it in chunks of <= 150 lines; it is ~600 lines):
`frame_features` (with `halfband_decimate` from common.py), `onset_envelope`, `estimate_tempo`, `track_beats`,
`bars_from_beats`, `bar_features`, `zf`, `intensity` (including the `w_acc * acc` term), `rate_trend`, `accel_per_bar`.
Use the existing `analysis/fft.*` (radix-2, float). All parameters come from `SongMapParams` (no magic numbers).

Structure:
- New files under `core/src/analysis/`: split by stage, each < ~500 lines, e.g. `songmap_frames.cpp` (streaming decimator +
  STFT + frame features), `songmap_rhythm.cpp` (onset, tempo, DP beats, bars, rate trend), `songmap_bars.cpp` (bar features,
  robust z, intensity), and an internal header `songmap_internal.h` declaring the work state (frame store, bar store,
  per-stage progress counters) so S3 can add `songmap_sections.cpp` against it. Add them to `GRWAVE_CORE_SOURCES`.
  Keep `songmap.cpp` as the driver of `SongMapBuilder` (begin / feed / step state machine).
- **Streaming**: `feed()` is called with chunks of any size <= `kSongMapChunk` (1, 777, 16384 ...). The decimator and the frame
  computation carry state across feeds and emit frames as soon as enough samples exist; the result must be **bit-identical
  for any chunking** (test with chunk sizes 1, 777 and 16384 on the same signal). Decimation matches the prototype
  (31-tap windowed sinc, `y = conv(x, h, 'same')[::2]`: the streaming version delays by 15 samples and flushes the tail
  with zeros at the end of input; that is the same as the prototype's zero-padded edges).
  Sample rates <= 32 kHz are not decimated. Frames: N = 2048, hop 512 at the analysis rate.
- **No heap allocation after `begin()`**; `begin()` sizes everything from `duration_s` / `sample_rate` (use
  `std::vector::assign`), with the capacities from design.md section 10 (`kSongMapMaxFrames`, bars <= 1024). Tracks that need more than
  `kSongMapMaxFrames` frames: merge frame pairs (double the hop) as design.md says, or fail `begin()` cleanly with a negative code
  if you cannot (say which in your report).
- **Resumable finalize**: `step(work_units)` must return quickly. One unit ~0.5 ms of work. Slice the heavy loops:
  tempo autocorrelation lags, the DP (slices of ~2000 frames), per-bar features (a few bars per unit), rate-trend windows.
  The state machine remembers where it is; `step` returns >0 until the last stage of YOUR half is done, then hands over to
  S3's stage (leave a clearly marked TODO hook `finalize_sections()` that S3 fills; until then `step` returns 0 and `valid`
  stays false, or fills bar data only).
- The autocorrelation in `estimate_tempo` is computed with FFT in numpy; in C++ a direct sum over the lag window only
  (the prototype needs r[l], r[2l], r[l/2] for lags in the 78-185 BPM range and `r[round(lag)]`): do it directly.
  The rate-trend window spectra use a 4096-point FFT of a Hann-windowed 10 s onset segment: use `Fft(4096)` (allocate in begin).
- Preallocate: windows, twiddles, DP arrays. No `std::function`, no recursion, no exceptions.

Verification (required):
1. A small native tool target (only when `GRWAVE_BUILD_TESTS=ON`): `core/tools/songmap_cli.cpp` ->
   executable `grwave_songmap_cli`, compiled with emcc for Node (`-sENVIRONMENT=node -sNODERAWFS=1
   -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1`), usage: `node build-s2-test/grwave_songmap_cli.js <file.f32> <sample_rate> > out.json`.
   It reads the interleaved stereo float32 file, feeds it in 16384-frame chunks, runs `step` to completion, and prints JSON with the same
   key names as the golden JSON (`bpm`, `conf`, `locked`, `edges`, `bar.{loud,low,lowshare,high,cent,ons,width,peaks,acc,...}`,
   `I`, `Is`, `thr` when available, `n_frames`, `frame_feat` at the same sampled frames) and the elapsed ms of feed and of finalize
   separately (use `std::chrono` in the tool only, never in core). S3 extends it with sections / plan.
2. A Python compare script `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\sub\compare_stage.py <name>` that runs the
   CLI on `golden/<name>.f32` and compares to `golden/<name>.json`. Tolerances to state and hold: frame features relative 1e-3
   (abs 1e-4 for tiny values); bpm within 0.5 %; beat count within 2; every bar edge within 0.06 s of the golden;
   per-bar loud / low / high / cent within 0.15 (their units: dB, dB, dB, log2 Hz); ons within 0.8 /s; `acc` within 0.15;
   `I` / `Is` within 0.05 absolute on >= 95 % of bars. Run it for all 12 golden names and put the table in your report.
   If a stage cannot match, find out why (differences in float32 vs float64 accumulation are fine; logic differences are not).
3. Unit tests in `core/tests/test_songmap_analysis.cpp` (registered): tempo of a synthetic click track at 90 / 128 / 174 BPM within 1 %,
   DP beat phase error < 1 frame, chroma of a 440 Hz tone peaks at pitch class A, robust-z floors (a 0.5 dB loudness wobble gives
   |z_loud| < 0.3), chunk-size invariance (1 / 777 / 16384 identical bit for bit on a 20 s signal), `rate_trend` of a synthetic
   accelerating click track is positive and of a steady one ~0, no allocation after begin (the repo has a pattern for counting
   allocations: see `frame_does_not_allocate`).
4. Timing: log the native-in-Node time of feed + finalize for `mm3-possession-protocol` (162 s) and
   `pd-chopin-funeral-march-xenopoulos` (180 s) for your half. Target: the whole pipeline <= 1.5 s for 5 min; report your half's share.
   If frame features dominate, consider computing two real frames per complex FFT (re/im packing) and say so in your report.

Build dir tags: `s2-test` (native tests + cli) only; no WASM build needed from you (S5 and I1 build WASM).
