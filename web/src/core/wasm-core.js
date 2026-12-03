// JS wrapper around the C ABI (grwave.h). Same interface as mock-core.js:
//
//   kind, windowSize, sampleRate
//   inputL, inputR            Float32Array views over core-owned input buffers (zero-copy)
//   drawList, drawLength      Float32Array view + valid float count (after frame())
//   strings, stringsLength    Uint8Array view + valid byte count (after frame())
//   setSampleRate(sr), setViewport(w, h, dpr), setLayout(id), setParam(id, v)
//   setTrackInfo(title, pos, dur), reset(), frame(dt, state)
//   bands(), peaks(), levels()   Float32Array views
//   hasV2                        true when the module exports the ABI v2 archetype/activation calls
//   setArchetype(id), setContest(on, periodS)
//   activation()  [state 0..3, reveal, surge, drive, energy, onset, hi_density, width]
//   stage()       [archetype, prev, transition_t, mode, turn_elapsed_s]
//   hasV3                        true when the module exports the ABI v3 scene / Show calls
//   sceneCount(), sceneName(i), sceneCode(i), setScene(i), setShow(on)
//   showState()   [scene, prev, cut_t, show_mode, scene_elapsed_s, phase 0 idle/1 boot/2 live/3 lost, phase_t, cuts, boundary_cuts]
//   hasV4                        true when the module exports the ABI v4 face calls
//   setOverview(peaks, points)   whole-track [peakL, peakR] pairs 0..1 (points 0 clears)
//   setPlaylist(items, current)  canvas track list, items [{title, duration}]
//   pageBy(delta)                turn the canvas list page (+1 / -1)
//   showItem(i)                  turn the canvas list to the page holding item i
//   hitTest(x, y)                {kind: 'none'|'track'|'seek'|'page'|'add', index, t} at CSS px
//   (reset() keeps the overview and the playlist; they are re-sent after a sample-rate change)
//   destroy()
//
// ABI v2 calls are feature-detected: on an ABI v1 module they are no-ops and activation() /
// stage() return the idle values (DORMANT, archetype 0, manual).

export const WINDOW_SIZE = 2048;
export const PARAM_CONTEST_MODE = 7;
export const PARAM_CONTEST_PERIOD = 8;
export const PARAM_SHOW_MODE = 9;
const TITLE_CAP = 256;
const DRAW_CAP_FLOATS = 131072;
const STRINGS_CAP = 8192;
const BAND_COUNT = 43;
const ACTIVATION_FLOATS = 8;
const STAGE_FLOATS = 5;
const SHOW_FLOATS = 9;
const OVERVIEW_MAX_POINTS = 1024;
const SONGMAP_CHUNK = 16384;        // GRWAVE_SONGMAP_CHUNK
const SONGMAP_MAX_SECTIONS = 128;   // GRWAVE_SONGMAP_MAX_SECTIONS
const PLAYLIST_BYTES = 16384;
const PLAYLIST_MAX_ITEMS = 256;
const HIT_KINDS = ['none', 'track', 'seek', 'page', 'add'];

// Shared idle values for cores without ABI v2. Never written.
const IDLE_ACTIVATION = new Float32Array(ACTIVATION_FLOATS);
const IDLE_STAGE = new Float32Array([0, 0, 1, 0, 0]);
const IDLE_SHOW = new Float32Array([0, 0, 1, 0, 0, 2, 0, 0, 0]);

export async function loadWasmCore({
  sampleRate = 44100,
  factory = null,
  moduleArg = {},
  moduleUrl = '../../wasm/grwave.js',
} = {}) {
  const create = factory || (await import(moduleUrl)).default;
  const m = await create(moduleArg);
  for (const fn of ['_grwave_create', '_grwave_frame', '_grwave_input_buffer', '_malloc']) {
    if (typeof m[fn] !== 'function') throw new Error(`WASM core is missing export ${fn}`);
  }
  const core = new WasmCore(m, sampleRate);
  // Self-check: first frame must produce a v1.x draw list.
  core.frame(0, 0);
  if (core.drawLength < 2 || (core.drawList[0] >>> 16) !== 1) {
    core.destroy();
    throw new Error('WASM core produced an unsupported draw list');
  }
  core.reset();
  return core;
}

