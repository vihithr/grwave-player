// Pure-JS stand-in with the same interface as wasm-core.js. Used when the WASM core
// cannot load. It draws a valid v1.0 "CORE OFFLINE" console face (hard-edged: hairlines,
// chamfered outline, tick scales, monospace telemetry text) and simple L/R level bars
// computed from the input window. It never uses v1.1 opcodes.

import { formatTime } from '../ui/format.js';

export const WINDOW_SIZE = 2048;
const VERSION = 0x00010000;

// opcodes (v1.0 only)
const CLEAR = 0, SET_COLOR = 1, SET_GLOW = 2, RECT = 3, RECT_STROKE = 4, LINE = 6, TEXT = 9;
// base slots
const BG = 0, INK = 3, PRIMARY = 5, WARN = 7, GRID = 9, SCREEN = 10, HUD = 11, HUD_DIM = 12;

const IDLE_ACTIVATION = new Float32Array(8);
const IDLE_STAGE = new Float32Array([0, 0, 1, 0, 0]);

export function createMockCore({ sampleRate = 44100 } = {}) {
  return new MockCore(sampleRate);
}

export class MockCore {
  constructor(sampleRate) {
    this.kind = 'mock';
    this.hasV2 = false;
    this.windowSize = WINDOW_SIZE;
    this.sampleRate = sampleRate;
    this.inputL = new Float32Array(WINDOW_SIZE);
    this.inputR = new Float32Array(WINDOW_SIZE);
    this.drawList = new Float32Array(4096);
    this.drawLength = 0;
    this.strings = new Uint8Array(2048);
    this.stringsLength = 0;
    this._bands = new Float32Array(43);
    this._peaks = new Float32Array(43);
    this._levels = new Float32Array(4);
    this._enc = new TextEncoder();
    this._w = 640;
    this._h = 360;
    this._title = '';
    this._pos = 0;
    this._dur = 0;
    this._n = 0;
    this._records = 0;
    this._rms = [0, 0];
    this._peak = [0, 0];
    this._time = 0;
    this._clockText = '';
    this._clockKey = -1;
  }

  setSampleRate(sampleRate) { this.sampleRate = sampleRate; }
  setViewport(w, h) { this._w = w; this._h = h; }
  setLayout() {}
  setParam(id, value) { if (id === 6) this._time = value; }
  setArchetype() {}
  setContest() {}
  // ABI v4 face data: the backup face has no overview or canvas list (no hitTest: the canvas stays inert).
  setOverview() {}
  setPlaylist() {}
  pageBy() {}
  debugFeatures() { return null; }
  // ABI v5 song map: the backup core has none (begin reports unsupported, so the host skips the analysis).
  songmapBegin() { return -1; }
  songmapBuffer() { return null; }
  songmapFeed() {}
  songmapStep() { return -1; }
  songmapClear() {}
  songmapInfo() { return null; }
  songmapSections() { return null; }
  setTrackInfo(title, positionS, durationS) {
    this._title = title;
    this._pos = positionS;
    this._dur = durationS;
  }

  reset() {
    this._rms[0] = this._rms[1] = 0;
    this._peak[0] = this._peak[1] = 0;
    this._levels.fill(0);
  }

  frame(dt, state) {
    // VU-style smoothing of the RMS of each channel; silent unless playing.
    const inputs = [this.inputL, this.inputR];
    for (let ch = 0; ch < 2; ch++) {
      let target = 0;
      let peak = 0;
      if (state === 1) {
        const buf = inputs[ch];
        let sum = 0;
        for (let i = 0; i < buf.length; i++) {
          const v = buf[i];
          sum += v * v;
          const av = v < 0 ? -v : v;
          if (av > peak) peak = av;
        }
        target = Math.sqrt(sum / buf.length) * 2.2;
        if (target > 1) target = 1;
      }
      const tau = target > this._rms[ch] ? 0.02 : 0.3;
      this._rms[ch] += (target - this._rms[ch]) * (1 - Math.exp(-dt / tau));
      const peakFall = this._peak[ch] - dt * 1.2;
      this._peak[ch] = peak > peakFall ? Math.min(1, peak) : Math.max(0, peakFall);
    }
    this._levels[0] = this._rms[0];
    this._levels[1] = this._rms[1];
    this._levels[2] = this._peak[0];
    this._levels[3] = this._peak[1];
    this._build();
  }

  _str(s) {
    const r = this._enc.encodeInto(s, this.strings.subarray(this.stringsLength));
    const off = this.stringsLength;
    this.stringsLength += r.written;
    return [off, r.written];
  }

  _rec(op, ...args) {
    const dl = this.drawList;
    if (this._n + 2 + args.length > dl.length) return;
    dl[this._n++] = op;
    dl[this._n++] = args.length;
    for (let i = 0; i < args.length; i++) dl[this._n++] = args[i];
    this._records++;
  }

