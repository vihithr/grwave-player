# I1 — Song Map: 3 rule fixes + port into the core

Project `F:\GRʷAVE Player`, git branch `phase2d-song-map` (already checked out; stay on it,
never touch `main`, never push). Read in small chunks (≤ 300 lines per read).
Long PowerShell chains are blocked by policy: write scripts to files and run them.
Environment: `. .\scripts\env.ps1` then `powershell -ExecutionPolicy Bypass -File scripts\build-wasm.ps1`;
core tests are built with emcc and run under Node via ctest (see CMakeLists / existing tests).

Inputs:
- Spec: `F:\GRʷAVE Player\.kiro\specs\phase2d-song-map\design.md` and `tasks.md` (written by R1).
- Prototype: `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\` (`songmap.py`,
  `synth.py`, `run_all.py`, `plot.py`, `table.py`, outputs in `out\`).
- Current machine: `core/src/dynamics/activation.*`, `core/src/analysis/params.h`, `tempo.*`, `features.*`.
- Steering: `.kiro/steering/architecture.md`, `cpp-core.md`, `compliance.md`, `visual-design.md` §3.

## Step 1 — three rule fixes in the prototype (then re-run all tracks + synth)

1. **Peak guarantee.** The track's strongest section gets at least one POSSESSED when it is
   clearly above the track's typical level (its intensity exceeds the median by a margin in σ
   and in dB, you pick numbers). Target: danse macabre 1925 gets a possession; a truly flat
   synthetic track still gets none. Report what edm-a does and why.
2. **Accelerando.** Add a local tempo / onset-rate trend feature (works without tempo lock):
   a section whose beat rate rises clearly counts toward BUILD / CLIMAX intensity.
   Target: Hall of the Mountain King's final accelerando becomes BUILD → CLIMAX.
3. **Margin / stability.** Rules fire only with a margin over their threshold; prefer the
   stronger candidate when two are close. Add a check that each source/opus pair
   (u-modern-trance ↔ mm3-possession-protocol, u-eerie-trance ↔ mm3-seance-frequency,
   u-upbeat ↔ mm3-lantern-jig) gives POSSESSED starts within one phrase (8 bars) of each other.
   Also try to keep Chopin's quiet trio from being labelled OUTRO.

Keep all 4 synthetic tests passing (add synth tests for 1 and 2). Regenerate PNGs, contact
sheets and `table.md`. Update design.md (§ rules, §12 results table). Safety ceiling stays ~35 %.

## Step 2 — port to C++ (tasks.md, all of it except the face annotation visuals)

- Core song-map analysis module (new files under `core/src/analysis/`), fed in chunks through
  a C ABI (`grwave_songmap_*` per design.md). No heap allocation inside the frame loop; any
  map buffers are preallocated or allocated at begin(). No platform headers in core.
- Activation v2: when a map exists for the current track, states come from the map plan
  (with live features still modulating intensity inside a state); without a map, today's
  machine is the fallback unchanged. Stop / track change / reset snap to DORMANT; pause
  releases naturally; seek is an instant lookup; reduced-motion caps at MANIFEST; ≤ 3 flashes/s.
- Expose the section list and the current section / next-climax countdown through `Frame`
  and through `core.debugFeatures()` so a later visual task can draw them. **Do not design or
  draw any new visuals** (that is reserved for an Opus task); at most expose data.
- Web host: feed decoded PCM to the songmap in idle-time chunks next to the existing overview
  computation (`web/src/...`, find it), ≤ 4 ms per chunk. Bundled and dropped-in tracks both.
- Every new or reused file follows compliance.md headers rules (new work needs no provenance line).
- Native tests with synthetic signals: riser → drop gives BUILD then CLIMAX and POSSESSED on the
  drop downbeat with min hold; flat track gives no POSSESSED; two climaxes; crescendo;
  accelerando; seek mid-climax; reset. Port the prototype numbers so C++ and Python agree on the
  synthetic tests (state the tolerance).
- Measure: WASM analysis time for a ~3 min track in headless Chrome or Node (real number),
  and per-frame core time stays ≤ 2 ms.
- Verify in a real browser (headless Chrome via the existing tooling) that the bundled tracks
  produce the planned state timelines (± one bar), and record a per-track table:
  BPM, sections, POSSESSED segments (start + duration), share %, first BUILD, first CLIMAX.

## Done when

All core tests, web tests and `node scripts/check-baseline.mjs` pass; WASM rebuilt; the
per-track table from the real browser matches the prototype within one phrase; spec updated.
Commit on `phase2d-song-map` with author `vihithr <56507868+vihithr@users.noreply.github.com>`
passed per command (`git -c user.name=... -c user.email=... commit`), never change git config,
do not push. Report: commit hash, test counts, the per-track table, measured timings,
anything you could not make work.
