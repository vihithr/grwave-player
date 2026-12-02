// Archetype selector (C-01..C-04), Contest toggle, deck state attributes and the
// aria-live announcements.
//
// Per-frame cost: update() reads two small views from the core and compares integers.
// The DOM is written only when the archetype, state or contest mode actually changes.
//
// Semantics:
//   - Picking an archetype (click or keys 1-4) is a manual pick: Contest Mode turns off and
//     the archetype stays until changed.
//   - Contest Mode (button or key C) keeps the current archetype and lets the core rotate it;
//     the selector follows whatever the core reports through stage().
//   - On a core without ABI v2 the selection is local only (the deck still changes accent).

import { ARCHETYPES, PALETTE, STATE_NAMES, applyArchetypeCss } from '../render/palettes.js';

export const CONTEST_PERIOD_S = 32;
const ANNOUNCE_GAP_MS = 2000;
const LOCAL_HOLD_MS = 150;

export class ArchetypePicker {
  /**
   * @param {Document} doc
   * @param {object} core wasm-core / mock-core interface
   * @param {{now?: () => number, palette?: object}} [opts]
   */
  constructor(doc, core, opts = {}) {
    this.doc = doc;
    this.core = core;
    this.now = opts.now || (() => performance.now());
    this.palette = opts.palette || PALETTE;
    const $ = (id) => doc.getElementById(id);
    this.chassis = $('chassis');
    this.group = $('archetype-picker');
    this.buttons = Array.from(this.group.querySelectorAll('.opt'));
    this.btnContest = $('btn-contest');
    this.note = $('entity-note');
    this.stateName = $('state-name');
    this.live = $('announce');

    this.archetype = 0;
    this.state = 0;
    this.contest = false;

    this._holdUntil = 0;
    this._lastAnnounce = -Infinity;
    this._announcedArch = 0;
    this._announcedState = 0;
    this._announcedContest = 0;
    this._pArch = -1;
    this._pState = -1;
    this._pContest = -1;

    this.group.addEventListener('click', (e) => {
      const b = e.target.closest('.opt');
      if (b) this.select(Number(b.dataset.id));
    });
    this.btnContest.addEventListener('click', () => this.toggleContest());
    doc.addEventListener('keydown', (e) => this._onKey(e));

    this._paintArchetype();
    this._paintContest();
    this._paintState();
  }

  // -- user actions -------------------------------------------------------

  /** Manual pick: leaves Contest Mode and holds the archetype. */
  select(id) {
    if (!(id >= 0 && id < ARCHETYPES.length)) return;
    this._holdUntil = this.now() + LOCAL_HOLD_MS;
    const wasContest = this.contest;
    this.contest = false;
    this.core.setContest(false, CONTEST_PERIOD_S);
    this.core.setArchetype(id);
    if (wasContest) this._paintContest();
    this._queueContest();
    this._setArchetype(id);
  }

  toggleContest() {
    this._holdUntil = this.now() + LOCAL_HOLD_MS;
    this.contest = !this.contest;
    this.core.setContest(this.contest, CONTEST_PERIOD_S);
    this._paintContest();
    this._queueContest();
  }

  _onKey(e) {
    if (e.defaultPrevented || e.ctrlKey || e.altKey || e.metaKey || e.repeat) return;
    const t = e.target;
    const tag = t && t.tagName;
    if (tag === 'TEXTAREA' || tag === 'SELECT' || (tag === 'INPUT' && t.type !== 'range' && t.type !== 'checkbox')) return;
    const k = e.key;
    if (k === '1' || k === '2' || k === '3' || k === '4') {
      e.preventDefault();
      this.select(Number(k) - 1);
    } else if (k === 'c' || k === 'C') {
      e.preventDefault();
      this.toggleContest();
    }
  }

  // -- per-frame sync -----------------------------------------------------

  /** Call once per frame after core.frame(). Writes the DOM only on change. */
  update(nowMs) {
    const core = this.core;
    let state = 0;
    let arch = this.archetype;
    let contest = this.contest;
    if (core.hasV2) {
      state = core.activation()[0] | 0;
      if (nowMs >= this._holdUntil) {
        const st = core.stage();
        arch = st[0] | 0;
        contest = (st[3] | 0) === 1;
      }
    }
    if (state < 0 || state > 3) state = 0;
    if (arch < 0 || arch >= ARCHETYPES.length) arch = 0;

    if (arch !== this.archetype) this._setArchetype(arch);
    if (contest !== this.contest) {
      this.contest = contest;
      this._paintContest();
      this._queueContest();
    }
    if (state !== this.state) {
      this.state = state;
      this._paintState();
      this._pState = state === this._announcedState ? -1 : state;
    }
    this._flush(nowMs);
  }

  // -- DOM writes (change only) --------------------------------------------

  _setArchetype(id) {
    this.archetype = id;
    this._paintArchetype();
    this._pArch = id === this._announcedArch ? -1 : id;
  }

  _paintArchetype() {
    const a = ARCHETYPES[this.archetype];
    this.chassis.dataset.archetype = a.code;
    applyArchetypeCss(this.archetype, this.palette, this.doc.documentElement);
    for (let i = 0; i < this.buttons.length; i++) {
      this.buttons[i].setAttribute('aria-pressed', String(i === this.archetype));
    }
    this.note.textContent = a.note;
  }

  _paintContest() {
    this.btnContest.setAttribute('aria-pressed', String(this.contest));
    this.chassis.dataset.mode = this.contest ? 'contest' : 'manual';
  }

  _paintState() {
    const name = STATE_NAMES[this.state];
    this.chassis.dataset.state = name;
    this.stateName.textContent = name;
  }

  // -- aria-live: at most one announcement per ANNOUNCE_GAP_MS ----------------

  _queueContest() {
    const v = this.contest ? 1 : 0;
    this._pContest = v === this._announcedContest ? -1 : v;
  }

  _flush(nowMs) {
    if (this._pArch < 0 && this._pState < 0 && this._pContest < 0) return;
    if (nowMs - this._lastAnnounce < ANNOUNCE_GAP_MS) return;
    const parts = [];
    if (this._pArch >= 0) {
      const a = ARCHETYPES[this._pArch];
      parts.push(`Entity ${a.code} ${a.name} on stage`);
      this._announcedArch = this._pArch;
    }
    if (this._pContest >= 0) {
      parts.push(this._pContest ? 'Contest mode on' : 'Contest mode off');
      this._announcedContest = this._pContest;
    }
    if (this._pState >= 0) {
      parts.push(`State ${STATE_NAMES[this._pState]}`);
      this._announcedState = this._pState;
    }
    this._pArch = this._pState = this._pContest = -1;
    this._lastAnnounce = nowMs;
    this.live.textContent = parts.join('. ');
  }
}
