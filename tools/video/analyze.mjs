// Analysis pass: run the core over each bundled AI track from a reset; write analysis/<i>.json
// node analyze.mjs [itemIndex...]   (default 1 2 3 = the MiniMax Music 3 tracks)
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { open, HERE } from './cdp.mjs';

const idx = process.argv.slice(2).map(Number);
const items = idx.length ? idx : [1, 2, 3];
const out = path.join(HERE, 'analysis');
mkdirSync(out, { recursive: true });
const { ev, close, info } = await open();
console.log('ready', JSON.stringify(info));
for (const i of items) {
  console.log('load', JSON.stringify(await ev(`window.__R.load(${i})`)));
  const a = await ev('window.__R.analyze(0, 1e9, 15)');
  writeFileSync(path.join(out, `${i}.json`), JSON.stringify(a));
  const st = a.rows.map((r) => r[1]);
  const firsts = [0, 1, 2, 3].map((s) => { const r = a.rows.find((x) => x[1] === s); return r ? r[0] : null; });
  console.log(`item ${i}: rows ${a.rows.length} beats ${a.beats.length} hits ${a.hits.length} first state times ${JSON.stringify(firsts)} lastBpm ${a.rows[a.rows.length - 1][5]}`);
}
close();
process.exit(0);
