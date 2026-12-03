# Phase 2d — Song Map and Activation v2 (design)

Status: research done, prototype measured on 11 tracks and 4 synthetic signals. No core or web code
changed yet. Owner asks covered: pitch / BPM / harmony features, tempo-aware switching speed,
build-up detection with annotation, a minimum POSSESSED hold, and statistics (extrema, variance)
instead of percentiles alone.

Prototype (Python + numpy, written to port 1:1 to C++17; no library beat, key or chord detector):
`C:\Users\Administrator\.kiro\crew\scratch\3b1dd674\songmap\` — `songmap.py` (the algorithm),
`oldmachine.py` (today's activation re-implemented from `activation.cpp` with default params),
`synth.py` (the four synthetic tests), `run_all.py`, `plot.py`, `table.py`, `dupcheck.py`.
Figures: `out\<track>.png`, `out\contact-sheet.png` (real tracks), `out\contact-sheet-synth.png`.

## 1. Shape

```
 host: decodeAudioData ─► AudioBuffer ─► idle-time job ─► grwave_songmap_feed(L, R, n) ...
                                                       └► grwave_songmap_step(budget) until done
 core: SongMapBuilder (offline, chunked, no clock, no files)
         frames ─► onset envelope ─► tempo + DP beats ─► bars ─► bar features ─► intensity
         ─► segmentation ─► labels ─► state plan  ═══►  SongMap (per track, kept across reset())
 core: Activation::step(position_s)  ── map present & matches duration? ── yes: plan lookup + live modulation
                                                                        └─ no : today's machine (unchanged)
```

- The map is a pure function of the PCM. It is built once per track, offline, in small pieces; the
  frame loop only does an O(log bars) lookup.
- The map may look ahead (owner decision 2026-12-03): a BUILD is labelled because a CLIMAX follows it.
- Activation stays separate from the Contest Director (architecture invariant). The face reads the map
  through `Frame` for annotations only.

## 2. Frame features (offline, ~43 frames/s)

Input is decimated to the analysis rate `sa = sr / 2` when `sr > 32 kHz` (22.05 or 24 kHz) with a
halfband FIR on the mono mix (15 taps, every other coefficient zero, ~8 MAC per output sample).
STFT: N = 2048 Hann, hop 512 (23.2 ms at 22.05 kHz). Magnitudes normalised as in `bands.cpp`
(`4/N`). Per frame `t`:

| name | formula | earns its place because |
|---|---|---|
| `pow` | mean of mono² over the window | loudness |
| `side` | mean of ((L−R)/2)² (time domain, full rate) | stereo width = side / (side + pow) |
| `low` | Σ P[k], 30–150 Hz | kick / bass, drop detection |
| `high` | Σ P[k], 4–10 kHz | hats, risers, orchestral brightening |
| `cent` | Σ f·|X| / Σ |X|, 50 Hz–10 kHz | brightness / riser sweep |
| `flux` | Σ max(0, ln(1+100|X_t|) − ln(1+100|X_{t−1}|)), 30 Hz–10 kHz | onset envelope |
| `lflux` | same, 30–200 Hz | downbeat pick |
| tonal peaks | local maxima of |X| in 100 Hz–4 kHz, parabolic refinement on ln|X| | pitch features below |
| `peaks` | number of peaks ≥ 10 % of the frame's max | harmonic density / polyphony |
| `height` | Σ w·log2 f / Σ w over those peaks | register (kept, low weight: tracks `cent` closely) |
| `chroma[12]` | peaks ≥ 5 % in 100 Hz–2 kHz, pc = round(12·log2(f/440)+69) mod 12, weight = |X| | harmony |

Onset envelope `o[t] = max(0, flux[t] − mean_1s(flux)[t])`.

## 3. Tempo, beats, bars

1. **Tempo**: autocorrelation `r` of `o` (mean removed, normalised by `r[0]`) over lags for
   78–185 BPM. Score `s(l) = r[l] + 0.5 r[2l] + 0.25 r[l/2]`, multiplied by a log-Gaussian prior
   (centre 125 BPM, σ = 1 octave). Parabolic refinement of the peak. `conf = r[lag]`.
   The 78–185 window is an octave fold: with 60–200 the two EDM tracks locked at 69.9 BPM (half
   time) and gave 13.7 s bars, which made the 8-bar hold 110 s long.
2. **Beats**: Ellis dynamic programming on `o/σ(o)`:
   `C[t] = o[t] + max_{p ∈ [t−2τ, t−τ/2]} (C[p] − α·ln²((t−p)/τ))`, α = 100, backtrace from the best
   `C` in the last period. Whole track, O(frames · τ). Handles mild rubato.
3. **Downbeat**: for each phase φ ∈ 0..3, mean over beats `i ≡ φ (mod 4)` of
   `z(lflux around the beat) + 0.7·z(1 − cos(chroma_i, chroma_{i−1}))`; best φ wins. 4/4 assumed.
4. **Bars**: every 4th beat from φ; a pickup bar from 0 if the first downbeat is > 0.3 s; extended
   with the period to the end. `locked = conf ≥ 0.12`. Unlocked tracks (Chopin −0.01, Mountain King
   0.06) still use the DP grid as pseudo-bars for statistics; only quantisation and the bar
   countdown are turned off (see §7).

## 4. Bar features and intensity (statistics, not percentiles)

Per bar (frames inside the bar): `loud = dB(mean pow)`, `low = dB(mean low)`,
`lowshare = low − loud`, `high = dB(mean high) − loud` (brightness share), `cent = log2 centroid`,
`ons` = onset peaks per second (local maxima of `o` above its 2 s mean + 0.5 sd: snare rolls raise it),
`width`, `peaks`, chroma (sum, scaled to max 1), `pc_active = #(chroma ≥ 0.4)`,
`entropy = H(chroma)/ln 12`, `hchange = 1 − cos(chroma_b, chroma_{b−1})`,
`keydist = 1 − cos(chroma_b, track chroma)`, `tension = 0.5 hchange + 0.5 keydist`.
Bars with `loud < −50 dBFS` are silent.

