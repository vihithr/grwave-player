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
| `POSSESSED` | costume peak | short burst: emblem fills (dot matrix lit by spectrum), scope takes the archetype trace style, frame and glow unify in archetype palette, one controlled flash |

Stability rules (algorithm and numbers in the Phase 2 spec design):

- Activation is a smoothed blend of loudness, low-band onsets, high-band density and stereo width.
- Separate enter / leave thresholds (hysteresis) and a minimum dwell per state.
- Visuals blend continuously between states (`reveal` 0..1); the state label is for the HUD.
- `POSSESSED` is **event-only**: entered on a strong surge or a sustained climax, lasts a few
  seconds, then decays to `MANIFEST`, followed by a cooldown. It can never be held.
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
| emblem | faceted geometric skull | symmetric calavera, flower eye sockets | talisman seal: paper strip + square stamp | symmetric hannya / kitsune mask |
| bar form | rib stack (curved rib per segment) | marigold petal stack | hanging talisman strips | rising hitodama wisps |
| cap glyph | cracked faceted pumpkin | 8-point marigold star | square seal stamp | will-o'-wisp flame |
| dial (L/R) | alchemy ring with an eye that dilates with level | eye socket with a petal iris | luopan compass, needle = level | kitsune eye, slit pupil = level |
| rail | bone-chain ticks | papel picado cut-out flags | bagua trigram ring segments | shide zigzag on a rope |
| corner | witch-hat chevron | tin-star bracket | seal-corner key fret | torii beam end |
| scope style | EMF anomaly spikes on transients | dotted procession of petals | cinnabar scan, brush-weight stroke | wisp trail with afterglow |
| field | alchemical circle (rings + triangle) | sunburst rays | luopan tick rings | torii frame splitting the screen |
| peak burst | ribs close like a ribcage | petal shower | talisman ignites edge-first | mask eyes flare, wisps scatter |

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

1. **Field** — decorative patterns; alpha capped (≤ 0.22), never behind text.
2. **Data** — spectrum, meters, scope; always full contrast in every state.
3. **Mount-point forms** — archetype shapes on bars, caps, dials, rails, corners.
4. **HUD** — archetype code, tradition, state, mode, title, time. Never covered or recolored
   below 4.5:1 contrast.

- Transport controls are DOM outside the canvas and are never covered.
- Flash budget: ≤ 1 full-face flash per surge, never more than 3 flashes per second (WCAG 2.3.1).
- `POSSESSED` time share stays under ~25 % on any track by construction (burst + cooldown).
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

## 8. Layouts (roadmap: 15, built from the same modules)

Every layout is a composition of modules (spectrum, meters/dial, scope, emblem, HUD) and gets all
archetypes and states for free.

1. **TELEMETRY** — spectrum, L/R dials + bars, dual scope, HUD (Phase 2 default)
2. **EMF SWEEP** — radar sweep, blips at spectral peaks
3. **SIGIL MATRIX** — full-face dot-matrix emblem lit by the spectrum
4. **RING SCAN** — radial spectrum around the emblem
5. **EVP SCOPE** — full-face scope
6. **LISSAJOUS** — X/Y L-vs-R trace
7. **HEX DUMP** — keygen data wall, band values as hex
8. **WATERFALL** — scrolling spectrogram
9. **MIRROR** — mirrored spectrum around the centre line
10. **PULSE** — ECG-style scrolling waveform with onset marks
11. **HORIZON** — spectrum as a skyline under a level moon
12. **TUNER** — dial whose needle follows the spectral centroid
13. **GATE** — screen split by the archetype's structure (torii, arch, seal frame)
14. **SCROLLER** — demoscene sine scroller over mini meters
15. **QUIET** — low-distraction view, activation capped at `AWAKE`

## Copy tone

English default, terse, instrument-like: `SIGNAL LOCKED`, `ENTITY C-02 ON STAGE`, `SUMMON TRACK`.
Controls keep plain labels in tooltips/aria ("Play", "Next track").
