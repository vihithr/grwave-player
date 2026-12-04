// Load one track in the render site (live WASM) and print the browser's song map: info + sections.
// node tools/video/probe-map.mjs [track index]   (run tools/video/setup.ps1 first)
import { open } from './cdp.mjs';
const idx = +(process.argv[2] || 1);
const { ev, close } = await open({ log: false });
const r = await ev(`window.__R.load(${idx})`);
console.log('load', JSON.stringify(r));
const out = await ev(`(() => { const c = window.__R.g.core; return { info: c.songmapInfo(), dur: window.__R.dur,
  secs: c.songmapSections().map((s) => [+s.t0.toFixed(1), +s.t1.toFixed(1), s.label, +s.score.toFixed(3)]) }; })()`);
console.log(JSON.stringify(out.info));
console.log('dur', out.dur);
for (const s of out.secs) console.log('sec', JSON.stringify(s));
close();
process.exit(0);
