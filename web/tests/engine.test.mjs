// Node test: Engine transport + Player flow against a fake Web Audio implementation.
// Run: node web/tests/engine.test.mjs
import assert from 'node:assert/strict';
import { Engine, STATE, volumeToGain } from '../src/audio/engine.js';
import { Player } from '../src/player.js';
import { Playlist } from '../src/audio/playlist.js';
import { computeOverview, computeOverviewAsync, createOverviewJob } from '../src/audio/overview.js';

class FakeParam { constructor() { this.value = 1; this.targets = []; } setTargetAtTime(v) { this.targets.push(v); } }
class FakeNode {
  constructor(ctx, kind) { this.ctx = ctx; this.kind = kind; this.connections = []; this.gain = new FakeParam(); }
  connect(dest, out = 0, inp = 0) { this.connections.push([dest, out, inp]); return dest; }
  disconnect() { this.connections.length = 0; }
}
class FakeSource extends FakeNode {
  constructor(ctx) { super(ctx, 'source'); this.started = null; this.stopped = false; this.onended = null; }
  start(when, offset) { this.started = { when, offset }; this.ctx.sources.push(this); }
  stop() { this.stopped = true; }
}
class FakeAudioContext {
  constructor(opts) {
    this.sampleRate = opts?.sampleRate || 44100;
    this.currentTime = 0;
    this.state = 'suspended';
    this.sources = [];
    this.destination = new FakeNode(this, 'destination');
    FakeAudioContext.last = this;
  }
  resume() { this.state = 'running'; return Promise.resolve(); }
  createGain() { return new FakeNode(this, 'gain'); }
  createChannelMerger() { return new FakeNode(this, 'merger'); }
  createChannelSplitter() { return new FakeNode(this, 'splitter'); }
  createAnalyser() {
    const n = new FakeNode(this, 'analyser');
    n.getFloatTimeDomainData = (arr) => arr.fill(0.25);
    return n;
  }
  createBufferSource() { return new FakeSource(this); }
}
globalThis.AudioContext = FakeAudioContext;

const stereo = { duration: 10, numberOfChannels: 2 };
const mono = { duration: 4, numberOfChannels: 1 };

// -- transport ------------------------------------------------------------
{
  let ended = 0;
  const e = new Engine({ onEnded: () => ended++ });
  const ctx = e.ensureContext();
  assert.equal(ctx.sampleRate, 44100);
  const an = e.analyserL;
  assert.equal(an.kind, 'analyser');

  e.load(stereo);
  assert.equal(e.state, STATE.STOPPED);
  assert.ok(e.play());
  assert.equal(ctx.sources.length, 1);
  assert.deepEqual(ctx.sources[0].started, { when: 0, offset: 0 });
  assert.equal(ctx.sources[0].connections[0][0], e.gain, 'stereo goes straight to gain');

  ctx.currentTime = 3;
  assert.equal(e.position, 3);
  e.pause();
  assert.equal(e.state, STATE.PAUSED);
  assert.equal(e.position, 3);
  assert.ok(ctx.sources[0].stopped);
  ctx.sources[0].onended?.(); // detached: must not count as natural end
  assert.equal(ended, 0);

  ctx.currentTime = 100; // time passes while paused
  assert.equal(e.position, 3);
  e.play();
  assert.deepEqual(ctx.sources[1].started, { when: 0, offset: 3 });
  ctx.currentTime = 102;
  assert.equal(e.position, 5);

  e.seek(8);
  assert.equal(ctx.sources[1].stopped, true);
  assert.equal(ctx.sources[2].started.offset, 8);
  e.seek(500);
  assert.ok(ctx.sources[3].started.offset < 10);
  e.seek(-4);
  assert.equal(ctx.sources[4].started.offset, 0);

  // natural end
  ctx.sources[4].onended();
  assert.equal(ended, 1);
  assert.equal(e.state, STATE.STOPPED);
  assert.equal(e.position, 0);

  // stop is not a natural end
  e.play();
  const s = ctx.sources.at(-1);
  e.stop();
  s.onended?.();
  assert.equal(ended, 1);
  assert.equal(e.position, 0);

  // seek while paused only moves the position
  e.play(); e.pause();
  const n = ctx.sources.length;
  e.seek(6);
  assert.equal(ctx.sources.length, n);
  assert.equal(e.position, 6);

  // mono goes through the merger on both inputs
  e.load(mono);
  e.play();
  const m = ctx.sources.at(-1).connections;
  assert.deepEqual(m.map((c) => [c[0] === e.merger, c[1], c[2]]), [[true, 0, 0], [true, 0, 1]]);

  // volume + mute
  e.setVolume(0.5);
  assert.equal(e.gain.gain.targets.at(-1), volumeToGain(0.5));
  e.setMuted(true);
  assert.equal(e.gain.gain.targets.at(-1), 0);

  // pull writes straight into the supplied views
  const L = new Float32Array(2048), R = new Float32Array(2048);
  assert.ok(e.pull(L, R));
  assert.equal(L[100], 0.25);
}

