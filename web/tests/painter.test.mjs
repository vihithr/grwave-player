// Node test: real WASM core -> draw list -> Painter against a stub 2D context.
// Run: node web/tests/painter.test.mjs
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { loadWasmCore } from '../src/core/wasm-core.js';
import { createMockCore } from '../src/core/mock-core.js';
import { OP, Painter } from '../src/render/painter.js';

const wasmUrl = new URL('../wasm/grwave.wasm', import.meta.url);
const jsUrl = new URL('../wasm/grwave.js', import.meta.url);
const SR = 44100;

// -- stub canvas / 2D context -------------------------------------------
function makeStubCtx(log) {
  const state = {};
  const handler = {
    get(_t, prop) {
      if (prop in state) return state[prop];
      if (prop === 'canvas') return null;
      return (...args) => {
        log.push([prop, ...args]);
        if (prop === 'createLinearGradient') return { addColorStop() {} };
        return undefined;
      };
    },
    set(_t, prop, value) {
      state[prop] = value;
      return true;
    },
  };
  return new Proxy({}, handler);
}
function makeStubCanvas() {
  const log = [];
  const ctx = makeStubCtx(log);
  return { width: 0, height: 0, getContext: () => ctx, log };
}
function makePainter() {
  const canvas = makeStubCanvas();
  const painter = new Painter(canvas, { createCanvas: makeStubCanvas });
  return { painter, canvas, glow: painter.glowCanvas };
}
const count = (log, name) => log.filter((e) => e[0] === name).length;

// -- 1. real WASM core ----------------------------------------------------
const wasmBytes = await readFile(wasmUrl);
const core = await loadWasmCore({
  sampleRate: SR,
  factory: (await import(jsUrl.href)).default,
  moduleArg: {
    instantiateWasm(imports, done) {
      WebAssembly.instantiate(wasmBytes, imports).then((r) => done(r.instance));
      return {};
    },
  },
});
assert.equal(core.kind, 'wasm');
assert.equal(core.inputL.length, 2048);
assert.equal(core.inputR.length, 2048);

function fillSine(freq, ampL, ampR, phase) {
  for (let i = 0; i < 2048; i++) {
    const v = Math.sin(2 * Math.PI * freq * (phase + i) / SR);
    core.inputL[i] = v * ampL;
    core.inputR[i] = v * ampR;
  }
  return phase + 735;
}

const seenOps = new Set();
function runWideAndNarrow(w, h) {
  const { painter, canvas, glow } = makePainter();
  painter.resize(w, h, 2);
  assert.equal(canvas.width, w * 2);
  assert.equal(glow.width, Math.ceil((w * 2) / 4));
  core.setViewport(w, h, 2);
  core.setLayout(0);
  let phase = 0;
  for (let f = 0; f < 120; f++) {
    phase = fillSine(1000, 0.8, 0.4, phase);
    core.setParam(5, 0);
    core.setParam(6, f / 60);
    core.setTrackInfo('Test ʷ Track', f / 60, 70);
    core.frame(1 / 60, 1);
    canvas.log.length = 0;
    const st = painter.paint(core.drawList, core.drawLength, core.strings, core.stringsLength);
    assert.ok(st.ok, 'paint ok');
    assert.equal(st.unknown, 0, 'core emitted an opcode the painter does not know');
    assert.equal(st.skipped, 0, 'painter skipped a record');
    assert.equal(st.truncated, false);
    assert.ok(st.records > 10, 'expected a populated draw list');
    // record every opcode the core actually used
    const list = core.drawList;
    let i = 2;
    for (let r = 0; r < list[1]; r++) { seenOps.add(list[i] | 0); i += 2 + (list[i + 1] | 0); }
    assert.equal(i, core.drawLength, 'records must tile the draw list exactly');
  }
  return { painter, canvas };
}
const wide = runWideAndNarrow(960, 540);
runWideAndNarrow(360, 450);
console.log('opcodes emitted by core:', [...seenOps].sort((a, b) => a - b).join(','));

// bands moved while playing, text decoded
assert.ok(Math.max(...core.bands()) > 0.3, 'spectrum should react to a 1 kHz sine');
assert.ok(core.levels()[0] > 0.05, 'left RMS should be non-zero');
assert.ok(wide.canvas.log.some((e) => e[0] === 'fillText' && /Test ʷ Track/.test(e[1])), 'title text drawn');
assert.ok(wide.canvas.log.some((e) => e[0] === 'drawImage'), 'glow layer composited');

// pause: meters decay, then stay still
const before = Math.max(...core.bands());
for (let f = 0; f < 90; f++) core.frame(1 / 60, 2);
const after = Math.max(...core.bands());
assert.ok(after < before * 0.2, `bands should release after pause (${before} -> ${after})`);
// reset clears
fillSine(1000, 0.8, 0.8, 0);
core.frame(1 / 60, 1);
core.reset();
core.frame(0, 0);
assert.ok(Math.max(...core.bands()) < 0.001, 'reset clears bands');
assert.ok(Math.max(...core.peaks()) < 0.001, 'reset clears peak caps');

