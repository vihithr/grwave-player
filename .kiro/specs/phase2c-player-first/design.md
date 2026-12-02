# Phase 2c — Player First

Status: **proposed, waiting for owner approval.** Replaces the direction of Phase 2b §"stage show".
Phase 2b code (stage, features, director, six scenes) is kept and re-mounted, not thrown away.

## Owner feedback (2026-12-02)

The detail and effects are good, but it does not feel like a music player. It is a show animation
wearing a player shell. Music features only drive the costume state and the spectrum. We must build
**a player that wears the costume**, where every moving part answers to a feature of the music:
where the beat lands, when the phrase lifts, how the sound dies away, which channel is playing.

## Principles

1. **The player face never leaves.** Track list, now playing, track number, play time, progress,
   spectrum with frequency axis, L/R meters and waveform are on screen in every scene and every state.
   The costume decorates the face; it never replaces it.
2. **Scenes live in a window.** The six Phase 2b scenes shrink to a central *stage window* on the face
   (the visual mode, switchable). They no longer take the whole canvas.
3. **You can see the music without reading numbers.** A listener with eyes open sees the downbeat land,
   the phrase lift, the tail decay and the left/right split in the same beat they hear it.
4. **Motion has rise and fall.** Every envelope is attack/release in milliseconds (attack 20–45 ms,
   release 180–750 ms), integrated with real `dt`. Large shape change on hits, held tension on sustained
   lows, a visible lag between centre and sides as sound dies away. Never "just brighter".
5. **Left is left, right is right.** Per-channel envelopes drive per-channel parts. When only one side
   plays, the other side stays still.
6. **Silence is still.** Paused freezes, stop clears, seek/track change drops all trails.

## The face (960×540 logical, one canvas)

```
┌ GRʷAVE  [C-01] WITCHING HOUR // WESTERN OCCULT              STATE ▮▮▯▯   ♩ 128 BPM  BAR 017.3 ┐
├──────────┬──────────────────────────────────────────────────────────────────┬──────────┤
│ L WING   │                     STAGE WINDOW (scene 1..6)                    │  R WING  │
│ channel  │                                                                  │ channel  │
│ envelope │                                                                  │ envelope │
│ + ticks  ├──────────────────────────────────────────────────────────────────┤ + ticks  │
│          │  SPECTRUM 43 · freq axis 30 Hz–16 kHz · peak hold + fall trail    │          │
├──────────┴──────────────────────────────────────────────────────────────────┴──────────┤
│ NOW PLAYING  TRK 03 / 04   Saint-Saëns — Danse macabre             PLAY TIME 01:24 / 03:00 │
│ ▁▂▃▅▇▅▃▂▁▂▃▅▆▇█▇▆▅▃▂▁▁▂▃▄▅▆▅▄▃▂  ← whole-track overview, played part lit, seek on click     │
├────────────────────────────────────────────────────────────────────────────────────────┤
│ 01 Moth Hymn …   02 Danse macabre ▶  03 Mountain King   04 Marche funèbre   + SUMMON        │  track list on canvas
└────────────────────────────────────────────────────────────────────────────────────────┘
          slim DOM control rail below (transport, volume, costume, scene) — unchanged
```

- **Track list on the canvas**, numbered cells (`TRK 01`…), current cell pulses on the beat, click to play.
  Long lists page. DOM list drawer stays for accessibility and file import.
- **Track overview**: the host decodes the whole file anyway; it passes a 512-point min/max envelope
  per channel to the core once per track (`grwave_set_overview`). Played part lit, playhead, click to seek.
- **Musical HUD**: BPM estimate, beat dot, bar.beat counter, phrase counter (every 8 or 16 bars),
  loudness (short-term, LU), stereo correlation. These are measured, honest numbers.

## New music features (core/src/analysis/features.*, add at end)

| Feature | How | Drives |
|---------|-----|--------|
| `low_hit` | low-band rise over its own 180 ms baseline, attack 22 ms / release 240 ms | stage window deformation, track cell pulse, wing kick |
| `low_hold` | low energy, attack 45 ms / release 750 ms | held tension (radius, width) |
| `env_l`, `env_r` | per-channel fast envelope, 30 ms / 300 ms | left / right wings independently |
| `bpm`, `beat_phase`, `bar`, `beat_in_bar` | onset autocorrelation over ~6 s, phase-locked; confidence gate | beat dot, bar counter, beat-locked motion |
| `phrase_lift` | 4–8 s loudness slope, smoothed | stage window opens, costume reveal ramps |
| `tail` | time since last hit, normalised | decay order: centre settles first, wings after |
| `lufs_short` | 3 s K-weighted-ish loudness (approximation, labelled `LU`) | HUD readout |

All unit-tested with synthetic signals (click train at known BPM → bpm ± 1, phase lock within 2 bars;
left-only signal → `env_r` stays at floor; silence → all decay to floor in expected time).

## The wings (L and R, the strongest "player" element)

Each wing is one channel's envelope drawn as a vertical instrument along the full face height, with
fixed outer ticks so its width reads against a scale. The archetype gives its form:
C-01 rib cage that opens, C-02 papel picado strip that flutters, C-03 talisman strip that swings,
C-04 shide rope that sways. Width = `env_*` (data never lies); hit = a short kick wave travelling down;
peak leaves a tick mark that fades. Left and right move independently.

## The stage window

