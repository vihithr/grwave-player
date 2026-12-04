// Edit decision list of the demo cut (v4, rebuilt 2026-12-04 after the v3 file was lost).
// Pure data: render.mjs steps it frame by frame, bed.mjs builds the music from pieces(),
// plan-v3.mjs / cutcheck.mjs read it. Video at 60 fps; track times on the offline beat grids
// (beatgrid.mjs: Possession 143.293 BPM, Séance 136.695 BPM, Lantern 164.83 BPM).
export const FPS = 60;
export const ITEMS = [null, 'mm3-possession-protocol.opus', 'mm3-seance-frequency.opus', 'mm3-lantern-jig.opus', null, null, 'pd-chopin-funeral-march-xenopoulos.opus'];
export const TITLES = [null, 'Possession Protocol [AI]', 'Séance Frequency [AI]', 'Lantern Jig [AI]', null, null, 'Chopin — Marche funèbre (Xenopoulos, CC0)'];
// [first downbeat (s), BPM]
const GRID = { 1: [0.195 + 60 / 143.293, 143.293], 2: [0.21, 136.695], 3: [0.03 + 3 * 60 / 164.83, 164.83] };
/** Track time of bar k (may be fractional) of playlist item i. */
export const B = (i, k) => GRID[i][0] + k * 4 * 60 / GRID[i][1];

// scene ids (core order) and archetype ids
const SC = { TELEMETRY: 0, CANDLE: 1, PROCESSION: 2, POLYGRAPH: 3, EMF: 4, GATE: 5, EVP: 6, SPECTRAL: 7, CROSSING: 8, SHUTTER: 9 };
const AR = { C01: 0, C02: 1, C03: 2, C04: 3 };
const MUSIC = 'Music: AI-generated with MiniMax Music 3';

// caption helpers (times relative to the segment start, seconds)
const cap = (t0, t1, tag, text, sub) => ({ t0, t1, cap: { kind: 'cap', tag, text, sub } });
const keys = (t0, t1, ...k) => ({ t0, t1, cap: { kind: 'key', keys: k.map(([key, label]) => ({ key, label })) } });
const music = (t0, t1, i) => ({ t0, t1, cap: { kind: 'music', text: TITLES[i], sub: MUSIC } });

