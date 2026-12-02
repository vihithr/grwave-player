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
