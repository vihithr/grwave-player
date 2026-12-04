---
inclusion: fileMatch
fileMatchPattern: ["web/**", "core/src/layouts/**", "core/src/render/**", "core/src/costumes/**", "core/src/dynamics/activation*", "**/theme*", "**/costume*"]
---

# Visual Design — Hard Telemetry, Costume Contest

GRʷAVE is a **paranormal telemetry instrument** that puts on a costume when the music
gets loud enough. At rest it is a cold, precise lab device. Driven by sound, it is
possessed by one of four cultural "contestants" and transforms structurally, not cosmetically.

The concept maps the contest name onto three mechanisms:

| Word | Mechanism | Driven by |
|------|-----------|-----------|
| **Costume** (transformation) | 4 activation states: `DORMANT → AWAKE → MANIFEST → POSSESSED` | audio activation |
| **Party** (gathering) | 4 cultural archetypes, each a complete symbol language | archetype data |
| **Contest** (taking turns) | archetypes rotate on the same chassis | Contest Mode timer / user |

## Reuse of prior work (owner decision 2026-12-02)

Code reuse of the owner's own prior MIT project is now allowed with disclosure; see
`compliance.md`. The "do not read its source / do not clone it" lines elsewhere in this file and
in Phase 2b briefs are superseded.

**Owner's rule (Phase 2c final wave): heuristic, not clone.** Inherit with disclosure, redesign
rather than clone. A prior painter or composition may be the starting point of a scene when
the file carries the provenance header and the README lists it, but the scene must be
redesigned around a measure the player face does not already show. Scenes that only restated
the face or copied a prior composition one-to-one were cut (HEX DUMP, LISSAJOUS, WEAVE,
DESCENT, CONTACTS). The ten scenes that stay are listed in §8.

## 0a. Player first (overrides §0 where they conflict)

GRʷAVE is a music player wearing a costume, not a show wearing a player shell.
Track list, now playing, track number, play time, track overview, spectrum and L/R channel wings
stay on the face in every scene and state. Scenes live inside a central stage window.
Every moving part answers a measured feature of the music (beat, bar, phrase lift, decay,
left/right envelope) with real attack/release timing. Details: `.kiro/specs/phase2c-player-first/design.md`.

## 0. The stage: one canvas, one show

GRʷAVE is not a web page with a visualizer in it. The canvas **is** the instrument and the
whole performance happens on it. Page chrome is kept to the minimum the browser needs.

- **One stage.** A single canvas fills the viewport at a fixed logical resolution (960×540),
  scaled to fit, letterboxed on the LAB background. Header strip, footer strip, track readout,
  state readout and the scene are all drawn by the core on that canvas.
- **Thin DOM.** Real DOM controls stay for accessibility and input, but as a slim control rail
  docked under the stage that fades after ~2.5 s without input and returns on any pointer or
  key activity (never fades while focused). The playlist is a drawer (`L`) the user opens on
  purpose; it may cover the stage only while open. No stacked panels below the stage.
- **Restraint gives tone.** Lots of dark negative space, 1 px lines, pixel type at integer
  sizes, one accent at a time. Density comes from fine telemetry text and tick scales, not
  from boxes. At most 3 framed regions per scene.
- **Performance, not decoration.** The show director (core) turns the session into a sequence:
  a short boot (`CALIBRATING … SIGNAL LOCKED`) on first play, the activation state reshaping
  the whole composition (DORMANT clinical and small, MANIFEST the scene opens up,
  POSSESSED takes the full stage while the HUD retracts to the edges but stays readable),
  scene cuts on phrase boundaries, and `SIGNAL LOST` at track end.
- **One metaphor per scene.** Each scene turns the data into one physical object or ritual
  (candles, a procession, a polygraph, a radar, a gate) and labels its own measured variable in
  small readouts (`FLAME 43`, `PEN 3 OFF-SCALE`, `CONTACT 04`). Fixed header and footer frame
  every scene the same way, so the body can change completely.
- **Flat by default.** Flat fills and 1 px strokes, one or two colors per scene. Glow is a
  state effect: none in DORMANT, a little in MANIFEST, full only in POSSESSED.
