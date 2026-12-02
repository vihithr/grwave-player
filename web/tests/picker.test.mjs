// Node test: ArchetypePicker, ScenePicker and the control Rail against a minimal fake DOM
// and fake cores.
// Run: node web/tests/picker.test.mjs
import assert from 'node:assert/strict';
import { ArchetypePicker } from '../src/ui/archetype-picker.js';
import { ScenePicker, PARAM_SHOW_MODE } from '../src/ui/scene-picker.js';
import { Rail, IDLE_MS } from '../src/ui/rail.js';

// -- fake DOM -------------------------------------------------------------
function makeEl(name) {
  const writes = { dataset: 0, text: 0, attr: 0 };
  const attrs = {};
  const listeners = {};
  const dataset = new Proxy({}, { set(t, k, v) { if (t[k] !== v) writes.dataset++; t[k] = v; return true; } });
  let text = '';
  return {
    name, writes, attrs, listeners, dataset,
    get textContent() { return text; },
    set textContent(v) { if (v !== text) writes.text++; text = v; },
    setAttribute(k, v) { if (attrs[k] !== v) writes.attr++; attrs[k] = v; },
    addEventListener(type, fn) { (listeners[type] ||= []).push(fn); },
    emit(type, ev) { for (const fn of listeners[type] || []) fn(ev); },
    children: [],
    querySelectorAll() { return this.children; },
  };
}
const chassis = makeEl('chassis');
const group = makeEl('group');
const opts = [0, 1, 2, 3].map((i) => { const b = makeEl(`opt${i}`); b.dataset.id = String(i); return b; });
group.children = opts;
const els = {
  chassis, 'archetype-picker': group, 'btn-contest': makeEl('contest'),
  'entity-note': makeEl('note'), 'state-name': makeEl('state'), announce: makeEl('live'),
};
const rootProps = {};
const doc = {
  getElementById: (id) => els[id],
  documentElement: { style: { setProperty: (k, v) => { rootProps[k] = v; } } },
  addEventListener(type, fn) { (this._l ||= {})[type] = fn; },
  key(k) {
    let prevented = false;
    this._l.keydown({ key: k, target: { tagName: 'BODY' }, preventDefault() { prevented = true; } });
    return prevented;
  },
};

// -- fake core ---------------------------------------------------------------
function makeCore(hasV2) {
  const act = new Float32Array(8);
  const stage = new Float32Array([0, 0, 1, 0, 0]);
  return {
    hasV2, act, st: stage, calls: [],
    setArchetype(id) { this.calls.push(['arch', id]); if (hasV2) stage[0] = id; },
    setContest(on, p) { this.calls.push(['contest', on, p]); if (hasV2) stage[3] = on ? 1 : 0; },
    activation() { return act; },
    stage() { return stage; },
  };
}

let t = 10000;
const core = makeCore(true);
const picker = new ArchetypePicker(doc, core, { now: () => t });