// -- player flow ------------------------------------------------------------
{
  const resets = [];
  const core = { reset: () => resets.push('reset') };
  const engine = new Engine({ onContext: () => {} });
  const playlist = new Playlist();
  // synthesized demo first, then the bundled tracks, all permanent
  assert.equal(playlist.items[0].url, undefined);
  assert.equal(playlist.permanentCount, 7);
  assert.ok(playlist.items.slice(1).every((it) => it.kind === 'demo' && /\/audio\/(pd|mm3)-.+\.opus$/.test(it.url)));
  // AI-generated tracks must say so in their visible label (MiniMax-Music3 Community License, Annex A)
  assert.ok(playlist.items.filter((it) => /mm3-/.test(it.url || '')).every((it) => /AI-generated/.test(it.label) && /\[AI\]$/.test(it.title)));
  assert.equal(playlist.clear(), false, 'exorcise keeps bundled tracks');
  // the flow below assumes a single permanent item
  playlist.items.length = 1;
  // stub demo + file decoding so no real audio is needed
  playlist.ensureBuffer = async (item) => {
    item.buffer = item.kind === 'demo' ? stereo : mono;
    item.duration = item.buffer.duration;
    return item.buffer;
  };
  playlist.items.push(
    { id: 90, kind: 'file', title: 'b', label: 'b', buffer: null, duration: 4, status: 'ready' },
    { id: 91, kind: 'file', title: 'c', label: 'c', buffer: null, duration: 4, status: 'ready' },
  );
  const player = new Player({ engine, core, playlist });

  assert.equal(player.status, 'stopped');
  player.play(); // fresh page: creates context synchronously, loads demo
  assert.ok(engine.ctx, 'context created synchronously inside the gesture');
  assert.equal(player.status, 'loading');
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.status, 'playing');
  assert.equal(player.index, 0);

  player.next();
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, 1);
  assert.ok(resets.length >= 2, 'core reset on track change');

  // natural end advances, then stops after the last item
  const before = resets.length;
  engine.ctx.sources.at(-1).onended();
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, 2);
  assert.ok(resets.length > before);
  engine.ctx.sources.at(-1).onended();
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, 2);
  assert.equal(player.status, 'stopped');

  // rapid selection: latest wins
  player.playIndex(1);
  player.playIndex(0);
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, 0);
  assert.equal(player.status, 'playing');

  // removing the current item unloads and selects the neighbour without playing
  player.playIndex(1);
  await new Promise((r) => setTimeout(r, 0));
  player.removeAt(1);
  assert.equal(player.items.length, 2);
  assert.equal(player.index, 1);
  assert.equal(player.status, 'stopped');
  // demo is permanent
  player.removeAt(0);
  assert.equal(player.items.length, 2);

  player.stop();
  assert.equal(player.status, 'stopped');

  // import: the first new track is selected; it plays only when nothing was playing
  const shown = [];
  core.showItem = (i) => shown.push(i);
  playlist.addFiles = async (files, hooks) => {
    for (const f of files) {
      const item = { id: 100 + playlist.items.length, kind: 'file', title: f, label: f, buffer: null, duration: 4, status: 'decoding' };
      playlist.items.push(item);
      hooks.onChange();
      await new Promise((r) => setTimeout(r, 0));
      item.status = f.startsWith('bad') ? 'error' : 'ready';
      hooks.onChange();
    }
    return files.length;
  };
  const n0 = player.items.length;
  await player.addFiles(['bad.mp3', 'x.mp3', 'y.mp3']);
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, n0 + 1, 'stopped: the first playable new track plays (a failed decode is skipped)');
  assert.equal(player.status, 'playing');
  assert.deepEqual(shown, []);
  await player.addFiles(['z.mp3']);
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, n0 + 1, 'playing: the current track keeps playing');
  assert.equal(player.status, 'playing');
  assert.equal(player.cue, n0 + 3, 'the new track is the cue');
  assert.deepEqual(shown, [n0 + 3], 'and the canvas list pages to it');
  player.playIndex(player.cue);
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(player.index, n0 + 3);
  assert.equal(player.cue, -1, 'playing a track clears the cue');
  player.stop();
}