- **Heuristic, not clone.** Inherit with disclosure, redesign rather than clone (see "Reuse of
  prior work"). An inherited composition is re-costumed and re-mapped so it answers a measure
  the face does not show; it is never a one-to-one copy, and never a second copy of the face's
  spectrum, wings, PLAY TIME or COR bar.
- **Every scene has its own style.** A scene is a complete composition with its own visual
  idea, driven by named audio features (see §8). Scenes share the stage frame, HUD grammar,
  archetype data and activation, never each other's look.

## 1. Base aesthetic: the chassis

Keygen / demoscene / precision instrument / EMF detector / modern electronic art.

**Use:** right angles and 45° chamfered corners · 1 px hairlines and tick scales ·
high-contrast scanlines and graticules · dot-matrix and vector line work ·
telemetry text (channel tags, hex values, units, serial codes) · a pixel font for headings ·
hard edges, `miter` joins, `butt` caps.

**Never:** rounded panels · soft drop shadows · faux screws, brushed metal or other skeuomorphic
hardware · soft-edge textures · gradient "card" UI · emoji or any font glyph used as a picture ·
bitmap clip-art of pumpkins, ghosts, bats.

Rules:

1. **Instrument first.** Every element looks like it measures something. Decoration that
   does not encode data or state lives only in the field layer (see §5).
2. **Light is emitted.** Dark ground, glowing strokes, one blurred glow layer per frame.
3. **Symbols are drawn by code.** Every motif is vector paths or a dot-matrix bitmap
   authored in this repo. No fonts, images or emoji for symbols.
4. **Data never lies.** A costume may change the *shape* of a bar, cap or meter, never its
   value mapping. Bar top = band value, always, in every state and archetype.
5. **Motion follows sound.** Silence is calm. Transformation intensity is a function of
   the shared activation signal only.

## 2. Separation of concerns (invariants)

```
 audio ─► Activation (core, one per frame) ──► state + reveal + surge ─┐
                                                                       ├─► Layout modules ─► draw list
 user / timer ─► Contest Director ─► archetype id + transition t ──────┘
```

- **Archetype** = *what* the costume looks like: symbols, patterns, palette, bar/cap/meter forms.
- **Activation state** = *how strongly* it manifests. Computed once per frame, shared by every module.
- Every archetype supports all four states. A module asks the archetype for a form and the
  activation for an intensity; neither knows about the other.
- **Contest Mode** only chooses and rotates archetypes. It never reads or writes activation state
  (it may read the shared onset signal to land a switch on a phrase boundary).
- Archetypes are **data** (glyph tables + form ids + parameters) rendered by shared routines.
  No per-archetype copy of the spectrum, meter or scope code.

## 3. The four activation states

| State | Feel | What changes |
|-------|------|--------------|
| `DORMANT` | a clean lab instrument | neutral palette, grid, data, a slow breathing status lamp. No cultural motif visible. |
| `AWAKE` | something noticed you | corner brackets grow etched marks; archetype emblem appears as a faint outline in the field; accent color seeps into ticks |
| `MANIFEST` | the costume is on | structural swaps: bars take the archetype bar form, caps become archetype glyphs, the L/R dial becomes its eye/compass, rails show the archetype pattern, emblem traced in full |
| `POSSESSED` | costume peak | the climax section: emblem fills (dot matrix lit by spectrum), scope takes the archetype trace style, frame and glow unify in archetype palette, one controlled flash |

Stability rules (algorithm and numbers in the Phase 2 spec design):

- Activation is a smoothed blend of loudness, low-band onsets, high-band density and stereo width.
- Separate enter / leave thresholds (hysteresis) and a minimum dwell per state.
- Visuals blend continuously between states (`reveal` 0..1); the state label is for the HUD.
- `POSSESSED` is **entered on an event** (a strong surge, a drop, or a sustained climax) and then
  **holds for the track's climax section** (owner decision 2026-12-03): it stays while the
  playhead is in the track's own loudest section and the drive stays up, with a capped maximum
  hold, then decays to `MANIFEST`, followed by a cooldown. It never holds outside a climax, and
  its share of any track stays under ~25 % (an explicit budget, not only the burst length).
- Pause and silence release naturally down to `DORMANT`. Stop, track change and reset snap to
  `DORMANT` and clear all envelopes.
- `prefers-reduced-motion`: max state `MANIFEST`, no flashes, no wipes, glyphs static.

## 4. The contestants (archetypes)

Each archetype fills the same **mount points** of the chassis. Shared terms:
*emblem* (central sigil), *rail* (top/bottom border pattern), *corner*, *bar form*, *cap glyph*,
*dial* (L/R level gauge), *scope style*, *field* (background pattern).

| Code | Name | Tradition | Palette (accents) |
|------|------|-----------|-------------------|
| `C-01` | **WITCHING HOUR** | Western Halloween / occult / EMF | pumpkin `#ff7a1a`, phosphor `#9dff6a`, violet `#a66bff` |
| `C-02` | **CALAVERA** | Día de los Muertos (Mexico) | marigold `#ffb000`, magenta `#ff2d8a`, turquoise `#19e3d0` |
| `C-03` | **TALISMAN** | Chinese folk ghost lore | cinnabar `#ff2a1a`, talisman paper `#e8c66a`, jade `#3fd6a0` |
| `C-04` | **HYAKKI** | Japanese yokai night parade | vermilion `#ff4a2a`, hitodama blue `#7fd8ff`, bone white `#f2efe6` |

| Mount point | C-01 WITCHING HOUR | C-02 CALAVERA | C-03 TALISMAN | C-04 HYAKKI |
|-------------|--------------------|---------------|---------------|-------------|
| emblem | faceted geometric skull | symmetric calavera, flower eye sockets | jiangshi face: official's cap, talisman strip hung over the face (invented marks) | symmetric hannya / kitsune mask |
| bar form | rib stack (curved rib per segment) | marigold petal stack | hanging talisman strips | rising hitodama wisps |
| cap glyph | cracked faceted pumpkin | 8-point marigold star | square seal stamp | will-o'-wisp flame |
| dial (L/R) | alchemy ring with an eye that dilates with level | eye socket with a petal iris | luopan compass, needle = level | kitsune eye, slit pupil = level |
| rail | bone-chain ticks | papel picado cut-out flags | bagua trigram ring segments | shide zigzag on a rope |
| corner | witch-hat chevron | tin-star bracket | seal-corner key fret | torii beam end |
| scope style | EMF anomaly spikes on transients | dotted procession of petals | cinnabar scan, brush-weight stroke | wisp trail with afterglow |
| field | alchemical circle (rings + triangle) | sunburst rays | luopan tick rings | torii frame splitting the screen |
| peak burst | ribs close like a ribcage | petal shower | talisman ignites edge-first | mask eyes flare, wisps scatter |
| aura (POSSESSED, around the emblem) | EMF ring: band ticks + octagon pulses | none: the sunburst field radiates | turning trigram ring + rising ash sparks | hitodama circling with trails |

### Cultural integrity

- One archetype = one tradition. Never mix motifs across archetypes.
- **Día de los Muertos** is a remembrance festival, not a horror holiday. Calaveras are joyful;
  `POSSESSED` for C-02 is celebration (petal burst), never gore or menace.
- **Talisman** strokes use an invented stroke grammar in the talisman *style*. No real religious
  text, no real temple or deity names. No real Chinese characters drawn as decoration.
- **Hyakki** uses masks, torii and hitodama as folklore imagery. No real shrine names or crests.
- Each archetype carries a one-line English context note (shown in the HUD info and README),
  e.g. "Día de los Muertos — a Mexican festival honouring the dead with marigolds and calaveras."
- Shapes are respectful abstractions, not caricatures of people.

## 5. Clarity at high activation

Layer order, bottom to top:

1. **Field** — decorative patterns; alpha capped (≤ 0.22), never behind text. One exception
   (owner decision 2026-12-04): in `POSSESSED` the emblem's eyes flare up to 0.6 (a small core and a
   lens-flare cross, flickering), and the S-01 emblem behind the scope rises to 0.8 so it stands out;
   data stays on top at full contrast and nothing sits behind text.