export class WasmCore {
  constructor(m, sampleRate) {
    this.kind = 'wasm';
    this.windowSize = WINDOW_SIZE;
    this.sampleRate = 0;
    this.m = m;
    this.ctx = 0;
    this.hasV2 = typeof m._grwave_set_archetype === 'function'
      && typeof m._grwave_activation === 'function'
      && typeof m._grwave_stage === 'function';
    this.hasV3 = typeof m._grwave_set_scene === 'function'
      && typeof m._grwave_scene_count === 'function'
      && typeof m._grwave_scene_name === 'function'
      && typeof m._grwave_show_state === 'function';
    this.hasV4 = typeof m._grwave_set_overview === 'function'
      && typeof m._grwave_overview_buffer === 'function'
      && typeof m._grwave_set_playlist === 'function'
      && typeof m._grwave_playlist_buffer === 'function'
      && typeof m._grwave_playlist_page === 'function'
      && typeof m._grwave_hit_test === 'function';
    this._sceneNames = null;
    this.titlePtr = m._malloc(TITLE_CAP);
    this._title = null;
    this._cfg = { w: 640, h: 360, dpr: 1, layout: 0, params: [], archetype: 0, scene: 0 };
    this._views = {};
    this.drawList = new Float32Array(0);
    this.drawLength = 0;
    this.strings = new Uint8Array(0);
    this.stringsLength = 0;
    this._dlPtr = -1;
    this._stPtr = -1;
    this._create(sampleRate);
  }

  _create(sampleRate) {
    const m = this.m;
    if (this.ctx) m._grwave_destroy(this.ctx);
    this.ctx = m._grwave_create(sampleRate | 0, WINDOW_SIZE);
    if (!this.ctx) throw new Error('grwave_create failed');
    this.sampleRate = sampleRate;
    this._views = {};
    this._dlPtr = -1;
    this._stPtr = -1;
    const pl = m._grwave_input_buffer(this.ctx, 0) >> 2;
    const pr = m._grwave_input_buffer(this.ctx, 1) >> 2;
    this.inputL = m.HEAPF32.subarray(pl, pl + WINDOW_SIZE);
    this.inputR = m.HEAPF32.subarray(pr, pr + WINDOW_SIZE);
    // Re-apply remembered configuration (matters when the sample rate changes).
    const c = this._cfg;
    m._grwave_set_viewport(this.ctx, c.w, c.h, c.dpr);
    m._grwave_set_layout(this.ctx, c.layout);
    for (let id = 0; id < c.params.length; id++) {
      if (c.params[id] !== undefined) m._grwave_set_param(this.ctx, id, c.params[id]);
    }
    if (this.hasV2) m._grwave_set_archetype(this.ctx, c.archetype);
    if (this.hasV3) m._grwave_set_scene(this.ctx, c.scene);
    // ABI v4 data lives in the context: re-send it to the new one.
    if (c.overview) this._applyOverview();
    if (c.playlist) this._applyPlaylist();
    this._title = null;
  }

  /** Re-create the analysis context when the AudioContext runs at a different rate. */
  setSampleRate(sampleRate) {
    if (sampleRate > 0 && sampleRate !== this.sampleRate) this._create(sampleRate);
  }

  setViewport(w, h, dpr) {
    this._cfg.w = w;
    this._cfg.h = h;
    this._cfg.dpr = dpr;
    this.m._grwave_set_viewport(this.ctx, w, h, dpr);
  }

  setLayout(id) {
    this._cfg.layout = id;
    this.m._grwave_set_layout(this.ctx, id);
  }

  setParam(id, value) {
    this._cfg.params[id] = value;
    this.m._grwave_set_param(this.ctx, id, value);
  }

  /** Manual archetype pick, id 0..3. No-op on an ABI v1 module. */
  setArchetype(id) {
    const v = id | 0;
    this._cfg.archetype = v < 0 ? 0 : v > 3 ? 3 : v;
    if (this.hasV2) this.m._grwave_set_archetype(this.ctx, this._cfg.archetype);
  }

  /** Contest Mode on/off with the turn period in seconds. No-op on an ABI v1 module. */
  setContest(on, periodS = 32) {
    if (!this.hasV2) return;
    this.setParam(PARAM_CONTEST_PERIOD, periodS);
    this.setParam(PARAM_CONTEST_MODE, on ? 1 : 0);
  }

