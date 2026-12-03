// Minimal CDP harness: serve the scratch site, start headless Chrome at 960x540 @2x, open render.html.
import { spawn } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const HERE = path.dirname(fileURLToPath(import.meta.url));
export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const PORT = 5291, DBG = 9391;

export async function open({ log = true } = {}) {
  const serve = spawn(process.execPath, [path.join(HERE, 'site', 'scripts', 'serve.mjs'), String(PORT)], { stdio: 'ignore' });
  const chromePath = process.env.CHROME || 'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe';
  const chrome = spawn(chromePath, [
    '--headless=new', `--remote-debugging-port=${DBG}`, '--autoplay-policy=no-user-gesture-required',
    `--user-data-dir=${path.join(HERE, '.profile')}`, '--no-first-run', '--hide-scrollbars',
    '--force-color-profile=srgb', '--window-size=960,540', 'about:blank',
  ], { stdio: 'ignore' });
  const close = () => { try { chrome.kill(); } catch {} try { serve.kill(); } catch {} };
  process.on('exit', close);
  let targets = [];
  for (let i = 0; i < 80; i++) {
    try { targets = await (await fetch(`http://127.0.0.1:${DBG}/json`)).json(); if (targets.some((t) => t.type === 'page')) break; } catch {}
    await sleep(200);
  }
  const page = targets.find((t) => t.type === 'page');
  const ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise((r) => (ws.onopen = r));
  let id = 0;
  const pending = new Map();
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); }
    else if (log && m.method === 'Runtime.consoleAPICalled') console.log('[page]', m.params.type, m.params.args.map((a) => a.value ?? a.description).join(' ').slice(0, 300));
    else if (m.method === 'Runtime.exceptionThrown') console.log('[page EXC]', (m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text || '').slice(0, 400));
  };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; pending.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true });
    if (r.error) throw new Error('CDP ' + JSON.stringify(r.error).slice(0, 300));
    if (r.result?.exceptionDetails) throw new Error('EVAL ' + (r.result.exceptionDetails.exception?.description || r.result.exceptionDetails.text).slice(0, 500));
    return r.result?.result?.value;
  };
  await send('Page.enable'); await send('Runtime.enable'); await send('DOM.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 960, height: 540, deviceScaleFactor: 2, mobile: false });
  await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/render.html` });
  await sleep(500);
  const info = await ev('window.__R.ready()');
  return { send, ev, close, info };
}
