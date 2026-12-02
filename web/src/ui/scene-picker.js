// Scene selector + Show Mode toggle (Phase 2b, ABI v3). Feature-detected on the core wrapper:
//
//   sceneCount() -> int, sceneName(i) -> string, setScene(i)   required; otherwise the group stays hidden
//   sceneCode(i) -> string                                      optional: "S-02" prefix in the option label
//   showState() -> [scene, prev, cut_t, show_mode, ...]         optional: grwave_show_state view
//   scene() -> int, show() -> bool                              optional: used when showState() is absent
//   setShow(on)                                                 optional; else setParam(PARAM_SHOW_MODE)
//                                                               when showState() exists
//
// Semantics mirror the archetype picker: a manual pick (select or key S) turns Show Mode off
// and holds the scene; Show Mode lets the core cut scenes and the select follows the core.

export const PARAM_SHOW_MODE = 9;
const LOCAL_HOLD_MS = 150;

const fn = (o, k) => typeof o[k] === 'function';

export class ScenePicker {
  /**
   * @param {Document} doc
   * @param {object} core
   * @param {{now?: () => number}} [opts]
   */
  constructor(doc, core, opts = {}) {
    this.doc = doc;
    this.core = core;
    this.now = opts.now || (() => performance.now());
    const $ = (id) => doc.getElementById(id);
    this.group = $('scene-group');
    this.select = $('scene-select');
    this.btnShow = $('btn-show');
    this.chassis = $('chassis');

    this.count = 0;
    this.scene = 0;
    this.showOn = false;
    this._holdUntil = 0;
    try {
      if (fn(core, 'sceneCount') && fn(core, 'sceneName') && fn(core, 'setScene')) {
        const n = core.sceneCount() | 0;
        this.count = n > 0 && n <= 64 ? n : 0;
      }
    } catch {
      this.count = 0;
    }
    this._setShow = null;
    if (this.count > 1) {
      if (fn(core, 'setShow')) this._setShow = (on) => core.setShow(on);
      else if (fn(core, 'showState') && fn(core, 'setParam')) this._setShow = (on) => core.setParam(PARAM_SHOW_MODE, on ? 1 : 0);
    }
    this.hasShow = !!this._setShow;

    if (this.count > 0) {
      for (let i = 0; i < this.count; i++) {
        const o = doc.createElement('option');
        o.value = String(i);
        let name = '';
        let code = '';
        try { name = String(core.sceneName(i) || ''); } catch { name = ''; }
        try { if (fn(core, 'sceneCode')) code = String(core.sceneCode(i) || ''); } catch { code = ''; }
        o.textContent = `${code ? `${code} ` : ''}${name || `SCENE ${i + 1}`}`;
        this.select.append(o);
      }
      this.group.hidden = false;
      this.select.addEventListener('change', () => this.pick(Number(this.select.value)));
      doc.addEventListener('keydown', (e) => this._onKey(e));
    }
    if (this.hasShow) {
      this.btnShow.hidden = false;
      this.btnShow.addEventListener('click', () => this.toggleShow());
    }
    this._paintScene();
    this._paintShow();
  }

  /** Manual pick: leaves Show Mode and holds the scene. */
  pick(i) {
    if (!(i >= 0 && i < this.count)) return;
    this._holdUntil = this.now() + LOCAL_HOLD_MS;
    if (this.showOn) {
      this.showOn = false;
      this._setShow(false);
      this._paintShow();
    }
    this.core.setScene(i);
    this.scene = i;
    this._paintScene();
  }

  next() {
    if (this.count > 0) this.pick((this.scene + 1) % this.count);
  }

  toggleShow() {
    if (!this.hasShow) return;
    this._holdUntil = this.now() + LOCAL_HOLD_MS;
    this.showOn = !this.showOn;
    this._setShow(this.showOn);
    this._paintShow();
  }

  _onKey(e) {
    if (e.defaultPrevented || e.ctrlKey || e.altKey || e.metaKey || e.repeat) return;
    const t = e.target;
    const tag = t && t.tagName;
    if (tag === 'TEXTAREA' || tag === 'SELECT' || (tag === 'INPUT' && t.type !== 'range' && t.type !== 'checkbox')) return;
    if (e.key === 's' || e.key === 'S') {
      e.preventDefault();
      this.next();
    }
  }

  /** Call once per frame after core.frame(). Writes the DOM only on change. */
  update(nowMs) {
    if (this.count === 0 || nowMs < this._holdUntil) return;
    const core = this.core;
    let s = this.scene;
    let on = this.showOn;
    if (fn(core, 'showState')) {
      const st = core.showState();
      s = st[0] | 0;
      on = (st[3] | 0) === 1;
    } else {
      if (fn(core, 'scene')) s = core.scene() | 0;
      if (fn(core, 'show')) on = !!core.show();
    }
    if (s >= 0 && s < this.count && s !== this.scene) {
      this.scene = s;
      this._paintScene();
    }
    if (this.hasShow && on !== this.showOn) {
      this.showOn = on;
      this._paintShow();
    }
  }

  _paintScene() {
    if (this.count === 0) return;
    const v = String(this.scene);
    if (this.select.value !== v) this.select.value = v;
    this.chassis.dataset.scene = v;
  }

  _paintShow() {
    this.btnShow.setAttribute('aria-pressed', String(this.showOn));
    this.chassis.dataset.show = this.showOn ? 'on' : 'off';
  }
}