  /** [state, reveal, surge, drive, energy, onset, hi_density, width]; valid until the next frame(). */
  activation() {
    if (!this.hasV2) return IDLE_ACTIVATION;
    return this._view('activation', this.m._grwave_activation(this.ctx), ACTIVATION_FLOATS);
  }

  /** [archetype, prev, transition_t, mode, turn_elapsed_s]; valid until the next frame(). */
  stage() {
    if (!this.hasV2) return IDLE_STAGE;
    return this._view('stage', this.m._grwave_stage(this.ctx), STAGE_FLOATS);
  }

  // -- ABI v3: scenes and Show mode (no-ops / single TELEMETRY entry on older modules) --------

  sceneCount() {
    return this.hasV3 ? this.m._grwave_scene_count(this.ctx) | 0 : 0;
  }

  _sceneStrings() {
    if (!this._sceneNames) {
      const n = this.sceneCount();
      const names = [];
      const codes = [];
      const fnCode = typeof this.m._grwave_scene_code === 'function';
      for (let i = 0; i < n; i++) {
        const p = this.m._grwave_scene_name(this.ctx, i);
        names.push(p ? this.m.UTF8ToString(p) : '');
        const q = fnCode ? this.m._grwave_scene_code(this.ctx, i) : 0;
        codes.push(q ? this.m.UTF8ToString(q) : '');
      }
      this._sceneNames = { names, codes };
    }
    return this._sceneNames;
  }

  /** Scene name, e.g. "CANDLE CIRCLE"; '' when out of range. */
  sceneName(i) {
    return this._sceneStrings().names[i | 0] || '';
  }

  /** Scene code, e.g. "S-02"; '' when out of range. */
  sceneCode(i) {
    return this._sceneStrings().codes[i | 0] || '';
  }

  /** Manual scene pick (cuts at once). */
  setScene(i) {
    if (!this.hasV3) return;
    const n = this.sceneCount();
    const v = i | 0;
    this._cfg.scene = v < 0 || v >= n ? 0 : v;
    this.m._grwave_set_scene(this.ctx, this._cfg.scene);
  }

  /** Show mode: scenes rotate on phrase boundaries (min 24 s per scene). */
  setShow(on) {
    if (!this.hasV3) return;
    this.setParam(PARAM_SHOW_MODE, on ? 1 : 0);
  }

  /** [scene, prev, cut_t, show_mode, scene_elapsed_s, phase, phase_t, cuts, boundary_cuts]; valid until the next frame(). */
  showState() {
    if (!this.hasV3) return IDLE_SHOW;
    const v = this._view('show', this.m._grwave_show_state(this.ctx), SHOW_FLOATS);
    this._cfg.scene = v[0] | 0;
    return v;
  }

  // -- ABI v4: the player face (overview, canvas track list, hit test). No-ops on older modules. ----

  /** Whole-track overview: `peaks` holds `points` pairs [peakL, peakR] 0..1 (<= 1024). points 0 clears. */
  setOverview(peaks, points) {
    let n = points | 0;
    if (n < 0) n = 0;
    if (n > OVERVIEW_MAX_POINTS) n = OVERVIEW_MAX_POINTS;
    if (!peaks || peaks.length < 2 * n) n = peaks ? peaks.length >> 1 : 0;
    this._cfg.overview = n > 0 ? Float32Array.from(peaks.subarray ? peaks.subarray(0, 2 * n) : peaks.slice(0, 2 * n)) : null;
    this._applyOverview();
  }

  _applyOverview() {
    if (!this.hasV4) return;
    const m = this.m;
    const ov = this._cfg.overview;
    const n = ov ? ov.length >> 1 : 0;
    if (n > 0) m.HEAPF32.set(ov, m._grwave_overview_buffer(this.ctx) >> 2);
    m._grwave_set_overview(this.ctx, n);
  }

  /** Canvas track list: items [{title, duration}], current index (-1 none). */
  setPlaylist(items, current) {
    this._cfg.playlist = { items: Array.isArray(items) ? items : [], current: current | 0 };
    this._applyPlaylist();
  }

