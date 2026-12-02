// Node test: ArchetypePicker against a minimal fake DOM and a fake ABI v2 core.
// Run: node web/tests/picker.test.mjs
import assert from 'node:assert/strict';
import { ArchetypePicker } from '../src/ui/archetype-picker.js';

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

console.log('picker.test: OK');