function segments() {
  const s = [];
  // 1. title card over Séance's intro (bed only); bar 4 of Séance lands on the cut to the face
  s.push({ name: 'TITLE', face: false, dur: B(2, 4),
    bed: { i: 2, from: 0, fadeIn: 0.3, tail: B(2, 6) - B(2, 4) },   // Séance bars 4-6 ring out under DORMANT
    card: { lines: [
      { text: 'KIROWEEN 2026 // COSTUME CONTEST', px: 10, scale: 2, color: 'dim', y: 300, at: 0.2, type: 0.6, spacing: 2 },
      { text: 'GRʷAVE', px: 48, scale: 3, disp: true, weight: '700', y: 350, at: 0.8, bar: true, spacing: 4 },
      { text: 'A HAUNTED TELEMETRY CONSOLE', px: 12, scale: 3, y: 600, at: 1.6, type: 0.8 },
      { text: 'a real music player that wears a Halloween costume', px: 10, scale: 2, color: 'dim', y: 690, at: 2.6 },
      { text: `${TITLES[2]} · ${MUSIC}`, px: 10, scale: 2, color: 'dim', y: 900, at: 3.2 },
    ] } });
  // 2. stopped: a cold lab instrument
  s.push({ name: 'DORMANT', cut: 'none', dur: B(1, 0) + 10.13 - B(2, 4) - B(1, 0),   // 2.90 s, Possession bar 0 lands on Séance bar 6
    ops: [{ op: 'load', i: 1 }, { op: 'show', on: false }, { op: 'contest', on: false }, { op: 'arch', id: AR.C01 }, { op: 'scene', id: SC.TELEMETRY }, { op: 'state', s: 0 }],
    caps: [cap(0.2, 2.9, 'DORMANT', 'STOPPED. A COLD LAB INSTRUMENT.')] });
  // 3. Possession Protocol 0-16: play, wake, first drop
  s.push({ name: 'RISE', track: 1, from: 0, to: B(1, 16), ops: [{ op: 'state', s: 1 }],
    events: [{ t: B(1, 8), ops: [{ op: 'scene', id: SC.GATE }] }, { t: B(1, 12), ops: [{ op: 'scene', id: SC.SPECTRAL }] }],
    caps: [keys(0, 2.4, ['SPACE', 'PLAY']), music(0, 6, 1),
      cap(2.4, 6.6, 'AWAKE', 'SOMETHING NOTICED YOU.'),
      cap(7.0, 11.8, 'FACE', 'A PLAYER FIRST.', 'track list · time · overview · spectrum · L/R wings'),
      cap(12.6, 17.6, 'MANIFEST', 'THE BAND COMES IN. COSTUME ON.', 'S-06 GATE · the first drop'),
      cap(20.9, 25.6, 'S-08', 'SPECTRAL RECORD', 'the last six seconds, read back')] });
  // 4. groove 16-33: scenes take turns on the bar
  const g0 = B(1, 16);
  s.push({ name: 'GROOVE', track: 1, cut: 'none', to: B(1, 33), atail: 30 / 143.293, ops: [{ op: 'scene', id: SC.EMF }],
    events: [{ t: B(1, 20), ops: [{ op: 'scene', id: SC.POLYGRAPH }] }, { t: B(1, 24), ops: [{ op: 'scene', id: SC.PROCESSION }] },
      { t: B(1, 28), ops: [{ op: 'scene', id: SC.CROSSING }] }],
    caps: [cap(0.2, 4.4, 'S-05', 'EMF SWEEP', 'one radar turn per bar · pings on hits'), keys(0.2, 4.4, ['S', 'NEXT SCENE']),
      cap(B(1, 20) - g0 + 0.2, B(1, 20) - g0 + 4.6, 'S-04', 'POLYGRAPH', 'four pens: low · mid · high · onset'),
      cap(B(1, 24) - g0 + 0.2, B(1, 24) - g0 + 4.6, 'S-03', 'PROCESSION', 'each hit releases a marcher'),
      cap(B(1, 28) - g0 + 0.2, B(1, 28) - g0 + 4.6, 'S-09', 'CROSSING', 'each gate replays the wave one gate earlier')] });
  // 5. edit bar 33 -> 67 (both drop-out bars: -18.7 / -18.5 dB, low 29 / 30 dB); breakdown and riser
  const k0 = B(1, 67);
  s.push({ name: 'BREAK', track: 1, from: k0, to: B(1, 74), afIn: 30 / 143.293, ops: [{ op: 'scene', id: SC.EVP }],
    events: [{ t: B(1, 71), ops: [{ op: 'scene', id: SC.SPECTRAL }] }],
    caps: [cap(0.2, 4.6, 'S-07', 'EVP RECORDER', 'the tape marks the bass going out and back'),
      cap(B(1, 71) - k0 + 0.2, B(1, 74) - k0 - 0.1, 'BUILD', 'THE RISER. THE BASS IS GONE.')] });
  // 6. main drop 74-89: POSSESSED holds the whole climax; the four archetypes take the stage in turn
  const d0 = B(1, 74);
  s.push({ name: 'ARCHETYPES', track: 1, cut: 'none', to: B(1, 89), afOut: B(1, 89) - B(1, 88),   // fade over bar 88, the first quieter bar
    ops: [{ op: 'arch', id: AR.C01 }, { op: 'scene', id: SC.GATE }],
    events: [{ t: B(1, 78), ops: [{ op: 'arch', id: AR.C02 }, { op: 'scene', id: SC.CANDLE }] },
      { t: B(1, 82), ops: [{ op: 'arch', id: AR.C03 }, { op: 'scene', id: SC.SHUTTER }] },
      { t: B(1, 86), ops: [{ op: 'arch', id: AR.C04 }, { op: 'scene', id: SC.PROCESSION }] }],
    caps: [cap(1.2, 6.4, 'POSSESSED', 'THE MAIN DROP. IT HOLDS THE WHOLE CLIMAX.', 'C-01 WITCHING HOUR · Western Halloween · occult · EMF'), keys(1.2, 6.4, ['1', 'ARCHETYPE']),
      cap(B(1, 78) - d0 + 0.1, B(1, 78) - d0 + 4.6, 'C-02', 'CALAVERA', 'Día de los Muertos · joyful, never gory'), keys(B(1, 78) - d0 + 0.1, B(1, 78) - d0 + 4.6, ['2', 'ARCHETYPE']),
      cap(B(1, 82) - d0 + 0.1, B(1, 82) - d0 + 4.6, 'C-03', 'TALISMAN', 'Chinese folk ghost lore · invented strokes, no real text'), keys(B(1, 82) - d0 + 0.1, B(1, 82) - d0 + 4.6, ['3', 'ARCHETYPE']),
      cap(B(1, 86) - d0 + 0.1, B(1, 86) - d0 + 4.2, 'C-04', 'HYAKKI', 'Japanese yokai night parade'), keys(B(1, 86) - d0 + 0.1, B(1, 86) - d0 + 4.2, ['4', 'ARCHETYPE'])] });
  // 7. Séance 23-32 (its possessed section, 42.8-56.8 s on the live core); Contest Mode on
  const e0 = B(2, 23);
  s.push({ name: 'SCENES', track: 2, from: e0, to: B(2, 32), afIn: 0.4, afOut: B(2, 32) - B(2, 31),
    ops: [{ op: 'load', i: 2 }, { op: 'show', on: false }, { op: 'arch', id: AR.C03 }, { op: 'contest', on: true, period: 6 }, { op: 'scene', id: SC.CROSSING }, { op: 'state', s: 1 }],
    events: [{ t: B(2, 26), ops: [{ op: 'scene', id: SC.SPECTRAL }] }, { t: B(2, 29), ops: [{ op: 'scene', id: SC.CANDLE }] }],
    caps: [music(0, 5, 2), cap(0.4, 5.2, 'CONTEST', 'CONTEST MODE: THEY TAKE TURNS.', 'archetypes rotate on the same chassis'), keys(0.4, 5.2, ['C', 'CONTEST'])] });
  // 8. Lantern Jig 8-17: the track list on the canvas, then the overview seek
  const l0 = B(3, 8);
  s.push({ name: 'TRACKLIST', track: 3, from: l0, to: B(3, 17), afIn: 0.25, atail: 30 / 164.83,   // half-beat crossfade into the seek
    ops: [{ op: 'load', i: 3 }, { op: 'contest', on: false }, { op: 'arch', id: AR.C02 }, { op: 'scene', id: SC.EVP }, { op: 'state', s: 1 }],
    events: [{ t: B(3, 13), ops: [{ op: 'scene', id: SC.GATE }] }],
    caps: [music(0, 5, 3), cap(0.4, 5.6, 'LIST', 'THE TRACK LIST IS ON THE CANVAS.', 'click a cell to play it · + ADD summons more music'),
      cap(B(3, 13) - l0 + 0.2, B(3, 17) - l0, 'SEEK', 'CLICK THE OVERVIEW TO SEEK.', 'phrase start to phrase start, 8 bars on')],
    reticles: [{ t0: 0.4, t1: 5.6, cell: 'track:3', label: 'CLICK: PLAY' }, { t0: B(3, 13) - l0 + 0.6, t1: B(3, 17) - l0, seekTo: B(3, 25), label: 'CLICK: SEEK' }] });
  // 9. seek bar 17 -> 25 (same repeating groove); drop your own file
  const m0 = B(3, 25);
  s.push({ name: 'SUMMON', track: 3, from: m0, to: B(3, 31), afIn: 30 / 164.83,
    events: [{ t: B(3, 27), ops: [{ op: 'scene', id: SC.PROCESSION }] }],
    overlay: [{ t0: B(3, 27) - m0 + 0.3, t1: B(3, 27) - m0 + 2.6 }],
    caps: [cap(B(3, 27) - m0 + 0.3, B(3, 27) - m0 + 3.0, 'DROP', 'DROP YOUR OWN FILE ANYWHERE.', 'it joins the playlist with its own scale'),
      keys(B(3, 27) - m0 + 3.1, B(3, 31) - m0, ['SPACE', 'PLAY/PAUSE'], ['←→', 'SEEK'], ['N P', 'TRACK'], ['L', 'PLAYLIST'], ['X', 'STOP'])] });
  // 10. last phrase, the track runs out on TELEMETRY
  s.push({ name: 'OUTRO', track: 3, cut: 'none', to: 51.30, ops: [{ op: 'scene', id: SC.TELEMETRY }],
    caps: [cap(0.2, 3.4, 'SCALE', 'EVERY TRACK GETS ITS OWN SCALE.', 'a song map finds its sections and its climax'),
      cap(3.5, 5.0, 'END', 'THE TRACK RUNS OUT...')] });
  // 11. natural end -> SIGNAL LOST; one Possession bed runs from here to the last frame:
  // its quiet intro (bars 0-7, before the beat enters at 14.0 s), then a crossfade into its
  // outro (bar 89 to the file end), aligned so the track ends on the last frame of the video.
  const TAIL = 2.8 + 16 + 6.27, P_END = 162.10, OUT0 = B(1, 89), XF = 1.3;
  const outAt = TAIL - (P_END - OUT0);   // offset of the outro from SIGNAL LOST
  s.push({ name: 'SIGNAL LOST', cut: 'none', dur: 2.8, ops: [{ op: 'reset' }, { op: 'state', s: 0 }],
    bed: { i: 1, from: 0, fadeIn: 1.0, len: outAt + XF, fadeOut: XF },
    caps: [cap(0.3, 2.8, 'LOST', 'SIGNAL LOST.')] });
  // 12. how it was built: the Kiro side of the project (real repo paths and counts), over Possession's outro
  const L0 = 160, K = (text, y, at, color = 'ink', px = 10, scale = 2) => ({ text, px, scale, color, y, at, type: 0.5, align: 'l', x: L0 });
  s.push({ name: 'KIRO', face: false, dur: 16,
    bed: { i: 1, from: OUT0, delay: outAt - 2.8, fadeIn: XF, toEnd: true },   // Possession's outro to the end
    card: { lines: [
      { text: 'HOW IT WAS BUILT // KIRO CREW', px: 12, scale: 3, color: 'acc', weight: '700', y: 120, at: 0.1, align: 'l', x: L0, bar: true },
      K('1 lead agent plans, writes contracts, accepts every delivery', 250, 0.8),
      K('40+ sub-agent runs · up to 4 in parallel · file ownership per stream', 300, 1.6),
      K('MODEL ROUTING   Opus: aesthetics + hard logic · Sonnet: engineering · Haiku: setup + lookups', 380, 2.6, 'acc'),
      K('.kiro/steering/  product · architecture · compliance · cpp-core · visual-design', 470, 4.0),
      K('.kiro/specs/     5 phases · requirements · design (= the contract) · tasks', 520, 5.2),
      K('.kiro/hooks/     core-boundary-check · guard-kiro-tracked  (same script as CI)', 570, 6.4),
      K('MEMORY          rules and licence decisions kept across context compaction', 650, 7.8, 'dim'),
      K('RECOVERY        failed sub-agents resumed, long contexts split into small tasks', 700, 8.8, 'dim'),
      K('CHECKS          independent QA agent · 134 native tests · frame-exact render', 750, 9.8, 'dim'),
      K('THE HUMAN       intent, constraints, taste, and ears', 850, 11.2, 'ink', 12, 2),
    ] } });
  s.push({ name: 'END CARD', face: false, dur: 6.27,
    card: { lines: [
      { text: 'GRʷAVE Player', px: 32, scale: 3, disp: true, weight: '700', y: 190, at: 0.1, bar: true, spacing: 2 },
      { text: 'A HAUNTED TELEMETRY CONSOLE', px: 12, scale: 2, y: 370, at: 0.4 },
      { text: 'github.com/vihithr/grwave-player', px: 12, scale: 3, color: 'acc', y: 450, at: 0.7 },
      { text: 'live: vihithr.github.io/grwave-player', px: 10, scale: 2, y: 540, at: 0.9 },
      { text: 'Built with Kiro · Kiroween 2026', px: 10, scale: 2, y: 610, at: 1.1 },
      { text: `${MUSIC}: Possession Protocol · Séance Frequency · Lantern Jig`, px: 10, scale: 2, color: 'dim', y: 700, at: 1.4 },
      { text: "Some modules adapted from the author's earlier MIT player. See README Provenance.", px: 10, scale: 2, color: 'dim', y: 750, at: 1.4 },
      { text: 'Rendered frame by frame from the real WASM core. No screen recording.', px: 10, scale: 2, color: 'dim', y: 800, at: 1.4 },
    ] } });
  return s;
}

