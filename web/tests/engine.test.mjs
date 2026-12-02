// Node test: Engine transport + Player flow against a fake Web Audio implementation.
// Run: node web/tests/engine.test.mjs
import assert from 'node:assert/strict';
import { Engine, STATE, volumeToGain } from '../src/audio/engine.js';
import { Player } from '../src/player.js';
import { Playlist } from '../src/audio/playlist.js';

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
  assert.equal(playlist.permanentCount, 4);
  assert.ok(playlist.items.slice(1).every((it) => it.kind === 'demo' && /\/audio\/pd-.+\.opus$/.test(it.url)));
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
}

console.log('engine.test: OK');
