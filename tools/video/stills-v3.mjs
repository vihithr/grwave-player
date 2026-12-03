// Composition check for plan v3 (single frames, current WASM): node stills-v3.mjs -> stills/v3-*.png
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { open, HERE } from './cdp.mjs';
import { B } from './timeline.mjs';
const out = path.join(HERE, 'stills'); mkdirSync(out, { recursive: true });
const { ev, close } = await open({ log: false });
const save = (name, url) => writeFileSync(path.join(out, name), Buffer.from(url.split(',')[1], 'base64'));
const run = async (name, specs) => { const r = await ev(`window.__R.frames(${JSON.stringify(specs)})`); save(name, r.out[r.out.length - 1]); console.log(name, JSON.stringify(r.log[r.log.length - 1])); };
const key = (...k) => ({ kind: 'key', keys: k.map(([key, label]) => ({ key, label })) });
// 1. C-02 on CANDLE CIRCLE, Possession bar 20.5, with the merged key cap
await run('v3-arch.png', [{ ops: [{ op: 'load', i: 1 }, { op: 'state', s: 1 }, { op: 'preroll', to: B(1, 20) }, { op: 'arch', id: 1 }, { op: 'scene', id: 1 }, { op: 'preroll', to: B(1, 20) + 0.6 }],
  caps: [{ kind: 'cap', tag: 'C-02', text: 'CALAVERA', sub: 'Día de los Muertos · joyful, never gory', a: 1 }, key(['2', 'ARCHETYPE'], ['S', 'S-02 CANDLE CIRCLE'])] }]);
// 2. main drop, Possession bar 75, GATE, contest on
await run('v3-drop.png', [{ ops: [{ op: 'preroll', to: B(1, 74) }, { op: 'contest', on: true, period: 8 }, { op: 'scene', id: 5 }, { op: 'preroll', to: B(1, 75) }],
  caps: [{ kind: 'cap', tag: 'POSSESSED', text: 'THE DROP. THE COSTUME TAKES OVER.', a: 1 }, key(['S', 'S-06 GATE'])] }]);
// 3. Lantern Jig bar 9.5 on EVP RECORDER with the track-list reticle
await ev('window.__R.load(3)');
const boxes = await ev('window.__R.hitBoxes()');
const b = boxes['track:3'];
await run('v3-list.png', [{ ops: [{ op: 'contest', on: false }, { op: 'arch', id: 1 }, { op: 'scene', id: 6 }, { op: 'state', s: 1 }, { op: 'preroll', to: B(3, 9.5) }],
  caps: [{ kind: 'cap', tag: 'LIST', text: 'THE TRACK LIST IS ON THE CANVAS.', sub: 'click a cell to play it · + ADD summons more music', a: 1 }],
  reticle: b ? { x: (b[0] + b[2]) / 2, y: (b[1] + b[3]) / 2, label: 'CLICK: PLAY', a: 1 } : undefined }]);
close(); process.exit(0);
