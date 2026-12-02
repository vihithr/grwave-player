# What makes the prior player feel like a player, and what GRʷAVE should take from it

Study date 2026-12-02. Read-only source study. Prior project root is quoted below as `PRIOR\`
(= `PRIOR memories\PRIOR\`). GRʷAVE root is
`F:\GRʷAVE Player\`. Line numbers are from the current files and may drift; function names are the anchor.

Two naming rules for this report: the game the prior project paid homage to is never named, and
the prior project's own product title (a header string literal) is referred to as "the title literal",
because it must not appear in GRʷAVE either.

---

## 0. Short answer

The prior player feels like a player because **the player is the chassis and the visual is a guest
in it**. Every one of its 17 custom layouts calls the same `PaintCustomHeader` (transport word + live
lamp) and `PaintCustomFooter` (full-width seek rail with playhead, now-playing line, selection, mm:ss).
Almost every layout also mounts L/R meters with peak-hold ticks and clip latches, and draws its
spectrum against a fixed scale (dB dotted lines, band dividers, frequency labels). Music is split
into a small set of **named envelopes with millisecond attack/release** (low hit, low sustain, mid
attack, high spark, per-channel meter), and each envelope has **one job**: a hit steps the baseline
from 1 px to 3 px hot, a high-frequency transient lights the frequency ticks, the sustain holds a
radius. Time is made visible with **history rings printed on clocks** (spectrogram rows at 15 Hz,
tracker rows at 12 Hz, depth-delayed envelopes), and animation speed follows the music through
**elastic clocks whose phase never jumps**, while pause freezes everything in place.

GRʷAVE today has good analysis (bands, ballistics, onset, flux, corr, pan, centroid) but its face is a
header, a hairline progress line and a title. In DORMANT the body shrinks to a small window and the
face shows almost nothing that belongs to a music player. Meters, spectrum scale, track list and
per-channel response live only inside some scenes.

---

## 1. Architecture map of the prior project

### 1.1 Modules

| Module | Files | Role | Platform |
|---|---|---|---|
| Analyzer | `PRIOR\src\core\spectrum.{h,cpp}` | 1024-frame FFT, 43 bands, 240-pt L/R waveform, L/R envelope | pure C++ |
| Decoder | `PRIOR\src\core\decoder.cpp`, `stb_vorbis.c` | Vorbis / WAVE → 44.1 kHz stereo s16 | pure C++ (+3rd party) |
| Envelope bus + stage memory | `PRIOR\src\stage.{h,cpp}` (`stage::Memory::advance`) | all cross-frame state: envelopes, clocks, history rings, peak holds | pure C++ |
| Shared painter | `PRIOR\src\scene.{h,cpp}` (4120 lines), `scene_state.h` | every page and layout, reads `SceneState` + `const Memory&` | pure C++ via `gfx.h` |
| Draw primitives | `PRIOR\src\gfx.h` | `gfx_rect/line/polyline/polygon/ellipse/blit/text/clip/alpha_rect` | interface |
| Desktop backend | `PRIOR\src\gfx_win32.cpp`, `ui.cpp`, `audio.cpp`, `catalog_windows.cpp`, `main.cpp` | GDI, waveOut/MCI, file dialogs, input | Win32 |
| WASM backend | `PRIOR\wasm\core\gfx_wasm.cpp`, `api.cpp`; replay `PRIOR\wasm\scene.js` | encodes `GfxCmd` (20-byte POD) + point pool, JS replays on Canvas 2D | Emscripten |
| Web shell | `PRIOR\wasm\app.js`, `worker.js`, `index.html` | Web Audio playback, decode worker, keyboard/mouse, packs `SceneState` | browser |
| Geometry | `PRIOR\src\layout.{h,cpp}` | `layout::Mode` enum (18 modes), ORIGINAL geometry tables | pure C++ |
| Themes | `PRIOR\assets\palettes.json` → `src\themes.generated.h` | 5 palettes, ~21 colour roles | data |

### 1.2 PCM → pixels

```
PCM (44.1k s16 stereo, whole track in memory)
  └─ visualCursor(seconds)  -> window start, 125 ms behind the playhead          (spectrum.cpp)
      └─ analyze(): FFT(L in re, R in im) -> 43 bars (bars / barsPrev / barsLevel 0..~96),
                    waveL/waveR[240] (every 4th sample /512), envL/envR (6/8 smoothing)
          └─ Memory::advance(spectrum, trackId, seconds, playing, paused)          (stage.cpp)
               envelopes, clocks, history rings, peaks, corr, pan, centroid, xyGain
               └─ sceneRender(SceneState, scale, const Memory&)                   (scene.cpp)
                    dispatch on page / layoutMode -> PaintXxxLayout()
                    -> gfx_* calls -> GDI directly (desktop) | GfxCmd buffer -> Canvas (web)