Hosts one of the six scenes, re-fitted to the window. Each scene must additionally answer the beat:
- TELEMETRY: bars kick on `low_hit`, scope gain follows `low_hold`.
- CANDLE CIRCLE: all flames duck then flare on the downbeat; ring radius = `low_hold`.
- PROCESSION: marchers step on the beat grid (`beat_phase`), new marcher on each bar.
- POLYGRAPH: paper speed locked to BPM, bar lines ruled on the paper.
- EMF SWEEP: one sweep revolution per bar, contacts ping on hits.
- GATE: gate breathes with `low_hold`, light burst on `low_hit`.

Costume states still work, but now ramp mostly with `phrase_lift` and the costume shows on the face
(rails, corners, wings, cap glyphs, track cell markers), not only inside the window.

## Acceptance

- Every screenshot in every state shows: track list, now playing, track number, play time, overview, spectrum, L/R wings.
- Same-clip A/B video (8–12 s, with audio) for: quiet passage, isolated hit, sustained loud, L/R alternating.
  In each, the hit is visible in the same frame it is heard; L-only passage moves only the left wing.
- BPM within ±1 on the synthesized demo (88 BPM) and on a 128 BPM click test; bar counter does not drift over 60 s.
- Click on a track cell plays it; click on the overview seeks.
- Pause freezes, stop clears, seek drops trails (tests).
- 60 fps at 1920×1080; core ≤ 2 ms, paint ≤ 6 ms.

## Work split (after approval)

| Stream | Model | Owns |
|--------|-------|------|
| P-A face + layout + track list + overview | Opus 5.5 (visual) | `core/src/layouts/face.*`, `stage.*`, overview ABI, painter |
| P-B music features (BPM, envelopes, phrase) | Sonnet 5.5 (DSP engineering) | `core/src/analysis/features.*`, tests |
| P-C wings + beat response in six scenes | Opus 5.5 (visual) | `core/src/costumes/forms_wing.*`, `core/src/scenes/*.cpp` |
| P-D host: overview envelope, canvas click hit-test, rail tidy | Sonnet 5.5 | `web/src/**` |

Order: P-B features header first (lead writes the contract), then all four in parallel.

## Revision 1 — after the prior-project source study (`prior-study.md`)

**Pause rule (resolves the conflict with `product.md`):** on pause, levels, bands and envelopes
decay to rest (tau ≈ 0.16 s), while scene clocks, trails and histories freeze. Stop and track change
clear everything. A seek of more than 0.1 s back or 1 s forward is detected by the core from
`position_s` and clears envelopes and histories but keeps animation clocks.

**Motion rule:** answers to music are geometric and discrete (baseline 1 → 3 px on `low_hit`,
ticks light on `high_spark`, radius `base + a·low_hold + b·low_hit`), never only glow. Scene motion
runs on elastic clocks (`clock += dt·(base + a·hold + b·hit)`), frozen when not playing.

**Reuse (owner-approved, disclosed in README Provenance):** port and adapt the prior envelope bus,
per-channel meter envelopes, peak hold / clip latch, XY auto-gain, stable lock, elastic clock,
history rings, telemetry side bay, 7-segment and correlation parts, wing algorithms, and the
DECK / SONO / TRACK / SINK / DIVE / RING / SHUTTER / LOOM / RELAY painters. Drop its analyzer,
everything from the recreated game screen, its draw buffer, palettes, atlases and fonts, and
POLY / WARP / MOIRE / RASTER / TORUS.

**The stage-window scenes (Revision 2, final wave).** Wave 3 ported fifteen. The owner then
ruled "heuristic, not clone": the five weakest by the QA ranking (HEX DUMP from TRACK, DESCENT
from SINK, LISSAJOUS from the RING centre XY, WEAVE from LOOM, CONTACTS from RELAY) were cut
because they restated the face or copied a prior composition one-to-one. The ten that stay were
renumbered and each was redesigned to answer a measure the face does not show:

| Code | Scene | Origin | Answers (not on the face) |
|------|-------|--------|---------------------------|
| S-01 | TELEMETRY | GRʷAVE + CROSS | X/Y phase, dual scope, punch (crest) gauge, correlation history |
| S-02 | CANDLE CIRCLE | GRʷAVE + RING radial / progress arc | downbeat duck/flare, long-term level (wax), pan (smoke) |
| S-03 | PROCESSION | GRʷAVE | onsets as marchers, count kept across scene switches |
| S-04 | POLYGRAPH | GRʷAVE | low/mid/high/onset pen traces over time, anomaly stamps |
| S-05 | EMF SWEEP | GRʷAVE | bar clock (one revolution per bar), contacts on hits, ping log by bar.beat |
| S-06 | GATE | GRʷAVE | L and R streams merging with correlation, tail decay |
| S-07 | EVP RECORDER | DECK (reels), redesigned | take count, EVP marks, tape tension |
| S-08 | SPECTRAL RECORD | SONO (−2/−4/−6 s marks), redesigned | six seconds of spectrum history with beat ticks |
| S-09 | CROSSING | DIVE, redesigned | waveform echoes one gate-period back |
| S-10 | SHUTTER | SHUTTER, redesigned | per-channel envelopes, stereo width, regional change |

QUIET becomes an activation cap flag, not a scene.

**Order:** (1) features + resets, (2) the face, (3) clock and history helpers + EVP RECORDER and
SPECTRAL RECORD, (4) beat answers in the six Phase 2b scenes, (5) the other inherited scenes
(final wave: two kept, CROSSING and SHUTTER; five cut, see the table above).