  _applyPlaylist() {
    if (!this.hasV4 || !this._cfg.playlist) return;
    const m = this.m;
    const { items, current } = this._cfg.playlist;
    let text = '';
    let bytes = 0;
    const cap = PLAYLIST_BYTES - 1;
    for (let i = 0; i < items.length && i < PLAYLIST_MAX_ITEMS; i++) {
      const it = items[i] || {};
      const dur = Number.isFinite(it.duration) && it.duration > 0
        ? (Math.floor(it.duration * 100) / 100).toFixed(2)   // floor, never round up: 159.996 s stays 02:39 like PLAY TIME
        : '0';
      const line = `${dur}\t${String(it.title ?? '').replace(/[\t\n\r\0]/g, ' ')}\n`;
      const lb = m.lengthBytesUTF8(line);
      if (bytes + lb > cap) break;   // whole items only
      text += line;
      bytes += lb;
    }
    const ptr = m._grwave_playlist_buffer(this.ctx);
    m.stringToUTF8(text, ptr, PLAYLIST_BYTES);
    m._grwave_set_playlist(this.ctx, bytes, current);
  }

  /** Turn the canvas track list page by delta (+1 / -1). */
  pageBy(delta) {
    if (this.hasV4) this.m._grwave_playlist_page(this.ctx, delta > 0 ? 1 : delta < 0 ? -1 : 0);
  }

  /** Turn the canvas list to the page holding item i (no-op on a core without the export). */
  showItem(i) {
    if (this.hasV4 && typeof this.m._grwave_playlist_show === 'function') this.m._grwave_playlist_show(this.ctx, i | 0);
  }

  /** Canvas click mapping (CSS px relative to the canvas) -> {kind: 'none'|'track'|'seek'|'page'|'add', index, t}. */
  hitTest(x, y) {
    if (!this.hasV4) return { kind: 'none', index: -1, t: 0 };
    const p = this.m._grwave_hit_test(this.ctx, x, y) >> 2;
    const h = this.m.HEAPF32;
    return { kind: HIT_KINDS[h[p] | 0] || 'none', index: h[p + 1] | 0, t: h[p + 2] };
  }

  // -- ABI v5: the song map. No-ops (-1 / null) on an older module. ----

  get hasV5() {
    const m = this.m;
    return typeof m._grwave_songmap_begin === 'function' && typeof m._grwave_songmap_buffer === 'function'
      && typeof m._grwave_songmap_feed === 'function' && typeof m._grwave_songmap_step === 'function'
      && typeof m._grwave_songmap_clear === 'function' && typeof m._grwave_songmap_info === 'function'
      && typeof m._grwave_songmap_sections === 'function';
  }

  /** 0 ok, <0 refused (bad arguments, track too long, no song-map support). Drops any previous map. */
  songmapBegin(sampleRate, durationS) {
    return this.hasV5 ? this.m._grwave_songmap_begin(this.ctx, sampleRate | 0, durationS) : -1;
  }

  /** Float32Array view of the core's chunk buffer for channel 0/1 (SONGMAP_CHUNK floats), or null. Fetch per chunk. */
  songmapBuffer(ch) {
    if (!this.hasV5) return null;
    const p = this.m._grwave_songmap_buffer(this.ctx, ch ? 1 : 0) >> 2;
    return p ? this.m.HEAPF32.subarray(p, p + SONGMAP_CHUNK) : null;
  }

  songmapFeed(frames) {
    if (this.hasV5) this.m._grwave_songmap_feed(this.ctx, frames | 0);
  }

  /** >0 call again, 0 done, <0 failed. */
  songmapStep(units) {
    return this.hasV5 ? this.m._grwave_songmap_step(this.ctx, units | 0) : -1;
  }

  songmapClear() {
    if (this.hasV5) this.m._grwave_songmap_clear(this.ctx);
  }

  /** {state, bpm, conf, locked, bars, sections, climaxes, share, duration}; null on an older module. */
  songmapInfo() {
    if (!this.hasV5) return null;
    const p = this.m._grwave_songmap_info(this.ctx) >> 2;
    const h = this.m.HEAPF32;
    return {
      state: h[p], bpm: h[p + 1], conf: h[p + 2], locked: h[p + 3], bars: h[p + 4],
      sections: h[p + 5], climaxes: h[p + 6], share: h[p + 7], duration: h[p + 8],
    };
  }