2. **Data** — spectrum, meters, scope; always full contrast in every state.
3. **Mount-point forms** — archetype shapes on bars, caps, dials, rails, corners.
4. **HUD** — archetype code, tradition, state, mode, title, time. Never covered or recolored
   below 4.5:1 contrast.

- Transport controls are DOM outside the canvas (the control rail) and are never covered.
  The playlist drawer is the only DOM allowed over the stage, and only while the user has it open.
- Flash budget: ≤ 1 full-face flash per surge, never more than 3 flashes per second (WCAG 2.3.1).
- `POSSESSED` time share stays under ~25 % on any track by construction (climax-only hold,
  max hold, cooldown and a share budget).
- Archetype transitions are ≤ 0.4 s and leave the HUD readable throughout.

## 6. Contest Mode

- **Manual:** pick an archetype; it stays until changed.
- **Contest (auto-cycle):** archetypes take turns in order. A turn lasts a period (default 32 s)
  and the switch waits up to a few seconds for a phrase boundary (a strong low-band onset or a
  quiet moment), otherwise switches on time.
- Transition: keygen screen wipe / EMF tuning sweep — horizontal slice wipe with a short static
  band and a sweeping frequency readout. Activation continues untouched through the switch.
- HUD line: `[C-03] TALISMAN // CN FOLK      STATE ▮▮▯▯ MANIFEST      CONTEST 00:21`.

