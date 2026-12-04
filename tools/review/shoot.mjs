// Aesthetic review capture: drive the LIVE site in headless Chrome over CDP, real-time playback.
// node tools/review/shoot.mjs  -> tools/review/shots/*.png + shots/log.json
import { spawn } from 'node:child_process';
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
// OUT=after: write into tools/review/after/ instead of shots/ (ONLY=after runs the polish check sequence)
const OUT = path.join(HERE, process.env.OUT || 'shots'); mkdirSync(OUT, { recursive: true });
const URL = process.env.URL || 'https://vihithr.github.io/grwave-player/';
const DBG = 9393;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const chrome = spawn(process.env.CHROME || 'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe', [
  '--headless=new', `--remote-debugging-port=${DBG}`, '--autoplay-policy=no-user-gesture-required',
  `--user-data-dir=${path.join(HERE, '.profile')}`, '--no-first-run', '--hide-scrollbars', '--force-color-profile=srgb',
  '--window-size=1280,720', 'about:blank'], { stdio: 'ignore' });
process.on('exit', () => { try { chrome.kill(); } catch {} });
let targets = [];
for (let i = 0; i < 80; i++) { try { targets = await (await fetch(`http://127.0.0.1:${DBG}/json`)).json(); if (targets.some((t) => t.type === 'page')) break; } catch {} await sleep(200); }
const ws = new WebSocket(targets.find((t) => t.type === 'page').webSocketDebuggerUrl);
await new Promise((r) => (ws.onopen = r));
let id = 0; const pending = new Map();
ws.onmessage = (e) => { const m = JSON.parse(e.data); if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); } };
const send = (method, params = {}) => new Promise((r) => { const i = ++id; pending.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
const ev = async (expression) => { const r = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true }); return r.result?.result?.value ?? (r.result?.exceptionDetails?.exception?.description || r.result?.exceptionDetails?.text); };
const key = async (k, code) => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: k, code, text: type === 'keyDown' && k.length === 1 ? k : undefined }); };
const log = [];
const STATES = ['DORMANT', 'AWAKE', 'MANIFEST', 'POSSESSED'];
const shot = async (name) => {
  const info = await ev(`(() => { const g = window.__grwave; const a = g.core.activation(); const s = g.core.stage(); const sh = g.core.showState();
    return { pos: +g.engine.position.toFixed(1), state: a[0] | 0, reveal: +a[1].toFixed(2), arch: s[0] | 0, scene: sh[0] | 0, title: g.player.title }; })()`);
  if (typeof info !== 'object') throw new Error(`state probe failed: ${info}`);
  info.stateName = STATES[info.state]; info.file = name;
  const r = await send('Page.captureScreenshot', { format: 'png' });
  writeFileSync(path.join(OUT, name), Buffer.from(r.result.data, 'base64'));
  log.push(info); console.log(JSON.stringify(info));
};
const at = async (t) => { while ((await ev('window.__grwave.engine.position')) < t) await sleep(150); };
const setup = async (arch, scene) => { await key(String(arch), `Digit${arch}`); await ev(`window.__grwave.scenes.pick(${scene})`); };

