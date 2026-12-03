// Writes plan-v3.txt: every scene/archetype shot of the v3 cut with its track time and musical reason.
// Video times come from timeline.mjs (build()), so the table stays in sync with the EDL.
import { writeFileSync } from 'node:fs';
import { build, B, TITLES, FPS } from './timeline.mjs';
const { S, frames } = build();
const seg = Object.fromEntries(S.map((s) => [s.name, s]));
const fmt = (s) => `${Math.floor(s / 60)}:${(s % 60).toFixed(2).padStart(5, '0')}`;
const v = (name, t) => seg[name].V0 + (t - seg[name].from);   // video time of track time t inside a segment
// [segment, track, bar from, bar to, scene, archetype, reason]
const R = [
  ['RISE', 1, 0, 8, 'S-01 TELEMETRY', 'C-01', 'intro bars 0-7 (energy -0.4..-1.1 z, no bass line): calm, so one long shot; the costume wakes DORMANT>AWAKE'],
  ['RISE', 1, 8, 12, 'S-06 GATE', 'C-01', 'bar 8 = first drop (novelty 2.92, the highest in the first minute; low band +5 dB): climax scene, MANIFEST>POSSESSED'],
  ['RISE', 1, 12, 16, 'S-08 SPECTRAL RECORD', 'C-01', 'bar 12 novelty 1.55: the drop dips (12-13) and rebuilds (14-15, kicks 7-8/bar): a build scene'],
  ['ARCHETYPES', 1, 16, 20, 'S-05 EMF SWEEP', 'C-01 WITCHING HOUR', 'groove 16-23 starts (steady, novelty <0.7): EMF fits the Western ghost-hunt archetype; one radar turn per bar'],
  ['ARCHETYPES', 1, 20, 24, 'S-02 CANDLE CIRCLE', 'C-02 CALAVERA', '4-bar step in the same groove; ofrenda candles for Día de los Muertos'],
  ['ARCHETYPES', 1, 24, 28, 'S-04 POLYGRAPH', 'C-03 TALISMAN', 'bar 24 = loud section starts (novelty 1.13, +2.6 dB): POLYGRAPH stamps the change; pen strokes match the stroke grammar'],
  ['ARCHETYPES', 1, 28, 33, 'S-03 PROCESSION', 'C-04 HYAKKI', 'loud steady drive 28-32 (energy 0.5-0.7 z): night parade on a march; ends on the bar-33 drop-out'],
  ['CONTEST', 1, 67, 71, 'S-04 POLYGRAPH', 'contest', 'EDIT bar 33 -> 67: both are drop-out bars (-18.7 vs -18.5 dB, low 29 vs 30 dB). Breakdown 67-70: ANOMALY stamps the bass going out and back'],
  ['CONTEST', 1, 71, 74, 'S-08 SPECTRAL RECORD', 'contest', 'bar 71 novelty 2.27: the riser, bass gone (low band ~0 dB at 72-73): build scene'],
  ['CONTEST', 1, 74, 78, 'S-06 GATE', 'contest', 'bar 74 = MAIN DROP (novelty 4.60, the track maximum; bars 74-87 are the loudest of the song, -10.5..-11.8 dB)'],
  ['CONTEST', 1, 78, 82, 'S-02 CANDLE CIRCLE', 'contest', 'climax continues, 4-bar cuts while energy stays at peak (0.8-0.9 z)'],
  ['CONTEST', 1, 82, 89, 'S-07 EVP RECORDER', 'contest', 'last climax phrase 82-87; fade over bar 88, the first quieter bar (-14.3 dB). Climax 74-88 is shown in full'],
  ['SCENES', 2, 23, 28, 'S-10 SHUTTER', 'C-03 TALISMAN', 'Séance enters on its dip bar 23 (-14.4 dB, fade-in 0.4 s) and hits the loud section at 24 (novelty 1.35)'],
  ['SCENES', 2, 28, 32, 'S-09 CROSSING', 'C-03', 'steady middle of the loud section (novelty <0.5)'],
  ['SCENES', 2, 32, 36, 'S-08 SPECTRAL RECORD', 'C-03', 'bars 31-35 descend into the breakdown (novelty 3.2-5.5, low band 44 -> 19 dB): the build to the drop'],
  ['SCENES', 2, 36, 40.5, 'S-02 CANDLE CIRCLE', 'C-03', 'bar 36 = Séance drop (novelty 6.45, the track maximum); ends on the song\'s own final hit, beat 3 of bar 40 (71.3 s), where its audio stops'],
  ['TRACKLIST', 3, 8, 13, 'S-07 EVP RECORDER', 'C-02 CALAVERA', 'Lantern comes in on its lead-in bar 8, hits the band entry at bar 9 (novelty 4.22): track list + ADD demo'],
  ['TRACKLIST', 3, 13, 17, 'S-06 GATE', 'C-02', 'half-phrase of the loud 9-16 section (8-bar phrases start at 1, 9, 17, 25); SEEK caption, reticle aims at bar 25'],
  ['SUMMON', 3, 25, 27, 'S-06 GATE', 'C-02', 'SEEK bar 17 -> 25: phrase start to phrase start, 8 bars later in the same repeating groove (novelty 1.56 / 0.75); half-beat crossfade, real core seek; scene kept so only the overview jumps'],
  ['SUMMON', 3, 27, 31, 'S-03 PROCESSION', 'C-02', 'steady jig groove (novelty <1.3): drop-your-file overlay, then SCALE + keys row (SPACE PLAY/PAUSE shown as a key, no pause)'],
  ['OUTRO', 3, 31, 35, 'S-01 TELEMETRY', 'C-02', 'bar 31 last phrase, 32 the ending (novelty 3.11); the track runs out naturally -> SIGNAL LOST on TELEMETRY'],
];
const L = ['# GRwAVE demo cut v3: plan (video time from timeline.mjs; track bars on the beat grids in beatgrid.mjs)',
  '# Analysis: structure.mjs -> analysis/struct<i>.txt (per bar: RMS, <150 Hz, >4 kHz, spectral flux, kick onsets, novelty = z-scored 2-bar-before/after distance, energy z).',
  '# video in  out     | scene                | archetype          | track (bars, track s)                     | why here',
  `0:00.00  ${fmt(seg.DORMANT.V0)}  | title card           | -                  | ${TITLES[2]} bars 0-4 (bed)          | 4-bar intro of Séance`,
  `${fmt(seg.DORMANT.V0)}  ${fmt(seg.RISE.V0)}  | S-01 TELEMETRY       | C-01               | stopped, Séance bars 4-6 ring out       | DORMANT; Possession bar 0 lands on Séance bar 6`];