```

- Desktop: `ui.cpp:UpdateVisualization` runs `visualCursor` + `analyze` on a 60 Hz timer,
  `OnTimer` calls `stageMemory.advance(...)`, then `PaintScene` packs `SceneState` and calls
  `sceneRender` into the GDI backbuffer.
- Web: `wasm/app.js` render loop copies 1024 frames from the `AudioBuffer` at the same 125 ms
  compensated cursor into the WASM heap, calls `_sm_spectrum`, writes scalar fields into the
  `SceneState` POD at fixed byte offsets (pinned by `static_assert` in `scene_state.h`), then
  `_scene_advance` and `_scene_render`. `scene.js` replays the command buffer.

### 1.3 Where things live

- **Spectrum ballistics**: inside `analyze()` (12-tap IIR, compression), not in a ballistics module.
  `barsPrev` (the previous smoothed value) is used everywhere as the "decay tail".
- **Envelopes and stage memory**: all in `stage::Memory` (`stage.h`), advanced only by
  `Memory::advance`. The painter gets `const Memory&`.
- **Exceptions**: four history rings and two lock trackers live as function-level statics in
  `scene.cpp` (`g_polyLock`, `g_warpLock`, `g_oblique`, `g_echo`, `g_mono`, `g_polyGhost`) because the
  painter only sees a const `Memory`. They step themselves inside the paint call. This is the one
  place the "painter is read-only" rule is broken.
- **Layout dispatch**: `sceneRender` (`scene.cpp` ~4012): if `page == 0` and `layoutMode != 0`,
  call `PaintXxxLayout()` and return (full-frame composition). Otherwise draw the ORIGINAL screen:
  `PaintWings(wingMode ? wingMode : stageMode+1)`, `PaintFrame`, then either `PaintSpectrum` or
  `stage::paint(mode)` for F7 stages, then title, grid, info, hints, channel rail.
- **Code sharing desktop/web**: one painter (`scene.cpp`), one analyzer, one `Memory::advance`;
  only `gfx_*` backends and shells differ. The web replays at scale 1; the desktop multiplies
  logical 640×480 by `g_scale` through `S()`.

---

## 2. All layouts, F7 stages and F8 wings

Conventions: `Lv(k)` = `stage::bandLevel(barsLevel[k])` (0..1, see §3.2). "Hit" = `impact`,
"LoS" = `lowSustain`, "MidS" = `midSustain`, "HiS" = `highSpark`, `meter[c]` = calibrated per-channel
level, `peak[c]` = `meterPeak[c]`. Every custom layout (1..17) also has the shared header and footer
(§4.1): transport word + lamp, seek rail with playhead, NOW line, SEL, mm:ss. That is not repeated
in each row's "player info" column.

### 2.1 The 18 layouts

| # | Layout (`PaintXxxLayout`) | Audio read | Mapping → visual (constants) | Time constants | Fixed scale / reference | Player info beyond header/footer | Verdict |
|---|---|---|---|---|---|---|---|
| 0 | ORIGINAL (sceneRender body) | bars, barsPrev, envL/R, waveL/R | recreation of the game screen | analyzer only | game geometry | game's own grid + info | **excluded** (game geometry/look). Studied only as context |
| 1 | FIELD | Lv, barsPrev, Hit, HiS, max Lv in LOW 0-7 / MID 12-23 / HI 28-42, corr, waveL/R | 43-col silhouette polygon, height `252*Lv`, peak polyline from barsPrev; baseline 1px→3px accentHot when Hit>0.08; 8 freq ticks hot when HiS>0.15; L/R triggered scopes ±18 px; L trace tints to accent by `0.6*Hit` | Hit 22/240 ms, HiS 15/140 ms | 3 dotted dB lines every 62 px, 8 band dividers at 48+78i, freq labels | TAB overlays the track grid | Clear division of labour (body = sustain, line = hit, ticks = highs). Weak: no meters |
| 2 | STACK | meter[2], peak[2], clip, Lv, barsPrev, Hit, corr, waveL/R | left bay: 60-cell meters (6 px), >44 cells hot, peak tick `peak*360`; centre 43 bars pitch 8 width 6, `268*Lv`, 3 px segments, barLit tail to barsPrev; right: **46 track cells** 2×23 | meter 25/260 ms, peak hold 48 frames then 0.55/s | dB ticks at 0/-6/-12/-24 (`10^(-dB/20)*360`), dotted refs every 70 px | track list with selection band, playing lamp blink, pip every 5th | The most "player" layout: list + meters + spectrum at once. Static otherwise |
| 3 | RING | Lv, barsPrev, Hit, xyGain, traces, waveL/R, meter, peak | 43 radial wedge stacks, len `84*Lv`, base radius `108+8*Hit`, inner two segments hot on Hit>0.08; centre XY (L−R)*.92, (L+R)*.72 × xyGain, clipped r=82, one ghost trace; rim r=196 breathes ±(6+6*Hit)*wave | xyGain 120 ms/1.6 s | ring 104/196, 12 radial ticks | **progress arc** 144 dots at r=96 lit to `progress`, hot head; **46 track ticks** r=212 (playing 5×5 blink, selected 3×3); SEL, order, PEAK readout | Progress and playlist are part of the dial. Strong |
| 4 | CROSS | Lv, barsPrev, Hit, HiS, xyGain, traces, waveL/R, meter, peak, clip, corr | 65/35 × 62/38 split; spectrum `204*Lv`; square XY scope 19 px grid with ghost; stacked L/R scopes ±30 px; transport bay with horizontal meters `120*meter`; hub dot hot on Hit | as above | axes with ticks every 8 px, major every 40; dB micro-scale 0/-12/-24 | transport word, TR:nn, order, EXIT, corr bar, clip LEDs; TAB grid | Good instrument split; axes deliberately never flash |
| 5 | SINK (Helix) | meter[2] + histL/R (64), correlation, waveL/R, coilAttack, Lv 0-7, barsPrev, peak | two DNA coils; radius `24+15*env`, env = `0.25*meter + 0.75*hist[delay]`, delay = depth×36 samples, so a hit **travels down** the shaft; orbit radius `46+14*(1-corr)/2` (wide stereo opens shafts); bonds carry 13-sample signed waveform, excursion 3.8·s·|s|; bond fade lowered by coilAttack | sinkClock rate `6.5+3.5*LoS+5*Hit`, hist sampled once per clock unit; coil 12/210 ms; meter 25/260 ms | parallax walls (far 0.45×, near 1.0×), depth tags D-nn every 80 px | **depth gauge** = progress, `-%04dM` = progress×9999; L/R meters with peak; LOW ladder 8 bands | Best example of "a hit travels" and stereo width as geometry |
| 6 | DIVE | waveL/R, diveWaves (5 snapshots), Lv, Hit, pan | 5 octagon gates, half-size `14*28^u`; nearest gate reads live PCM, older gates replay their own snapshot (45 % live), rim 2 px hot on Hit; 10 outer solids light when band >0.72; vanishing point ±6 px by pan | diveClock `0.26+0.24*LoS+0.55*Hit`; beacons pulse 1.8 s playing / 3.0 s idle | fixed aiming ring r=42, graticule with PAN/CENT cursors | shared telemetry bay (meters, clip, LO/MD/HI, COR/PAN/CEN, order) | Rich, but most motion is autonomous travel; music mostly reshapes |
| 7 | SONO | sono[88][43] at 15 rows/s, Lv, barsPrev, meter, peak, clip, corr | live mini spectrum 28 px prints into a waterfall, 4 px rows, 5 hard colour steps (<20 none, ≤70, ≤135, ≤205, else hot) | 15 rows/s, fractional scroll `frac*4` locked to ring head | freq ruler, SUB/LOW/MID/HIGH tags, **time marks −2S/−4S/−6S** | 200 px L/R meters, legend, COR, order | Time becomes space: a chord, a melody line and a drum line are readable afterwards. Strong |
| 8 | TRACK | trackHex[32][8] at 12 rows/s, trackBeat (attack>0.30), Lv per 8 groups | 8 channel meters 52 px; hex pattern rows 14 px with value text + 44×8 energy blocks; beat row gets 3 px hot cursor; playhead slot at row 3, channels >60 light a 2 px trigger bar | 12 rows/s | row numbers, every 4th highlighted | none extra | Rhythm readable at a glance; tracker culture fits "data wall" |
| 9 | DECK | progress, seconds, meter, peak, clip, corr, Lv, Hit | **reels**: left radius `52-20p`, right `32+20p`; rotor at 2.2 rad/s; tape head drops `4*Hit` px; 48-cell PPM meters, >36 hot; compact 43-bar VFD spectrum `78*Lv` | deckClock 2.2 rad/s constant | dB row −30..+3 at fixed cells (0,15,26,35,39,44,47), corr bar | **7-segment mm:ss**, colon blinks `tick%60<30` while playing, lit when paused/stopped; LOCK lamp, SYNC on hit, TR:nn, order, transport | The most literal player: progress is physical. Strong |
| 10 | POLY | Lv(i*3+2) per vertex, MidS, Hit, HiS, waveL/R, meter, peak, corr | icosahedron vertex radius `1+0.52*Lv`; cube scale `0.56+0.14*MidS`; tetra `0.26+0.10*Hit`; camera pulls in `0.14*Hit`; PCM equator ring; StableLock reticle on loudest vertex | polyClock `0.70+0.65*MidS+1.35*Hit`; lock 36 frames, 1.25× | perspective floor, XZ top view | band decision bay (SUB/MID/AIR SYNC/NORM), meters | Looks like a screensaver; weakest link between motion and music |
| 11 | WARP | warpRows[16][24] (band max), meter avg, HiS, Hit, pan | mirrored terrain, each row a past spectrum; near peaks >0.72 dotted hot; 32 star streaks, tail `0.05+0.14*level`; seam 2 px hot on Hit>0.10; StableLock on near peak shows `PK:<freq>` | warpClock `4.5+4.5*LoS+7.5*Hit` rows/unit, max 8 catch-up rows | azimuth scale −60..+60 | console: 36-cell meters, clip, LO/MD/HI, COR/PAN | History as landscape, good; stars are decoration |
| 12 | MOIRE | Lv, waveL, corr, pan, Hit | 18 oblique slices (~1.8 s), slice = `0.65*band + 0.45*pcm`, newest 2 px with hot dots >0.72 | moireClock `0.65+0.55*MidS+0.45*centroid`, push at clock×12 | 45° corridor | COR, PAN, TRIG only | Name and header say interference rings; code draws oblique slices. Out of date, weak info |
| 13 | RASTER | Lv (16 echo layers ~1.3 s), Hit, LoS/MidS/HiS, corr, pan | inverted curtain hanging from a ceiling, depth `230-4*age`, drift `6.5*age`; ceiling 2 px hot on Hit | rasterClock `1.6+1.2*MidS+2.0*Hit`, push at ×7.5 | freq poles, rising altitude lines | numeric LO/MD/HI, COR, PAN | Same idea as WARP/MOIRE, no meters |
| 14 | TORUS | 8 grouped bands × 16 slices, Hit, meter, peak, corr, pan, centroid | stacked rotating octagons, radius `34+56*band`, newest bold, hot vertex >0.72 | torusClock `0.85+0.70*MidS+1.20*Hit`, push ×10 | well walls, height ruler H-nn | 296 px L/R meters (>0.86 hot), COR/PAN/CEN, order | Fine, but a third "history stack" |
| 15 | SHUTTER | Lv, waveL/R | 43 jaw pairs close by `30+124*Lv`; PCM traces visible through the gap; tip marks >0.72 | none (no clock) | zero line, band index 00..42 every 7 | MEAN, PEAK band | Honest and calm; no meters, no hit response |
| 16 | LOOM | waveL/R (180 triggered), xyGain clamp 1..2, corr | L and R traces on a 20° diagonal, threads join same sample; cloth tint by sign of L−R, thread ink by \|L−R\|/48 | xyGain | ±116 rails with ticks, zero line | SIDE %, GAIN, corr bar | Shows stereo width directly; mono collapses to one edge |
| 17 | RELAY | Lv | 43 contacts on a serpentine 4-6-8-7-8-6-4; arm travel `Lv/0.60`, closes at 0.60; 5 teeth = continuous level | none | band numbers, threshold label | CLOSED/OPEN count, PEAK BAND | Readable, but purely spectrum; no hit or stereo |

### 2.2 F7 stage modes (`stage::paint`, inside the ORIGINAL panel 148..492 × 80..238)

| Mode | Function | Audio | Mapping | Constants | Note |
|---|---|---|---|---|---|
| 1 Occultation | `eclipse` | LoS, Hit, barsLevel | 3 tilted orbits, ring radius `136+14*LoS+12*Hit`; core disc `30+5*LoS+6*Hit`; 86 radial ticks `inner+4+24*sqrt(level)+7*Hit`; orbit bead only when LoS>0.035 | LoS 45/750, Hit 22/240 ms | Documented in `docs\visual-motion-roadmap.md`: "whole ring opens on the low rise, highs keep local ticks" |
| 2 Strata | `strata` | ridges[24][43] (pushed every ≥45 ms) | 24 back-to-front filled ridgelines, each row `54*level` plus a fixed contour; newest in accent | ~22 rows/s | occlusion gives depth |
| 3 Phase | `phase` | traces[6][120] (XY), xyGain | 4 newest XY traces, newest accent, older fade | xyGain 120 ms/1.6 s | mono = a line, wide = open figure |

These are the owner's designs but they are fitted to the ORIGINAL panel rectangle, so the
algorithms can be inherited and the placement must be redone.

### 2.3 F8 wings (`PaintWings`, x=70 / 570 columns of the ORIGINAL screen)

| Style | Audio | Mapping | Note |
|---|---|---|---|
| 1 Level | envL/R, waveL/R | ORIGINAL meter + side wave | **excluded** (game look) |
| 2 Fold | `wing[c]`, waveL/R | 44 rows, row width `2+(span-2)*contour`, span `2+61*wing`, contour `0.16+0.84*peak/110` (linear, sqrt killed the bounce); odd/even row colours heat with `0.62*contour+0.38*wing`; **fixed edge ticks** at ±64 every row, long every 5th | strongest wing: width reads against fixed ticks |
| 3 Ribbon | `wing[c]`, waveL/R | two edges at `center ± (3+0.37*|v-lag12|)`, centre `base+0.58*v`; edges heat to stripHot with wing | attack opens the ribbon, tail closes it |
| 4 Matrix | `wing[c]` | 44×12 dot cells lit to width, heat with wing | lit area advances and retreats |

`wing[c]` = `follow(channelDrive(env, wave), 30 ms, 300 ms)`, `channelDrive` = `smoothstep(.02,.78,max(env*2.7, rms*1.8))`.
This "hot" curve was kept for the wings; the custom layouts use the calmer `calibratedMeter` (§3.4).

---

## 3. Shared audio-derived signals and their maths

All followers use one primitive (`stage.cpp`):

```cpp
float follow(float current,float target,float dt,double attack,double release){
    const double tau=target>current?attack:release;
    return current+(target-current)*float(1.0-std::exp(-dt/tau));
}
```

`dt` = audio position delta (seconds), clamped to 1..120 ms. GRʷAVE already has the same function
(`core\src\dynamics\ballistics.cpp:follow`, symmetric tau; the asymmetric pick is done by callers).

### 3.1 Analyzer and spectrum ballistics (`spectrum.cpp:analyze`) — DROP, documented for contrast

- 1024-frame window (23 ms at 44.1 k), raised-cosine window, L in real part and R in imaginary part,
  magnitude `|re|+|im|`, per-bin weight `(p + (1-p)*0.025)/150` with `p=(i/512)^0.85`.
- 43 bars from a fixed bin grouping (1,3,4,8,16,64 bins per group of 6 bars), level `sum*128/count`,
  then two soft-knee compressions (`>96: (l-96)/2+96`, `>64: (l-64)/2+64`), smoothed
  `bars = (level + 11*old)/12`, and `barsPrev = old`.
- `envL/R`: attack `(7*level+prev)/8`, release `(5*prev+level)/6` per frame.
- `visualCursor`: window starts 125 ms (22050 bytes) behind the playhead.
- The source comments state these tables and constants were measured from the game's binary
  (addresses and function names in comments). That makes the analyzer part of the excluded game
  material. GRʷAVE's own `BandAnalyzer` (2048 Hann, log 30 Hz–16 kHz, dB −72..0, +3 dB/oct tilt over
  1 kHz) and `Ballistics` (12 ms / 280 ms, gravity peak 0.45 s hold, 2.2 u/s²) replace it.

### 3.2 Display remap `stage::bandLevel` (`stage.h`)

```cpp
const float x = raw/96 clamped 0..1;
const float y = (x-0.12f)/0.88f;            // 12 % noise floor
return y<=0 ? 0 : (y>=1 ? 1 : y*sqrt(y));   // gamma 1.5
```

Purpose: quiet passages read quiet, peaks still reach full scale. The /96 is specific to the old
analyzer; the floor + gamma idea is portable to GRʷAVE's 0..1 dB bands as a display-only remap.

### 3.3 Low / mid / high envelope bus (`Memory::advance`)

| Signal | Input | Formula | Attack / release |
|---|---|---|---|
| `low` | mean of bands 0..5, `/96` | — | — |
| `lowFloor` | low | follow | 180 ms / 1.1 s |
| `lowSustain` | low | follow | 45 ms / 750 ms |
| `impact` (low hit) | `max(0,low-lowFloor)*1.55 + max(0,low-lastLow)*0.85`, clamp 0..1 | follow | **22 ms / 240 ms** |
| `mid` | mean of bands 6..27 | — | — |
| `midFloor` / `midSustain` | mid | follow | 160/900 ms, 45/450 ms |
| `midAttack` | `max(0,mid-midFloor)*1.60 + max(0,mid-lastMid)*0.90` | follow | 18 / 180 ms |
| `high` | mean of bands 28..42 | — | — |
| `highFloor` | high | follow | 140 / 800 ms |
| `highSpark` | `max(0,high-highFloor)*1.8 + max(0,high-lastHigh)*1.0` | follow | 15 / 140 ms |
| `centroid` | `Σk·w / (42·Σw)`, `w = bandLevel` | follow | 80 / 350 ms |

The hit is "rise over a slower floor" plus "rise since last frame". Thresholds used by painters:
`impact > 0.08` = beat visual (baseline hot, hub lit, TRIG lamp), `> 0.10` seam/ceiling hot,
`> 0.18` spec plate flash and MOIRE pulse retrigger; `highSpark > 0.15..0.25` = tick/vertex flashes;
band `> 0.72` = hot vertex/peak dots everywhere.

### 3.4 Per-channel envelopes

```cpp
// calibratedMeter: honest meter for the custom layouts
const float raw = clamp(max(env*1.15f, rms*1.30f), 0, 1);   // rms over 60 wave samples /64
const float y   = clamp((raw-0.04f)/0.94f, 0, 1);            // 4 % floor
return pow(y, 0.8f);                                         // ordinary music rides 55..85 %
```

- `meter[c] = follow(calibratedMeter, 25 ms, 260 ms)`.
- `coilAttack[c] = follow(clamp(4*(input-meter),0,1), 12 ms, 210 ms)`: per-channel onset.
- `wing[c] = follow(channelDrive, 30 ms, 300 ms)` (hot curve, wings only).
- `meterPeak[c]`: jumps to `meter` on rise; held 48 frames (0.8 s at 60 fps) then falls 0.55 /s.
  (Frame-counted hold; GRʷAVE should use seconds.)
- `clipHold[c]`: set to 1 s when `env >= 0.94` or any wave sample `|v| >= 61` (≈95 % FS), decrements by dt.

### 3.5 Stereo

- `pan = follow((meter[1]-meter[0])/(meter[0]+meter[1]+0.08), 60 ms, 220 ms)`; the +0.08 keeps silence centred.
- `correlation = follow(ΣLR/√(ΣLL·ΣRR) over 120 samples, 80 ms, 220 ms)`, 0 when energy < 1e-3.
- XY trace: `x = (L−R)*0.92`, `y = (L+R)*0.72` (45° rotated Lissajous, mono = vertical line).
- `xyGain = follow(clamp(56/peak, 0.5, 4), 120 ms, 1.6 s)`, peak = max over the trace: quiet stereo
  opens up, one spike cannot squash what follows.
- `TriggerOffset(wave)`: first rising zero crossing in samples 1..60, so a steady tone stands still.

### 3.6 History and clocks

| Ring | Size | Push rule | Used by |
|---|---|---|---|
| `ridges` / `traces` | 24×43 / 6×120 XY | every ≥45 ms of audio | Strata, Phase, RING/CROSS ghost |
| `histL/R` | 64 | once per `sinkClock` unit (elastic, ~6.5–15 /s) | SINK depth delay |
| `sono` | 88×43 u8 | 15 rows/s, ≤8 catch-up rows | SONO |
| `trackHex` + `trackBeat` | 32×8 u8 | 12 rows/s; beat = `attack > 0.30` | TRACK |
| `warpRows` | 16×24 u8 (band max) | 1 per warpClock unit | WARP |
| `diveWaves` | 5×240 s8 | 1 per new tunnel gate | DIVE |
| painter statics | 18×48, 16×43, 16×8 | clock × 12 / 7.5 / 10 | MOIRE, RASTER, TORUS |

Elastic clocks (phase only ever increases; music changes speed, never position):

```cpp
sinkClock  += dt*(6.5 +3.5*lowSustain+5.0*impact);
diveClock  += dt*(0.26+0.24*lowSustain+0.55*impact);
polyClock  += dt*(0.70+0.65*midSustain+1.35*impact);
warpClock  += dt*(4.5 +4.5*lowSustain+7.5*impact);
moireClock += dt*(0.65+0.55*midSustain+0.45*centroid);
sonoClock  += dt*15.0;  trackClock += dt*12.0;  deckClock += dt*2.2;
```

Fractional scroll offsets (`sonoClock - sonoLast`) are taken from the same phase that pushes the
ring, so the scroll never rebounds.

### 3.7 BPM / onset

There is **no BPM, bar or phrase logic** in the prior project. The only discrete beat is
`trackBeat = attack > 0.30` per tracker row, and `moirePulse` retriggers on `impact > 0.18` when the
previous pulse has expanded past 0.45. GRʷAVE's planned BPM/phase-lock (Phase 2c P-B) is new work;
the prior project gives the onset function (`impact` and its attack term) to feed it, not the tempo tracker.

### 3.8 Standby, pause, seek, track change (`Memory::advance` head)

```cpp
if(id!=track || (playing && motion>=0 && (seconds+.10<motion || seconds-motion>1.0))){
    *this=Memory{}; track=id; restore(keep);      // drop envelopes + history, keep clocks
}
if(!playing){ decay all energies with tau 0.16 s, snap <0.002 to 0; clipHold-=1/60; return; }
if(paused) return;                                 // frozen picture
```

- Track change or a seek (back > 0.1 s or forward > 1 s) clears envelopes, peaks and rings but
  keeps every animation clock, so the picture never jumps.
- Not playing: energies decay over ~0.25 s, the picture and clocks stay where they were.
- dt == 0 compensation (`sameSecFrames`, `clockComp`): when the audio clock did not tick between two
  60 Hz frames, advance 1/60 for up to 3 frames and repay later. GRʷAVE gets real `dt` from rAF and
  does not need this.
- Inconsistency: the desktop passes `playing=true, paused=true` on pause (freeze, no decay), while the
  web passes `playing=false` and also calls `_sm_spectrum_reset()` every non-playing frame, so on the
  web the bars snap to zero on pause. The painter-local statics (MOIRE/RASTER/TORUS/POLY) only reset on
  track change, not on seek.

---

## 4. Player UX

### 4.1 Header and footer (every custom layout)

`PaintCustomHeader(code)`: 28 px strip; signal block, title literal, layout code (e.g. `RING / 03`),
theme name, transport word (`LOAD / STOP / PAUSE / PLAY`, from `TransportWord`), and a 4×4 accent lamp
lit while playing, blinking `tick%30 < 20` while paused.

`PaintCustomFooter(showGridHint)`: 28 px strip at y 452. Full-width seek rail 16..624 (2 px seam,
bar-coloured played part), playhead 3×4 px that blinks when paused. One text line:
`NOW : <title | TRACK nn | LOCAL FILE | <SILENCE>>` left, hint (`TAB GRID / F9` or `F9 LAYOUT`) shown
only while idle < 150 frames or nothing plays, `SEL:...`, and `mm:ss` right.

### 4.2 Track list and selection

- STACK: 46 cells in 2 columns × 23 rows (80×16 px). Selected = band `lerp(selBand,panel,.3)` + 3 px
  bar; playing = 4×4 accent lamp blinking `tick%30<20`; pip every 5th row as a rhythm marker.
- RING: 46 ticks on r=212; selected 3×3 `selEdge`, playing 5×5 in a framed box, blinking.
- FIELD and CROSS: TAB overlays the ORIGINAL grid (excluded geometry).
- LIB page (`PaintArchivePage`): 7 visible rows, `001` numbering, cursor bar, a 3-bar mini spectrum
  next to the playing row (`barsLevel[3+4j]/10`), `ORDER/ONE/LOOP/SHUFFLE`, PLAY/PAUSE, Stop, page `n / m`,
  seek rail, `HOLD / ON AIR`, `mm:ss/mm:ss`.
- The ORIGINAL 5-frame selection pulse and `PLAY TIME : nnSEC` line are game look (excluded).

### 4.3 Time and progress as objects

- RING progress arc: 144 dots, lit count `progress*144`, hot head dot.
- SINK depth gauge: 14×7 cursor on a 10-division rule, `-%04dM`.
- DECK reels radii `52-20p` / `32+20p`, 7-segment mm:ss (18×34 digits, 3 px segments, unlit ghost
  segments), colon blink `tick%60<30` while playing, steady when paused/stopped.
- Footer seek rail on every layout.

### 4.4 Rail idle fade and acknowledgements

- `channelRail`: fully visible while active, fades after `kRailIdleDelayFrames = 150` over
  `kRailFadeFrames = 60` (2.5 s + 1 s); hover forces it visible.
- Layout switch: `PaintLayoutSwitchSweep` draws a 10-frame calibration line down the screen and flashes
  `CAL // LOCK` for 6 frames; explicitly outside the music clocks.