**Robust floored z-score** over the audible bars:
`z(x) = clip((x − median) / max(1.4826·MAD, σ_floor), −3, 3)`.
σ floors are physical: loud 2 dB, low 2.5 dB, high 2.5 dB, cent 0.15 oct, ons 0.6 /s, width 0.03,
peaks 1.2. A flat master therefore has small z everywhere instead of inflated noise; this is how
"flat tracks get a gentler lifecycle" falls out of the statistics. Median/MAD instead of mean/σ:
a 20 s fade-out or a silent intro no longer drags every other bar upward.

**Intensity** `I_b = 0.30 z_loud + 0.16 z_low + 0.16 z_high + 0.08 z_cent + 0.12 z_ons + 0.12 z_peaks + 0.06 z_width + 0.30 acc_b`,
silent bars −3, then smoothed `[¼ ½ ¼]` (the map may look one bar ahead).

**Accelerando term `acc_b` (0..2), works without a tempo lock.** An onset-rate trend, octave-safe:
the modulation spectrum of the onset envelope (|FFT| of a 10 s Hann window, zero-padded to 4096, 0.8–12 Hz) is resampled on a
log-frequency grid (24 bins / octave, light Gaussian smoothing, centred, unit norm). Two windows 12 s apart are compared by
cross-correlating their log spectra over ±10 bins; the (parabolic-refined) lag of the peak is the change of the event rate in
octaves per 12 s, `d`, with correlation `c`. A speeding-up pattern shifts every harmonic by the same amount, so the estimate
has no octave ambiguity (a plain autocorrelation tempo tracker lost Mountain King's 107 → 198 BPM run to half-tempo
lags). Per bar: the `c²`-weighted mean of `d` over ±12 s, `acc = cons · clip((rate − 0.06) / 0.06, 0, 2)` where
`cons = clip((frac_{d ≥ 0.04} − 0.5) / 0.3, 0, 1)` (a real accelerando rises in nearly every window pair, rubato swings both ways).
Runs of rising bars shorter than 24 s are dropped (a texture change is not an accelerando; Danse Macabre 1925 has a 20 s
one in the intro). `acc` also enters the build cue (`+ 0.15 acc`). Constant-tempo tracks give exactly 0.
Why these weights: `high` (brightness share) carries orchestral crescendi on level-normalised
recordings (Mountain King's RMS stays within −18…−14.7 dB while its 2 kHz+ share rises by 30 dB);
`peaks` is the polyphony term the owner asked for; `low` is absolute (relative low share fell on a
synthetic crescendo as voices were added and cancelled it). Chroma itself is used for
segmentation and tension, not for intensity.

## 5. Segmentation

1. Bar vector `v_b = [chroma_b/‖chroma_b‖ (12), (z_loud, z_low, z_high, z_cent, z_ons, z_width, z_peaks)/3]`,
   centred, unit length. Self-similarity `S_ij = v_i·v_j`.
2. Foote novelty with Gaussian-tapered checkerboard kernels of half-size 8 and 4 bars
   (`N = N8/max + 0.5·N4/max`), plus the intensity step `|mean I[b, b+4) − mean I[b−4, b)|`;
   `nov = 0.6 N/max + 0.4 step/max`. Only a band `|i−j| < 16` of S is needed: no full matrix.
3. Phrase grid: the residue `ph ∈ 0..3` of bar index mod 4 that carries most novelty.
4. Boundaries: local maxima (±3 bars) above `mean + 0.3 sd`; snapped to the phrase grid when a grid
   bar within ±1 (±2) bars has ≥ 50 % (80 %) of the peak novelty. Sections ≥ 4 bars (the stronger
   boundary wins), and ≤ 16 bars: a longer one is split at its strongest phrase-aligned novelty.

## 6. Labels

Section score `S_k = mean I` over its bars; duration-weighted section mean `μ_S` and spread `σ_S`
over audible sections; `thr = max(0.35, μ_S + 0.6 σ_S)`.

- **CLIMAX** (any of three routes; never section 0; ≥ 6 s; never on a flat track, `σ_S < 0.2`):
  - *peak*: `S_k ≥ thr`, local maximum among sections (or within 0.35 of the track's top section),
    and contrast `S_k − min(S_{k−1}, S_{k−2}) ≥ 0.5`;
  - *crescendo*: the track's top section with `S_k ≥ μ_S + 1.0 σ_S` (no step needed: the gradual
    Mountain King / synthetic crescendo case);
  - *drop*: `k ≥ 2`, `S_k − S_{k−1} ≥ 0.5`, `S_k ≥ max(μ_S, 0.35)`, within 0.35 of the top section:
    a mid-track return after a break or filter-down.
  - *soft* (only when no route fired and `σ_S ≥ 0.3`): the top section (within 0.15) that follows a
    dip ≥ 0.8. Top-heavy tracks (most bars at the peak, so the peak is not an upward outlier, but with
    real breaks) get one climax held for the minimum only. Seance / eerie-trance and the jig use it.
  - *peak guarantee* (only when no route fired): the track's strongest section (k ≥ 1, ≥ 6 s, audible) gets a
    soft climax when it stands clearly above the typical level in **both** measures: `S_k − med(I) ≥ 1.0 · max(1.4826·MAD(I), 0.15) + 0.04`
    over the audible bars, and its mean loudness is ≥ 1.5 dB above the median audible bar. A flat track fails both; a compressed
    recording with one real peak (Danse Macabre 1925: +1.6 σ and +1.8 dB at 0:35) passes. edm-a does not: its best section is
    +0.5 σ and −0.3 dB (its verses are the loudest part; the breakdown is a filter-down at equal loudness).
  Several climaxes are allowed.
  **Margins and ties.** Every rule above fires only with a margin `m = 0.04` over its threshold (`S_k ≥ thr + m`,
  contrast `≥ 0.5 + m`, `σ_S ≥ flat_sd + m`, soft contrast `≥ 0.8 + m`, soft `σ_S ≥ 0.3 + m`, build rise `≥ 0.35 + m`, build slope
  `≥ 1.1 × 0.035`). When two soft candidates compete the stronger one wins, the earlier one on an exact tie. A decision inside
  the margin is "no", so the two masters of one song fall on the same side of an edge more often than not.
- **BUILD**: for each climax start `c`, try windows `[c−L, c)` with L = 16, 12, 8, 4 bars (not crossing
  the previous climax). Build cue `r = 0.35 I + 0.2 z_cent + 0.2 z_high + 0.15 z_ons + 0.1 z_tension + 0.15 acc`.
  Accept the longest window whose mean I is ≥ 0.3 below the climax and which either rises
  (regression slope of `r` ≥ 0.035/bar × 1.1, rise ≥ 0.35 + m, and its first half also rises for L ≥ 8) or is a
  drop-out build (mean `z_lowshare` ≥ 1.0 below the climax's, and centroid, high or onset density
  slope > 0.03/bar). The window cuts into the existing sections; consecutive BUILD pieces merge.
- **INTRO**: section 0 when below `max(S_1, 0.25)`; section 1 too when below 0 and below S_2.
- **BREAK**: interior, `S_k < S_{k−1} − 0.5` and mean `z_lowshare < −0.5` (bass removed).
- **OUTRO**: the last one or two sections after the last BUILD/CLIMAX, when falling or below 0, and each at most 30 s
  (a longer quiet tail is a VERSE: Chopin's 40 s trio is not an outro; the plan makes it DORMANT either way).
- **LIFT** (`S ≥ 0.25`, high but not a climax) and **VERSE** for the rest.
- The face prints `DROP` instead of `CLIMAX` when the climax follows a BUILD or BREAK and its low share
  returns (cosmetic, no separate rule in the plan).

## 7. State plan and runtime

### 7.1 Plan (per bar, offline)

| section | state |
|---|---|
| silent bar | DORMANT |
| CLIMAX core (below) | POSSESSED |
| BUILD | AWAKE for its first half, MANIFEST for its second half; `anticip` ramps 0 → 1 over the build |
| `S ≥ 0.25`, or `S ≥ 0` and `S ≥ μ_S + 0.5 σ_S` | MANIFEST |
| `S ≥ −0.6` | AWAKE |
| else | DORMANT |

**POSSESSED region** for each climax section `[a, b)`:
- entry = first bar with `I ≥ max(S_k, thr)`, moved back to the phrase-grid bar (`(bar − ph) % 4 == 0`)
  if that bar is within 0.15 of `S_k`. So POSSESSED starts on a phrase downbeat, not on the section's
  run-in (edm-b: 30.8 s instead of 13.7 s);
- exit = section end, minus a fading tail (2+ trailing bars more than 0.5 below `S_k`); short dips
  inside are ignored; regions closer than 2 bars merge;
- **minimum hold**: `max(8 bars, the bars needed for 6 s)` from the entry, even past the section end;
  a soft climax holds exactly the minimum;
- no other maximum: the hold is the climax section (the old 20 s cap cut trance drops in half).

**Safety ceiling 35 %** of the audible duration (replaces the 22–25 % share budget as a rule; it is only
a backstop). When exceeded, the weakest region is cut back towards its minimum hold first, then whole
regions are dropped weakest first. It fired on edm-b before the entry fix and on the synthetic
two-climax track (34.7 %). Recommendation: keep 35 %; 30 % would have cut Chopin (32.6 %).

### 7.2 Runtime (per frame, `Activation::step`)

- Lookup: bar index by binary search on bar edges from `position_s`; the map is used only while the
  host's duration matches the map's within 1 % or 0.5 s (same rule as today's profile).
- **Quantised transitions**: the plan changes only at bar edges, so a locked grid quantises state
  changes to bars by construction. Rises land on the downbeat; to look on time, `reveal` starts
  easing ½ beat before the edge (the map knows what is next).
- **Tempo-aware speed** (`beat = 60/bpm`; unlocked: beat = 0.5 s): reveal rise τ = 1 beat, fall
  τ = 2 beats; POSSESSED surge rise 1 beat with the flash on the climax downbeat, fall 2 bars;
  POSSESSED → MANIFEST decay over 1 bar. At 140 BPM: rise 0.43 s, fall 0.86 s, surge fall 3.4 s.
- **Live modulation inside a state**: `drive = 0.6 · plan_level + 0.4 · live_drive`, where
  `plan_level` maps the bar's `I` to the state's band (DORMANT 0–0.2, AWAKE 0.2–0.48, MANIFEST
  0.48–0.7, POSSESSED 0.7–1). Onsets, flashes and `surge` jitter still come from the live signals, so
  motion follows sound; the state does not.
- **Outputs added** to `ActivationOut` (end of struct): `section` (label id), `section_t` (0..1),
  `bars_to_climax` (−1 when none ahead within 32 bars), `anticip` (0..1), `map_conf` (0 = fallback),
  `bpm_map`, `climax_index` / `climax_count`.
- **Seek**: instant lookup; reveal snaps to the target over 0.15 s; no flash unless the seek lands within
  ¼ beat after a climax downbeat.
- **Pause** releases as today; **stop / track change / reset** snap to DORMANT. The map survives
  `grwave_reset()` (like the overview) and is cleared by `grwave_songmap_begin` or a duration mismatch.
- **reduced motion**: max state MANIFEST, no flashes (unchanged rule); annotations still shown.

### 7.3 Fallback

No map (live input, decode pending, map failed: < 20 s audible, < 8 bars, or all silent) → today's
machine, unchanged, including its profile route. A map that arrives mid-play takes over at the next
bar edge, with reveals easing from the current values (no snap).

## 8. Face annotations (described, not drawn)

- **Section strip** on the track overview: a 3 px band under the overview bar, one segment per section,
  colour by class from the archetype palette slots (CLIMAX = accent, BUILD = accent at 50 % with a
  1 px rising hatch, BREAK = dim, others base grey). 1 px ticks at section edges. Labels appear only on
  hover / focus (`BUILD 16`, `CLIMAX 16`, with bar counts) so the strip stays telemetry, not decoration.
- **Header readout** next to the state label: `SEC VERSE 03/09`, during a build `BUILD ▸ 4 BARS`
  counting down on each downbeat (`BUILD ▸ 6 S` when unlocked), `DROP 01/02` (or `CLIMAX`) while
  POSSESSED, `HOLD 12 BARS` remaining in the footer telemetry.
- **Anticipation**: during BUILD the corner brackets tick inward one notch per bar (`anticip` 0..1), and
  the last bar before the drop blinks the header readout on each beat. No flash before the downbeat.
- Data never lies: the strip is the map's own result; `MAP --` is shown while the map is pending or in
  fallback.

## 9. C ABI additions (ABI v5, C POD only)

```c
/* Song map: offline analysis of the decoded track, fed in chunks from idle time. */
int          grwave_songmap_begin(grwave_ctx*, int sample_rate, float duration_s); /* 0 ok, <0 too long */
float*       grwave_songmap_buffer(grwave_ctx*, int channel);   /* core-owned, kSongmapChunk frames */
void         grwave_songmap_feed(grwave_ctx*, int frames);      /* consumes the buffers (<= kSongmapChunk) */
int          grwave_songmap_step(grwave_ctx*, int work_units);  /* after the last feed: >0 = call again, 0 = done, <0 = failed */
void         grwave_songmap_clear(grwave_ctx*);
const float* grwave_songmap_info(grwave_ctx*);   /* [state, bpm, conf, locked, bars, sections, climaxes, share] */
const float* grwave_songmap_sections(grwave_ctx*); /* sections x [t0, t1, label, score, bars] */
```

- Zero-copy like `grwave_input_buffer`: the host writes `kSongmapChunk = 16384` frames per call into the
  core buffers (0.34 s of audio at 48 kHz, ~16 FFTs, well under 1 ms in WASM).
- `grwave_songmap_step(work_units)` runs the finalize stages in bounded pieces: autocorrelation,
  DP in slices of 2 000 frames, bar features, banded SSM novelty, labels + plan. One unit ≈ 0.5 ms; the
  host passes 6 per idle slice.
- Web host: `web/src/audio/songmap.js` mirrors `overview.js` (`createSongMapJob(buffer).step(budgetMs)`,
  idle callbacks, cancel on track change token). Cached per playlist item like the overview.
  `mock-core.js` gets no-ops.

## 10. Memory and time budget

Memory (fixed, allocated in `grwave_create`, no heap in the frame loop):
frame store 21 floats × `kMaxFrames = 32768` (12.7 min at 43 fps) = 2.75 MB; tracks longer than that
double the hop (frame pairs merged on the fly). Bars ≤ 1024 (bar store 40 floats × 1024 = 160 KB),
SSM band 1024 × 32 floats = 128 KB, DP arrays 2 × 32768 = 256 KB, FFT scratch 16 KB.
Total ≈ 3.4 MB in the WASM heap.

Time for a 5 min track at 48 kHz (estimated from operation counts; Python prototype times in §12 are not
representative): halfband 7.2 M outputs × 8 MAC ≈ 58 M MAC; 13 000 FFTs of 2048 ≈ 13 000 × 35 µs ≈
0.45 s in WASM; peaks / chroma ≈ 0.1 s; autocorrelation 13 000 × 150 lags ≈ 2 M MAC; DP 13 000 × 100
≈ 1.3 M; SSM band 300 bars × 32 × 19 dims. Total ≈ 0.7–0.9 s of CPU in WASM, spread over idle slices of
≤ 4 ms each: 1.5 s budget holds. The map for the first track is ready about 1–2 s after decode on a
mid-range laptop; until then the fallback runs.

## 11. Test plan

Native tests (`core/tests/`), synthetic signals generated in the test (the Python versions are in
`synth.py` and gave the results in brackets):

1. **build riser → drop** (128 BPM; 16 bars verse, 8 bars pad-only break, 8 bars snare roll 4→32 per bar
   + high-pass noise sweep 200 Hz→8 kHz, 16 bars drop with lead and hats, 8 bars outro):
   BPM 128 ± 1 and locked; one CLIMAX starting within 1 bar of 60.0 s; a BUILD ending at the climax;
   POSSESSED ≥ 8 bars from the drop downbeat. [128.6 BPM, conf 0.80; BUILD 30–60 s, CLIMAX 59.7 s,
   POSSESSED 59.7 + 30.0 s. The flat break got merged into the build: see §13.]
2. **flat** (64 identical bars): no CLIMAX, no POSSESSED, no state change after the intro. [none]
3. **two climaxes** (verse, drop, break, build, drop, outro): two CLIMAX, two POSSESSED regions, share
   ≤ 35 %. [30.2 + 16.9 s and 89.7 + 30.0 s, 34.7 %: the ceiling trimmed the first]
4. **classical crescendo** (no drums, 8 voices entering every 14 s, −34 → −6 dB, brightening, 3 s fade):
   CLIMAX in the last 30 s by the crescendo route, unlocked or locked both acceptable. [CLIMAX 120 s,
   POSSESSED 120.0 + 13.7 s, conf 0.30]
5. Unit tests: tempo of a click track at 90/128/174 BPM ± 1 %; DP beat phase error < 1 frame; chroma of
   a 440 Hz tone = A; z floors (a 0.5 dB wobble gives |z| < 0.3); section split ≤ 16 bars; ceiling;
   seek lookup; duration mismatch → fallback; chunked feed with chunk sizes 1, 777, 16384 gives the
   same map bit for bit (the order of operations must not depend on chunking).
6. Golden runs: the 6 bundled tracks through the native build vs this prototype's table (§12): section
   count within ±2, POSSESSED starts within 1 bar.

## 12. Results (prototype)

Labels: I INTRO, V VERSE, L LIFT, B BUILD, C CLIMAX, K BREAK, O OUTRO, number = bars.
"old" = today's machine re-implemented in `oldmachine.py` (60 fps, approximated band / level / lift
inputs, default params); its numbers are approximate. "transitions" = state changes.

| track | dur s | BPM / conf | sections (label+bars) | POSSESSED (start s + dur s) | share new / old | first BUILD | first CLIMAX | transitions new / old |
|---|---|---|---|---|---|---|---|---|
| mm3-lantern-jig | 51 | 163.1 / 0.71 | I4 I6 C8 O14 O4 | 14.0+11.6 (soft) | 22.7 % / 11.6 % | - | 0:14.0 | 4 / 7 |
| mm3-possession-protocol | 162 | 143.3 / 0.77 | I7 V10 V10 L8 V8 L16 B16 C16 O6 | 125.3+26.6 | 16.4 % / 19.3 % | 1:38.8 | 2:05.3 | 9 / 16 |
| mm3-seance-frequency | 73 | 136.3 / 0.68 | I9 I16 C8 K4 O6 | 42.6+14.0 (soft) | 19.3 % / 23.1 % | - | 0:42.6 | 3 / 15 |
| pd-chopin-funeral-march-xenopoulos | 180 | 96.7 / −0.01 (unlocked) | I16 B12 C12 B4 C12 O16 | 71.8+29.2, 111.0+29.4 | 32.6 % / 17.2 % | 0:41.3 | 1:11.8 | 6 / 26 |
| pd-danse-macabre-stokowski-1925 | 180 | 102.9 / 0.25 | I8 V8 L6 V14 V4 V16 V12 V6 O4 | none | 0.0 % / 23.0 % | - | - | 4 / 21 |
| pd-hall-mountain-king-musopen | 154 | 121.1 / 0.06 (unlocked) | I4 V8 V12 V8 V4 V8 L4 C8 L6 O11 O4 | 96.8+15.7 | 10.3 % / 23.0 % | - | 1:36.8 | 5 / 8 |
| u-modern-trance (= possession-protocol master) | 162 | 143.3 / 0.78 | I7 V10 V10 L8 V8 L16 B16 C16 O6 | 125.3+26.6 | 16.6 % / 18.8 % | 1:38.8 | 2:05.3 | 7 / 14 |
| u-eerie-trance (= seance-frequency master) | 73 | 136.3 / 0.68 | I9 I16 C8 K4 O6 | 42.6+14.0 (soft) | 19.5 % / 23.1 % | - | 0:42.6 | 5 / 11 |
| u-upbeat (= lantern-jig master) | 51 | 163.1 / 0.71 | I6 B12 C14 O4 | 25.6+11.6 | 22.6 % / 23.1 % | 0:08.1 | 0:25.6 | 5 / 5 |
| u-edm-a | 160 | 140.6 / 0.39 | I12 I4 V16 V16 V16 V4 V4 V16 O6 | none | 0.0 % / 5.6 % | - | - | 4 / 15 |
| u-edm-b | 160 | 140.6 / 0.59 | I2 B16 C12 V10 K2 B16 C16 V8 K8 O4 | 30.8+20.6, 113.1+13.7 | 21.4 % / 20.1 % | 0:03.4 | 0:30.8 | 11 / 12 |

Synthetic: see §11 (all four pass their stated expectation).

Duplicates (`dupcheck.py`, 50 ms RMS envelope correlation at best lag): the two EDM uploads
(`64ae2b43…`, `9cb7e212…`) are **different tracks** (same size 2 560 749 B and same 160.0 s length, but
different MD5 and envelope correlation 0.23). Three uploads are the source masters of the bundled
opus files: modern-trance ↔ possession-protocol (0.992), eerie-trance ↔ seance-frequency (0.863),
upbeat ↔ lantern-jig (0.977). These pairs are a free encoding-robustness test: two of three pairs give
the identical POSSESSED plan; the jig pair does not (§13).

What changed against the old machine, in short: POSSESSED now starts on a bar-aligned phrase
downbeat and holds the whole drop (possession-protocol: one 26.6 s hold at 2:05 instead of three
pieces); state changes drop from 5–26 to 3–11 per track; the build-up before the drop is labelled;
tracks with no statistical climax (danse macabre 1925, edm-a) get no POSSESSED instead of 6–23 %.

## 13. Where it fails (honest list)

1. **Borderline decisions flip between masters of the same song.** The jig (51 s) gets its climax at
   14.0 s from the opus file and at 25.6 s from the source MP3 (soft route vs peak route). Short tracks
   with all sections within ±0.3 sit on rule edges. Mitigation for implementation: require a margin
   (route fires only with ≥ 0.1 of slack, else fall back to the soft route) and add the pair test to
   the golden runs.
2. **No POSSESSED on danse macabre (1925) and edm-a.** Both are statistically flat at the section level
   (danse: shellac recording with compressed dynamics, section spread 0.2; edm-a: the breakdown is a
   filter-down at equal loudness, return is not above the first verse). This is the rule doing what it
   says. Widening the soft route to `σ_S ≥ 0.2` does not help edm-a either (checked: still none),
   because its return after the breakdown sits only ~0.6 above the dip, under the 0.8 soft contrast.
   If the owner wants every track possessed at least once, that needs a separate "at least one soft
   climax per track" rule, which this design does not recommend.
3. **Classical rubato / no drums**: Chopin (conf −0.01) and Mountain King (0.06) are unlocked; their
   "bars" are DP pseudo-bars, so the minimum hold is enforced in seconds and the countdown in seconds.
   Danse macabre is in 3/4; bars are 4 beats anyway, so sections are not musical phrases there.
   Mountain King's climax lands at 1:37 (the recording's loudest bars) rather than the final
   accelerando, because this recording's level falls in the last 40 s.
4. **Chopin's quiet trio is labelled OUTRO and planned DORMANT** (40 s of soft piano). DORMANT is the
   right look, the label is wrong: the excerpt ends at 3:00 inside the trio.
5. **Break + riser merge into one BUILD** when the break already rises slightly (synthetic test 1:
   BUILD 30–60 s instead of BREAK 30–45 + BUILD 45–60). The countdown then starts 16 bars early.
6. **Downbeat phase** is a heuristic (low onsets + chroma change). A wrong phase shifts the phrase grid
   by 1–3 beats; transitions still land on beats.
7. The old-machine column is a re-implementation with approximated inputs, not the WASM build.

## 14. Parameters (new `SongMapParams` in `params.h`)

`silence_db −50`, σ floors (§4), intensity weights (§4), `tempo 78–185 BPM, prior 125, 1 oct`,
`dp_alpha 100`, `lock_conf 0.12`, `seg_k 8/4`, `section 4–16 bars`, `climax_z 0.35`,
`climax_sd 0.6`, `climax_outlier_sd 1.0`, `climax_contrast 0.5`, `climax_near 0.35`, `flat_sd 0.2`,
`soft_sd 0.3`, `soft_contrast 0.8`, `climax_min_s 6`, `hold_min_bars 8`, `hold_min_s 6`,
`merge_gap_bars 2`, `build_lens 16/12/8/4`, `build_slope 0.035`, `build_rise 0.35`,
`manifest_s 0.25`, `awake_s −0.6`, `ceiling 0.35`, runtime: `rise_beats 1`, `fall_beats 2`,
`surge_fall_bars 2`, `plan_mix 0.6`.