// sample-rate swap re-creates the context and keeps viewport/params
core.setSampleRate(48000);
assert.equal(core.sampleRate, 48000);
core.frame(1 / 60, 0);
assert.ok(core.drawLength > 2, 'frame works after sample rate change');

// -- 2. every opcode, unknown ops, truncation -----------------------------
{
  const { painter, canvas, glow } = makePainter();
  painter.resize(200, 100, 1);
  const enc = new TextEncoder();
  const strings = new Uint8Array(64);
  const n = enc.encodeInto('HELLO ʷ', strings).written;
  const recs = [
    [OP.CLEAR, 0],
    [OP.SET_COLOR, 5, 0.8],
    [OP.SET_GLOW, 0.7],
    [OP.RECT, 1, 2, 3, 4],
    [OP.RECT, 10, 2, 3, 4],
    [OP.RECT_STROKE, 1, 1, 50, 20, 2],
    [OP.ROUND_RECT, 5, 5, 40, 20, 4, 0],
    [OP.ROUND_RECT, 5, 5, 40, 20, 4, 1.5],
    [OP.LINE, 0, 0, 10, 10, 1],
    [OP.LINE, 0, 5, 10, 15, 1],
    [OP.POLYLINE, 1.5, 3, 0, 0, 10, 10, 20, 0],
    [OP.ARC, 50, 50, 10, 0, 3.14, 2],
    [OP.ARC, 50, 50, 10, 0, 3.14, 0],
    [OP.ARC, 50, 50, -3, 0, 3.14, 0], // invalid radius must be skipped, not thrown
    [OP.TEXT, 10, 90, 12, 1, 0, 0, n],
    [OP.LINEAR_GRADIENT_RECT, 0, 0, 100, 50, 1, 2, 0.5],
    [99, 3, 1, 2, 3], // unknown opcode: skipped via argc
    [OP.RECT, 7, 7, 7, 7], // must still be drawn after the unknown record
  ];
  const buf = [0x00010000, recs.length];
  for (const [op, ...args] of recs) buf.push(op, args.length, ...args);
  const list = new Float32Array(buf);
  const st = painter.paint(list, list.length, strings, n);
  assert.ok(st.ok);
  assert.equal(st.records, recs.length);
  assert.equal(st.unknown, 1);
  assert.equal(st.skipped, 1, 'negative-radius arc counted as skipped');
  assert.equal(count(canvas.log, 'fillText'), 1);
  assert.equal(canvas.log.find((e) => e[0] === 'fillText')[1], 'HELLO ʷ');
  assert.equal(count(canvas.log, 'createLinearGradient'), 1);
  assert.equal(count(canvas.log, 'drawImage'), 1, 'exactly one glow composite per frame');
  // batching: 2 consecutive RECTs, then later one more => rect called 3 times, fill batches < rect calls
  assert.equal(count(canvas.log, 'rect'), 3);
  // text y is the alphabetic baseline
  const ctxStub = canvas.getContext();
  assert.equal(ctxStub.textBaseline, 'alphabetic');

  // truncated list: record claims more args than present
  const bad = new Float32Array([0x00010000, 2, OP.RECT, 4, 1, 2]);
  const st2 = painter.paint(bad, bad.length, strings, n);
  assert.equal(st2.truncated, true);

  // unsupported major version draws nothing and does not throw
  const v2 = new Float32Array([0x00020000, 1, OP.RECT, 4, 1, 2, 3, 4]);
  canvas.log.length = 0;
  const st3 = painter.paint(v2, v2.length, strings, n);
  assert.equal(st3.ok, false);
  assert.equal(count(canvas.log, 'fill'), 0);

  // short argc for a known opcode is skipped, minor version bumps are fine
  const short = new Float32Array([0x00010007, 2, OP.RECT, 2, 1, 2, OP.RECT, 4, 1, 2, 3, 4]);
  const st4 = painter.paint(short, short.length, strings, n);
  assert.equal(st4.ok, true);
  assert.equal(st4.skipped, 1);

  // empty / missing list never throws
  painter.paint(new Float32Array(0), 0, strings, 0);
  painter.paint(null, 0, null, 0);
}

// -- 3. mock core draws a valid v1.0 list the painter accepts ---------------
{
  const mock = createMockCore({ sampleRate: SR });
  const { painter, canvas } = makePainter();
  painter.resize(640, 360, 1);
  mock.setViewport(640, 360, 1);
  for (let i = 0; i < 2048; i++) mock.inputL[i] = mock.inputR[i] = 0.5 * Math.sin(i * 0.1);
  mock.setTrackInfo('Mock Track', 3, 70);
  for (let f = 0; f < 30; f++) mock.frame(1 / 60, 1);
  const st = painter.paint(mock.drawList, mock.drawLength, mock.strings, mock.stringsLength);
  assert.ok(st.ok);
  assert.equal(st.unknown, 0);
  assert.equal(st.skipped, 0);
  assert.ok(canvas.log.some((e) => e[0] === 'fillText' && e[1] === 'CORE OFFLINE'));
  assert.ok(mock.levels()[0] > 0.1);
  mock.reset();
  mock.frame(0, 0);
  assert.equal(mock.levels()[0], 0);
}

core.destroy();
console.log('painter.test: OK');
