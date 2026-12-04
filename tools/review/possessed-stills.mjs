// Possessed stills of chosen scenes (offline render host, same WASM as tools/video/site/web/wasm).
// node tools/review/possessed-stills.mjs [tag] [scene ids...] -> tools/review/after/poss-<tag>-S<id>-C<arch>.png
// Possession Protocol is POSSESSED from ~2:05 to ~2:32; frames are taken at 2:14 and 2:20.
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { open, HERE } from '../video/cdp.mjs';
const out = path.join(HERE, '..', 'review', 'after'); mkdirSync(out, { recursive: true });
const tag = process.argv[2] || 'now';
const scenes = process.argv.slice(3).map(Number);
const ids = scenes.length ? scenes : [2, 3, 4, 6, 8];
const { ev, close } = await open({ log: false });
const save = (name, url) => writeFileSync(path.join(out, name), Buffer.from(url.split(',')[1], 'base64'));
await ev(`window.__R.frames(${JSON.stringify([{ ops: [{ op: 'load', i: 1 }, { op: 'state', s: 1 }, { op: 'preroll', to: 128 }] }])})`);
let t = 128;
for (const id of ids) {
  for (const arch of [0, 2]) {
    t += 1.6;
    const r = await ev(`window.__R.frames(${JSON.stringify([{ ops: [{ op: 'arch', id: arch }, { op: 'scene', id }, { op: 'preroll', to: t }] }])})`);
    const name = `poss-${tag}-S${String(id + 1).padStart(2, '0')}-C0${arch + 1}.png`;
    save(name, r.out[r.out.length - 1]);
    console.log(name, t.toFixed(1), JSON.stringify(r.log[r.log.length - 1]).slice(0, 160));
  }
}
close(); process.exit(0);
