// Node test: the song-map feeder job against a fake core.
// Run: node web/tests/songmap.test.mjs
import assert from 'node:assert/strict';
import { createSongMapJob, runSongMapJob, SONGMAP_CHUNK } from '../src/audio/songmap.js';

function makeBuffer(length, channels = 2, sampleRate = 44100) {
  const data = [];
  for (let c = 0; c < channels; c++) {
    const a = new Float32Array(length);
    for (let i = 0; i < length; i++) a[i] = (c + 1) * 1000 + i;   // distinct per channel and frame
    data.push(a);
  }
  return { length, sampleRate, duration: length / sampleRate, numberOfChannels: channels, getChannelData: (c) => data[c] };
}

/** Fake core recording every call; `stepsToDone` songmapStep calls report >0 before the final 0. */
function makeCore({ begin = 0, stepsToDone = 3, stepResult = null } = {}) {
  const bufs = [new Float32Array(SONGMAP_CHUNK), new Float32Array(SONGMAP_CHUNK)];
  const core = {
    calls: [], fed: [[], []], chunks: [], steps: 0, cleared: 0, tick: () => {},
    songmapBegin(sr, dur) { core.calls.push('begin'); core.begun = { sr, dur }; core.tick(); return begin; },
    songmapBuffer(ch) { return bufs[ch]; },
    songmapFeed(n) {
      core.calls.push('feed'); core.chunks.push(n);
      core.fed[0].push(Array.from(bufs[0].subarray(0, n))); core.fed[1].push(Array.from(bufs[1].subarray(0, n)));
      bufs[0].fill(-1); bufs[1].fill(-1);
      core.tick();
    },
    songmapStep() {
      core.calls.push('step'); core.steps++; core.tick();
      if (stepResult !== null) return stepResult;
      return core.steps >= stepsToDone ? 0 : 1;
    },
    songmapClear() { core.calls.push('clear'); core.cleared++; },
  };
  return core;
}

function drain(job, budget = 4, max = 100000) {
  let s;
  for (let i = 0; i < max; i++) { s = job.step(budget); if (s !== 'running') return s; }
  throw new Error('step loop did not terminate');
}

const tests = [];
const test = (name, fn) => tests.push([name, fn]);

test('stereo: every chunk fed once, in order, last chunk short, then steps to done', () => {
  const n = SONGMAP_CHUNK * 2 + 123;
  const buf = makeBuffer(n, 2);
  const core = makeCore();
  const job = createSongMapJob(buf, core);
  assert.equal(drain(job), 'done');
  assert.deepEqual(core.chunks, [SONGMAP_CHUNK, SONGMAP_CHUNK, 123]);
  assert.equal(core.begun.sr, 44100);
  assert.ok(Math.abs(core.begun.dur - n / 44100) < 1e-9);
  assert.deepEqual(core.calls, ['begin', 'feed', 'feed', 'feed', 'step', 'step', 'step']);
  const l = core.fed[0].flat();
  const r = core.fed[1].flat();
  assert.equal(l.length, n);
  for (let i = 0; i < n; i++) { assert.equal(l[i], 1000 + i); assert.equal(r[i], 2000 + i); }
  assert.equal(job.progress, 1);
  assert.equal(core.cleared, 0);
});

test('mono feeds the same data to both channels', () => {
  const n = SONGMAP_CHUNK + 5;
  const core = makeCore();
  assert.equal(drain(createSongMapJob(makeBuffer(n, 1), core)), 'done');
  assert.deepEqual(core.fed[0].flat(), core.fed[1].flat());
  assert.equal(core.fed[0].flat()[n - 1], 1000 + n - 1);
});

test('exact multiple of the chunk size has no empty trailing chunk', () => {
  const core = makeCore();
  drain(createSongMapJob(makeBuffer(SONGMAP_CHUNK * 2), core));
  assert.deepEqual(core.chunks, [SONGMAP_CHUNK, SONGMAP_CHUNK]);
});

