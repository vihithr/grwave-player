// Zoom on single kicks: low-band energy (1 ms bins, 4 ms printed) around the track position where
// the core raised low_hit. Shows whether the attack is inside the core's window at that frame.
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { HERE } from './cdp.mjs';
import { ITEMS } from './timeline.mjs';
const seg = process.argv[2] || 'ARCHETYPES', SR = 44100;
const log = JSON.parse(readFileSync(path.join(HERE, 'frames-log.json'), 'utf8')).filter((e) => e.seg === seg && e.l);
const idx = log[0].l[7];
const r = spawnSync('ffmpeg', ['-v', 'error', '-i', path.join(HERE, 'site', 'web', 'audio', ITEMS[idx]), '-ac', '1', '-ar', String(SR), '-f', 'f32le', '-'], { maxBuffer: 1 << 30 });
const x = new Float32Array(r.stdout.buffer, r.stdout.byteOffset, r.stdout.length >> 2);
const a = 1 - Math.exp(-2 * Math.PI * 150 / SR);
const lpE = (t0, t1) => { let lp = 0, e = 0, n = 0; for (let i = Math.round((t0 - 0.03) * SR); i < Math.round(t1 * SR); i++) { lp += a * (x[i] - lp); if (i >= t0 * SR) { e += lp * lp; n++; } } return Math.sqrt(e / n); };
let prev = 0, shown = 0;
for (const e of log) {
  const [t, , , , , hit] = e.l;
  if (hit > 0.5 && prev <= 0.5 && shown < 4 && e.f % 3 === 0) {
    shown++;
    const row = [];
    for (let d = -48; d <= 40; d += 4) row.push((d === 0 ? '|' : '') + Math.round(1000 * lpE(t + d / 1000, t + (d + 4) / 1000)));
    console.log(`t=${t.toFixed(3)} energy x1000 from -48 ms to +44 ms ('|' = window end):`, row.join(' '));
  }
  prev = hit;
}
