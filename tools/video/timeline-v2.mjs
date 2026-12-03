// The edit decision list: one source of truth for the frame render (render.mjs), the music bed
// (bed.mjs) and edl.txt. Track times come from the beat grids in analysis (beatgrid.mjs):
// every cut sits on a bar line of the track that is playing.
export const FPS = 60;
export const ITEMS = { 1: 'mm3-possession-protocol.opus', 2: 'mm3-seance-frequency.opus', 3: 'mm3-lantern-jig.opus' };
export const TITLES = { 1: 'Possession Protocol [AI]', 2: 'Séance Frequency [AI]', 3: 'Lantern Jig [AI]' };
const GRID = { 1: { bar0: 0.614, bpm: 143.293 }, 2: { bar0: 0.21, bpm: 136.695 }, 3: { bar0: 1.122, bpm: 164.83 } };
export const BAR = (i) => 240 / GRID[i].bpm;
export const B = (i, k) => +(GRID[i].bar0 + k * BAR(i)).toFixed(4);   // track time of bar k
const DISCLOSE = 'Music: AI-generated with MiniMax Music 3';
const music = (i) => ({ kind: 'music', text: '♪ ' + TITLES[i], sub: DISCLOSE });

// Segment fields:
//   name, dur (video s) or track+from+to, face (default true), state (1 play, 2 paused, 0 stopped)
//   ops (run before the first frame), events [{t: track s, ops}], caps [{t0, t1, cap}] (segment s)
//   reticles [{t0, t1, x, y, label}] (segment s, face CSS px), overlay [{t0, t1}], card
//   audio: 'track' (the face's own audio), null (silence), or {i, from, to} (bed only)
//   cut: how the bed joins the previous piece: 'seek' (30 ms), 'edit' (half a beat), 'track' (one beat)
const ARCH = [
  ['C-01', 'WITCHING HOUR', 'Western Halloween · EMF ghost hunting'],
  ['C-02', 'CALAVERA', 'Día de los Muertos · joyful, never gory'],
  ['C-03', 'TALISMAN', 'Chinese folk ghost lore · invented stroke grammar'],
  ['C-04', 'HYAKKI', 'Japanese yokai night parade'],
];
const SCENES = [   // [scene index, code, name, line]
  [1, 'S-02', 'CANDLE CIRCLE', 'flames duck and flare on the downbeat'],
  [4, 'S-05', 'EMF SWEEP', 'one radar revolution per bar'],
  [7, 'S-08', 'SPECTRAL RECORD', 'the last six seconds, with beat ticks'],
  [5, 'S-06', 'GATE', 'left and right merge as the mix turns mono'],
  [8, 'S-09', 'CROSSING', 'each gate replays an earlier waveform'],
  [2, 'S-03', 'PROCESSION', 'a spirit enters on each beat'],
  [3, 'S-04', 'POLYGRAPH', 'sudden spectral change is stamped ANOMALY'],
  [6, 'S-07', 'EVP RECORDER', 'the tape marks the hits that come back'],
  [9, 'S-10', 'SHUTTER', 'left jaws follow L, right jaws follow R'],
];
const cap = (tag, text, sub, extra = {}) => ({ kind: extra.kind || 'cap', tag, text, sub, ...extra });
const keys = (...k) => ({ kind: 'key', keys: k.map(([key, label]) => ({ key, label })) });