/** {S, frames}: segments with name, F0, n, V0, V1 and (face segments with a track) from / to. */
export function build() {
  const S = segments();
  let F = 0, prev = null;
  for (const s of S) {
    if (s.track && s.cut === 'none' && prev && prev.track === s.track) s.from = prev.from + prev.n / FPS;   // continuous playback
    const d = s.dur ?? (s.to - s.from);
    s.n = Math.round(d * FPS);
    s.F0 = F; s.V0 = F / FPS; F += s.n; s.V1 = F / FPS;
    if (s.track) s.to = s.from + s.n / FPS;
    prev = s;
  }
  return { S, frames: F };
}

/** Audio pieces for bed.mjs: {i, from, dur, at, fadeIn, fadeOut, tail}; continuous runs merge. */
export function pieces(S) {
  const P = [];
  let last = null;
  for (const s of S) {
    if (s.bed) {
      const b = s.bed, dur = b.toEnd ? null : (b.len ?? s.n / FPS);
      P.push({ i: b.i, from: b.from, dur: dur ?? 0, toEnd: !!b.toEnd, at: s.V0 + (b.delay || 0), fadeIn: b.fadeIn, fadeOut: b.fadeOut, tail: b.tail });
      last = null;
    }
    if (!s.track) { if (!s.bed) last = null; continue; }
    if (s.cut === 'none' && last && last.i === s.track) {
      last.dur += s.n / FPS;
      if (s.afOut) last.fadeOut = s.afOut;
      if (s.atail) last.tail = s.atail;
    } else {
      // frame j shows the core window ending at from + (j+1)/60, so that sample plays at frame j's time
      last = { i: s.track, from: s.from + 1 / FPS, dur: s.n / FPS, at: s.V0, fadeIn: s.afIn, fadeOut: s.afOut, tail: s.atail };
      P.push(last);
    }
  }
  // a toEnd bed runs to the end of the video
  const end = S[S.length - 1].V1;
  for (const p of P) if (p.toEnd) p.dur = end - p.at;
  return P;
}
