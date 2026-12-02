// Pointer and key input on the face canvas.
//
// The core draws the track list, the overview bar and the page buttons, so only it knows what is under
// a point. core.hitTest(x, y) takes CSS px relative to the canvas and answers
// { kind: 'none'|'track'|'seek'|'page', index, t }; this module turns that into player calls:
//   track -> play that track (a click on the track already loaded toggles play / pause)
//   seek  -> seek to t * duration (never resets the core: it detects the jump itself)
//   page  -> core.pageBy(delta) when the core has it (delta = hit.index, +1 / -1)
//   add   -> onAdd(): the + SUMMON cell opens the host's file picker
// A core without hitTest (older WASM, offline mock) leaves the canvas inert.

export const HIT_NONE = Object.freeze({ kind: 'none', index: -1, t: 0 });

/** Enter on the face: plays the cue when one is set, else the current track (resumes it when loaded). */
export function playSelected(player) {
  const cue = player.cue;
  if (cue >= 0 && cue < player.items.length && cue !== player.index) { player.playIndex(cue); return; }
  if (player.engine.buffer && !player.loading) player.play();
  else player.playIndex(player.index);
}

/** Map one hit-test answer onto the player. Returns the kind that was acted on, or 'none'. */
export function dispatchHit(hit, player, core, onAdd = null) {
  if (!hit) return 'none';
  switch (hit.kind) {
    case 'track': {
      const i = hit.index | 0;
      if (i < 0 || i >= player.items.length) return 'none';
      if (i === player.index && player.engine.buffer && !player.loading) player.togglePlay();
      else player.playIndex(i);
      return 'track';
    }
    case 'seek': {
      const dur = player.engine.duration;
      if (!player.engine.buffer || !(dur > 0)) return 'none';
      const t = hit.t < 0 ? 0 : hit.t > 1 ? 1 : hit.t;
      player.seekTo(t * dur);
      return 'seek';
    }
    case 'page': {
      if (typeof core.pageBy !== 'function') return 'none';
      core.pageBy(hit.index < 0 ? -1 : 1);
      return 'page';
    }
    case 'add': {
      if (typeof onAdd !== 'function') return 'none';
      onAdd();   // opens the file picker: must stay inside the click handler (user activation)
      return 'add';
    }
    default:
      return 'none';
  }
}

export class CanvasInput {
  /**
   * @param {HTMLCanvasElement} canvas
   * @param {object} core
   * @param {import('../player.js').Player} player
   */
  constructor(canvas, core, player, { onAdd = null } = {}) {
    this.canvas = canvas;
    this.core = core;
    this.player = player;
    this.onAdd = onAdd;
    this._hover = null;      // last pointer position awaiting a hover test, or null
    this._cursor = '';

    canvas.addEventListener('click', (e) => this._onClick(e));
    canvas.addEventListener('pointermove', (e) => {
      if (e.pointerType === 'touch') return;
      this._hover = this._local(e);
    });
    canvas.addEventListener('pointerleave', () => { this._hover = null; this._setCursor(''); });
    canvas.addEventListener('keydown', (e) => this._onKey(e));
  }

  _canHit() {
    return typeof this.core.hitTest === 'function';
  }

  _local(e) {
    const r = this.canvas.getBoundingClientRect();
    return { x: e.clientX - r.left, y: e.clientY - r.top };
  }

  _onClick(e) {
    if (!this._canHit()) return;
    const { x, y } = this._local(e);
    dispatchHit(this.core.hitTest(x, y), this.player, this.core, this.onAdd);
  }

  /** Enter plays the cue (a track imported while another played), else the current track. */
  _onKey(e) {
    if (e.key !== 'Enter' || e.ctrlKey || e.altKey || e.metaKey || e.repeat) return;
    e.preventDefault();
    playSelected(this.player);
  }

  /** Once per frame: at most one hit test, only when the pointer moved. */
  update() {
    const p = this._hover;
    if (!p) return;
    this._hover = null;
    if (!this._canHit()) return;
    const hit = this.core.hitTest(p.x, p.y);
    this._setCursor(hit && hit.kind !== 'none' ? 'pointer' : '');
  }

  _setCursor(c) {
    if (c === this._cursor) return;
    this._cursor = c;
    if (c) this.canvas.dataset.hit = 'true';
    else delete this.canvas.dataset.hit;
  }
}
