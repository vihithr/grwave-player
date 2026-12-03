// Print state runs, tempo and a beat grid summary for analysis/<i>.json
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { HERE } from './cdp.mjs';
const i = process.argv[2] || '1';
const a = JSON.parse(readFileSync(path.join(HERE, 'analysis', `${i}.json`), 'utf8'));
const runs = [];
for (const r of a.rows) { if (!runs.length || runs[runs.length - 1][1] !== r[1]) runs.push([r[0], r[1]]); }
console.log('state runs (t,state):', runs.map((x) => `${x[0]}:${x[1]}`).join(' '));
// energy every 4 s (levels[0]) and bpm
const e = [];
for (const r of a.rows) if (Math.abs(r[0] / 4 - Math.round(r[0] / 4)) < 0.13) e.push(`${Math.round(r[0])}:${r[8]}/${r[5]}`);
console.log('t:lvl/bpm', e.join(' '));
// beat intervals: median
const d = a.beats.slice(1).map((b, k) => b - a.beats[k]).sort((x, y) => x - y);
console.log('beats', a.beats.length, 'median ibi', d[d.length >> 1]?.toFixed(4), 'first beats', a.beats.slice(0, 6).join(' '));
console.log('first hits', a.hits.slice(0, 12).join(' '));
