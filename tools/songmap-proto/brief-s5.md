# S5 — Web host: song-map job, wasm-core wrappers, player wiring (tasks.md T3, web half)

NAMING NOTE: S1's mock already uses the lower-case spelling `songmapBegin / songmapBuffer / songmapFeed / songmapStep / songmapClear /
songmapInfo / songmapSections` (in `web/src/core/mock-core.js`, where `songmapBegin` and `songmapStep` return -1 = "no analysis"). Use
EXACTLY those names everywhere in JS (wherever this brief writes `songMapX`, read `songmapX`); the debug fields keep camelCase
(`mapConf`, `barsToClimax`, ...). The core's `SongMapBuilder` is a member of `grwave_ctx` (S1), the activation already points at its map.

Read `brief-common.md` first. S1 (contracts + ABI v5) is finished: the C ABI `grwave_songmap_begin / _buffer / _feed / _step /
_clear / _info / _sections` exists in `core/include/grwave/grwave.h`, exported in `platform/wasm/CMakeLists.txt`, mocked in
`web/src/core/mock-core.js`. The builder behind it is still a stub (S2/S3 build it in parallel), so **you work against a fake core
in tests** and with a stub-returning real WASM until the builder lands. Never edit anything under `core/` except you may rebuild.

You own: `web/src/audio/songmap.js` (new), `web/src/core/wasm-core.js`, `web/src/player.js` (+ `engine.js` only if it is the right
place for the decode hook; look first), `web/tests/songmap.test.mjs` (new). Read `web/src/audio/overview.js` first and mirror its
structure and conventions (idle-time job, cancel token, how it is cached and started after decode).

Requirements:
- `createSongMapJob(audioBuffer, core, opts)` -> `{ step(budgetMs) -> 'running' | 'done' | 'failed' | 'cancelled', cancel(), progress }`.
  It calls `core.songMapBegin(sampleRate, duration)`, then feeds the channels in chunks of `kSongMapChunk = 16384` frames
  (`core.songMapBuffer(ch)` returns a Float32Array view of the WASM heap: copy `channelData.subarray(a, a + n)` into it, then
  `core.songMapFeed(n)`; mono buffers feed the same data to both channels), then calls `core.songMapStep(6)` repeatedly until it
  returns 0 (done) or < 0 (failed). `step(budgetMs)` does work in a loop but **never runs longer than the budget** (check
  `performance.now()` between units; one chunk copy + feed is the smallest unit): the default slice is **4 ms**.
  The WASM heap view must be re-fetched after any call that may grow memory (the module has memory growth off, but still fetch
  the view per chunk, as `wasm-core.js` does for the overview).
- Scheduling in `player.js` like the overview: after `decodeAudioData` and after the overview job, run the song-map job in idle time
  (`requestIdleCallback` with a `setTimeout(…, 0)` fallback, a 4 ms budget per slice), cancel it on track change / stop / a new
  load (same token pattern as the overview), start it for bundled tracks and for dropped-in files alike. Live input (no AudioBuffer) never starts
  one. Playback must never wait for it; until the map is ready the core runs its fallback machine (that logic is in the core).
  On track change the core's old map is cleared by `songMapBegin` of the new job (or `songMapClear()` when the new track has no job).
  A JS-side cache of results is NOT needed (the core holds one map; recomputing takes ~1 s).
- `wasm-core.js`: wrappers with feature detection (`typeof Module._grwave_songmap_begin === 'function'`; older wasm = no-ops
  returning -1 / zeros so the page still works): `songMapBegin(sr, dur)`, `songMapBuffer(ch)`, `songMapFeed(n)`, `songMapStep(units)`,
  `songMapClear()`, `songMapInfo()` -> `{state, bpm, conf, locked, bars, sections, climaxes, share, duration}` (9 floats, see header),
  `songMapSections()` -> array of `{t0, t1, label, score, bars}`. And extend `debugFeatures()` to the 20-float layout:
  `[0..9]` as before, then `mapConf, section, sectionT, barsToClimax, anticip, bpmMap, climaxIndex, climaxCount, holdBarsLeft, mapState`
  (indexes 10..19, being implemented by another task right now: read the existing wrapper and keep its first ten names unchanged).
  `mock-core.js` already has the no-ops; add the new `debugFeatures` fields there if it mocks them.
- The player exposes (data only, **no new visuals**): `player.songMap` getter returning `{info, sections}` once the job is done
  (null before / after cancel), and the job's state in the existing debug/status surface if there is one. Nothing is drawn.
- Tests (`web/tests/songmap.test.mjs`, same runner as the other web tests; look at `package.json` / how `engine.test.mjs` runs):
  with a fake core, budget respected (a fake clock via an injectable `now()`), every chunk fed exactly once and in order, last
  chunk size correct, mono and stereo, cancel mid-way stops feeding and leaves the core cleared, `failed` propagates (begin < 0), a
  zero-length / very short buffer is handled, and the step loop terminates.
- Manual check that you CAN do: build WASM (`scripts/build-wasm.ps1` uses `build-wasm`; use your own dir `build-s5-wasm` and copy
  nothing into `web/wasm/` unless the wasm in there is older than the ABI; if you must, copy the fresh `grwave.js/.wasm` there and say so),
  load the page in headless Chrome with the existing tooling (look for it: `scripts/serve.mjs`, `docs/`, or a playwright / puppeteer
  install; ask nothing, find it), play a bundled track and confirm the job runs and the main thread long tasks stay under ~6 ms
  while it runs (PerformanceObserver `longtask` or measured slice times). If no headless browser tooling exists, say so and
  stop at the Node tests.

Done when: `node --test` (or the repo's web test command) is green including the new test, `node scripts/check-baseline.mjs` passes
(run it; if it fails for reasons unrelated to you say so), and the report lists the slice-time measurements. Build dir tag: `s5`.