- Page switch: 12-frame line sweep. Entrance: 32-frame dark fade.

### 4.5 Keyboard map (web, `wasm/app.js` keydown)

| Key | TR page | LIB page | SYS page |
|---|---|---|---|
| Arrows | move selection in the grid | ↑↓ cursor, ←→ seek ±5 s | ↑↓ row, ←→ adjust |
| Enter / Space | play selected; same track toggles pause | Enter play, Space pause | adjust |
| S / Esc | stop | Esc back to TR | Esc back |
| N/P, PgDn/PgUp | next / prev local | PgUp/PgDn ±7 rows | — |
| + / − | volume ±5 | — | adjust |
| C / T | cycle theme | — | cycle theme |
| F7 / F8 / F9 | stage / wing / layout | — | same |
| Tab | grid overlay (FIELD/CROSS) | — | — |
| F1–F3, Ctrl+L | pages | `/` search | — |
| Ctrl+O, Ctrl+Q, Alt+Enter | open, stop, fullscreen | | |

Weak point: on the TR page there is no seek key (arrows move selection); seek is mouse-only there.

### 4.6 Resets

- Pause: freeze (desktop) / decay + spectrum zero (web), see §3.8.
- Stop (`reset()` in app.js): epoch++, source detached, `current = null` → `Memory` resets on the
  next frame through the id change.
