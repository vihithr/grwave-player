// Offline beat grid: decode with ffmpeg, low-band onset envelope, fit tempo + phase by comb score.
// node beatgrid.mjs <file.opus> <bpmGuess> [beatsPerBar=4]  -> prints grid and per-bar RMS (dB)
import { spawnSync } from 'node:child_process';
const [file, guessS, bpbS] = process.argv.slice(2);
const guess = +guessS, bpb = +(bpbS || 4), SR = 22050;
const r = spawnSync('ffmpeg', ['-v', 'error', '-i', file, '-ac', '1', '-ar', String(SR), '-f', 'f32le', '-'], { maxBuffer: 1 << 30 });
const x = new Float32Array(r.stdout.buffer, r.stdout.byteOffset, r.stdout.length >> 2);
const dur = x.length / SR;
// one-pole low-pass ~120 Hz, energy per 5 ms hop, positive flux
const hop = Math.round(SR * 0.005), a = 1 - Math.exp(-2 * Math.PI * 120 / SR);
let lp = 0; const env = [];
for (let i = 0, acc = 0; i < x.length; i++) { lp += a * (x[i] - lp); acc += lp * lp; if ((i + 1) % hop === 0) { env.push(Math.sqrt(acc / hop)); acc = 0; } }
const flux = env.map((v, i) => Math.max(0, v - (env[i - 1] || 0)));
const at = (t) => { const k = Math.round(t / 0.005); return flux[k] || 0; };
let best = { s: -1 };
for (let bpm = guess * 0.985; bpm <= guess * 1.015; bpm += 0.01) {
  const p = 60 / bpm;
  for (let ph = 0; ph < p; ph += 0.005) {
    let s = 0; for (let t = ph; t < dur; t += p) s += at(t) + 0.5 * (at(t - 0.005) + at(t + 0.005));
    if (s > best.s) best = { s, bpm, ph };
  }
}
const p = 60 / best.bpm;
// downbeat phase: beat index mod bpb with the biggest flux sum
const sums = new Array(bpb).fill(0);
for (let k = 0, t = best.ph; t < dur; t += p, k++) sums[k % bpb] += at(t);
const db = sums.indexOf(Math.max(...sums));
const bar0 = best.ph + db * p;
console.log(JSON.stringify({ file: file.split(/[\\/]/).pop(), dur: +dur.toFixed(3), bpm: +best.bpm.toFixed(3), beat0: +best.ph.toFixed(3), bar0: +bar0.toFixed(3), barLen: +(p * bpb).toFixed(4), modSums: sums.map((v) => +v.toFixed(1)) }));
// per-bar RMS in dB, 8 bars a line
const line = [];
for (let b = 0, t = bar0 - Math.ceil(bar0 / (p * bpb)) * p * bpb; t < dur; t += p * bpb, b++) {
  const s0 = Math.max(0, Math.round(t * SR)), s1 = Math.min(x.length, Math.round((t + p * bpb) * SR));
  let e = 0; for (let i = s0; i < s1; i++) e += x[i] * x[i];
  line.push(`${t.toFixed(1)}:${(10 * Math.log10(e / Math.max(1, s1 - s0) + 1e-12)).toFixed(0)}`);
}
for (let i = 0; i < line.length; i += 8) console.log(line.slice(i, i + 8).join(' '));
