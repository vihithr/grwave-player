# R1 — Song Map research (activation v2)

Project: `F:\GRʷAVE Player` (C++17 core → WASM, web host). Read the steering files in
`F:\GRʷAVE Player\.kiro\steering\` (architecture, visual-design §3, compliance) first.
Read big files in small chunks (≤ 300 lines per read): long contexts have caused TLS failures.

## Why

The owner checked the live build and is happy except for the 4-state activation
(`core/src/dynamics/activation.cpp/.h`, params in `core/src/analysis/params.h`, tempo in
`core/src/analysis/tempo.cpp`, features in `core/src/analysis/features.cpp`).
Today it is mostly loudness-driven: a causal drive (loudness, low onset, hi density, width,
phrase lift) plus a whole-track **peak-loudness percentile** profile. POSSESSED needs an event,
holds while the playhead is in the loudest percentile, max 20 s, share cap 25 %.

Owner's asks (verbatim intent):
- use pitch, BPM, multi-pitch harmony (how many notes / how dense the harmony is);
- tune how fast states switch;
- detect the **build-up before a climax** and **annotate** it;
- once POSSESSED triggers, keep it for at least a while;
- do not rely only on proportions/percentiles: also judge by **extrema and variance**.

## Direction (Kiro approved; you design the details)

1. **Song map, computed once per track, offline, in the core.** The host already decodes the
   whole file (it builds the track overview in idle-time chunks). Add a pure core analysis that
   the host feeds decoded PCM in chunks (e.g. `grwave_songmap_begin(sr, seconds)`,
   `..._feed(ptrL, ptrR, n)`, `..._end()`), so the main thread never blocks and core stays a pure
   function (no files, no clock). Live input without a map falls back to today's machine.
2. **Per-beat / per-bar features** on a tempo grid (reuse tempo.cpp ideas, offline is easier:
   whole-track autocorrelation): loudness, low energy, onset density, spectral flux, centroid,
   stereo width, **chroma (12 pitch classes from FFT bins)**, **harmonic density / polyphony**
   (e.g. number of active pitch classes, chroma entropy), pitch register / melodic height,
   maybe tonal tension (chroma change vs previous bar). Pick what earns its place.
3. **Segmentation** into sections (novelty on a bar self-similarity matrix, or simpler if it
   works as well), boundaries snapped to bars and preferably 4/8-bar phrases.
4. **Section intensity from statistics, not only percentiles:** z-scores against the track's own
   mean and σ, local extrema, variance of the intensity curve, contrast with the previous
   section. A climax is a statistical outlier / local maximum, not "the top 8 %". Flat tracks
   (small σ) get a gentler lifecycle, not a fake climax. Several climaxes are allowed.
5. **Build-up detection and labels:** sections leading into a climax with rising intensity
   slope, rising centroid / high-band riser, rising onset density (rolls), low-band drop-out
   (filter sweep), harmonic tension. Label each section: INTRO / VERSE / BUILD / CLIMAX
   (DROP) / BREAK / OUTRO (names are yours). The map may look ahead: annotating a build-up
   before the drop is now the point (owner decision 2026-12-03, supersedes "nothing ahead is
   read").
6. **State plan from the map:** DORMANT/AWAKE/MANIFEST follow section intensity; BUILD ramps
   AWAKE → MANIFEST with anticipation; POSSESSED enters on the climax downbeat (bar-aligned)
   and holds **at least a minimum (in bars, e.g. 8 bars, and ≥ ~6 s)** or to the end of the
   climax section, ignoring short dips; then decays to MANIFEST. Live features still modulate
   intensity inside a state (motion follows sound). Switching speed tempo-aware (rise/fall
   in beats, transitions quantised to beat/bar when locked). Replace the 25 % share budget as
   the main rule with the statistical criterion; keep only a loose safety ceiling
   (propose a number, ~35 %) so a track is never possessed throughout.
7. Seek = instant lookup in the map. Stop / track change still snap to DORMANT.
8. Propose how the face shows the annotations (e.g. section strip on the track overview,
   `BUILD ▸ 4 BARS` countdown in the header). Describe it; do not draw it.

## Your job (research + design, NO core/web code changes)

1. Build a prototype in `C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\`
   (Python with numpy/scipy/matplotlib installed with `pip install --user` is fine, or Node).
   Decode with ffmpeg to mono/stereo float. Do not use librosa or any library's beat/key/chord
   detector in the proposed algorithm: everything must be portable to plain C++ (you may use
   a library only as a cross-check).
2. Test tracks:
   - `F:\GRʷAVE Player\web\audio\*.opus` (6 tracks: 3 AI trance/jig, 3 classical).
   - `C:\Users\Administrator\.kiro\crew\uploads\381a038c2fc34c079c9c691d61d9c95e_*.mp3` (modern trance),
     `b639b2cb4e57434794db52cbb8c928af_*.mp3` (eerie trance), `3efcad6b777a4dff878bb76beb5db6c7_*.mp3` (upbeat),
     `64ae2b43cedd439f8903e2b077171764_*.mp3` and `9cb7e212549a4b688080004cf136839e_*.mp3` (EDM; check whether these two are identical).
3. For every track produce one PNG: intensity curve, features, section labels, old vs new state
   timeline (re-implement the old machine roughly, or approximate it from its rules).
   Build a contact sheet of all PNGs.
4. Write `F:\GRʷAVE Player\.kiro\specs\phase2d-song-map\design.md` (English): features and
   formulas, segmentation, labelling rules, state plan, timing in beats/bars, min hold,
   safety ceiling, fallback, C ABI additions, memory/time budget (offline analysis of a 5 min
   track must run in chunks of ≤ 4 ms, total ≤ ~1.5 s on the web), test plan with synthetic
   signals (build-up riser → drop, flat track, two climaxes, classical crescendo), and a
   per-track result table (section labels, POSSESSED segments with times and durations,
   share %, first BUILD and first CLIMAX time). Also `tasks.md` split into independent
   implementation tasks (core analysis, activation v2, C ABI + web host feeding, face
   annotation visuals) with owners left blank.
5. Be honest where it fails (classical rubato, tracks with no drums, flat masters).

## Stop condition

Done when design.md, tasks.md, the PNGs and contact sheet exist. Report: path list, the
per-track table, the 3 biggest risks. Do not commit, do not edit files outside the spec folder
and your scratch folder. Long shell chains are blocked by policy: write scripts to files and run them.