- Seek: `Memory` detects the position jump and clears rings; painter statics do not.

---

## 5. Reuse list for GRʷAVE

Target tree: `F:\GRʷAVE Player\core\src\...`. Every adapted file gets the header line
`Adapted from the author's prior MIT project (see README Provenance).` and README `Provenance` lists it.
GRʷAVE coordinates are 960×540 units with `g.u`/`g.snap`; prior code is 640×480 absolute ints through
`S()`. Colours must become palette slots (`kSlot*`, `k.acc(...)`), not `COLORREF`.

### 5.1 Scrub list (applies to everything ported)

- The title literal in `PaintCustomHeader`, the second word of that title used as the DECK window label
  (`DrawCellsTL(... , 268, 74, 2)` in `PaintDeckLayout`), and the analyzer namespace (same word).
- Comments citing binary addresses, function names from the disassembly and the game's build tool.
- `kTrackCount` = 46, `TR:%02d`, `TR LOOP`, `ARCHIVE // 46`, `game_tracks.h`, the hint line in `PaintHints`.
- `pak*`, `HS_*` env vars, `__hsTest`, `hsbgm`, font file names containing the game name.
- Anything reading `barsLevel` on the 0..96 scale (rescale to GRʷAVE 0..1).

### 5.2 Table

| # | Prior source | Mark | Lands in GRʷAVE | Effort | Notes / reason |
|---|---|---|---|---|---|
| 1 | `stage.cpp:Memory::advance` envelope bus: lowFloor/lowSustain/impact, mid*, highFloor/highSpark (§3.3) | **ADAPT** | `core\src\analysis\features.{h,cpp}`, new fields at the end: `low_floor`, `low_hold`, `low_hit`, `mid_hold`, `mid_hit`, `high_spark` | 2 h + tests | Exactly the Phase 2c `low_hit`/`low_hold` spec (22/240, 45/750). Compute from GRʷAVE bands with Hz ranges (≈30–120 Hz, 250 Hz–4 kHz, >4 kHz) instead of band indices |
| 2 | `calibratedMeter` + `meter[c]` 25/260 ms + `coilAttack` 12/210 ms (§3.4) | **ADAPT** | `features`: `env_l`, `env_r`, `hit_l`, `hit_r` | 1.5 h | Phase 2c `env_l/env_r`. Input: GRʷAVE `rms_l/r` (dB-unit) plus window peak; retune floor/gamma on demo tracks |
| 3 | `meterPeak` hold + fall, `clipHold` | **ADAPT** | `features` (`env_peak_l/r`, `clip_l/r`) or reuse `LinearPeak` in `ballistics.h` | 0.5 h | Convert 48 frames → 0.8 s. `LinearPeak` already exists; feed it `env_*` |
| 4 | `xyGain` 120 ms / 1.6 s and XY mapping (L−R)*.92, (L+R)*.72 | **REUSE** | `features` (`xy_gain`) + `analysis\scope` | 0.5 h | Pure maths; GRʷAVE scope traces are −1..1, rescale 56/peak → ~0.85/peak |
| 5 | pan from meters, correlation | **SKIP** | — | — | GRʷAVE `features.cpp` already has corr / width / pan / centroid |
| 6 | Standby rules: keep clocks, decay energies tau 0.16 s, discontinuity reset (back >0.1 s, fwd >1 s) | **ADAPT** | `grwave.cpp:grwave_frame` + `features.step`; detect jump from `position_s` set by `grwave_set_track_info` | 1.5 h | Fixes seek trails without relying on the host. Drop the dt==0 compensation (GRʷAVE has real dt) |
| 7 | Elastic clocks (`clock += dt*(base + a*hold + b*hit)`) | **ADAPT** | new `core\src\dynamics\clock.h` (struct ElasticClock), owned in scene mem | 0.5 h | Gives scenes music-driven speed with no phase jumps; freeze when `state != 1` |
| 8 | History rings (sono/track/warp/hist/dive) with catch-up guard ≤ 8 and shared fractional phase | **ADAPT** | `core\src\dynamics\history.h` template `Ring<Rows,Cols,T>` + `push_on_clock` | 2 h | Live in `SceneCtx::mem` (64 KB is enough: sono 88×43 B = 3.8 KB). Fixes the prior painter-statics problem |
| 9 | `StableLock` (36-frame dwell, 1.25× hysteresis, 0.22 lerp) | **REUSE** | `core\src\dynamics\lock.h` | 0.5 h | Convert to seconds (0.6 s) and dt-based smoothing (tau ≈ 65 ms at 60 fps) |
| 10 | `TriggerOffset` | **CHECK / REUSE** | `analysis\scope.cpp` | 0.2 h | GRʷAVE scope header says "triggered"; reuse only if its trigger is weaker |
| 11 | `stage::bandLevel` floor + gamma | **ADAPT** | `core\src\render\` display helper (e.g. `display_level()`) | 0.3 h | Display-only; data stays undistorted per visual-design §8 |
| 12 | `PaintCustomHeader` / `PaintCustomFooter` content | **REDESIGN** | `core\src\layouts\stage.cpp:hud` (and the Phase 2c face) | in P-A | Take the content: transport word + lamp, paused blink 20/30, playhead blink, hint only when idle. Not the pixels |
| 13 | `PaintScopeTelemetryBay` (meters 28×6 px, clip lamps, LO/MD/HI bars, COR/PAN/CEN, order) | **ADAPT** | `core\src\costumes\forms_rail.cpp` or new `forms_bay.cpp` | 3 h | A ready "instrument column" for the face's wings or a scene side bay |
| 14 | `PaintCorrelationBar`, `PaintClipLed`, `Draw7Seg`, meter column loops | **REUSE** | `core\src\render\shapes.cpp` / `forms_*` | 1 h | Generic instrument parts; 7-seg map `0x3F,0x06,0x5B,...` is the standard table |
| 15 | F8 Fold / Ribbon / Matrix wing algorithms | **ADAPT** | `core\src\costumes\forms_wing.cpp` (Phase 2c P-C) | 3 h | Width = env against fixed edge ticks is exactly the Phase 2c wing. Re-place for 960×540; archetype forms (ribs, papel picado, talisman, shide) replace the bar shapes |
| 16 | F7 eclipse / strata / phase | **ADAPT** | scene algorithms (CANDLE CIRCLE ring radius, a Strata-like ridge history, LISSAJOUS) | 2 h each | Fitted to the excluded ORIGINAL panel rect; keep algorithms, redo geometry |
| 17 | SONO, TRACK, DECK, SINK, DIVE, RING, SHUTTER, LOOM, RELAY painters | **ADAPT** | `core\src\scenes\<name>.cpp` | 3–6 h each | Port to DrawList (`dl.rect/line/polyline/polygon/dots`, slots, `g.u`). Proposed names in §7 |
| 18 | POLY, WARP, MOIRE, RASTER, TORUS | **DROP** (or idea only) | — | — | Three near-duplicate history stacks plus a screensaver core; weakest music→motion link; MOIRE's name no longer matches its code |
| 19 | FIELD, STACK, CROSS compositions | **REDESIGN** into the face / TELEMETRY | `layouts\face.*`, `scenes\telemetry_scene.cpp` | in P-A | Their value (silhouette + peak line + hit baseline, list + meters + spectrum, instrument split) becomes the always-on face |
| 20 | `core\spectrum.cpp` FFT tables, `BarBins`, compression, `MeterEnvelope`, `visualCursor` | **DROP** | — | — | Measured from the game binary (comments say so). GRʷAVE has its own analyzer |
| 21 | ORIGINAL components (`PaintFrame/Spectrum/LevelMeter/SideWave/Title/Selection/Grid/Info/Hints`), `layout.cpp` ORIGINAL tables, F8 style 1 | **DROP** | — | — | Game geometry and look |
| 22 | `gfx.h` + `gfx_wasm.cpp` + `scene.js` command buffer, `scene_state.h` POD with byte offsets | **DROP** | — | — | GRʷAVE's versioned float draw list and C ABI are better; byte-offset POD is fragile |
| 23 | Palettes (`palettes.json`), cell atlases, title bitmaps, fonts | **DROP** | — | — | ORIGINAL palette and atlases are game art; GRʷAVE has archetype slots and its own pixel font |
| 24 | `decoder.cpp`, `stb_vorbis.c` | **DROP** | — | — | GRʷAVE decodes with Web Audio; stb keeps its own license if ever needed |
| 25 | Rail idle-fade timing, layout-switch sweep | **REUSE idea** | `web\src\ui\rail.js`, stage cut overlay | 0.5 h | 2.5 s delay + 1 s fade; acknowledgement outside music clocks |

Estimated total for the core signal work (items 1–11): about 11 hours including unit tests.

---

## 6. Gap list: what GRʷAVE lacks today, by impact

1. **No player face at rest.** `layouts\stage.cpp:body` makes the DORMANT body a 736×414 window inside
   an otherwise empty stage; `hud` shows mark, scene, archetype, state, a hairline progress line,
   `NOW SUMMONING` title, mode, a lamp and `mm:ss / mm:ss`. No meters, no spectrum scale, no track list
   on the face. Prior evidence: every custom layout mounts header + footer (§4.1), and STACK/RING/DECK
   put list, meters and progress in the composition itself (§2.1 rows 2, 3, 9).
2. **No per-channel envelope with attack/release.** `Features::rms_l/r` come from `Ballistics::step`
   with a symmetric 300 ms VU follower, so a wing cannot kick on a hit and fall slower. Prior:
   `meter[c]` 25/260 ms, `coilAttack[c]` 12/210 ms, `wing[c]` 30/300 ms (§3.4).
3. **No separated low hit vs low hold.** `features.cpp` onset is a ratio over a 4 s mean, decaying
   with a 50 ms tau; good as a trigger, too short and too normalised to shape geometry. Prior:
   `impact` 22/240 ms over a 180 ms/1.1 s floor, `lowSustain` 45/750 ms, used for different jobs (§3.3).
4. **Motion is not tied to music speed.** Scenes animate on `f.time_s` (ambient clock) and their own
   timers. Prior: elastic clocks (§3.6) and the rule "music changes speed and shape, phase never jumps".
5. **One visual response per event is missing.** GRʷAVE uses glow/flash/reveal scaling
   (`set_glow_scale(0.15*r1+0.35*r2+0.5*surge)`), which reads as "brighter". Prior: discrete,
   geometric answers with fixed thresholds: baseline 1→3 px at `impact>0.08`, ticks at
   `highSpark>0.15`, hot dots at band `>0.72`, radius `+8*impact`.
6. **Spectrum without a fixed scale on the face.** Frequency labels, dB references and band dividers
   exist only in TELEMETRY. Prior: FIELD/STACK/CROSS/SONO/DECK all draw them; DECK even draws a fixed
   dB row (−30..+3).
7. **No peak-hold ticks and clip latch on L/R levels outside TELEMETRY's dials.** Prior: almost every
   layout (STACK, RING, CROSS, SINK, SONO, DECK, POLY, WARP, TORUS, DIVE bay).
8. **Pause semantics are contradictory.** `product.md` says pause = release to rest; Phase 2c says
   paused freezes; the core treats pause as silence (`state != 1` → `silent`), so bands fall and scene
   clocks keep running on `time_s`. Prior desktop: picture and clocks freeze, energies decay in ~0.25 s.
   Recommendation: freeze geometry and clocks, decay energies with tau ≈ 0.16 s, keep the HOLD plate.
9. **Seek does not drop trails.** `web\src\player.js:seekTo` calls `engine.seek` only; `core.reset()`
   runs on stop/track change. Afterimages, scope trail and scene histories survive a seek. Prior: the
   core detects the position jump itself (§3.8).
10. **No history made visible.** GRʷAVE scenes keep local rings (POLYGRAPH paper), but no feature-level
    history or "−2 s / −4 s" time marks. Prior: SONO waterfall with time marks, TRACK rows, SINK depth delay.
11. **Progress is a 1 px line.** Prior: RING arc, SINK depth gauge, DECK reels + 7-segment clock with a
    colon that blinks only while playing.
12. **Transport state is not on the canvas.** GRʷAVE shows it only via the HOLD/STANDBY plate. Prior:
    `PLAY / PAUSE / STOP / LOAD` word + lamp in the header of every layout, blinking playhead when paused.
13. **No stereo-width geometry on the face.** GRʷAVE computes `corr/width/pan`, but only CANDLE CIRCLE
    (smoke drift by pan) and GATE (width) use them. Prior: SINK orbit radius from `1-corr`, LOOM weave,
    XY phase in RING/CROSS, COR/PAN readouts in the bay.
14. **Keyboard is close to complete.** GRʷAVE already has Space, ←/→ ±5 s, ↑/↓ volume, N/P, X stop, M mute,
    S next scene. Missing compared to the prior: canvas track-list navigation and Enter-to-play.

Not a gap: GRʷAVE's analyzer, ballistics, onset/beat, flux, crest, centroid, corr/width/pan,
loud_rel and quiet timer are as good as or better than the prior's, and frame-rate independent.

---

## 7. Proposed layout set for GRʷAVE (15 total)

### 7.1 The face is not a layout

FIELD, STACK and CROSS stop being layouts and become the **face** that every scene is mounted in
(Phase 2c §"The face"):

- Header: mark, archetype, state, transport word + lamp (blink when paused), BPM/bar when confident.
- L and R wings at the stage edges: Fold-style width = `env_*` against fixed ticks, peak tick 0.8 s hold
  then fall, clip latch 1 s, archetype form as the row shape. Left and right independent.
- Spectrum strip under the stage window: FIELD's silhouette + peak line, dB dotted references, band
  dividers, frequency labels; baseline steps 1→3 px on `low_hit`; ticks light on `high_spark`.
- Footer: NOW PLAYING, track number, play time, whole-track overview with lit part and playhead, then the
  canvas track list (STACK's cell rules: selection band + bar, playing lamp, pip every 5th).
- Scene readouts never cover these. Costume decorates the face; DORMANT still shows all of it.

### 7.2 The 15 stage-window scenes

| # | Scene | Source | Keep / inherit / merge | Must answer |
|---|---|---|---|---|
| 1 | TELEMETRY | GRʷAVE S-01 + CROSS | keep, absorb CROSS's XY square and stacked scopes | bars kick on `low_hit`, XY with `xy_gain` |
| 2 | CANDLE CIRCLE | GRʷAVE S-02 + RING + Occultation | keep, adopt RING's radial base radius `+k*low_hit`, progress arc around the circle, Occultation's `ring = base + a*low_hold + b*low_hit` | flames duck/flare on hit, radius on hold |
| 3 | PROCESSION | GRʷAVE S-03 | keep | marchers on `beat_phase` once BPM lands; until then on `beat` |
| 4 | POLYGRAPH | GRʷAVE S-04 | keep; paper speed as an elastic clock | bar lines ruled on the paper |
| 5 | EMF SWEEP | GRʷAVE S-05 | keep | one sweep per bar, ping on `low_hit` |
| 6 | GATE | GRʷAVE S-06 | keep | breathes with `low_hold`, burst on `low_hit` |
| 7 | EVP RECORDER | DECK | inherit, re-costume as a reel-to-reel spirit-voice recorder | reels by progress, head drop on hit, 7-seg time, colon blinks only while playing |
| 8 | SPECTRAL RECORD | SONO | inherit (waterfall, 15 rows/s, −2/−4/−6 s marks, 5 hard colour steps in archetype slots) | history readable after the fact |
| 9 | HEX DUMP | TRACK | inherit, matches roadmap #8 | 8 channels, 12 rows/s, beat rows from `beat` |
| 10 | DESCENT | SINK | inherit; coils become the archetype's rope/chain/rib form | hit travels down via depth-delayed `env_*`, shafts open with `1-corr` |
| 11 | CROSSING | DIVE | inherit, re-costume gates as the archetype's threshold (torii, arch, seal, circle) | near gate live PCM, older gates replay snapshots; rim hot on hit |
| 12 | LISSAJOUS | RING centre + Phase study | inherit, matches roadmap #9 | mono = a line, wide = open; 4 aging traces; `xy_gain` |
| 13 | SHUTTER | SHUTTER | inherit, re-costume jaws (coffin lid slats, shutters, paper doors) | add `low_hit` jaw snap and L/R trace colours |
| 14 | WEAVE | LOOM | inherit | stereo difference opens the cloth; corr bar |
| 15 | CONTACTS | RELAY | inherit, re-costume as a séance contact board | contacts close at 60 %; add per-contact `low_hit` chatter |

QUIET (roadmap #15) becomes an activation cap flag on any scene, not a scene.

### 7.3 Dropped or merged

| Item | Decision | Reason |
|---|---|---|
| FIELD, STACK | merged into the face | they are the player face |
| CROSS | merged into TELEMETRY | same instrument-bench idea |
| RING | split into CANDLE CIRCLE (radial + progress) and LISSAJOUS (XY) | both parts are strong, the dial frame is not needed twice |
| POLY | drop | weakest music→motion link, reads as a screensaver |
| WARP, RASTER, TORUS, MOIRE | drop | three near-duplicate history stacks; SPECTRAL RECORD and DESCENT cover history; MOIRE's code and name disagree |
| Roadmap SIGIL MATRIX, HORIZON, TUNER, MIRROR, SCROLLER | drop | no measured job the 15 above do not already do |
| ORIGINAL, F8 style 1 | excluded | game recreation |

### 7.4 Order of work that gives the biggest "player" gain first

1. Features: `low_hit/low_hold/mid_hit/high_spark/env_l/env_r/hit_l/hit_r/xy_gain/clip`, jump-detect reset,
   pause freeze rule (items 1–6 in §5). Unit tests: click train → `low_hit` peaks within 30 ms;
   L-only signal → `env_r` at floor; seek jump → histories empty.
2. The face (§7.1) with wings, spectrum strip, overview and track list.
3. Elastic clock + history ring helpers, then port EVP RECORDER and SPECTRAL RECORD first (most player-like).
4. Re-fit the six Phase 2b scenes to the window with their beat answers.
5. The remaining inherited scenes.

---

What this study did not check: I did not build or run either project, did not view all 90 screenshots
(viewed STACK and SINK in DARK), and did not read `PRIOR\src\ui.cpp` beyond the input and frame paths or
`PRIOR\wasm\scene.js` replay details. Effort figures are estimates. The claim that the analyzer is game
material rests on the source comments in `spectrum.cpp`, which cite binary addresses.
