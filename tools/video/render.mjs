// Frame-exact render: executes the EDL in headless Chrome (render.html), pipes PNG frames into
// ffmpeg (H.264 High, CRF 18, 60 fps) -> video.mp4, and writes frames-log.json (per-frame core log).
// node render.mjs [--from=SEGNAME] [--max=N]   (partial renders for checks write video-part.mp4)
import { spawn } from 'node:child_process';
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { open, HERE, sleep } from './cdp.mjs';
import { build, FPS } from './timeline.mjs';

const arg = (k) => (process.argv.find((a) => a.startsWith(`--${k}=`)) || '').split('=')[1];
const maxFrames = +(arg('max') || 1e9);
const { S, frames } = build();
const { send, ev, close } = await open({ log: false });

// drop overlay: the real DOM plate, captured once as a transparent screenshot (canvas hidden)
await send('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } });
await ev(`(() => { const st = document.createElement('style'); st.id = 'ovl'; st.textContent = 'html,body,.chassis,.stage{background:transparent!important}#face{visibility:hidden}'; document.head.appendChild(st); document.body.classList.add('is-dragging'); return 1; })()`);
await sleep(800);
const shot = await send('Page.captureScreenshot', { format: 'png' });
await ev(`(() => { document.getElementById('ovl').remove(); document.body.classList.remove('is-dragging'); return 1; })()`);
await send('Emulation.setDefaultBackgroundColorOverride', {});
console.log('overlay', JSON.stringify(await ev(`window.__R.setOverlay('data:image/png;base64,${shot.result.data}')`)));

mkdirSync(path.join(HERE, 'out'), { recursive: true });
const outFile = path.join(HERE, 'out', maxFrames < 1e9 ? 'video-part.mp4' : 'video.mp4');
const ff = spawn('ffmpeg', ['-v', 'error', '-y', '-f', 'image2pipe', '-c:v', 'png', '-framerate', String(FPS), '-i', '-',
  '-c:v', 'libx264', '-profile:v', 'high', '-preset', 'slow', '-crf', '18', '-pix_fmt', 'yuv420p', '-r', String(FPS),
  '-color_primaries', 'bt709', '-color_trc', 'bt709', '-colorspace', 'bt709', '-movflags', '+faststart', outFile], { stdio: ['pipe', 'inherit', 'inherit'] });
const write = (buf) => new Promise((r) => { if (ff.stdin.write(buf)) r(); else ff.stdin.once('drain', r); });

const log = [];
let boxes = null, done = 0;
const t0 = Date.now();
for (const s of S) {
  if (done >= maxFrames) break;
  const evs = (s.events || []).map((e) => ({ ...e, used: false }));
  const segOps = [...(s.ops || [])];
  if (s.face !== false && s.from !== undefined && s.cut !== 'none') {   // land exactly on the segment's track time
    if (!segOps.some((o) => o.op === 'preroll') && !segOps.some((o) => o.op === 'load')) segOps.push({ op: 'seek', to: s.from });
    else segOps.push({ op: 'preroll', to: s.from - 1 / FPS }, { op: 'seek', to: s.from });
  }
  let first = true;
  for (let j0 = 0; j0 < s.n && done < maxFrames; j0 += 6) {
    const specs = [];
    for (let j = j0; j < Math.min(s.n, j0 + 6) && done + specs.length < maxFrames; j++) {
      const tr = j / FPS, tt = (s.from ?? 0) + (j + 1) / FPS;
      const ops = first ? segOps : [];
      first = false;
      for (const e of evs) if (!e.used && (s.state === 2 ? true : e.t <= tt + 1e-6)) { e.used = true; ops.push(...e.ops); }
      const sp = { ops, face: s.face !== false };
      if (s.card) sp.card = { ...s.card, t: tr };
      sp.caps = (s.caps || []).filter((c) => tr >= c.t0 && tr < c.t1).map((c) => ({ ...c.cap, a: c.cap.kind === 'cap' || !c.cap.kind ? (tr - c.t0) / 0.35 : 1 }));
      const ov = (s.overlay || []).find((o) => tr >= o.t0 && tr < o.t1);
      if (ov) sp.overlay = Math.min(1, (tr - ov.t0) / 0.12, (ov.t1 - tr) / 0.12);
      const rt = (s.reticles || []).find((r) => tr >= r.t0 && tr < r.t1);
      if (rt) {
        if (!boxes) boxes = await ev('window.__R.hitBoxes()');
        let x, y;
        if (rt.seekTo !== undefined) { const b = boxes['seek:-1']; x = b[0] + (b[2] - b[0]) * (rt.seekTo / 51.317); y = (b[1] + b[3]) / 2; }
        else { const b = boxes[rt.cell]; x = (b[0] + b[2]) / 2; y = (b[1] + b[3]) / 2; }
        sp.reticle = { x, y, label: rt.label, a: Math.min(1, (tr - rt.t0) / 0.2) };
      }
      specs.push(sp);
    }
    const r = await ev(`window.__R.frames(${JSON.stringify(specs)})`);
    for (const url of r.out) await write(Buffer.from(url.slice(url.indexOf(',') + 1), 'base64'));
    r.log.forEach((l, k) => log.push({ f: s.F0 + j0 + k, seg: s.name, l }));
    done += r.out.length;
    if (r.log.some((l) => l === null) === false && done % 600 < 6) console.log(`${done}/${frames} ${s.name} ${((Date.now() - t0) / 1000).toFixed(0)}s`);
  }
  boxes = null;   // the track list may page between segments
}
ff.stdin.end();
await new Promise((r) => ff.on('close', r));
writeFileSync(path.join(HERE, 'out', 'frames-log.json'), JSON.stringify(log));
console.log('done', done, 'frames ->', outFile, ((Date.now() - t0) / 1000).toFixed(0) + 's');
close(); process.exit(0);