export function build() {
  const S = [];
  // 1. cold open: title card over the opening four bars of Séance Frequency
  S.push({ name: 'TITLE', face: false, dur: B(2, 4), audio: { i: 2, from: 0, to: B(2, 4) },
    card: { lines: [
      { text: 'KIROWEEN 2026 // COSTUME CONTEST', px: 10, scale: 3, color: 'dim', y: 300, at: 0.4, type: 0.8 },
      { text: 'GRʷAVE', px: 40, scale: 5, disp: true, weight: '700', y: 360, at: 1.75 },
      { text: 'A HAUNTED TELEMETRY CONSOLE', px: 12, scale: 4, color: 'acc', weight: '700', y: 640, at: 3.5, type: 1.2, bar: true },
      { text: 'a real music player that wears a Halloween costume', px: 10, scale: 3, color: 'ink', y: 740, at: 5.3, type: 1.0 },
      { text: '♪ ' + TITLES[2] + ' · ' + DISCLOSE, px: 10, scale: 2, color: 'dim', y: 940, at: 0.4 },
    ] } });
  // 2. the face at rest: stopped, DORMANT. The bed lets Séance ring out under it.
  const idleDur = B(2, 6) - B(1, 0) - B(2, 4);   // Possession's bar 0 lands on Séance's bar 6
  S.push({ name: 'DORMANT', track: 1, state: 0, dur: idleDur, cut: 'none', ops: [{ op: 'load', i: 1 }, { op: 'state', s: 0 }],
    audio: { i: 2, from: B(2, 4), to: B(2, 6), fadeOut: BAR(2) * 1.5, ring: true },
    caps: [{ t0: 0.2, t1: idleDur, cap: cap('DORMANT', 'STOPPED. A COLD LAB INSTRUMENT.', 'one canvas, drawn by a C++ core compiled to WebAssembly') }] });
  // 3. press play: boot, then the costume rises on the build and the first drop
  // the drop plays out and the breakdown carries it straight into bar 24: no edit inside Possession
  S.push({ name: 'RISE', track: 1, from: 0, to: B(1, 24), ops: [{ op: 'state', s: 1 }], cut: 'track',
    caps: [
      { t0: 0, t1: 2.6, cap: keys(['SPACE', 'PLAY']) },
      { t0: 0, t1: 4, cap: music(1) },
      { t0: 2.6, t1: 7.6, cap: cap('AWAKE', 'SOMETHING NOTICED YOU.', 'the costume follows the music, not a timer') },
      { t0: 7.6, t1: B(1, 8) - 0.3, cap: cap('FACE', 'A PLAYER FIRST.', 'L/R wings · 43-band spectrum · overview · BPM and BAR · LU') },
      { t0: 15.27, t1: 18.2, cap: cap('MANIFEST', 'THE BAND COMES IN. COSTUME ON.') },
      { t0: 18.27, t1: B(1, 13), cap: cap('POSSESSED', 'THE DROP. A FEW SECONDS ONLY.', 'then it settles and cools down') },
      { t0: B(1, 16) + 0.05, t1: B(1, 24) - 0.3, cap: cap('COOLDOWN', 'THE BURST FADES. IT NEVER STAYS AT PEAK.', 'the breakdown pulls the costume back down') },
    ] });
  // 4. four archetypes, four bars each, on the downbeats (Possession bars 24..40)
  const archEvents = [], archCaps = [];
  for (let a = 0; a < 4; a++) {
    // C-04's bar line sits 70 ms after the measured attack (cutcheck.mjs): snap to the attack
    const t = B(1, 24 + 4 * a) - (a === 3 ? 0.07 : 0);
    archEvents.push({ t, ops: [{ op: 'arch', id: a }] });
    archCaps.push({ t0: t - B(1, 24) + 0.05, t1: t - B(1, 24) + 4 * BAR(1) - 0.3, cap: cap(ARCH[a][0], ARCH[a][1], ARCH[a][2]) });
    archCaps.push({ t0: t - B(1, 24), t1: t - B(1, 24) + 1.2, cap: keys([String(a + 1), 'ARCHETYPE']) });
  }
  S.push({ name: 'ARCHETYPES', track: 1, from: B(1, 24), to: B(1, 40), cut: 'none',
    events: archEvents, caps: archCaps, arch: true });
  // 5. contest mode: the turn timer runs, the next archetype takes over near a phrase boundary
  // the loud section ends at bar 56; fade out over the first quiet bar instead of cutting mid-phrase
  S.push({ name: 'CONTEST', track: 1, from: B(1, 40), to: B(1, 57), fadeOut: BAR(1), ops: [{ op: 'contest', on: true, period: 8 }], cut: 'none',
    caps: [{ t0: 0, t1: 1.2, cap: keys(['C', 'CONTEST']) },
      { t0: 0.05, t1: B(1, 56) - B(1, 40) - 0.3, cap: cap('CONTEST', 'CONTEST MODE: THEY TAKE TURNS.', 'switch near a phrase boundary · the state carries on') }] });
  // 6. scenes on Séance Frequency, two bars each (bars 16..34); enters on its quiet bar 15,
  //    fades out over the quiet bar 33
  const S0 = B(2, 15);
  const scEv = [], scCaps = [{ t0: 0, t1: 4, cap: music(2) }];
  SCENES.forEach(([id, code, name, line], k) => {
    const t = B(2, 16 + 2 * k), rel = t - S0;
    scEv.push({ t, ops: [{ op: 'scene', id }] });
    scCaps.push({ t0: rel + 0.05, t1: rel + 2 * BAR(2) - 0.25, cap: cap(code, name, line) });
  });
  const lastRel = B(2, 16 + 2 * (SCENES.length - 1)) - S0;
  scCaps.push({ t0: lastRel, t1: lastRel + 1.4, cap: keys(['S', 'NEXT SCENE']) });
  S.push({ name: 'SCENES', track: 2, from: S0, to: B(2, 34), fadeIn: 0.4, fadeOut: BAR(2), cut: 'track',
    ops: [{ op: 'load', i: 2 }, { op: 'contest', on: false }, { op: 'arch', id: 0 }, { op: 'show', on: false }, { op: 'preroll', to: B(2, 16) }],
    events: scEv, caps: scCaps });
  // 7. player features on Lantern Jig: track list, overview seek, pause, drop your own file, keys
  const L = (k) => B(3, k), LB = BAR(3);
  S.push({ name: 'TRACKLIST', track: 3, from: L(8), to: L(12), fadeIn: 0.3, cut: 'track',
    ops: [{ op: 'load', i: 3 }, { op: 'scene', id: 0 }, { op: 'arch', id: 1 }, { op: 'preroll', to: L(8) }],
    caps: [{ t0: 0, t1: 4, cap: music(3) },
      { t0: 0.05, t1: 4 * LB - 0.2, cap: cap('LIST', 'THE TRACK LIST IS ON THE CANVAS.', 'click a cell to play it · + ADD summons more music') }],
    reticles: [{ t0: 1.2, t1: 2.6, cell: 'track:3', label: 'CLICK: PLAY' }, { t0: 3.0, t1: 4 * LB - 0.6, cell: 'add:-1', label: '+ ADD' },
      { t0: 4 * LB - 0.4, t1: 99, seekTo: L(18), label: 'CLICK: SEEK' }] });
  S.push({ name: 'SEEK', track: 3, from: L(18), to: L(20), cut: 'seek',
    caps: [{ t0: 0, t1: 2 * LB, cap: cap('SEEK', 'CLICK THE OVERVIEW TO SEEK.', 'the whole track, drawn once, played part lit') }],
    reticles: [{ t0: 0, t1: 0.9, seekTo: L(18), label: 'CLICK: SEEK' }] });
  S.push({ name: 'PAUSE', track: 3, from: L(20), to: L(20), dur: LB, state: 2, ops: [{ op: 'state', s: 2 }], audio: null,
    caps: [{ t0: 0, t1: LB, cap: keys(['SPACE', 'PAUSE']) }] });
  S.push({ name: 'SUMMON', track: 3, from: L(20), to: L(24), ops: [{ op: 'state', s: 1 }], cut: 'seek',
    events: [{ t: L(22) + LB * 0.5, ops: [{ op: 'addfile', url: '/own/my-haunted-loop.wav', name: 'My Haunted Loop.wav' }] }],
    overlay: [{ t0: LB * 0.75, t1: 2.5 * LB }],
    caps: [{ t0: 0, t1: 0.7, cap: keys(['SPACE', 'PLAY']) },
      { t0: LB * 0.75, t1: 4 * LB - 0.2, cap: cap('DROP', 'DROP YOUR OWN FILE ANYWHERE.', 'decoded in your browser · nothing is uploaded') },
      { t0: 2.6 * LB, t1: 4 * LB, cap: keys(['←→', 'SEEK'], ['↑↓', 'VOLUME'], ['N P', 'TRACK'], ['M', 'MUTE'], ['L', 'PLAYLIST'], ['X', 'STOP']) }] });
  // 8. the end of Lantern Jig: natural end -> core reset (as the host's onEnded does) -> SIGNAL LOST
  //    Lantern Jig plays on from SUMMON to its own end: no jump, no cut
  const oLen = 51.3 - L(24);
  S.push({ name: 'OUTRO', track: 3, from: L(24), to: 51.3, cut: 'none',
    caps: [{ t0: 0.3, t1: oLen - 3.4, cap: cap('SCALE', 'EVERY TRACK GETS ITS OWN SCALE.', "thresholds come from the song's own loudness") },
      { t0: oLen - 3.0, t1: oLen, cap: cap('END', 'THE TRACK RUNS OUT...') }] });
  // 9. SIGNAL LOST, then the end card, both over the quiet outro of Possession Protocol (bar 91 to
  //    the end): the bed fades in under SIGNAL LOST, so there is no silent gap
  const lostDur = 2.8, endDur = 162.09 - B(1, 91) - lostDur;
  S.push({ name: 'SIGNAL LOST', track: 3, from: 51.3, to: 51.3, dur: lostDur, state: 0, ops: [{ op: 'reset' }, { op: 'state', s: 0 }],
    audio: { i: 1, from: B(1, 91), to: 162.09, fadeIn: 1.2, fadeOut: 2.5, ring: true },
    caps: [{ t0: 0.3, t1: lostDur, cap: cap('LOST', 'SIGNAL LOST.', 'it names the track that ended, then goes quiet') }] });
  S.push({ name: 'END CARD', face: false, dur: endDur, audio: null, cut: 'track',
    card: { lines: [
      { text: 'GRʷAVE Player', px: 30, scale: 4, disp: true, weight: '700', y: 230, at: 0.0 },
      { text: 'A HAUNTED TELEMETRY CONSOLE', px: 12, scale: 3, color: 'acc', weight: '700', y: 420, at: 0.4, type: 0.8, bar: true },
      { text: 'github.com/vihithr/grwave-player', px: 14, scale: 3, color: 'ink', weight: '700', y: 520, at: 1.0, type: 1.0 },
      { text: 'Built with Kiro', px: 12, scale: 3, color: 'ink', y: 610, at: 2.0, type: 0.6 },
      { text: DISCLOSE + ': Possession Protocol · Séance Frequency · Lantern Jig', px: 10, scale: 2, color: 'dim', y: 780, at: 2.6 },
      { text: "Some modules adapted from the author's earlier MIT player. See README Provenance.", px: 10, scale: 2, color: 'dim', y: 830, at: 2.6 },
      { text: 'Rendered frame by frame from the real WASM core. No screen recording.', px: 10, scale: 2, color: 'dim', y: 880, at: 2.6 },
    ] } });

  // frame-exact placement
  let F = 0, prev = null;
  for (const s of S) {
    if (s.cut === 'none' && prev && s.from !== undefined) s.from = prev.from + prev.n / FPS;   // continuous: no jump at all
    const dur = s.dur ?? s.to - s.from;
    prev = s;
    s.F0 = F; s.n = Math.round((F / FPS + dur) * FPS) - F; F += s.n;
    s.V0 = s.F0 / FPS; s.V1 = (s.F0 + s.n) / FPS;
    if (s.audio === undefined) s.audio = 'track';
  }
  return { S, frames: F };
}

