// Print sections (label, score) and per-bar states from a songmap_cli JSON between t0 and t1 seconds.
// node tools/songmap-proto/states.mjs map.json [t0] [t1]
import { readFileSync } from 'node:fs';
const [f, a = '0', b = '1e9'] = process.argv.slice(2);
const j = JSON.parse(readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
const t0 = +a, t1 = +b, E = j.edges, N = ['DOR', 'AWK', 'MAN', 'POS'];
console.log(`thr ${j.thr}  share ${j.share}  bpm ${j.bpm}`);
j.secs.forEach(([s, e], k) => {
  if (E[e] < t0 || E[s] > t1) return;
  console.log(`sec ${k} bars ${s}-${e} ${E[s].toFixed(1)}-${E[e].toFixed(1)} s  ${j.labels[k]}  S ${(+j.S[k]).toFixed(3)}  states ${j.states.slice(s, e).map((x) => N[x][0]).join('')}`);
});
