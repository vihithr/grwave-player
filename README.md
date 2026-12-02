# GRʷAVE Player: A Haunted Telemetry Music Player

> *Grave + Wave.* A music player that wears a Halloween costume.

**Kiroween 2026 · Costume Contest** · MIT License · runs in the browser, no install

<!-- TODO live link: public GitHub Pages URL of this repo -->
<!-- TODO screenshot: hero, DORMANT face (docs/img/hero-dormant.png) -->
<!-- TODO screenshot: hero, POSSESSED face (docs/img/hero-possessed.png) -->

[English](#english) · [中文](#中文)

---

## English

### What it is

GRʷAVE Player is a working music player: playlist, seek, volume, drag-and-drop import, a
per-channel level display and a measured tempo readout. It looks like a cold lab instrument, a
paranormal telemetry console, until the music wakes it up. Then it puts on a cultural costume.

How strongly the costume shows depends on the music. The player moves through four activation
states:

| State | What you see |
|-------|--------------|
| `DORMANT` | A clean lab instrument. Neutral palette, no cultural motif. |
| `AWAKE` | Something noticed you. Faint archetype marks appear and the accent colour seeps into the ticks. |
| `MANIFEST` | The costume is on. Rails, corners, wings and cap glyphs take the archetype's forms. |
| `POSSESSED` | A short, event-only peak (a drop, a surge or a climax). It always decays and is followed by a cooldown. |

Four archetypes ("contestants") take the stage. Each is one cultural symbol language drawn by
code, with its own emblem, wing form, rails, corners and palette:

| Code | Archetype | Context |
|------|-----------|---------|
| `C-01` | **WITCHING HOUR** | Western Halloween: occult symbols and ghost-hunting EMF telemetry. |
| `C-02` | **CALAVERA** | Día de los Muertos: a Mexican festival honouring the dead with marigolds and calaveras. |
| `C-03` | **TALISMAN** | Chinese folk ghost lore: talisman-style paper seals in an invented stroke grammar. |
| `C-04` | **HYAKKI** | Japanese yokai night parade: masks, torii and hitodama folklore imagery. |

Pick one with keys `1` to `4`, or switch on **Contest mode** (`C`): the archetypes take turns on the
same instrument, 32 seconds each by default. A switch waits a few seconds for a phrase boundary and
otherwise happens on time. Contest mode never touches the activation state.

<!-- TODO screenshot: four archetypes side by side (docs/img/archetypes.png) -->

### Features

**The player face (always on screen, in every scene and state)**

- **Header:** archetype, activation state, transport word, `BPM` estimate, `BAR` counter, short-term loudness in `LU` (an approximation, labelled as such), Contest or Manual mode.
- **L / R wings:** one vertical instrument per channel along the stage edge. Width is that channel's envelope read against fixed edge ticks. If only the left channel plays, the right wing stays still. From `MANIFEST` the wings take the archetype's form (rib cage, cut-paper flags, talisman strips, shide zigzag paper).
- **Spectrum strip:** 43 log-spaced bands (30 Hz to 16 kHz) with a frequency axis, dB reference lines, peak hold and falling peaks.
- **Overview:** the whole track as a mirrored L / R peak envelope. The played part is lit and the playhead is drawn. Click to seek.
- **Canvas track list:** numbered track cells (six per page with a pager). Click a cell to play it. Long titles scroll.
- **Telemetry bay:** LO / MD / HI bars, correlation bar, pan cursor, clip latches and a 7-segment clock.
- **Stage window:** the central window that hosts one of 15 scenes (below).
- **Show director:** a boot sequence on first play (`CALIBRATING`, `SIGNAL LOCKED`), a per-state stage framing and `SIGNAL LOST` at the end of a track.

**Music features the visuals answer to (computed in the C++ core)**

- Low-band hit and hold envelopes with attack and release in milliseconds, so a kick is visible in the frame it is heard.
- Per-channel envelopes, peak hold and clip latches.
- Tempo: BPM, beat phase, beat in bar and bar count from onset autocorrelation, shown only once the estimate is confident.
- Phrase lift (loudness slope over several seconds), tail since the last hit, short-term loudness.
- Stereo correlation, width and pan; spectral centroid and flux.
- Pause freezes the scene clocks and lets the levels fall to rest. Stop and track change clear everything. A seek is detected from the playhead and clears envelopes and trails.

**Scenes** (select with the `SCN` dropdown or `S` for the next scene; the `SHOW` button lets scenes take turns)

| # | Scene | One line |
|---|-------|----------|
| S-01 | TELEMETRY | The lab bench: X/Y phase square, two-channel scope and L / R dials. |
| S-02 | CANDLE CIRCLE | 43 candles in a séance circle; flame length is the band value, the ring breathes with the low end. |
| S-03 | PROCESSION | A shadow-play parade on a horizon; a spirit enters on each beat and marchers step on the beat grid. |
| S-04 | POLYGRAPH | Four pens write on a scrolling paper strip; sudden spectral change is stamped `ANOMALY`. |
| S-05 | EMF SWEEP | A radar disc; blip bearing is the band, distance is its value, one revolution per bar when the tempo is locked. |
| S-06 | GATE | The archetype's structure frames a mirrored spectrum; the gate opens with stereo width and kicks on the low hit. |
| S-07 | EVP RECORDER | A reel-to-reel recorder; the live scope is printed onto the tape and reels turn with the music. |
| S-08 | SPECTRAL RECORD | The spectrum prints into a falling record of the last six seconds, with beat ticks in the margin. |
| S-09 | HEX DUMP | A keygen data wall; eight frequency channels print as hex columns, read like a tracker pattern. |
| S-10 | DESCENT | A shaft with one coil per channel; hits travel down it and wide stereo pulls the shafts apart. |
| S-11 | CROSSING | A corridor of receding thresholds; each gate replays the waveform from one gate-period earlier. |
| S-12 | LISSAJOUS | The stereo phase figure (L against R) across the whole window, with ageing traces stamped on the beat. |
| S-13 | SHUTTER | 43 pairs of jaws close by band value; the L and R waveforms are seen through the gap. |
| S-14 | WEAVE | Stereo woven on a diagonal; threads join L and R at the same sample, a shuttle crosses on the beat. |
| S-15 | CONTACTS | A séance contact board; 43 relay contacts chatter on the low hit and a planchette walks the wiring once per bar. |

<!-- TODO screenshot: scene gallery, e.g. S-02, S-05, S-08, S-10 (docs/img/scenes.png) -->

**Bundled audio** (works with zero setup; the first Play is one click)

- *Moth Hymn for a Dying Valve*: an original 70 s piece synthesized in code at runtime, D minor, 88 BPM.
- Three **AI-generated** electronic tracks made by the author with MiniMax Music 3 (*Possession Protocol*, *Séance Frequency*, *Lantern Jig*). They are machine-generated, not human performances, and are labelled `AI-generated · MiniMax Music 3` in the track list. They are used under the [MiniMax-Music3 Community License](https://huggingface.co/MiniMaxAI/MiniMax-Music3), not this repo's MIT license.
- Three public-domain or CC0 recordings (Saint-Saëns, Grieg, Chopin).

Credits and licences for every file are in [ASSETS.md](ASSETS.md).

**Your own music**

- Drop audio files anywhere on the page, or use **Summon a track** in the playlist drawer (`L`). Decoding uses the browser's own decoder (mp3, wav, flac, ogg, opus, m4a, aac and so on, depending on the browser). Files stay on your machine; nothing is uploaded.
- Limits in the code: 200 playlist items, 300 MB per file.

### Controls

| Input | Action |
|-------|--------|
| `Space` | Play / pause |
| `←` / `→` | Seek −5 s / +5 s |
| `↑` / `↓` | Volume +5 % / −5 % |
| `N` / `P` | Next / previous track |
| `X` | Stop |
| `M` | Mute |
| `1` `2` `3` `4` | Pick archetype C-01 to C-04 (leaves Contest mode) |
| `C` | Toggle Contest mode |
| `S` | Next scene (leaves Show mode) |
| `L` | Open / close the playlist drawer |
| `Esc` | Close the drawer |
| `Enter` (canvas focused) | Play the current track |
| Click a track cell | Play it (click the current one to toggle play / pause) |
| Click the overview | Seek |
| Click the pager | Previous / next page of the track list |
| Drag and drop files | Add to the playlist |

The control rail under the stage fades after 2.5 s without input and comes back on any pointer or
key activity. It never fades while a key focus is inside it or while the drawer is open.

### Run locally

The browser build needs the C++ core compiled to WebAssembly. The `.wasm` file is not committed;
the Pages workflow builds it on every push to `main`.

```
# 1. Build the core (Windows, PowerShell). Needs the Emscripten SDK, CMake and Ninja.
. .\scripts\env.ps1                          # puts emcc, cmake and ninja on PATH
powershell -ExecutionPolicy Bypass -File scripts/build-wasm.ps1
#   add -Test to also build and run the native core unit tests, -Clean for a fresh build

# 2. Serve web/ on http://127.0.0.1:5173
node scripts/serve.mjs                       # optional port: node scripts/serve.mjs 8080
```

`scripts/env.ps1` expects the emsdk at `F:\emsdk`; set `EMSDK_ROOT` to point elsewhere. On
Linux or macOS use `scripts/build-wasm.sh` (this is what CI runs). Without a built core the page
falls back to a small offline mock face and says so on screen.

Before submitting or pushing, run `node scripts/check-baseline.mjs` (contest compliance checks).

### Architecture

```
Web Audio graph ──PCM (L/R)──▶ C++ core (WASM) ──draw list──▶ Canvas 2D painter
                               FFT · 43 bands · envelopes · tempo · activation
                               contest director · show director · face · 15 scenes
```

- A **platform-agnostic C++17 core** is a pure function of (PCM window, dt, parameters, viewport) to a draw list. It never touches audio devices, files, the DOM or the clock. Platform headers inside `core/` are rejected by the baseline check.
- The core emits one flat, versioned `float32` **draw list** (opcodes such as `RECT`, `LINE`, `POLYLINE`, `POLYGON`, `DOTS`, `TEXT`, `CLIP_RECT`) plus a UTF-8 string table. Colours are palette slot indices; the host resolves them. Unknown opcodes are skipped.
- The whole show is **one canvas at a fixed logical 960 × 540**, scaled to fit and letterboxed. The core draws the face, the scenes and the HUD. The DOM holds only the slim control rail, the playlist drawer and the screen-reader live regions.
- Archetypes are **data tables** (glyphs, form ids, palette) rendered by shared routines. Activation (how strongly) and the Contest Director (which one) are separate modules and do not read each other's state.
- The browser host compiles the core with **Emscripten**. It is **single-threaded** (no pthreads, no `SharedArrayBuffer`, no special server headers), so it runs on any static host, including GitHub Pages.
- A C ABI (`core/include/grwave/grwave.h`) is the only boundary. The core has native unit tests (`core/tests/`, built with `-DGRWAVE_BUILD_TESTS=ON`) that run without Emscripten.

| Path | Purpose |
|------|---------|
| `core/` | C++ core: analysis, dynamics (activation), costumes, face and stage layouts, 15 scenes, draw list |
| `web/` | Browser host: Web Audio engine, playlist, canvas painter, control rail, canvas input |
| `platform/wasm/` | Emscripten bindings and build glue |
| `scripts/` | Local server, WASM build, compliance check |
| `docs/` | Demo video script, notes on how Kiro was used |
| `.kiro/` | Kiro steering files, hooks and specs used to build this project |

### Accessibility

- **Reduced motion:** the page follows `prefers-reduced-motion`. The core then holds the activation state below `POSSESSED`, draws no flashes, static glyphs and shorter archetype transitions.
- **Keyboard:** every transport, archetype, scene, contest and playlist action has a key (table above). Buttons have `aria-label`s and pressed states, the canvas is focusable and has a descriptive label, and the seek and volume sliders expose value text.
- **Screen readers:** archetype, state and contest changes are announced through a polite live region, at most one announcement every two seconds.
- **Flash budget:** at most one full-face flash per `POSSESSED` surge, at least 0.34 s apart (never more than three per second, WCAG 2.3.1). `POSSESSED` is event-only and is followed by a 10 s cooldown, so it cannot be held.
- **Readable HUD:** the archetype never covers the data layer or the HUD text; `hud_dim` text is chosen for at least 4.5:1 contrast on the screen colour.

### Built with Kiro

The project was built spec-first with [Kiro](https://kiro.dev). `.kiro/steering/` holds the product,
architecture, visual and compliance rules, `.kiro/hooks/` holds two guard hooks, and
`.kiro/specs/` holds one spec per phase. See [docs/kiro-usage.md](docs/kiro-usage.md). The demo video
script is in [docs/demo-video.md](docs/demo-video.md).

### Provenance

GRʷAVE Player was started and built during the Kiroween 2026 submission period (2026-10-30 to
2026-12-04). The git history shows when each part landed.

Some modules were **adapted from the author's own earlier MIT-licensed player project**,
[hellsinker-sound-memoirs](https://github.com/vihithr/hellsinker-sound-memoirs). Every adapted file
carries the header line `Adapted from the author's prior MIT project (see README Provenance).`

**Adapted from that project** (algorithms and instrument parts, re-fitted to this project's 960 × 540
stage, palette slots and draw list):

- Envelope bus (low / mid / high floor, hold and hit followers) and per-channel meter envelopes
- Peak hold and clip latch, X/Y auto-gain, stable target lock, elastic clock, history rings
- Telemetry bay parts: LO / MD / HI bars, correlation bar, clip LEDs, 7-segment digits
- Player-face content: transport word and lamp, track cell rules, spectrum scale
- Wing algorithms (width = channel envelope against fixed edge ticks)
- Painters behind these scenes: EVP RECORDER, SPECTRAL RECORD, HEX DUMP, DESCENT, CROSSING, LISSAJOUS, SHUTTER, WEAVE, CONTACTS, the X/Y phase square in TELEMETRY, and the radial base radius of CANDLE CIRCLE's ring

**Not taken from that project:** its audio analyzer (this project has its own FFT and 43-band
analysis), anything that recreates the game screen the old project paid homage to, and its fonts,
bitmap atlases and palettes (this project uses its own pixel font, vector and dot-matrix glyphs
drawn by code, and archetype palette slots).

Written new in the window: the four archetypes' glyphs and forms, the activation state machine, the
contest director, the show director, the tempo tracker, the C ABI and draw list, the web host, and
the scenes PROCESSION, POLYGRAPH, EMF SWEEP and GATE, plus the rest of each scene beyond the
adapted parts listed above.

### Assets and licensing

- Code: [MIT](LICENSE).
- Synthesized demo track, vector and dot-matrix symbols, pixel font: generated or drawn by code in this repo.
- Three bundled recordings are public domain or CC0. Three bundled tracks are AI-generated with MiniMax Music 3 and follow the MiniMax-Music3 Community License (AI-generated disclosure included). Every non-code asset is listed in [ASSETS.md](ASSETS.md) with its source and licence.
- No copyrighted music, samples, fonts, images or logos.

---

## 中文

### 这是什么

GRʷAVE Player（Grave + Wave）是一个"穿着万圣节服装的音乐播放器"。它是一个能正常使用的播放器
（播放列表、拖拽导入、进度、音量、左右声道电平、实测 BPM），平时是一台冷静的灵异遥测仪器；
音乐越激烈，它越被"附身"，经过 `DORMANT → AWAKE → MANIFEST → POSSESSED` 四个状态，
换上四种文化"参赛者"之一的装扮：C-01 西方万圣节、C-02 墨西哥亡灵节、C-03 中国民俗志怪、C-04 日本百鬼夜行。
**Contest 模式**（按 `C`）让四位参赛者轮流登场。界面包含 15 个可切换的舞台场景。

运行：先用 `scripts/env.ps1` 和 `scripts/build-wasm.ps1` 构建 WASM 核心，再运行 `node scripts/serve.mjs`，
打开 `http://127.0.0.1:5173`。键盘：`Space` 播放/暂停，`←/→` 快退/快进，`↑/↓` 音量，
`1`–`4` 选择参赛者，`C` Contest，`S` 下一场景，`L` 播放列表。

项目溯源：本项目在 Kiroween 2026 提交期内构建；部分模块改编自作者本人早期的 MIT 开源播放器项目，
改编清单见上方英文 Provenance 一节。示例音轨由代码合成；三首电子曲为作者用 MiniMax Music 3 生成的 AI 音乐，已在播放列表中标注"AI-generated"，遵循 MiniMax-Music3 社区许可协议；其余内置录音为公有领域或 CC0，详见 `ASSETS.md`。
许可：MIT。
