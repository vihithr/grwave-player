// Compare the activation-state runs of two renders: node tools/video/compare-states.mjs [old.json] [new.json]
// Prints each run as "video time  state  length" for both, plus total seconds per state.
import { readFileSync, statSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const oldF = process.argv[2] || path.join(HERE, 'out', 'v4-before-1204', 'frames-log.json');
const newF = process.argv[3] || path.join(HERE, 'out', 'frames-log.json');
const NAMES = ['DORMANT', 'AWAKE', 'MANIFEST', 'POSSESSED'];
const fmt = (t) => `${Math.floor(t / 60)}:${(t % 60).toFixed(1).padStart(4, '0')}`;

function load(f) {
  const j = JSON.parse(readFileSync(f, 'utf8'));
  const frames = Array.isArray(j) ? j : j.frames || [];
  const fps = j.fps || 60;
  return { frames, fps };
}
function runs({ frames, fps }) {
  const out = [];
  const tot = [0, 0, 0, 0];
  frames.forEach((fr, i) => {
    // render.mjs log row: { f, seg, l: [track_t, R.state, activation state, archetype, scene, low_hit, ..., track idx] }
    const s = fr.l ? fr.l[2] : undefined;
    if (s === undefined) return;
    tot[s] += 1 / fps;
    const last = out[out.length - 1];
    if (last && last.s === s) last.n++;
    else out.push({ s, t: i / fps, n: 1 });
  });
  return { out: out.map((r) => ({ ...r, len: r.n / fps })), tot };
}
for (const [label, f] of [['OLD', oldF], ['NEW', newF]]) {
  const st = statSync(f);
  const d = load(f);
  const r = runs(d);
  console.log(`== ${label} ${f} (${d.frames.length} frames, ${st.mtime.toISOString()})`);
  for (const x of r.out) if (x.len >= 0.5) console.log(`  ${fmt(x.t)}  ${NAMES[x.s].padEnd(9)} ${x.len.toFixed(1)} s`);
  console.log('  total: ' + r.tot.map((v, i) => `${NAMES[i]} ${v.toFixed(1)} s`).join(', '));
}