// initial paint matches the defaults and announces nothing
assert.equal(chassis.dataset.archetype, 'C-01');
assert.equal(chassis.dataset.state, 'DORMANT');
assert.equal(opts[0].attrs['aria-pressed'], 'true');
assert.equal(els.announce.textContent, '');
assert.match(rootProps['--accent'], /^#ff7a1a$/);

// steady frames write nothing
{
  const before = JSON.stringify([chassis.writes, els['state-name'].writes, els.announce.writes]);
  for (let f = 0; f < 120; f++) { t += 16; picker.update(t); }
  assert.equal(JSON.stringify([chassis.writes, els['state-name'].writes, els.announce.writes]), before, 'no DOM writes while nothing changes');
}

// keys 1-4 pick an archetype, leave contest, accent follows
assert.equal(doc.key('3'), true);
assert.deepEqual(core.calls.slice(-2), [['contest', false, 32], ['arch', 2]]);
assert.equal(chassis.dataset.archetype, 'C-03');
assert.equal(rootProps['--accent'], '#ff2a1a');
assert.equal(opts[2].attrs['aria-pressed'], 'true');
assert.equal(opts[0].attrs['aria-pressed'], 'false');
t += 16; picker.update(t);
assert.equal(chassis.dataset.archetype, 'C-03', 'stays on the pick after the core reports it');

// first announcement goes out immediately (gap measured from -infinity)
assert.equal(els.announce.textContent, 'Entity C-03 TALISMAN on stage');

// state changes within 2 s are held, then announced once, latest value only
core.act[0] = 1; t += 16; picker.update(t);
assert.equal(chassis.dataset.state, 'AWAKE');
assert.equal(els['state-name'].textContent, 'AWAKE');
core.act[0] = 2; t += 100; picker.update(t);
assert.equal(chassis.dataset.state, 'MANIFEST');
assert.equal(els.announce.textContent, 'Entity C-03 TALISMAN on stage', 'throttled: still the old text');
t += 2000; picker.update(t);
assert.equal(els.announce.textContent, 'State MANIFEST');

// a state that returns to the announced one before the gap ends is never announced
const announcedWrites = els.announce.writes.text;
core.act[0] = 3; t += 2100; picker.update(t); // announced POSSESSED
assert.equal(els.announce.textContent, 'State POSSESSED');
core.act[0] = 2; t += 16; picker.update(t); // queued
core.act[0] = 3; t += 16; picker.update(t); // back to announced -> dropped
t += 3000; picker.update(t);
assert.equal(els.announce.textContent, 'State POSSESSED');
assert.equal(els.announce.writes.text, announcedWrites + 1);

// contest: key C toggles, the selector follows the core's rotation
core.act[0] = 0; t += 100; picker.update(t);
assert.equal(doc.key('c'), true);
assert.deepEqual(core.calls.slice(-1), [['contest', true, 32]]);
assert.equal(els['btn-contest'].attrs['aria-pressed'], 'true');
assert.equal(chassis.dataset.mode, 'contest');
t += 500; picker.update(t); // past the local hold
core.st[0] = 3; // the core's director switched the archetype
t += 16; picker.update(t);
assert.equal(chassis.dataset.archetype, 'C-04');
assert.equal(opts[3].attrs['aria-pressed'], 'true');
// contest turned off by the core (e.g. other host) is mirrored
core.st[3] = 0; t += 16; picker.update(t);
assert.equal(els['btn-contest'].attrs['aria-pressed'], 'false');

// a manual pick during contest turns contest off
doc.key('c');
assert.equal(core.st[3], 1);
doc.key('2');
assert.equal(core.st[3], 0);
assert.equal(els['btn-contest'].attrs['aria-pressed'], 'false');
assert.equal(chassis.dataset.archetype, 'C-02');

// non-matching keys and modified keys are ignored
assert.equal(doc.key('5'), false);
assert.equal(doc.key('x'), false);
doc._l.keydown({ key: '1', ctrlKey: true, target: { tagName: 'BODY' }, preventDefault() { assert.fail('ctrl+1 must not be handled'); } });
doc._l.keydown({ key: '1', target: { tagName: 'INPUT', type: 'text' }, preventDefault() { assert.fail('typing in a text field must not be handled'); } });

// click delegation
group.emit('click', { target: { closest: () => ({ dataset: { id: '0' } }) } });
assert.equal(chassis.dataset.archetype, 'C-01');

// out-of-range values from a bad core fall back safely
core.act[0] = NaN; core.st[0] = 99; t += 500; picker.update(t);
assert.equal(chassis.dataset.state, 'DORMANT');
assert.equal(chassis.dataset.archetype, 'C-01');

// ABI v1 core: the selector is local and activation stays DORMANT
{
  const old = makeCore(false);
  const p = new ArchetypePicker(doc, old, { now: () => t });
  p.select(3);
  t += 1000; p.update(t);
  assert.equal(chassis.dataset.archetype, 'C-04', 'local selection is not overwritten by idle stage()');
  assert.equal(chassis.dataset.state, 'DORMANT');
}

// -- ScenePicker -------------------------------------------------------------------
{
  const make = (id) => Object.assign(makeEl(id), {
    hidden: true, value: '', options: [],
    append(o) { this.options.push(o); },
  });
  const sEls = { chassis: makeEl('chassis'), 'scene-group': make('g'), 'scene-select': make('sel'), 'btn-show': make('show') };
  const sDoc = {
    getElementById: (id) => sEls[id],
    createElement: () => ({ value: '', textContent: '' }),
    addEventListener(type, fn) { (this._l ||= {})[type] = fn; },
    key(k, extra = {}) { let pv = false; this._l.keydown({ key: k, target: { tagName: 'BODY' }, preventDefault() { pv = true; }, ...extra }); return pv; },
  };
  // no scene ABI: the group and SHOW stay hidden and keys pass through
  const bare = new ScenePicker({ ...sDoc, addEventListener() {} }, {});
  assert.equal(bare.count, 0);
  assert.equal(sEls['scene-group'].hidden, true);
  assert.equal(sEls['btn-show'].hidden, true);

  const sc = {
    cur: 0, showOn: false, calls: [],
    sceneCount: () => 3, sceneName: (i) => ['TELEMETRY', 'CANDLE CIRCLE', 'GATE'][i],
    setScene(i) { this.calls.push(['scene', i]); this.cur = i; },
    scene() { return this.cur; },
    setShow(on) { this.calls.push(['show', on]); this.showOn = on; },
    show() { return this.showOn; },
  };
  let st = 0;
  const sp = new ScenePicker(sDoc, sc, { now: () => st });
  assert.equal(sEls['scene-group'].hidden, false);
  assert.equal(sEls['btn-show'].hidden, false);
  assert.deepEqual(sEls['scene-select'].options.map((o) => o.textContent), ['TELEMETRY', 'CANDLE CIRCLE', 'GATE']);
  // S cycles scenes and wraps
  assert.equal(sDoc.key('s'), true);
  assert.deepEqual(sc.calls.at(-1), ['scene', 1]);
  assert.equal(sEls['scene-select'].value, '1');
  sDoc.key('S'); sDoc.key('s');
  assert.deepEqual(sc.calls.at(-1), ['scene', 0]);
  // Show Mode: the select follows the core's cuts
  sEls['btn-show'].emit('click');
  assert.deepEqual(sc.calls.at(-1), ['show', true]);
  assert.equal(sEls['btn-show'].attrs['aria-pressed'], 'true');
  sc.cur = 2; st += 500; sp.update(st);
  assert.equal(sEls['scene-select'].value, '2');
  assert.equal(sEls.chassis.dataset.scene, '2');
  // a manual pick leaves Show Mode
  sEls['scene-select'].value = '1'; sEls['scene-select'].emit('change');
  assert.deepEqual(sc.calls.slice(-2), [['show', false], ['scene', 1]]);
  assert.equal(sEls['btn-show'].attrs['aria-pressed'], 'false');
  // modified keys are ignored
  assert.equal(sDoc.key('s', { ctrlKey: true }), false);

  // ABI v3 shape: showState() view + setParam(9) for Show Mode, sceneCode() in the label
  for (const k of ['scene-select', 'btn-show']) { sEls[k].options = []; sEls[k].hidden = true; sEls[k].listeners = {}; }
  const ss = new Float32Array(8);
  const params = [];
  const v3 = {
    sceneCount: () => 2, sceneName: (i) => ['TELEMETRY', 'GATE'][i], sceneCode: (i) => `S-0${i + 1}`,
    setScene(i) { ss[0] = i; }, showState: () => ss, setParam(id, v) { params.push([id, v]); },
  };
  const p3 = new ScenePicker(sDoc, v3, { now: () => st });
  assert.equal(sEls['scene-select'].options[1].textContent, 'S-02 GATE');
  sEls['btn-show'].emit('click');
  assert.deepEqual(params.at(-1), [PARAM_SHOW_MODE, 1]);
  ss[0] = 1; ss[3] = 1; st += 500; p3.update(st);
  assert.equal(p3.scene, 1);
  ss[3] = 0; st += 16; p3.update(st);
  assert.equal(sEls['btn-show'].attrs['aria-pressed'], 'false', 'Show Mode turned off by the core is mirrored');
}

// -- Rail: idle fade and drawer ---------------------------------------------------------
{
  let rt = 0;
  const win = { addEventListener(type, fn) { (this._l ||= {})[type] = fn; } };
  const node = (id) => Object.assign(makeEl(id), { hidden: false, focus() { rDoc.activeElement = this; }, contains: () => false });
  const rEls = {
    chassis: makeEl('chassis'), rail: node('rail'), stage: node('stage'), drawer: node('drawer'),
    'btn-list': node('list'), 'btn-drawer-close': node('close'), face: Object.assign(node('face'), { isConnected: true }), messages: Object.assign(node('msgs'), { childElementCount: 0 }),
  };
  rEls.drawer.hidden = true;
  const railKids = new Set([rEls['btn-list']]);
  rEls.rail.contains = (n) => railKids.has(n);
  rEls.drawer.contains = (n) => n === rEls['btn-drawer-close'];
  rEls.drawer.querySelector = () => null;
  const rDoc = {
    defaultView: win, body: { tagName: 'BODY' }, activeElement: null,
    getElementById: (id) => rEls[id],
    addEventListener(type, fn) { (this._l ||= {})[type] = fn; },
    key(k) { let pv = false; this._l.keydown({ key: k, target: { tagName: 'BODY' }, preventDefault() { pv = true; } }); return pv; },
  };
  rDoc.activeElement = rDoc.body;
  const rail = new Rail(rDoc, { now: () => rt });
  const C = rEls.chassis;

  rt = IDLE_MS - 1; rail.update(rt);
  assert.equal(rail.idle, false, 'not idle before the timeout');
  rt = IDLE_MS; rail.update(rt);
  assert.equal(C.dataset.idle, 'true', 'fades after IDLE_MS');
  win._l.pointermove({}); 
  assert.equal(C.dataset.idle, 'false', 'any pointer activity wakes it');

  // keyboard focus inside the rail pins it; pointer focus does not
  rEls['btn-list'].focus();
  rDoc.key('Tab');
  rt += IDLE_MS * 3; rail.update(rt);
  assert.equal(rail.idle, false, 'keyboard focus in the rail never fades');
  win._l.pointerdown({});
  rt += IDLE_MS; rail.update(rt);
  assert.equal(rail.idle, true, 'focus left by a click does not pin the rail');

  // L opens the drawer, which pins the rail; Esc closes it and returns focus to LIST
  assert.equal(rDoc.key('l'), true);
  assert.equal(rEls.drawer.hidden, false);
  assert.equal(C.dataset.drawer, 'open');
  assert.equal(rEls['btn-list'].attrs['aria-expanded'], 'true');
  assert.equal(rDoc.activeElement, rEls['btn-drawer-close'], 'focus moves into the drawer');
  rt += IDLE_MS * 4; rail.update(rt);
  assert.equal(rail.idle, false, 'never fades with the drawer open');
  assert.equal(rDoc.key('Escape'), true);
  assert.equal(rEls.drawer.hidden, true);
  assert.equal(rDoc.activeElement, rEls['btn-list']);
  assert.equal(rDoc.key('Escape'), false, 'Esc with the drawer closed is not consumed');
  // opened by L with nothing focused: Esc hands focus to the face canvas, so Enter then plays
  rDoc.activeElement = rDoc.body;
  rDoc.key('l');
  rDoc.key('Escape');
  assert.equal(rDoc.activeElement, rEls.face, 'focus goes to the face, not the LIST button');
  // a press on the stage closes an open drawer
  rDoc.key('L');
  rEls.stage.emit('pointerdown');
  assert.equal(rEls.drawer.hidden, true);
  // a visible message pins the rail
  win._l.pointerdown({});
  rEls.messages.childElementCount = 1;
  rt += IDLE_MS * 2; rail.update(rt);
  assert.equal(rail.idle, false);
}

// -- CanvasInput: hitTest dispatch ----------------------------------------------------------------
{
  const { CanvasInput, dispatchHit, playSelected } = await import('../src/ui/canvas-input.js');
  const calls = [];
  const mkPlayer = (over = {}) => ({
    index: 1, cue: -1, loading: false, items: [{}, {}, {}],
    play: () => calls.push(['resume']),
    engine: { buffer: {}, duration: 200 },
    playIndex: (i) => calls.push(['play', i]),
    togglePlay: () => calls.push(['toggle']),
    seekTo: (s) => calls.push(['seek', s]),
    ...over,
  });
  const pageCalls = [];
  const mcore = { pageBy: (d) => pageCalls.push(d) };

  assert.equal(dispatchHit({ kind: 'track', index: 2, t: 0 }, mkPlayer(), mcore), 'track');
  assert.deepEqual(calls.splice(0), [['play', 2]]);
  dispatchHit({ kind: 'track', index: 1, t: 0 }, mkPlayer(), mcore);
  assert.deepEqual(calls.splice(0), [['toggle']], 'the loaded track toggles play / pause');
  dispatchHit({ kind: 'track', index: 1, t: 0 }, mkPlayer({ engine: { buffer: null, duration: 0 } }), mcore);
  assert.deepEqual(calls.splice(0), [['play', 1]], 'nothing loaded: play it');
  assert.equal(dispatchHit({ kind: 'track', index: 9, t: 0 }, mkPlayer(), mcore), 'none', 'index out of range');
  assert.equal(dispatchHit({ kind: 'seek', index: -1, t: 0.25 }, mkPlayer(), mcore), 'seek');
  assert.deepEqual(calls.splice(0), [['seek', 50]]);
  dispatchHit({ kind: 'seek', index: -1, t: 7 }, mkPlayer(), mcore);
  assert.deepEqual(calls.splice(0), [['seek', 200]], 't is clamped to 0..1');
  assert.equal(dispatchHit({ kind: 'seek', index: -1, t: 0.5 }, mkPlayer({ engine: { buffer: null, duration: 0 } }), mcore), 'none');
  assert.equal(dispatchHit({ kind: 'page', index: -1, t: 0 }, mkPlayer(), mcore), 'page');
  dispatchHit({ kind: 'page', index: 1, t: 0 }, mkPlayer(), mcore);
  assert.deepEqual(pageCalls, [-1, 1]);
  assert.equal(dispatchHit({ kind: 'page', index: 1, t: 0 }, mkPlayer(), {}), 'none', 'core without pageBy');
  assert.equal(dispatchHit({ kind: 'none', index: -1, t: 0 }, mkPlayer(), mcore), 'none');
  assert.equal(dispatchHit(null, mkPlayer(), mcore), 'none');
  assert.deepEqual(calls, []);

  // wiring: CSS px relative to the canvas, one hover test per frame, no hitTest => inert
  const canvas = makeEl('canvas');
  canvas.getBoundingClientRect = () => ({ left: 100, top: 50 });
  canvas.style = {};
  const hits = [];
  const hcore = { hitTest: (x, y) => { hits.push([x, y]); return x < 50 ? { kind: 'track', index: 2, t: 0 } : { kind: 'none', index: -1, t: 0 }; } };
  const input = new CanvasInput(canvas, hcore, mkPlayer());
  canvas.emit('click', { clientX: 130, clientY: 80 });
  assert.deepEqual(hits.splice(0), [[30, 30]]);
  assert.deepEqual(calls.splice(0), [['play', 2]]);
  canvas.emit('pointermove', { clientX: 110, clientY: 60, pointerType: 'mouse' });
  canvas.emit('pointermove', { clientX: 120, clientY: 70, pointerType: 'mouse' });
  assert.deepEqual(hits, [], 'moves only record the point');
  input.update();
  assert.deepEqual(hits.splice(0), [[20, 20]], 'one test per frame, latest point');
  assert.equal(canvas.dataset.hit, 'true');
  input.update();
  assert.deepEqual(hits, [], 'no move, no test');
  canvas.emit('pointermove', { clientX: 300, clientY: 70, pointerType: 'mouse' });
  input.update();
  assert.equal(canvas.dataset.hit, undefined);
  canvas.emit('pointermove', { clientX: 110, clientY: 70, pointerType: 'touch' });
  input.update();
  assert.equal(hits.length, 1, 'touch moves are ignored (only the mouse move above was tested)');
  let prevented = false;
  canvas.emit('keydown', { key: 'Enter', preventDefault() { prevented = true; } });
  assert.deepEqual(calls.splice(0), [['resume']], 'Enter plays the loaded track (never pauses it)');
  assert.ok(prevented);
  // Enter plays the cue (a track imported while another one played), else loads the current one
  playSelected(mkPlayer({ cue: 2 }));
  assert.deepEqual(calls.splice(0), [['play', 2]]);
  playSelected(mkPlayer({ cue: -1, engine: { buffer: null, duration: 0 } }));
  assert.deepEqual(calls.splice(0), [['play', 1]]);
  playSelected(mkPlayer({ cue: 1 }));
  assert.deepEqual(calls.splice(0), [['resume']], 'a cue on the current track just plays it');
  // + SUMMON: the add cell opens the host's picker, and is inert without one
  let opened = 0;
  assert.equal(dispatchHit({ kind: 'add', index: -1, t: 0 }, mkPlayer(), mcore, () => opened++), 'add');
  assert.equal(opened, 1);
  assert.equal(dispatchHit({ kind: 'add', index: -1, t: 0 }, mkPlayer(), mcore), 'none');
  const addCanvas = makeEl('c3');
  addCanvas.getBoundingClientRect = () => ({ left: 0, top: 0 });
  new CanvasInput(addCanvas, { hitTest: () => ({ kind: 'add', index: -1, t: 0 }) }, mkPlayer(), { onAdd: () => opened++ });
  addCanvas.emit('click', { clientX: 5, clientY: 5 });
  assert.equal(opened, 2, 'a click on + SUMMON opens the picker');
  assert.deepEqual(calls, []);
  const inert = new CanvasInput(makeEl('c2'), {}, mkPlayer());
  inert.canvas.getBoundingClientRect = () => ({ left: 0, top: 0 });
  inert.canvas.emit('click', { clientX: 1, clientY: 1 });
  inert.update();
  assert.deepEqual(calls, []);
}

console.log('picker.test: OK');
