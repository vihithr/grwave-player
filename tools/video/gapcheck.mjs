// node gapcheck.mjs <wav> <t0> <t1> [ffmpeg -af filter, e.g. highpass=f=4000]: RMS dBFS in 50 ms steps over [t0, t1]
import { spawnSync } from 'node:child_process';
const [f, t0, t1, af] = [process.argv[2], +process.argv[3], +process.argv[4], process.argv[5]];
const SR = 48000;
const r = spawnSync('ffmpeg', ['-v', 'error', '-ss', String(t0), '-t', String(t1 - t0), '-i', f, ...(af ? ['-af', af] : []), '-ac', '1', '-ar', String(SR), '-f', 'f32le', '-'], { maxBuffer: 1 << 28 });
const x = new Float32Array(r.stdout.buffer, r.stdout.byteOffset, r.stdout.length >> 2);
const n = SR * 0.05;
const out = [];
for (let s = 0; s + n <= x.length; s += n) { let e = 0; for (let k = 0; k < n; k++) e += x[s + k] ** 2; out.push((t0 + s / SR).toFixed(2) + ':' + (10 * Math.log10(e / n + 1e-12)).toFixed(0)); }
console.log(out.join(' '));