## 7. Palette slots

The chassis uses the **neutral base slots** (identical for every archetype, the "same stage").
Each archetype adds its own accent slots, so two archetypes can be drawn in one frame during a
transition. Archetype color strength ramps in with `reveal`; `DORMANT` uses base slots only.

Base palette "LAB": bg `#050608`, screen `#020304`, grid `#141a22`, ink `#dbe4ee`,
ink_dim `#5b6675`, data `#8fe8ff`, warn `#ff3b4a`.

## 8. Scenes (ten compositions in the stage window)

A scene turns **measured audio features** into one full-stage picture with its own style.
The core computes features once per frame and every scene reads them:

| Feature | Meaning |
|---------|---------|
| `band[43]` | dB per log band (data, never distorted) |
| `rms_l/r`, `peak_l/r`, `crest` | loudness, peaks, peak-to-RMS (punch) |
| `low / mid / high` | energy in three ranges |
| `onset` | low-band onset strength (beats, hits) |
| `flux` | spectral change frame to frame (movement, texture) |
| `centroid` | spectral brightness (dark ↔ bright) |
| `corr`, `width`, `pan` | stereo correlation, width, balance |

Rules: each scene states which features drive which visual variable, keeps the HUD grammar
(header: scene code + archetype + state; footer: track, progress, time), uses the archetype's
forms and palette, and responds to all four activation states. No two scenes share a composition.

The final wave kept ten scenes (owner decision: heuristic, not clone). Each answers a measure
the face does not show. "Inherited" marks a scene adapted from the author's prior project with
disclosure (README Provenance); every inherited one was redesigned, none is a one-to-one copy.

| Code | Scene | Idea: what it answers that the face does not | Driven by |
|------|-------|-----------------------------------------------|-----------|
| S-01 | **TELEMETRY** | the lab bench: X/Y phase square and dual scope, plus a punch (crest) gauge and a correlation needle with a few seconds of history | scope, xy_gain, crest, corr history |
| S-02 | **CANDLE CIRCLE** | 43 candles in a séance circle around the emblem; flames duck and flare on the downbeat, wax melts with long-term level, smoke drifts to the louder channel | band, downbeat, rms history, pan |
| S-03 | **PROCESSION** | a shadow-play parade on the horizon; each onset releases a marcher sized by the hit; the count continues across scene switches and the parade is pre-filled on entry | onset, low_hit, crest, flux, bar |
| S-04 | **POLYGRAPH** | four pens scratch a scrolling paper strip with sub-frame interpolation and ink smoothing; anomalies are stamped in the margin | low/mid/high, onset, flux, centroid |
| S-05 | **EMF SWEEP** | a centred radar; one revolution per bar, contacts ping on hits; a CONTACTS panel and a PING LOG (bar.beat of each ping) flank the scope | bar, beat_phase, band, low_hit |
| S-06 | **GATE** | the archetype's gate (alchemy circle, arch of marigolds, paifang, torii); L and R streams flow through it and merge as the mix turns mono | env_l/env_r, hit_l/hit_r, corr, flux, tail |
| S-07 | **EVP RECORDER** (inherited) | a spirit-voice tape recorder; take count and EVP marks on the tape, one tape-tension meter, reels that answer the music | phrase, transients, crest, low_hold |
| S-08 | **SPECTRAL RECORD** (inherited) | the spectrum prints into a falling record of the last six seconds with beat ticks, so you read the past back | band history, beat, bar |
| S-09 | **CROSSING** (inherited) | a corridor of receding thresholds; each gate replays the waveform from one gate-period earlier | scope history, low_hit |
| S-10 | **SHUTTER** (inherited) | costume jaws that answer the channels: left jaws follow L, right jaws follow R, the aperture opens with stereo width, changing regions chatter | env_l/env_r, hit_l/hit_r, width, flux |

**Show mode** (optional): scenes rotate on phrase boundaries alongside Contest Mode, so a
judge who just presses Play sees several scenes and archetypes in one track.

## Copy tone

English default, terse, instrument-like: `SIGNAL LOCKED`, `ENTITY C-02 ON STAGE`, `SUMMON TRACK`.
Controls keep plain labels in tooltips/aria ("Play", "Next track").
