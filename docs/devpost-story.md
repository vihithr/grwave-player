## Inspiration

Most web music players look like generic media cards, and most Halloween themes stop at slapping orange gradients or emoji onto a UI. **GRʷAVE Player** (*Grave + Wave*) started from a different idea: what if a local music player felt like a cold, precision paranormal telemetry console—inspired by keygen/demoscene aesthetics and analog lab instruments—that gets progressively "possessed" by real audio energy?

For the **Costume Contest** category, I broke the theme into three concrete mechanics:
- **Costume (State Transition):** Audio energy drives a four-state machine (`DORMANT` → `AWAKE` → `MANIFEST` → `POSSESSED`), transforming a restrained electronic instrument into an active haunting without ever hiding the underlying telemetry. Each track is first analysed into a song map (sections, build-ups, climaxes), so `POSSESSED` holds through the song's own climax instead of flashing for a few seconds.
- **Party (Cross-Cultural Folklore):** Instead of sticking to a single cliché, four cultural traditions are translated into code-drawn geometric symbols (no emoji, no images): **C-01** Western Occult (rib-cage spectrum bars), **C-02** Día de los Muertos (marigold petal bursts), **C-03** Chinese Folklore (abstract procedural talisman strips), and **C-04** Japanese Yokai (rising hitodama wisps).
- **Contest (Rotating on One Chassis):** All four costumes mount onto the same hardware chassis and take turns on stage.

## What it does

- **Local-First Playback + Built-In Demo Tracks:** Drag-and-drop or pick local audio files (with playlist, seek, volume, and keyboard controls), or click Play immediately using bundled AI-generated (*MiniMax Music 3*) and public-domain/CC0 tracks.
- **Always-On Player Chassis:** Even in `DORMANT`, the track list, clock, full-track overview, fixed-scale spectrum, and independent L/R stereo wings with peak-hold and clip latches remain visible and usable.
- **10 Audio-Reactive Scenes:** Includes scenes like *Telemetry*, *Candle Circle* (43 candles reacting to downbeats), *EVP Recorder* (reel-to-reel tape physics), *Spectral Record* (waterfall spectrogram), *Polygraph*, *EMF Sweep* (bar-locked radar), and more—each answering specific measured audio features (beat, bar, low hit/hold, high spark, stereo width).
- **Real-Time Performance:** Runs at 1920×1080 with ~0.16 ms core frame time and ~2.3 ms Canvas paint time, using single-threaded WebAssembly so it deploys cleanly on any static host without special COOP/COEP headers.

## How we built it

- **Architecture (~19,000 lines of C++17 + ~3,500 lines of JavaScript):** A platform-independent C++17 core handles FFT band analysis, attack/release envelope ballistics, tempo/bar tracking, elastic clocks, history rings, and a flat draw-command list with palette slots (allowing smooth two-costume cross-fades in a single frame). Compiled via **Emscripten** to single-threaded WASM; a thin browser shell handles Web Audio decoding and Canvas 2D rendering.
- **How Kiro Was Used (Kiro Crew):** I started in Kiro IDE and moved to **Kiro Crew** to run a structured multi-agent workflow:
  - **Steering & Specs:** Five `.kiro/steering/` documents (product, architecture, visual design, C++ conventions, hackathon compliance) and five phased `.kiro/specs/` directories guided every wave.
  - **Hooks & Compliance:** Automated hooks and CI scripts verified build integrity, kept `.kiro/` tracked, and enforced IP/asset redlines.
  - **Three-Tier Model Routing:** **Opus** handled hard logic and all aesthetic/symbol decisions; **Sonnet** handled DSP, state machines, and web integration; **Haiku** handled environment setup and lookups. Across **40+ sub-agent runs** (up to 4 parallel streams per wave + main thread), shared contracts and strict per-stream file ownership prevented merge conflicts.
  - **Independent Verification:** 134 native C++ unit tests pass, backed by an independent QA sub-agent pass and an offline frame-by-frame rendered demo video driven directly by the real WASM core.

## Challenges we ran into

- **Visual taste vs. passing tests:** Early builds passed all automated checks yet felt like "an animation wearing a player's shell" rather than a reactive instrument. Flipping the hierarchy to an always-on player chassis and tying every visual element to distinct attack/release envelopes solved it.
- **Perception gaps:** Automated tests (91 unit tests at the time) missed seek-trail persistence and 2–3 frame beat latency—caught by an independent QA sub-agent (cutting kick-to-half-response from 31.7 ms to 9.4 ms). Agents also cannot hear audio clipping or awkward video cut seams, which required human ears to catch and fix.
- **Long-context fragility & cost:** Very long sub-agent contexts occasionally hit TLS drops; splitting remaining work into fresh, smaller tasks resolved it. Rigorous lead re-verification across every wave also pushed credit spend higher than expected, underscoring the need for explicit stop conditions alongside model tiering.

## What we learned

- **Aesthetics can drive clean architecture:** Needing two cultural costumes to overlap mid-transition forced a palette-slot and mount-point system that kept all four costumes cleanly decoupled.
- **Context curation is the highest-leverage human input:** Letting the agent study the engineering patterns from my own prior MIT-licensed player (`prior-study.md`) unlocked the biggest leap in "player feel" across the entire build.
- **Rigor and cost are coupled:** Multi-agent self-verification delivers impressive stability and polish, but needs explicit per-wave budgets and human perception checkpoints before running long loops.

## Provenance & Disclosures

- Built as a new project during the **Kiroween 2026 Submission Period** using **Kiro Crew**.
- Some modules (envelope bus, elastic clocks, history rings, wing geometry) were adapted from the author's own earlier MIT-licensed player, listed in the `README.md` Provenance section; no game names, sprites, or copyrighted assets are included.
- Demo tracks *Possession Protocol*, *Séance Frequency*, and *Lantern Jig* were AI-generated with **MiniMax Music 3** under the MiniMax-Music3 Community License; classical recordings are public domain / CC0 (see `ASSETS.md`).
- MIT License. All symbols are code-drawn.

## Read more

The full Kiro Crew review, including what went wrong and what it cost: [I Set Out to Test Opus as an Engineer. It Built a Player That Gets Possessed by Music.](https://dev.to/vihithr/i-set-out-to-test-opus-as-an-engineer-it-built-a-player-that-gets-possessed-by-music-1n1b)
