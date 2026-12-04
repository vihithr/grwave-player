// Player: glue between Playlist, Engine and Core. Owns track selection, loading
// state and the "clean reset" rules (stop / track change / natural end -> core.reset()).

import { STATE } from './audio/engine.js';
import { OVERVIEW_POINTS, computeOverviewAsync } from './audio/overview.js';
import { createSongMapJob, runSongMapJob, resampleForSongMap } from './audio/songmap.js';

export class Player {
  constructor({ engine, core, playlist }) {
    this.engine = engine;
    this.core = core;
    this.playlist = playlist;
    this.index = 0;
    this.cue = -1;           // imported track selected while another one plays (Enter plays it)
    this.loading = false;
    this._token = 0;
    this._listeners = new Set();
    this._messageListeners = new Set();
    this._playlistKey = '';
    this._songMapJob = null;
    this._songMap = null;
    this._songMapEnd = 'idle';
    engine.onEnded = () => this._onEnded();
    this._pushPlaylist();
  }

  // -- observation --------------------------------------------------------

  onChange(fn) { this._listeners.add(fn); return () => this._listeners.delete(fn); }
  onMessage(fn) { this._messageListeners.add(fn); return () => this._messageListeners.delete(fn); }
  _emit() {
    this._pushPlaylist();
    for (const fn of this._listeners) fn();
  }

  // -- core sync ----------------------------------------------------------
  // The core draws the track list and the overview bar. Wrapper methods are feature-detected
  // so an older core (or the offline mock) simply never receives them.

  /** Send the title/duration list and current index when any of them changed. */
  _pushPlaylist(force = false) {
    const core = this.core;
    if (typeof core.setPlaylist !== 'function') return;
    const items = this.items;
    let key = `${this.index}|${items.length}`;
    for (const it of items) key += `|${it.title}:${Math.round((it.duration || 0) * 1000)}`;
    if (!force && key === this._playlistKey) return;
    this._playlistKey = key;
    core.setPlaylist(items.map((it) => ({ title: it.title, duration: it.duration || 0 })), this.index);
  }

  /** Cached overview for the loaded track, else compute it in slices and send it once. Resolves when settled. */
  _pushOverview(item, buffer, token) {
    const core = this.core;
    if (typeof core.setOverview !== 'function' || !item || !buffer) return Promise.resolve();
    if (item.overview) { core.setOverview(item.overview, OVERVIEW_POINTS); return Promise.resolve(); }
    return computeOverviewAsync(buffer, OVERVIEW_POINTS, { cancelled: () => token !== this._token })
      .then((peaks) => {
        if (!peaks) return;
        item.overview = peaks;
        if (token === this._token && this.engine.buffer === buffer) core.setOverview(peaks, OVERVIEW_POINTS);
      })
      .catch(() => {});
  }

  // -- song map -----------------------------------------------------------
  // After the overview, the decoded buffer is streamed to the core's song-map builder in idle time (4 ms slices).
  // Playback never waits for it; until the map is ready the core runs its fallback machine. Data only: nothing is drawn.

  /** {info, sections} once the job is done; null before, after a cancel or a failure. */
  get songMap() { return this._songMap; }
  /** 'idle' | 'running' | 'done' | 'failed' | 'cancelled' (the job's state, for the debug surface). */
  get songMapState() { return this._songMapJob ? this._songMapJob.state : this._songMapEnd; }

  /** Cancel a running job and drop the core's map (track change / stop / removal / new load). */
  _cancelSongMap() {
    const job = this._songMapJob;
    this._songMapJob = null;
    this._songMap = null;
    this._songMapEnd = 'idle';
    if (job) job.cancel();
    if (typeof this.core.songmapClear === 'function') this.core.songmapClear();
  }