  _text(x, y, size, align, s) {
    if (!s) return;
    if (this.stringsLength + s.length * 4 > this.strings.length) return;
    const [off, len] = this._str(s);
    if (len > 0) this._rec(TEXT, x, y, size, align, 0, off, len);
  }

  /** Chamfered outline (45 degree corner cuts) from eight hairlines. */
  _chamferOutline(x, y, w, h, c, lw) {
    const r = x + w, b = y + h;
    this._rec(LINE, x + c, y, r - c, y, lw);
    this._rec(LINE, r, y + c, r, b - c, lw);
    this._rec(LINE, r - c, b, x + c, b, lw);
    this._rec(LINE, x, b - c, x, y + c, lw);
    this._rec(LINE, r - c, y, r, y + c, lw);
    this._rec(LINE, r, b - c, r - c, b, lw);
    this._rec(LINE, x + c, b, x, b - c, lw);
    this._rec(LINE, x, y + c, x + c, y, lw);
  }

  _build() {
    const w = this._w;
    const h = this._h;
    this._n = 2;
    this._records = 0;
    this.stringsLength = 0;

    this._rec(CLEAR, BG);
    this._rec(SET_COLOR, SCREEN, 1);
    this._rec(RECT, 8, 8, w - 16, h - 16);
    this._rec(SET_COLOR, GRID, 1);
    this._rec(RECT_STROKE, 8.5, 8.5, w - 17, h - 17, 1);
    this._rec(SET_COLOR, HUD_DIM, 1);
    this._chamferOutline(4.5, 4.5, w - 9, h - 9, 14, 1);

    const flicker = 0.85 + 0.15 * Math.sin(this._time * 2.1);
    const cx = w / 2;
    const big = Math.max(18, Math.min(54, w / 12));
    this._rec(SET_GLOW, 0.8);
    this._rec(SET_COLOR, WARN, flicker);
    this._text(cx, h * 0.34, big, 1, 'CORE OFFLINE');
    this._rec(SET_GLOW, 0);

    const small = Math.max(10, Math.min(15, w / 48));
    this._rec(SET_COLOR, HUD_DIM, 1);
    this._text(cx, h * 0.34 + big * 0.7, small, 1, 'ANALYSIS CORE FAILED TO LOAD');
    this._text(cx, h * 0.34 + big * 0.7 + small * 1.6, small, 1, 'AUDIO PLAYBACK STILL WORKS');

    // L / R level bars with a hairline frame and tick scale
    const bx = 40;
    const bw = w - 80;
    const bh = Math.max(8, h * 0.035);
    for (let ch = 0; ch < 2; ch++) {
      const by = h * 0.58 + ch * (bh + 14);
      this._rec(SET_COLOR, GRID, 1);
      this._rec(RECT, bx, by, bw, bh);
      this._rec(SET_COLOR, HUD_DIM, 1);
      this._rec(RECT_STROKE, bx - 0.5, by - 0.5, bw + 1, bh + 1, 1);
      for (let k = 0; k <= 10; k++) this._rec(LINE, bx + (bw * k) / 10, by + bh, bx + (bw * k) / 10, by + bh + (k % 5 === 0 ? 5 : 3), 1);
      this._rec(SET_COLOR, PRIMARY, 1);
      this._rec(SET_GLOW, 0.6);
      this._rec(RECT, bx, by, bw * this._levels[ch], bh);
      this._rec(SET_GLOW, 0);
      this._rec(RECT, bx + bw * this._levels[2 + ch] - 2, by - 2, 2, bh + 4);
      this._rec(SET_COLOR, HUD, 1);
      this._text(bx - 8, by + bh - 1, small, 2, ch === 0 ? 'L' : 'R');
    }

    // readout strip
    this._rec(SET_COLOR, INK, 1);
    this._text(30, h - 30, small + 1, 0, this._title ? `NOW SUMMONING: ${this._title}` : 'NOW SUMMONING: NOTHING');
    const key = Math.floor(this._pos) * 100000 + Math.floor(this._dur);
    if (key !== this._clockKey) {
      this._clockKey = key;
      this._clockText = `${formatTime(this._pos)} / ${formatTime(this._dur)}`;
    }
    this._text(w - 30, h - 30, small + 1, 2, this._clockText);

    this.drawList[0] = VERSION;
    this.drawList[1] = this._records;
    this.drawLength = this._n;
  }

  bands() { return this._bands; }
  peaks() { return this._peaks; }
  levels() { return this._levels; }
  /** Idle: DORMANT. */
  activation() { return IDLE_ACTIVATION; }
  /** Idle: archetype 0, manual. */
  stage() { return IDLE_STAGE; }
  destroy() {}
}
