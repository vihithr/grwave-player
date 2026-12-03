// Second sync view: the track position (core window end) of each visual kick vs the nearest beat of
// the offline beat grid of that track (beatgrid.mjs). Offset in frames, + = visual after the beat.
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { HERE } from './cdp.mjs';
const GRID = { 1: [0.195, 143.293], 2: [0.21, 136.695], 3: [0.03, 164.83] };
const log = JSON.parse(readFileSync(path.join(HERE, 'frames-log.json'), 'utf8'));
const by = {};
let prev = 0;
for (const e of log) {
  if (!e.l) { prev = 0; continue; }
  const [t, , , , , hit, , idx] = e.l;
  if (hit > 0.5 && prev <= 0.5 && GRID[idx] && e.l[1] === 1) {
    const [b0, bpm] = GRID[idx], p = 60 / bpm, k = Math.round((t - b0) / p);
    (by[e.seg] ||= []).push((t - (b0 + k * p)) * 60);
  }
  prev = hit;
}
for (const [seg, v] of Object.entries(by)) {
  v.sort((a, b) => a - b);
  console.log(seg.padEnd(11), 'kicks', String(v.length).padStart(3), 'median', v[v.length >> 1].toFixed(2), 'p10', v[Math.floor(v.length * 0.1)].toFixed(2), 'p90', v[Math.floor(v.length * 0.9)].toFixed(2));
}