  _startSongMap(buffer, token) {
    const core = this.core;
    if (typeof core.songmapBegin !== 'function' || !buffer) return;
    if (token !== this._token || this.engine.buffer !== buffer) return;
    this._cancelSongMap();
    // The analysis runs at one fixed rate on every device: the song map's sections depend on the frame grid, so a
    // 44.1 kHz and a 48 kHz decode of the same file would otherwise plan different states.
    resampleForSongMap(buffer).then((input) => {
      if (token !== this._token || this.engine.buffer !== buffer) return;
      this._runSongMap(input, core);
    });
  }

  _runSongMap(buffer, core) {
    const job = createSongMapJob(buffer, core);
    this._songMapJob = job;
    runSongMapJob(job).then((state) => {
      if (this._songMapJob !== job) return;
      this._songMapJob = null;
      this._songMapEnd = state;
      if (state === 'done') this._songMap = { info: core.songmapInfo(), sections: core.songmapSections() || [] };
    }).catch(() => { if (this._songMapJob === job) { this._songMapJob = null; this._songMapEnd = 'failed'; } });
  }

  /** Overview first, then the song map. */
  _analyse(item, buffer, token) {
    this._pushOverview(item, buffer, token).then(() => this._startSongMap(buffer, token));
  }

  /** Re-send everything the core holds from the host (the core was re-created or reset). */
  syncCore() {
    this._pushPlaylist(true);
    if (this.engine.buffer) this._analyse(this.current, this.engine.buffer, this._token);
  }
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
      // stop() cancels the job but keeps the buffer: restart the analysis for the replay.
      if (!this._songMapJob && !this._songMap && this._songMapEnd !== 'failed') this._startSongMap(this.engine.buffer, this._token);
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
    this._cancelSongMap();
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
    this.cue = -1;
    this._cancelSongMap();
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
    this._analyse(item, buffer, token);
    this._emit();
  }

  removeAt(i) {
    const item = this.items[i];
    if (!item || item.kind === 'demo') return;
    const wasCurrent = i === this.index;
    if (wasCurrent) {
      this._token++;
      this.loading = false;
      this._cancelSongMap();
      this.engine.unload();
      this.core.reset();
    }
    this.playlist.remove(i);
    if (i === this.cue) this.cue = -1;
    else if (i < this.cue) this.cue--;
    if (i < this.index) this.index--;
    if (this.index >= this.items.length) this.index = Math.max(0, this.items.length - 1);
    this._emit();
  }

  /** "Exorcise": drop every imported file, keep the demo. */
  exorcise() {
    if (this.current?.kind !== 'demo') {
      this._token++;
      this.loading = false;
      this._cancelSongMap();
      this.engine.unload();
      this.core.reset();
      this.index = 0;
    }
    this.playlist.clear();
    this.cue = -1;
    this._emit();
  }

  /** Re-render observers after a background change (e.g. demo prefetch). */
  refresh() {
    this._emit();
  }

  /**
   * Import files. Once the first new track has decoded it is selected: when nothing was playing it
   * plays; when a track is playing or paused, that one keeps going and the canvas list pages to the
   * new track instead (it becomes the cue that Enter on the face plays).
   */
  addFiles(files) {
    const list = Array.from(files || []);
    if (!list.length) return Promise.resolve(0);
    const start = this.items.length;
    const busy = this.loading || this.engine.state === STATE.PLAYING || this.engine.state === STATE.PAUSED;
    let selected = false;
    let first = start;
    const select = () => {
      if (selected) return;
      while (this.items[first] && this.items[first].status !== 'decoding' && !this._playable(this.items[first])) first++;
      const item = this.items[first];
      if (!item || item.status === 'decoding') return;
      selected = true;
      if (!busy && !this.loading && this.engine.state !== STATE.PLAYING) {
        this.playIndex(first);
        return;
      }
      this.cue = first;
      if (typeof this.core.showItem === 'function') this.core.showItem(first);
    };
    return this.playlist.addFiles(list, {
      onError: (msg) => this.notify(msg, 'error'),
      onChange: () => { this._emit(); select(); },
    });
  }

  _onEnded() {
    this.core.reset();
    const n = this._playableAfter(this.index);
    if (n >= 0) this.playIndex(n);
    else this._emit();
  }
}