test('budget is respected: a slice stops at the first check past the budget', () => {
  let t = 0;
  const core = makeCore({ stepsToDone: 5 });
  core.tick = () => { t += 1; };               // every core call costs 1 ms
  const job = createSongMapJob(makeBuffer(SONGMAP_CHUNK * 10), core, { now: () => t });
  let slices = 0;
  let s;
  do {
    const before = core.calls.length;
    s = job.step(4);
    slices++;
    // begin + feeds + steps each cost 1 ms: a 4 ms slice runs 4 units (the check comes after each unit)
    if (s === 'running') assert.equal(core.calls.length - before, 4);
  } while (s === 'running' && slices < 1000);
  assert.equal(s, 'done');
  assert.ok(slices > 3);
  // budget 0 still makes progress (one unit)
  const core2 = makeCore();
  const job2 = createSongMapJob(makeBuffer(SONGMAP_CHUNK * 3), core2);
  assert.equal(job2.step(0), 'running');
  assert.equal(core2.calls.length, 1);
  assert.equal(job2.step(0), 'running');
  assert.equal(core2.calls.length, 2);
});

test('cancel mid-way stops feeding and clears the core', () => {
  const core = makeCore();
  const job = createSongMapJob(makeBuffer(SONGMAP_CHUNK * 6), core);
  job.step(0); job.step(0); job.step(0);       // begin + 2 feeds
  const fedSoFar = core.chunks.length;
  job.cancel();
  assert.equal(core.cleared, 1);
  assert.equal(job.step(1000), 'cancelled');
  assert.equal(core.chunks.length, fedSoFar);
  assert.equal(core.steps, 0);
  job.cancel();                                  // idempotent
  assert.equal(core.cleared, 1);
});

test('cancel before the first step leaves the core untouched', () => {
  const core = makeCore();
  const job = createSongMapJob(makeBuffer(100), core);
  job.cancel();
  assert.equal(job.step(4), 'cancelled');
  assert.deepEqual(core.calls, []);
});

test('begin < 0 fails (no analysis) and nothing is fed', () => {
  const core = makeCore({ begin: -1 });
  const job = createSongMapJob(makeBuffer(SONGMAP_CHUNK), core);
  assert.equal(job.step(4), 'failed');
  assert.equal(job.step(4), 'failed');
  assert.deepEqual(core.chunks, []);
});

test('a failing songmapStep (< 0) reports failed and clears', () => {
  const core = makeCore({ stepResult: -1 });
  const job = createSongMapJob(makeBuffer(1000), core);
  assert.equal(drain(job), 'failed');
  assert.equal(core.cleared, 1);
});

test('a throwing core fails the job instead of throwing', () => {
  const core = makeCore();
  core.songmapFeed = () => { throw new Error('boom'); };
  assert.equal(drain(createSongMapJob(makeBuffer(1000), core)), 'failed');
});

test('zero-length and very short buffers', () => {
  const c0 = makeCore();
  assert.equal(createSongMapJob(makeBuffer(0), c0).step(4), 'failed');
  assert.deepEqual(c0.chunks, []);
  const c1 = makeCore();
  assert.equal(drain(createSongMapJob(makeBuffer(1), c1)), 'done');
  assert.deepEqual(c1.chunks, [1]);
  assert.equal(createSongMapJob(null, makeCore()).step(4), 'failed');
});

test('runSongMapJob drives the job on the scheduler and resolves with the end state', async () => {
  const core = makeCore();
  const job = createSongMapJob(makeBuffer(SONGMAP_CHUNK * 3), core);
  let scheduled = 0;
  const state = await runSongMapJob(job, { budgetMs: 0, schedule: (fn) => { scheduled++; setImmediate(fn); } });
  assert.equal(state, 'done');
  assert.ok(scheduled > 3);
  const c2 = makeCore();
  const j2 = createSongMapJob(makeBuffer(SONGMAP_CHUNK * 3), c2);
  const p = runSongMapJob(j2, { budgetMs: 0, schedule: (fn) => setImmediate(fn) });
  j2.cancel();
  assert.equal(await p, 'cancelled');
});

let failed = 0;
for (const [name, fn] of tests) {
  try { await fn(); console.log(`ok   ${name}`); } catch (e) { failed++; console.log(`FAIL ${name}\n${e.stack}`); }
}
if (failed) { console.log(`${failed} failed`); process.exit(1); }
console.log(`${tests.length} songmap tests passed`);
