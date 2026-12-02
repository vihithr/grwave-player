// Control rail idle fade + playlist drawer (visual-design §0, §5).
//
// - The rail fades after IDLE_MS without pointer or key input and returns on any activity.
//   It never fades while it holds keyboard focus, while the pointer is over it, while a seek
//   drag is in progress or while the drawer is open. A click leaves focus on a button; that
//   pointer focus does not pin the rail, keyboard focus does.
// - The playlist drawer opens with L or the LIST button and closes with Esc, L, the close
//   button or a press on the stage. Focus moves into the drawer on open and back on close.
// - update(now) is polled once per frame: it compares numbers and writes the DOM only when
//   the idle flag flips.

export const IDLE_MS = 2500;

export class Rail {
  /**
   * @param {Document} doc
   * @param {{now?: () => number}} [opts]
   */
  constructor(doc, opts = {}) {
    this.doc = doc;
    this.now = opts.now || (() => performance.now());
    const $ = (id) => doc.getElementById(id);
    this.chassis = $('chassis');
    this.rail = $('rail');
    this.stage = $('stage');
    this.drawer = $('drawer');
    this.btnList = $('btn-list');
    this.btnClose = $('btn-drawer-close');
    this.messages = $('messages');

    this.idle = false;
    this.open = false;
    this.keyboard = false;   // last input was a key (focus inside the rail then pins it)
    this.hover = false;
    this.pressed = false;    // pointer held down on the rail (seek / volume drag)
    this._last = this.now();

    const wake = () => this.wake();
    const win = doc.defaultView;
    for (const type of ['pointermove', 'pointerdown', 'wheel', 'touchstart']) {
      win.addEventListener(type, (e) => { if (type !== 'pointermove') this.keyboard = false; wake(e); }, { passive: true });
    }
    doc.addEventListener('focusin', wake);
    doc.addEventListener('keydown', (e) => this._onKey(e));
    win.addEventListener('pointerup', () => { this.pressed = false; wake(); });
    win.addEventListener('pointercancel', () => { this.pressed = false; });
    this.rail.addEventListener('pointerenter', () => { this.hover = true; });
    this.rail.addEventListener('pointerleave', () => { this.hover = false; });
    this.rail.addEventListener('pointerdown', () => { this.pressed = true; });

    this.btnList.addEventListener('click', () => this.toggleDrawer());
    this.btnClose.addEventListener('click', () => this.closeDrawer());
    this.stage.addEventListener('pointerdown', () => { if (this.open) this.closeDrawer(false); });
  }

  /** Any user activity: show the rail and restart the idle timer. */
  wake() {
    this._last = this.now();
    if (this.idle) this._setIdle(false);
  }

  _pinned() {
    if (this.open || this.hover || this.pressed) return true;
    if (this.messages && this.messages.childElementCount > 0) return true; // keep errors readable
    const a = this.doc.activeElement;
    return this.keyboard && !!a && a !== this.doc.body && this.rail.contains(a);
  }

  /** Call once per frame. */
  update(nowMs) {
    if (this.idle) return;
    if (this._pinned()) { this._last = nowMs; return; }
    if (nowMs - this._last >= IDLE_MS) this._setIdle(true);
  }

  _setIdle(v) {
    this.idle = v;
    this.chassis.dataset.idle = String(v);
  }

  // -- drawer ----------------------------------------------------------------

  toggleDrawer() {
    if (this.open) this.closeDrawer();
    else this.openDrawer();
  }

  openDrawer() {
    if (this.open) return;
    // Where focus goes back on close: the element that had it (the LIST button when it was clicked),
    // else the face canvas, so Enter after Esc plays instead of re-opening the drawer (QA #15).
    const a = this.doc.activeElement;
    this._returnTo = a && a !== this.doc.body && a !== this.doc.documentElement ? a : this.doc.getElementById('face');
    this.open = true;
    this.drawer.hidden = false;
    this.chassis.dataset.drawer = 'open';
    this.btnList.setAttribute('aria-expanded', 'true');
    this.wake();
    const target = this.drawer.querySelector('.trk[aria-current="true"]') || this.btnClose;
    if (target && target.focus) target.focus();
  }

  /** @param {boolean} [restoreFocus] return focus to where it was before the drawer opened (default true) */
  closeDrawer(restoreFocus = true) {
    if (!this.open) return;
    const hadFocus = this.drawer.contains(this.doc.activeElement);
    this.open = false;
    this.drawer.hidden = true;
    this.chassis.dataset.drawer = 'closed';
    this.btnList.setAttribute('aria-expanded', 'false');
    if (restoreFocus || hadFocus) {
      const t = this._returnTo && this._returnTo.isConnected && !this.drawer.contains(this._returnTo) ? this._returnTo : this.btnList;
      if (t && t.focus) t.focus();
    }
    this._returnTo = null;
    this.wake();
  }

  _onKey(e) {
    this.keyboard = true;
    this.wake();
    if (e.defaultPrevented || e.ctrlKey || e.altKey || e.metaKey) return;
    if (e.key === 'Escape') {
      if (this.open) { e.preventDefault(); this.closeDrawer(); }
      return;
    }
    if (e.repeat) return;
    const t = e.target;
    const tag = t && t.tagName;
    if (tag === 'TEXTAREA' || tag === 'SELECT' || (tag === 'INPUT' && t.type !== 'range' && t.type !== 'checkbox')) return;
    if (e.key === 'l' || e.key === 'L') {
      e.preventDefault();
      this.toggleDrawer();
    }
  }
}