// the music bed as pieces: {i, from, dur, at, fadeIn, fadeOut, tail}
export function pieces(S) {
  const P = [];
  for (const s of S) {
    if (!s.audio) continue;
    const a = s.audio === 'track' ? { i: s.track, from: s.from + 1 / FPS, to: s.from + 1 / FPS + s.n / FPS } : s.audio;
    // the face's frame j shows the core window ending at from + (j+1)/60: that sample plays at frame j's time
    const dur = a.ring ? a.to - a.from : s.n / FPS;
    P.push({ seg: s.name, i: a.i, from: a.from, dur, at: s.V0, fadeOut: a.fadeOut || s.fadeOut || 0, fadeIn: a.fadeIn ?? s.fadeIn, cut: s.cut || 'track' });
  }
  // the previous piece rings past each cut and fades: a seek 30 ms, an edit half a beat, a track change one beat
  for (let k = 1; k < P.length; k++) {
    const prev = P[k - 1], cur = P[k];
    const beat = 60 / ({ 1: 143.293, 2: 136.695, 3: 164.83 }[prev.i]);
    const tail = cur.cut === 'none' ? 0 : cur.cut === 'seek' ? 0.03 : cur.cut === 'edit' ? beat / 2 : beat;
    if (cur.cut === 'none' && cur.i === prev.i) cur.from = prev.from + prev.dur;   // the same audio, continued
    if (prev.at + prev.dur <= cur.at + 1e-6 && !prev.fadeOut) { prev.tail = tail; }
    cur.fadeIn = cur.cut === 'none' ? 0 : (cur.fadeIn ?? 0.012);
  }
  return P;
}