// -- overview envelope -----------------------------------------------------------------------------
{
  const mkBuf = (l, r) => ({
    length: l.length, numberOfChannels: r ? 2 : 1, duration: l.length / 1000,
    getChannelData: (c) => (c === 0 ? l : r),
  });

  // 4000 samples, 512 bins: a lone spike lands in the right bin, per channel, sign ignored
  const l = new Float32Array(4000);
  const r = new Float32Array(4000);
  l[1000] = -0.75;           // bin floor(1000*512/4000) = 128
  r[3999] = 0.5;             // last bin
  r[0] = 3;                  // clipped to 1
  const peaks = computeOverview(mkBuf(l, r), 512);
  assert.equal(peaks.length, 1024);
  assert.equal(peaks[128 * 2], 0.75);
  assert.equal(peaks[128 * 2 + 1], 0);
  assert.equal(peaks[511 * 2 + 1], 0.5);
  assert.equal(peaks[511 * 2], 0);
  assert.equal(peaks[1], 1, 'clamped to 1');
  assert.ok(peaks.every((v) => v >= 0 && v <= 1));

  // mono: L = R
  const m = new Float32Array(1024);
  m.fill(0.25, 512);
  const mp = computeOverview(mkBuf(m), 4);
  assert.deepEqual(Array.from(mp), [0, 0, 0, 0, 0.25, 0.25, 0.25, 0.25]);

  // a constant sine's envelope is flat, and every bin sees its own slice
  const sine = new Float32Array(44100);
  for (let i = 0; i < sine.length; i++) sine[i] = 0.6 * Math.sin(i * 0.05);
  const sp = computeOverview(mkBuf(sine, sine), 64); // 689 samples per bin, several periods each
  assert.ok(sp.every((v) => v > 0.59 && v <= 0.6001));

  // fewer samples than bins and an empty buffer do not throw
  assert.equal(computeOverview(mkBuf(new Float32Array(3).fill(0.5)), 8).length, 16);
  assert.ok(computeOverview(mkBuf(new Float32Array(0)), 8).every((v) => v === 0));

  // time slicing: a tiny budget spreads the work over many slices and the result is identical
  let t = 0;
  const job = createOverviewJob(mkBuf(l, r), 512, () => (t += 1)); // every clock read costs 1 ms
  let slices = 1;
  while (!job.step(4)) slices++;
  assert.ok(slices > 50, `sliced (${slices})`);
  assert.deepEqual(job.out, peaks);

  // async: yields between slices, honours cancel
  let scheduled = 0;
  let clock = 0;
  const viaIdle = await computeOverviewAsync(mkBuf(l, r), 512, {
    schedule: (fn) => { scheduled++; setTimeout(fn, 0); }, budgetMs: 2, now: () => (clock += 1),
  });
  assert.ok(scheduled > 10);
  assert.deepEqual(viaIdle, peaks);
  let stop = false;
  const cancelled = await computeOverviewAsync(mkBuf(l, r), 512, { schedule: (fn) => { stop = true; setTimeout(fn, 0); }, cancelled: () => stop });
  assert.equal(cancelled, null);
}

