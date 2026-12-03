// Probe: scene list, hit boxes, track-end (SIGNAL LOST) behaviour, contest switch timing.
import { open } from './cdp.mjs';
const { ev, close } = await open({ log: false });
console.log('scenes', JSON.stringify(await ev('window.__R.scenes()')));
await ev('window.__R.load(3)');
// play the last 4 s of Lantern Jig, then keep stepping past the end in each candidate host state
const endTest = await ev(`(() => { const R = window.__R, c = R.g.core, out = [];
  c.reset(); R.t = 0; R.state = 1; while (R.t < R.dur - 4) R.step();
  const snap = (tag) => { const s = c.showState(); out.push(tag + ' t' + R.t.toFixed(2) + ' ph' + (s[5] | 0) + ' pt' + s[6].toFixed(2) + ' st' + (c.activation()[0] | 0)); };
  while (R.t < R.dur) R.step(); snap('atEnd');
  for (let i = 0; i < 60; i++) R.step(); snap('play+1s');
  R.state = 0; for (let i = 0; i < 60; i++) R.step(); snap('stopped+1s');
  for (let i = 0; i < 120; i++) R.step(); snap('stopped+3s');
  return out; })()`);
console.log('end', JSON.stringify(endTest));
console.log('hit', JSON.stringify(await ev('window.__R.hitBoxes()')));
// contest: Possession from bar 40 (67.61 s) with a short period; when does the archetype switch?
await ev('window.__R.load(1)');
const ct = await ev(`(() => { const R = window.__R, c = R.g.core, out = [];
  c.reset(); c.setArchetype(3); R.t = 0; R.state = 1; while (R.t < 67.61) R.step();
  c.setContest(true, 8); let last = c.stage()[0];
  while (R.t < 95) { R.step(); const s = c.stage(); if ((s[0] | 0) !== last) { out.push('t' + R.t.toFixed(2) + ' arch' + (s[0] | 0) + ' tr' + s[2].toFixed(2)); last = s[0] | 0; } }
  return out; })()`);
console.log('contest', JSON.stringify(ct));
close(); process.exit(0);