  /** [{t0, t1, label 0..6, score, bars}] copied out of the heap; [] when there is no map. */
  songmapSections() {
    if (!this.hasV5) return [];
    const info = this.songmapInfo();
    const n = info ? Math.min(info.sections | 0, SONGMAP_MAX_SECTIONS) : 0;
    const p = this.m._grwave_songmap_sections(this.ctx) >> 2;
    const h = this.m.HEAPF32;
    const out = [];
    for (let i = 0; i < n; i++) {
      const o = p + i * 5;
      out.push({ t0: h[o], t1: h[o + 1], label: h[o + 2] | 0, score: h[o + 3], bars: h[o + 4] });
    }
    return out;
  }

  /**
   * Debug: {low_hit, low_hold, env_l, env_r, bpm, bpm_conf, beat_phase, state, reveal, surge,
   * mapConf, section, sectionT, barsToClimax, anticip, bpmMap, climaxIndex, climaxCount, holdBarsLeft, mapState};
   * null when absent. The last ten come from an ABI v5 core (20 floats); an older core has 10, so they read as 0.
   */
  debugFeatures() {
    if (typeof this.m._grwave_debug_features !== 'function') return null;
    const p = this.m._grwave_debug_features(this.ctx) >> 2;
    const h = this.m.HEAPF32;
    const v5 = this.hasV5;
    const x = (i) => (v5 ? h[p + i] : 0);
    return {
      low_hit: h[p], low_hold: h[p + 1], env_l: h[p + 2], env_r: h[p + 3], bpm: h[p + 4],
      bpm_conf: h[p + 5], beat_phase: h[p + 6], state: h[p + 7], reveal: h[p + 8], surge: h[p + 9],
      mapConf: x(10), section: x(11), sectionT: x(12), barsToClimax: x(13), anticip: x(14),
      bpmMap: x(15), climaxIndex: x(16), climaxCount: x(17), holdBarsLeft: x(18), mapState: x(19),
    };
  }

  setTrackInfo(title, positionS, durationS) {
    if (title !== this._title) {
      this.m.stringToUTF8(title, this.titlePtr, TITLE_CAP);
      this._title = title;
    }
    this.m._grwave_set_track_info(this.ctx, this.titlePtr, positionS, durationS);
  }

  reset() {
    this.m._grwave_reset(this.ctx);
  }

  frame(dt, state) {
    const m = this.m;
    m._grwave_frame(this.ctx, dt, state);
    const dlLen = m._grwave_drawlist_length(this.ctx);
    const dlPtr = m._grwave_drawlist_data(this.ctx);
    if (dlPtr !== this._dlPtr || dlLen > this.drawList.length) {
      const start = dlPtr >> 2;
      this.drawList = m.HEAPF32.subarray(start, start + Math.max(dlLen, DRAW_CAP_FLOATS));
      this._dlPtr = dlPtr;
    }
    this.drawLength = dlLen;
    const stLen = m._grwave_strings_length(this.ctx);
    const stPtr = m._grwave_strings_data(this.ctx);
    if (stPtr !== this._stPtr || stLen > this.strings.length) {
      this.strings = m.HEAPU8.subarray(stPtr, stPtr + Math.max(stLen, STRINGS_CAP));
      this._stPtr = stPtr;
    }
    this.stringsLength = stLen;
  }

  _view(name, ptr, count) {
    const v = this._views[name];
    if (v && v.ptr === ptr) return v.view;
    const start = ptr >> 2;
    const view = this.m.HEAPF32.subarray(start, start + count);
    this._views[name] = { ptr, view };
    return view;
  }

  bands() {
    return this._view('bands', this.m._grwave_bands(this.ctx), BAND_COUNT);
  }

  peaks() {
    return this._view('peaks', this.m._grwave_band_peaks(this.ctx), BAND_COUNT);
  }

  /** [rmsL, rmsR, peakL, peakR] */
  levels() {
    return this._view('levels', this.m._grwave_levels(this.ctx), 4);
  }

  destroy() {
    if (this.ctx) this.m._grwave_destroy(this.ctx);
    if (this.titlePtr) this.m._free(this.titlePtr);
    this.ctx = 0;
    this.titlePtr = 0;
  }
}
