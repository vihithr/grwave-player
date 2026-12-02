// Player: glue between Playlist, Engine and Core. Owns track selection, loading
// state and the "clean reset" rules (stop / track change / natural end -> core.reset()).

import { STATE } from './audio/engine.js';

export class Player {
  constructor({ engine, core, playlist }) {
    this.engine = engine;
    this.core = core;
    this.playlist = playlist;
    this.index = 0;
    this.loading = false;
    this._token = 0;
    this._listeners = new Set();
    this._messageListeners = new Set();
    engine.onEnded = () => this._onEnded();
  }

  // -- observation --------------------------------------------------------

  onChange(fn) { this._listeners.add(fn); return () => this._listeners.delete(fn); }
  onMessage(fn) { this._messageListeners.add(fn); return () => this._messageListeners.delete(fn); }
  _emit() { for (const fn of this._listeners) fn(); }
  notify(text, kind = 'info') { for (const fn of this._messageListeners) fn(text, kind); }

  get items() { return this.playlist.items; }
  get current() { return this.playlist.items[this.index] || null; }

  /** 'loading' | 'stopped' | 'playing' | 'paused' */
  get status() {
    if (this.loading) return 'loading';
    return this.engine.state === STATE.PLAYING ? 'playing' : this.engine.state === STATE.PAUSED ? 'paused' : 'stopped';
  }

  get title() {
    return this.current ? this.current.title : '';
  }

  // -- transport ----------------------------------------------------------

  /** Must run synchronously inside the click/keydown handler (autoplay policy). */
  _wake() {
    this.engine.ensureContext();
    this.engine.resume();
  }

  play() {
    if (this.loading || this.engine.state === STATE.PLAYING) return;
    try {
      this._wake();
    } catch (e) {
      this.notify(String(e.message || e), 'error');
      return;
    }
    if (this.engine.buffer) {
      this.engine.play();
      this._emit();
    } else {
      this.playIndex(this.index);
    }
  }

  pause() {
    if (this.engine.pause()) this._emit();
  }

  togglePlay() {
    if (this.engine.state === STATE.PLAYING) this.pause();
    else this.play();
  }

  stop() {
    this._token++;
    this.loading = false;
    this.engine.stop();
    this.core.reset();
    this._emit();
  }

  next() {
    const n = this._playableAfter(this.index);
    if (n >= 0) this.playIndex(n);
  }

  prev() {
    if (this.engine.buffer && this.engine.position > 3) {
      this.engine.seek(0);
      this._emit();
      return;
    }
    for (let i = this.index - 1; i >= 0; i--) {
      if (this._playable(this.items[i])) { this.playIndex(i); return; }
    }
    if (this.engine.buffer) this.engine.seek(0);
    this._emit();
  }

  seekTo(seconds) {
    if (!this.engine.buffer) return;
    this.engine.seek(seconds);
    this._emit();
  }

  seekBy(delta) {
    if (!this.engine.buffer) return;
    this.seekTo(this.engine.position + delta);
  }

  setVolume(v) {
    this.engine.setVolume(v);
    this._emit();
  }

  volumeBy(delta) {
    this.setVolume(Math.round((this.engine.volume + delta) * 100) / 100);
  }

  toggleMute() {
    this.engine.setMuted(!this.engine.muted);
    this._emit();
  }

  // -- playlist -----------------------------------------------------------

  _playable(item) {
    return !!item && item.status === 'ready';
  }

  _playableAfter(from) {
    for (let i = from + 1; i < this.items.length; i++) if (this._playable(this.items[i])) return i;
    return -1;
  }

  /** Select + load + play an item. Safe against rapid repeated calls (latest wins). */
  async playIndex(i, { autoplay = true } = {}) {
    const item = this.items[i];
    if (!this._playable(item)) return;
    const token = ++this._token;
    try {
      this._wake();
    } catch (e) {
      this.notify(String(e.message || e), 'error');
      return;
    }
    this.engine.unload();
    this.core.reset();
    this.index = i;
    this.loading = true;
    this._emit();
    let buffer;
    try {
      buffer = await this.playlist.ensureBuffer(item, this.engine.ctx.sampleRate);
    } catch {
      if (token !== this._token) return;
      this.loading = false;
      this.notify(`${item.title}: could not be summoned (decode failed).`, 'error');
      this._emit();
      return;
    }
    if (token !== this._token) return;
    this.loading = false;
    this.engine.load(buffer);
    if (autoplay) this.engine.play();
    this._emit();
  }

  removeAt(i) {
    const item = this.items[i];
    if (!item || item.kind === 'demo') return;
    const wasCurrent = i === this.index;
    if (wasCurrent) {
      this._token++;
      this.loading = false;
      this.engine.unload();
      this.core.reset();
    }
    this.playlist.remove(i);
    if (i < this.index) this.index--;
    if (this.index >= this.items.length) this.index = Math.max(0, this.items.length - 1);
    this._emit();
  }

  /** "Exorcise": drop every imported file, keep the demo. */
  exorcise() {
    if (this.current?.kind !== 'demo') {
      this._token++;
      this.loading = false;
      this.engine.unload();
      this.core.reset();
      this.index = 0;
    }
    this.playlist.clear();
    this._emit();
  }

  /** Re-render observers after a background change (e.g. demo prefetch). */
  refresh() {
    this._emit();
  }

  addFiles(files) {
    const list = Array.from(files || []);
    if (!list.length) return Promise.resolve(0);
    return this.playlist.addFiles(list, {
      onError: (msg) => this.notify(msg, 'error'),
      onChange: () => this._emit(),
    });
  }

  _onEnded() {
    this.core.reset();
    const n = this._playableAfter(this.index);
    if (n >= 0) this.playIndex(n);
    else this._emit();
  }
}