for (const [sg, i, k0, k1, sc, ar, why] of R) {
  const t0 = B(i, k0), t1 = Math.min(B(i, k1), seg[sg].to), a = v(sg, t0), b = v(sg, t1);
  L.push(`${fmt(a)}  ${fmt(b)}  | ${sc.padEnd(20)} | ${ar.padEnd(18)} | ${(TITLES[i] + ` bars ${k0}-${k1} (${t0.toFixed(2)}-${t1.toFixed(2)})`).padEnd(41)} | ${why}`);
}
L.push(`${fmt(seg['SIGNAL LOST'].V0)}  ${fmt(seg['END CARD'].V0)}  | S-01 TELEMETRY       | C-02               | stopped; bed ${TITLES[1]} bar 91-end   | SIGNAL LOST; bed fades in on Possession's quiet outro`);
L.push(`${fmt(seg['END CARD'].V0)}  ${fmt(frames / FPS)}  | end card             | -                  | bed continues to 162.09 s, fade 2.5 s   | disclosures, repo, Built with Kiro`);
// scene screen time
const tot = {};
for (const [sg, i, k0, k1, sc] of R) tot[sc] = (tot[sc] || 0) + (Math.min(B(i, k1), seg[sg].to) - B(i, k0));
tot['S-01 TELEMETRY'] += seg.DORMANT.V1 - seg.DORMANT.V0 + seg['SIGNAL LOST'].V1 - seg['SIGNAL LOST'].V0;
L.push('', '# screen time per scene (s): ' + Object.entries(tot).sort((x, y) => y[1] - x[1]).map(([k, s]) => `${k} ${s.toFixed(1)}`).join(' · '));
L.push(`# total ${fmt(frames / FPS)} (${(frames / FPS).toFixed(2)} s). Audio joins: 1 in-song edit (Possession 33->67), 1 seek (Lantern 17->25), track changes at Possession bar 88 fade and Séance's own final hit. No pause, no silence (silencedetect -45 dB / 0.1 s finds only the end-card fade-out).`);
writeFileSync(new URL('./plan-v3.txt', import.meta.url), L.join('\n') + '\n');
console.log(L.join('\n'));