// -- core sync: playlist, overview, no reset on seek -------------------------------------------------
{
  const log = [];
  const core = {
    reset: () => log.push(['reset']),
    setPlaylist: (items, cur) => log.push(['playlist', items.map((i) => `${i.title}:${i.duration}`).join(','), cur]),
    setOverview: (peaks, n) => log.push(['overview', peaks.length, n]),
  };
  const buf = (d) => ({ duration: d, length: 4096, numberOfChannels: 1, getChannelData: () => new Float32Array(4096).fill(0.5) });
  const engine = new Engine({ onContext: () => {} });
  const playlist = new Playlist();
  playlist.items.length = 1;
  playlist.ensureBuffer = async (item) => {
    item.buffer = item.buffer || buf(item.kind === 'demo' ? 10 : 4);
    item.duration = item.buffer.duration;
    return item.buffer;
  };
  playlist.items.push({ id: 80, kind: 'file', title: 'b', label: 'b', buffer: null, duration: 4, status: 'ready' });
  const player = new Player({ engine, core, playlist });
  const pl = () => log.filter((e) => e[0] === 'playlist');
  assert.equal(pl().length, 1, 'sent at construction');
  assert.equal(pl()[0][2], 0);

  player.refresh();
  assert.equal(pl().length, 1, 'unchanged list is not re-sent');

  player.playIndex(1);
  await new Promise((r) => setTimeout(r, 20));
  assert.equal(player.index, 1);
  assert.equal(pl().at(-1)[2], 1, 'current index follows');
  assert.deepEqual(log.filter((e) => e[0] === 'overview'), [['overview', 1024, 512]]);
  assert.ok(playlist.items[1].overview, 'cached on the item');

  // back to the cached track: sent again at once, nothing recomputed
  player.playIndex(0);
  await new Promise((r) => setTimeout(r, 20));
  player.playIndex(1);
  await new Promise((r) => setTimeout(r, 20));
  const ovs = log.filter((e) => e[0] === 'overview');
  assert.equal(ovs.length, 3);
  assert.equal(playlist.items[1].overview.length, 1024);

  // title / duration change re-sends; add and remove re-send
  playlist.items[1].duration = 5;
  player.refresh();
  assert.match(pl().at(-1)[1], /b:5$/);
  const n = pl().length;
  player.removeAt(1);
  assert.equal(pl().length, n + 1);

  // a track switched away before its overview is ready never reaches the core
  playlist.items.push({ id: 81, kind: 'file', title: 'c', label: 'c', buffer: null, duration: 4, status: 'ready' });
  const before = log.filter((e) => e[0] === 'overview').length;
  player.playIndex(1);
  player.playIndex(0);
  await new Promise((r) => setTimeout(r, 20));
  const after = log.filter((e) => e[0] === 'overview');
  assert.equal(after.length - before, 1, 'only the track that stayed current');

  // seeking does not reset the core
  const resets = log.filter((e) => e[0] === 'reset').length;
  player.seekTo(2);
  player.seekBy(1);
  assert.equal(log.filter((e) => e[0] === 'reset').length, resets);

  // forced re-send after the core is re-created
  const pn = pl().length;
  const on = log.filter((e) => e[0] === 'overview').length;
  player.syncCore();
  assert.equal(pl().length, pn + 1);
  assert.equal(log.filter((e) => e[0] === 'overview').length, on + 1);
}

console.log('engine.test: OK');
