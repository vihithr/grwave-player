// For every cut / event time in the EDL, the offset of the nearest strong low-band attack in the
// track audio (+-150 ms). Small offsets = the cut sits on the downbeat.
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import { HERE } from './cdp.mjs';
import { build, ITEMS } from './timeline.mjs';
const SR = 22050, cache = {};
const env = (i) => {
  if (cache[i]) return cache[i];
  const r = spawnSync('ffmpeg', ['-v', 'error', '-i', path.join(HERE, 'site', 'web', 'audio', ITEMS[i]), '-ac', '1', '-ar', String(SR), '-f', 'f32le', '-'], { maxBuffer: 1 << 30 });
  const x = new Float32Array(r.stdout.buffer, r.stdout.byteOffset, r.stdout.length >> 2);
  const a = 1 - Math.exp(-2 * Math.PI * 150 / SR), hop = Math.round(SR * 0.002), e = [];
  let lp = 0; for (let k = 0, acc = 0; k < x.length; k++) { lp += a * (x[k] - lp); acc += lp * lp; if ((k + 1) % hop === 0) { e.push(Math.sqrt(acc / hop)); acc = 0; } }
  // attack strength: energy over the next 30 ms minus the previous 30 ms
  const s = e.map((_, k) => { let p = 0, q = 0; for (let d = 1; d <= 15; d++) { p += e[k + d] || 0; q += e[k - d] || 0; } return (p - q) / 15; });
  return (cache[i] = s);
};
const near = (i, t) => { const s = env(i), k0 = Math.round(t / 0.002); let b = -1e9, bk = k0; for (let k = k0 - 75; k <= k0 + 75; k++) if (s[k] > b) { b = s[k]; bk = k; } return +((bk * 0.002 - t) * 1000).toFixed(0); };
const { S } = build();
const out = [];
for (const s of S) {
  if (!s.track || s.from === undefined || s.face === false) continue;
  if (s.from > 0.5) out.push(`${s.name}@${s.from.toFixed(2)}:${near(s.track, s.from)}ms`);
  for (const e of s.events || []) out.push(`${s.name}.ev@${e.t.toFixed(2)}:${near(s.track, e.t)}ms`);
}
console.log(out.join('  '));
