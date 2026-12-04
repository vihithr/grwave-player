// CROSSING motion strip: frames every 0.4 s on Possession Protocol (offline render host).
// node tools/review/crossing-strip.mjs [tag] [start_s] -> tools/review/after/cross-<tag>-<n>.png
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { open, HERE } from '../video/cdp.mjs';
const out = path.join(HERE, '..', 'review', 'after'); mkdirSync(out, { recursive: true });
const tag = process.argv[2] || 'now';
const t0 = Number(process.argv[3] || 60);
const { ev, close } = await open({ log: false });
const save = (name, url) => writeFileSync(path.join(out, name), Buffer.from(url.split(',')[1], 'base64'));
await ev(`window.__R.frames(${JSON.stringify([{ ops: [{ op: 'load', i: 1 }, { op: 'state', s: 1 }, { op: 'arch', id: 3 }, { op: 'scene', id: 8 }, { op: 'preroll', to: t0 }] }])})`);
for (let n = 1; n <= 4; n++) {
  const r = await ev(`window.__R.frames(${JSON.stringify([{ ops: [{ op: 'preroll', to: t0 + 0.4 * n }] }])})`);
  save(`cross-${tag}-${n}.png`, r.out[r.out.length - 1]);
  console.log(n, JSON.stringify(r.log[r.log.length - 1]).slice(0, 120));
}
close(); process.exit(0);
