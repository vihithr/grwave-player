// Build the music bed from the EDL pieces with ffmpeg: bed.wav (48 kHz stereo, not yet normalised)
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import { HERE } from './cdp.mjs';
import { build, pieces, ITEMS, FPS } from './timeline.mjs';

const { S, frames } = build();
const P = pieces(S);
const total = frames / FPS, SR = 48000;
const args = ['-v', 'error', '-y'];
const chains = [];
P.forEach((p, k) => {
  args.push('-i', path.join(HERE, 'site', 'web', 'audio', ITEMS[p.i]));
  const len = p.dur + (p.tail || 0);
  const f = [`aresample=${SR}`, `atrim=start=${p.from.toFixed(6)}:duration=${len.toFixed(6)}`, 'asetpts=PTS-STARTPTS'];
  if (p.fadeIn) f.push(`afade=t=in:st=0:d=${p.fadeIn}`);
  if (p.tail) f.push(`afade=t=out:st=${p.dur.toFixed(6)}:d=${p.tail.toFixed(6)}`);
  else if (p.fadeOut) f.push(`afade=t=out:st=${(p.dur - p.fadeOut).toFixed(6)}:d=${p.fadeOut.toFixed(6)}`);
  f.push(`adelay=delays=${Math.round(p.at * SR)}S:all=1`);
  chains.push(`[${k}:a]${f.join(',')}[p${k}]`);
});
const mix = `${P.map((_, k) => `[p${k}]`).join('')}amix=inputs=${P.length}:normalize=0:dropout_transition=0,apad,atrim=duration=${total.toFixed(6)}[out]`;
args.push('-filter_complex', [...chains, mix].join(';'), '-map', '[out]', '-t', total.toFixed(6), '-ac', '2', '-ar', String(SR), '-c:a', 'pcm_f32le', path.join(HERE, 'out', 'bed.wav'));   // -t: hard cap, never a runaway file
const r = spawnSync('ffmpeg', args, { encoding: 'utf8' });
if (r.status !== 0) { console.error(r.stderr.slice(0, 2000)); process.exit(1); }
console.log('bed.wav', total.toFixed(3), 's,', P.length, 'pieces');
