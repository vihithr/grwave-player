# Common brief for the Song Map port (I1 sub-tasks)

Project `F:\GRʷAVE Player` (C++17 core compiled with emscripten, web host in `web/`). Git branch `phase2d-song-map` is
already checked out. **Stay on it. Never `git commit`, `git push`, `git checkout`, `git stash`, `git reset`**: the
parent (I1) commits. Other subagents edit other files of the same working tree at the same time; touch only the files
your task names (plus new files you create) and never reformat or revert files you do not own.

## Read first (small chunks, <= 300 lines per read)
- Spec: `F:\GRʷAVE Player\.kiro\specs\phase2d-song-map\design.md` and `tasks.md`. NOTE: the Python prototype is newer
  than design.md in three places (the parent updates design.md at the end): (1) **peak guarantee** rule in
  `label_sections` (`peak_on`, `peak_sd`, `peak_sd_floor`, `peak_db`), (2) **accelerando** feature `rate_trend` /
  `accel_per_bar` (`rt_*`, `w_acc`, `acc_r`) added to the intensity and to the build cue, (3) **decision margins**
  (`margin`) on the climax / soft / build rules and an `outro_max_s` limit on OUTRO. **The Python code is the
  ground truth, not design.md.**
- Prototype (ground truth, port it, never import it): `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\songmap.py`
  (+ `common.py` for the halfband decimator). Synthetic signals: `synth.py` there.
- Golden data: `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\golden\<name>.f32` (interleaved stereo float32,
  44100 Hz) and `<name>.json` (stage values of the prototype: frame features of sampled frames, tempo, beats, bar edges,
  per-bar features, I / Is, sections, labels, plan states, POSSESSED regions, rate trend). Names: `mm3-lantern-jig`,
  `mm3-possession-protocol`, `mm3-seance-frequency`, `pd-chopin-funeral-march-xenopoulos`,
  `pd-danse-macabre-stokowski-1925`, `pd-hall-mountain-king-musopen`, `synth_build_drop`, `synth_flat`,
  `synth_two_climaxes`, `synth_crescendo`, `synth_one_peak`, `synth_accelerando`.
- Steering: `F:\GRʷAVE Player\.kiro\steering\architecture.md`, `cpp-core.md`, `compliance.md` (file header rules: every new file
  gets the project's header form; new work needs no provenance line), `visual-design.md` section 3 (only for context).
- Existing code you will touch or mirror: `core/src/analysis/{fft,bands,features,tempo,params}.*`,
  `core/src/dynamics/activation.*`, `core/src/grwave.cpp`, `core/include/*.h`, `core/src/context.h`,
  `core/src/layouts/frame.h`, `platform/wasm/CMakeLists.txt`, `CMakeLists.txt`, `core/tests/*`, `web/src/audio/overview.js`.

## Rules
- Core: plain C++17, no platform headers, no exceptions / RTTI (`-fno-exceptions -fno-rtti`), no heap allocation inside
  the per-frame loop (`Activation::step`, `grwave_frame`); the song-map analysis may allocate its buffers once in
  `begin()`. Warnings clean at `-Wall -Wextra -Wpedantic`.
- **Do not design or draw any new visuals.** At most expose data. No new draw opcodes, no face changes.
- Follow existing code style and naming; add tests for non-trivial logic (tests live in `core/tests/test_*.cpp`
  and are listed in `GRWAVE_TEST_NAMES` in `CMakeLists.txt`: look at how an existing test file registers itself).
- Environment (PowerShell): `. .\scripts\env.ps1` puts emcc / cmake / ninja on PATH. Configure and build with
  **your own build directories** (never reuse `build-test` / `build-wasm`): e.g.
  `emcmake cmake -G Ninja -S . -B build-<tag>-test -DGRWAVE_BUILD_TESTS=ON` then
  `cmake --build build-<tag>-test --target grwave_tests` and `ctest --test-dir build-<tag>-test --output-on-failure`.
  WASM: `-B build-<tag>-wasm -DGRWAVE_BUILD_TESTS=OFF`, target `grwave_wasm`. `build-*/` is git-ignored.
- `CMakeLists.txt` (`GRWAVE_TEST_NAMES`, `GRWAVE_CORE_SOURCES`) is edited by several tasks at the same time: make small
  single-line `str_replace` edits, never rewrite the whole file, and re-read the lines you added at the end of your task to
  confirm they survived. Registered tests live in a runner capped at `kMaxTests = 128` (S1 counted ~59 + per-scene): if you need
  more than ~12 test names, fold related checks into fewer test functions.
- S1 finished: `SongMap` / `SongMapBuilder` (`core/src/analysis/songmap.h`), `SongMapParams` (`params.h`), `ActivationOut` additions,
  ABI v5 wrappers (`grwave.cpp`), mocks. The builder is a member of `grwave_ctx`; its map survives `grwave_reset()`.
- Long chained PowerShell commands are blocked by the host policy: put multi-step commands in a `.ps1` file in
  `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\sub\` and run that file. Never run a command in the same step as the
  write of the file it needs (write first, run in the next step).
- Keep reads small and keep your context lean: this task may be long. If you notice you are re-reading the same
  files repeatedly, stop reading and write code.
- When done, reply with: files changed (absolute paths), what you verified (commands + results, test counts),
  numbers you measured, anything you could not make work. Be factual and short.