await send('Page.enable'); await send('Runtime.enable');
await send('Emulation.setDeviceMetricsOverride', { width: 1280, height: 720, deviceScaleFactor: 1, mobile: false });
await send('Page.navigate', { url: URL });
for (let i = 0; i < 100 && !(await ev('!!window.__grwave')); i++) await sleep(200);
await sleep(4000); // demo buffer warm-up
if (process.env.ONLY === 'possessed') {
  // Possession Protocol from 0, natural run-in, then the climax (1:17-1:36).
  await ev('window.__grwave.player.playIndex(1)');
  for (let i = 0; i < 100 && (await ev('window.__grwave.engine.position')) < 0.5; i++) await sleep(200);
  await setup(4, 5); await at(84); await shot('14-S06-gate-C04-climax.png');
  await setup(2, 1); await at(90); await shot('15-S02-candle-C02-climax.png');
  writeFileSync(path.join(OUT, 'log-possessed.json'), JSON.stringify(log, null, 2));
  process.exit(0);
}
if (process.env.ONLY === 'telemobile') {
  // TELEMETRY emblem size on a phone in portrait (MANIFEST run-up of Possession Protocol).
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await ev('window.__grwave.player.playIndex(1)');
  for (let i = 0; i < 100 && (await ev('window.__grwave.engine.position')) < 0.5; i++) await sleep(200);
  await setup(3, 0); await ev('window.__grwave.player.seekTo(100)'); await at(115); await shot('25-S01-telemetry-C03-mobile.png');
  process.exit(0);
}
if (process.env.ONLY === 'telemetry') {
  // TELEMETRY emblem behind the scope + glowing eyes: play Possession Protocol through to the climax (2:05-2:32).
  await ev('window.__grwave.player.playIndex(1)');
  for (let i = 0; i < 100 && (await ev('window.__grwave.engine.position')) < 0.5; i++) await sleep(200);
  await setup(3, 0); await at(115); await shot('20-S01-telemetry-C03-manifest.png');
  await at(131); await shot('21-S01-telemetry-C03-possessed.png');
  await setup(1, 0); await at(136); await shot('22-S01-telemetry-C01-possessed.png');
  await setup(4, 0); await at(141); await shot('23-S01-telemetry-C04-possessed.png');
  await setup(2, 0); await at(146); await shot('24-S01-telemetry-C02-possessed.png');
  writeFileSync(path.join(OUT, 'log-telemetry.json'), JSON.stringify(log, null, 2));
  process.exit(0);
}
if (process.env.ONLY === 'after') {
  // Polish check: review items 1/3-8/12 and the face emblem in AWAKE / MANIFEST / POSSESSED (Possession Protocol).
  await shot('00-idle-landing.png');
  await ev('window.__grwave.player.playIndex(1)');
  for (let i = 0; i < 100 && (await ev('window.__grwave.engine.position')) < 0.5; i++) await sleep(200);
  await setup(1, 8); await at(14); await shot('01a-S09-crossing-C01-awake.png');
  await setup(4, 3); await at(20); await shot('01-S04-polygraph-C04.png');
  await ev('window.__grwave.player.seekTo(64)'); await sleep(500);
  await setup(3, 5); await at(72); await shot('02-S06-gate-C03.png');
  await setup(1, 9); await at(76); await shot('03-S10-shutter-C01.png');
  await setup(4, 6); await at(81); await shot('04-S07-evp-C04.png');
  await setup(2, 7); await at(86); await shot('05-S08-spectral-C02.png');
  await setup(1, 8); await at(91); await shot('06-S09-crossing-C01.png');
  await setup(2, 9); await at(96); await shot('07-S10-shutter-C02.png');
  // no seek: the climax (2:05-2:32) is reached by playing through, so the songmap run-in is natural
  await setup(3, 5); await at(132); await shot('08-S06-gate-C03-possessed.png');
  await setup(1, 8); await at(137); await shot('09-S09-crossing-C01-possessed.png');
  await setup(2, 9); await at(142); await shot('10-S10-shutter-C02-possessed.png');
  await setup(4, 6); await at(146); await shot('11-S07-evp-C04-possessed.png');
  writeFileSync(path.join(OUT, 'log.json'), JSON.stringify(log, null, 2));
  process.exit(0);
}
await shot('00-idle-landing.png');
await key(' ', 'Space');
for (let i = 0; i < 100 && (await ev('window.__grwave.engine.position')) < 0.5; i++) await sleep(200);

// Opening section (expected DORMANT / AWAKE)
await setup(1, 0); await at(7); await shot('01-S01-telemetry-C01.png');
await setup(2, 1); await at(13); await shot('02-S02-candle-C02.png');
await setup(3, 2); await at(19); await shot('03-S03-procession-C03.png');
await setup(4, 3); await at(25); await shot('04-S04-polygraph-C04.png');
// Build toward the climax (expected MANIFEST)
await ev('window.__grwave.player.seekTo(52)'); await sleep(500);
await setup(1, 4); await at(64); await shot('05-S05-emfsweep-C01.png');
await setup(3, 5); await at(72); await shot('06-S06-gate-C03.png');
// Climax 1:17-1:36 (expected POSSESSED)
await setup(4, 6); await at(81); await shot('07-S07-evp-C04.png');
await setup(2, 7); await at(86); await shot('08-S08-spectral-C02.png');
await setup(1, 8); await at(91); await shot('09-S09-crossing-C01.png');
await setup(2, 9); await at(96); await shot('10-S10-shutter-C02.png');
// Contest mode + playlist drawer
await key('c', 'KeyC'); await at(100.2); await shot('11-contest-wipe.png');
await key('l', 'KeyL'); await sleep(800); await shot('12-playlist-drawer.png'); await key('l', 'KeyL');
// Mobile portrait
await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
await sleep(1500); await shot('13-mobile-390x844.png');
writeFileSync(path.join(OUT, 'log.json'), JSON.stringify(log, null, 2));
process.exit(0);
