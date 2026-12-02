// Draw list -> Canvas 2D painter (draw list protocol v1.x; v1.1 adds POLYGON, DOTS, clips).
//
// - Any minor version of major 1 is accepted. Unknown opcodes are skipped using argc.
// - Consecutive RECTs (and same-width LINEs) are batched into one path; DOTS is one path.
// - Primitives drawn while glow > 0 are mirrored into a quarter-resolution glow
//   layer; that layer is blurred and composited once per frame.
// - CLIP_RECT clips both the main and the glow canvas. CLIP_RESET lifts every open clip
//   (clips nest by intersection); clips still open at frame end are lifted automatically.
// - Joins are miter and caps are butt (hard telemetry look).
// - Text y is the alphabetic baseline.

import { getPalette, SLOT } from './palettes.js';

export const OP = Object.freeze({
  CLEAR: 0,
  SET_COLOR: 1,
  SET_GLOW: 2,
  RECT: 3,
  RECT_STROKE: 4,
  ROUND_RECT: 5,
  LINE: 6,
  POLYLINE: 7,
  ARC: 8,
  TEXT: 9,
  LINEAR_GRADIENT_RECT: 10,
  POLYGON: 11,
  DOTS: 12,
  CLIP_RECT: 13,
  CLIP_RESET: 14,
});

// Minimum argc per opcode (POLYLINE / POLYGON / DOTS: header only; points are checked separately).
const MIN_ARGC = [1, 2, 1, 4, 5, 6, 5, 2, 6, 7, 7, 1, 2, 4, 0];
const SUPPORTED_MAJOR = 1;
const GLOW_DIV = 4;
const MAX_CLIP_DEPTH = 16;

const FONT_MONO = 'ui-monospace, "Cascadia Mono", "SF Mono", Consolas, Menlo, "DejaVu Sans Mono", monospace';
const FONT_DISPLAY = '"Bahnschrift", "DIN Alternate", "Franklin Gothic Medium", "Arial Narrow", Arial, sans-serif';
const ALIGN = ['left', 'center', 'right'];

const BATCH_NONE = 0;
const BATCH_RECT = 1;
const BATCH_LINE = 2;

function clamp01(v) {
  return v > 0 ? (v < 1 ? v : 1) : 0;
}

function roundRectPath(c, x, y, w, h, r) {
  if (w < 0) { x += w; w = -w; }
  if (h < 0) { y += h; h = -h; }
  r = Math.max(0, Math.min(r, w / 2, h / 2));
  c.beginPath();
  if (typeof c.roundRect === 'function') {
    c.roundRect(x, y, w, h, r);
    return;
  }
  c.moveTo(x + r, y);
  c.arcTo(x + w, y, x + w, y + h, r);
  c.arcTo(x + w, y + h, x, y + h, r);
  c.arcTo(x, y + h, x, y, r);
  c.arcTo(x, y, x + w, y, r);
  c.closePath();
}

function gradientRect(ctx, x, y, w, h, top, bottom, alpha) {
  const grad = ctx.createLinearGradient(0, y, 0, y + h);
  grad.addColorStop(0, top);
  grad.addColorStop(1, bottom);
  ctx.globalAlpha = alpha;
  ctx.fillStyle = grad;
  ctx.fillRect(x, y, w, h);
}

export class Painter {
  /**
   * @param {HTMLCanvasElement} canvas
   * @param {{palette?: object, createCanvas?: () => any}} [opts]
   */
  constructor(canvas, opts = {}) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d', { alpha: false });
    const create = opts.createCanvas || (() => document.createElement('canvas'));
    this.glowCanvas = create();
    this.glowCtx = this.glowCanvas.getContext('2d');
    this.theme = opts.palette || getPalette();

    this.cssW = 1;
    this.cssH = 1;
    this.sx = 1;
    this.sy = 1;
    this.gx = 1 / GLOW_DIV;
    this.gy = 1 / GLOW_DIV;
    this.pxW = 1;
    this.pxH = 1;
    this.glowW = 1;
    this.glowH = 1;
    this.filter = 'blur(6px)';

    // style state
    this.slot = SLOT.INK;
    this.alpha = 1;
    this.glow = 0;
    this.glowDirty = false;
    this.batch = BATCH_NONE;
    this.batchLineWidth = 0;
    this.batchGlow = false;
    this.clipDepth = 0;

    this.fontCache = new Map();
    this.strCache = new Map();
    this.decoder = new TextDecoder();

    /** Per-frame stats; reused object, valid until the next paint(). */
    this.stats = { ok: false, records: 0, unknown: 0, skipped: 0, truncated: false, version: 0 };
    this.warnedVersion = false;
  }

  setPalette(palette) {
    this.theme = palette;
    this.resize(this.cssW, this.cssH, this.pxW / this.cssW);
  }

  /** Size the backing stores. cssW/cssH in CSS px, dpr = device pixels per CSS px. */
  resize(cssW, cssH, dpr) {
    this.cssW = Math.max(1, cssW);
    this.cssH = Math.max(1, cssH);
    const d = dpr > 0 ? dpr : 1;
    this.pxW = Math.max(1, Math.round(this.cssW * d));
    this.pxH = Math.max(1, Math.round(this.cssH * d));
    if (this.canvas.width !== this.pxW) this.canvas.width = this.pxW;
    if (this.canvas.height !== this.pxH) this.canvas.height = this.pxH;
    this.sx = this.pxW / this.cssW;
    this.sy = this.pxH / this.cssH;

    this.glowW = Math.max(1, Math.ceil(this.pxW / GLOW_DIV));
    this.glowH = Math.max(1, Math.ceil(this.pxH / GLOW_DIV));
    this.glowCanvas.width = this.glowW;
    this.glowCanvas.height = this.glowH;
    this.gx = this.glowW / this.cssW;
    this.gy = this.glowH / this.cssH;
    // The filter runs while compositing at full device resolution.
    this.filter = `blur(${(this.theme.glowBlurPx * d).toFixed(1)}px)`;
    this.glowDirty = false;

    // Backing-store resize resets context state; fill with bg so a resize never flashes white.
    this.ctx.setTransform(1, 0, 0, 1, 0, 0);
    this.ctx.fillStyle = this.theme.slots[SLOT.BG];
    this.ctx.fillRect(0, 0, this.pxW, this.pxH);
  }

  _color(slot) {
    const s = this.theme.slots;
    return s[slot] !== undefined ? s[slot] : s[SLOT.INK];
  }

  _applyStyle() {
    const color = this._color(this.slot);
    const c = this.ctx;
    c.fillStyle = color;
    c.strokeStyle = color;
    c.globalAlpha = this.alpha;
    if (this.glow > 0) {
      const g = this.glowCtx;
      g.fillStyle = color;
      g.strokeStyle = color;
      g.globalAlpha = this.alpha * this.glow;
    }
  }

  _font(size, font) {
    const key = Math.round(size * 4) * 2 + (font ? 1 : 0);
    let f = this.fontCache.get(key);
    if (f === undefined) {
      f = font ? `700 ${size}px ${FONT_DISPLAY}` : `${size}px ${FONT_MONO}`;
      if (this.fontCache.size > 128) this.fontCache.clear();
      this.fontCache.set(key, f);
    }
    return f;
  }

  _string(strings, strLen, off, len) {
    const key = off * 16384 + len;
    const e = this.strCache.get(key);
    if (e !== undefined && e.bytes.length === len) {
      let same = true;
      for (let i = 0; i < len; i++) {
        if (e.bytes[i] !== strings[off + i]) { same = false; break; }
      }
      if (same) return e.s;
    }
    const bytes = strings.slice(off, off + len);
    const s = this.decoder.decode(bytes);
    if (this.strCache.size > 256) this.strCache.clear();
    this.strCache.set(key, { bytes, s });
    return s;
  }

  _flush() {
    if (this.batch === BATCH_NONE) return;
    const c = this.ctx;
    if (this.batch === BATCH_RECT) {
      c.fill();
      if (this.batchGlow) this.glowCtx.fill();
    } else {
      c.lineWidth = this.batchLineWidth;
      c.stroke();
      if (this.batchGlow) {
        this.glowCtx.lineWidth = this.batchLineWidth;
        this.glowCtx.stroke();
      }
    }
    if (this.batchGlow) this.glowDirty = true;
    this.batch = BATCH_NONE;
  }

  /** Lift every open clip on both canvases (save/restore stay balanced). */
  _unclip() {
    if (this.clipDepth === 0) return;
    while (this.clipDepth > 0) {
      this.ctx.restore();
      this.glowCtx.restore();
      this.clipDepth--;
    }
    // restore() brings back the style captured at save time; re-apply the current one.
    this._applyStyle();
  }

  _begin(kind, lw) {
    if (this.batch === kind && (kind !== BATCH_LINE || this.batchLineWidth === lw)) return;
    this._flush();
    this.batch = kind;
    this.batchLineWidth = lw;
    this.batchGlow = this.glow > 0;
    this.ctx.beginPath();
    if (this.batchGlow) this.glowCtx.beginPath();
  }

  /**
   * Paint one frame.
   * @param {Float32Array} list draw list view
   * @param {number} length number of valid floats in `list`
   * @param {Uint8Array} strings UTF-8 string table view
   * @param {number} stringsLength valid bytes in `strings`
   * @returns stats object (reused)
   */
  paint(list, length, strings, stringsLength) {
    const st = this.stats;
    st.ok = false;
    st.records = 0;
    st.unknown = 0;
    st.skipped = 0;
    st.truncated = false;

    const c = this.ctx;
    const g = this.glowCtx;

    // Frame setup. A previous frame that threw mid-paint may have left clips open.
    this._unclip();
    if (this.glowDirty) {
      g.setTransform(1, 0, 0, 1, 0, 0);
      g.clearRect(0, 0, this.glowW, this.glowH);
      this.glowDirty = false;
    }
    c.setTransform(this.sx, 0, 0, this.sy, 0, 0);
    g.setTransform(this.gx, 0, 0, this.gy, 0, 0);
    c.globalCompositeOperation = 'source-over';
    c.textBaseline = 'alphabetic';
    g.textBaseline = 'alphabetic';
    c.lineJoin = 'miter';
    g.lineJoin = 'miter';
    c.lineCap = 'butt';
    g.lineCap = 'butt';
    this.slot = SLOT.INK;
    this.alpha = 1;
    this.glow = 0;
    this.batch = BATCH_NONE;
    this._applyStyle();

    if (!list || length < 2) return st;
    const version = list[0] | 0;
    st.version = version;
    if ((version >>> 16) !== SUPPORTED_MAJOR) {
      if (!this.warnedVersion) {
        this.warnedVersion = true;
        console.warn('GRwave painter: unsupported draw list major version', version >>> 16);
      }
      return st;
    }

    const count = list[1] | 0;
    let i = 2;
    for (let r = 0; r < count; r++) {
      if (i + 1 >= length) { st.truncated = true; break; }
      const op = list[i] | 0;
      const argc = list[i + 1] | 0;
      const a = i + 2;
      if (argc < 0 || a + argc > length) { st.truncated = true; break; }
      i = a + argc;
      st.records++;

      if (op < 0 || op >= MIN_ARGC.length) { st.unknown++; continue; }
      if (argc < MIN_ARGC[op]) { st.skipped++; continue; }

      switch (op) {
        case OP.CLEAR: {
          this._flush();
          c.globalAlpha = 1;
          c.fillStyle = this._color(list[a] | 0);
          c.fillRect(0, 0, this.cssW, this.cssH);
          g.setTransform(1, 0, 0, 1, 0, 0);
          g.clearRect(0, 0, this.glowW, this.glowH);
          g.setTransform(this.gx, 0, 0, this.gy, 0, 0);
          this.glowDirty = false;
          this._applyStyle();
          break;
        }
        case OP.SET_COLOR:
          this._flush();
          this.slot = list[a] | 0;
          this.alpha = clamp01(list[a + 1]);
          this._applyStyle();
          break;
        case OP.SET_GLOW:
          this._flush();
          this.glow = clamp01(list[a]);
          this._applyStyle();
          break;
        case OP.RECT: {
          let x = list[a], y = list[a + 1], w = list[a + 2], h = list[a + 3];
          if (w < 0) { x += w; w = -w; }
          if (h < 0) { y += h; h = -h; }
          this._begin(BATCH_RECT, 0);
          c.rect(x, y, w, h);
          if (this.batchGlow) g.rect(x, y, w, h);
          break;
        }
        case OP.RECT_STROKE: {
          this._flush();
          const lw = list[a + 4];
          c.lineWidth = lw;
          c.strokeRect(list[a], list[a + 1], list[a + 2], list[a + 3]);
          if (this.glow > 0) {
            g.lineWidth = lw;
            g.strokeRect(list[a], list[a + 1], list[a + 2], list[a + 3]);
            this.glowDirty = true;
          }
          break;
        }
        case OP.ROUND_RECT: {
          this._flush();
          const x = list[a], y = list[a + 1], w = list[a + 2], h = list[a + 3], rad = list[a + 4], lw = list[a + 5];
          roundRectPath(c, x, y, w, h, rad);
          if (lw > 0) { c.lineWidth = lw; c.stroke(); } else c.fill();
          if (this.glow > 0) {
            roundRectPath(g, x, y, w, h, rad);
            if (lw > 0) { g.lineWidth = lw; g.stroke(); } else g.fill();
            this.glowDirty = true;
          }
          break;
        }
        case OP.LINE: {
          const lw = list[a + 4];
          this._begin(BATCH_LINE, lw);
          c.moveTo(list[a], list[a + 1]);
          c.lineTo(list[a + 2], list[a + 3]);
          if (this.batchGlow) {
            g.moveTo(list[a], list[a + 1]);
            g.lineTo(list[a + 2], list[a + 3]);
          }
          break;
        }
        case OP.POLYLINE: {
          this._flush();
          const lw = list[a];
          let n = list[a + 1] | 0;
          const avail = (argc - 2) >> 1;
          if (n > avail) n = avail;
          if (n < 2) { st.skipped++; break; }
          const glowing = this.glow > 0;
          c.beginPath();
          c.moveTo(list[a + 2], list[a + 3]);
          if (glowing) { g.beginPath(); g.moveTo(list[a + 2], list[a + 3]); }
          for (let k = 1; k < n; k++) {
            const px = list[a + 2 + k * 2], py = list[a + 3 + k * 2];
            c.lineTo(px, py);
            if (glowing) g.lineTo(px, py);
          }
          c.lineWidth = lw;
          c.stroke();
          if (glowing) { g.lineWidth = lw; g.stroke(); this.glowDirty = true; }
          break;
        }
        case OP.ARC: {
          this._flush();
          const cx = list[a], cy = list[a + 1], rad = list[a + 2], a0 = list[a + 3], a1 = list[a + 4], lw = list[a + 5];
          if (!(rad >= 0) || !Number.isFinite(rad)) { st.skipped++; break; }
          const glowing = this.glow > 0;
          c.beginPath();
          if (glowing) g.beginPath();
          if (lw > 0) {
            c.arc(cx, cy, rad, a0, a1);
            c.lineWidth = lw;
            c.stroke();
            if (glowing) { g.arc(cx, cy, rad, a0, a1); g.lineWidth = lw; g.stroke(); }
          } else {
            c.moveTo(cx, cy);
            c.arc(cx, cy, rad, a0, a1);
            c.closePath();
            c.fill();
            if (glowing) { g.moveTo(cx, cy); g.arc(cx, cy, rad, a0, a1); g.closePath(); g.fill(); }
          }
          if (glowing) this.glowDirty = true;
          break;
        }
        case OP.TEXT: {
          this._flush();
          const off = list[a + 5] | 0;
          const len = list[a + 6] | 0;
          if (off < 0 || len <= 0 || off + len > stringsLength || !strings) { st.skipped++; break; }
          const text = this._string(strings, stringsLength, off, len);
          const font = this._font(list[a + 2], (list[a + 4] | 0) === 1 ? 1 : 0);
          const align = ALIGN[list[a + 3] | 0] || 'left';
          const x = list[a], y = list[a + 1];
          c.font = font;
          c.textAlign = align;
          c.fillText(text, x, y);
          if (this.glow > 0) {
            g.font = font;
            g.textAlign = align;
            g.fillText(text, x, y);
            this.glowDirty = true;
          }
          break;
        }
        case OP.LINEAR_GRADIENT_RECT: {
          this._flush();
          const x = list[a], y = list[a + 1], w = list[a + 2], h = list[a + 3];
          const top = this._color(list[a + 4] | 0);
          const bottom = this._color(list[a + 5] | 0);
          const alpha = clamp01(list[a + 6]);
          gradientRect(c, x, y, w, h, top, bottom, alpha);
          if (this.glow > 0) { gradientRect(g, x, y, w, h, top, bottom, alpha * this.glow); this.glowDirty = true; }
          this._applyStyle();
          break;
        }
        case OP.POLYGON: {
          this._flush();
          let n = list[a] | 0;
          const avail = (argc - 1) >> 1;
          if (n > avail) n = avail;
          if (n < 3) { st.skipped++; break; }
          const glowing = this.glow > 0;
          c.beginPath();
          c.moveTo(list[a + 1], list[a + 2]);
          if (glowing) { g.beginPath(); g.moveTo(list[a + 1], list[a + 2]); }
          for (let k = 1; k < n; k++) {
            const px = list[a + 1 + k * 2], py = list[a + 2 + k * 2];
            c.lineTo(px, py);
            if (glowing) g.lineTo(px, py);
          }
          c.closePath();
          c.fill('evenodd');
          if (glowing) { g.closePath(); g.fill('evenodd'); this.glowDirty = true; }
          break;
        }
        case OP.DOTS: {
          this._flush();
          const size = list[a];
          let n = list[a + 1] | 0;
          const avail = (argc - 2) >> 1;
          if (n > avail) n = avail;
          if (!(size > 0) || !Number.isFinite(size)) { st.skipped++; break; }
          if (n < 1) break;
          const half = size / 2;
          const glowing = this.glow > 0;
          c.beginPath();
          if (glowing) g.beginPath();
          for (let k = 0; k < n; k++) {
            const px = list[a + 2 + k * 2] - half, py = list[a + 3 + k * 2] - half;
            c.rect(px, py, size, size);
            if (glowing) g.rect(px, py, size, size);
          }
          c.fill();
          if (glowing) { g.fill(); this.glowDirty = true; }
          break;
        }
        case OP.CLIP_RECT: {
          this._flush();
          if (this.clipDepth >= MAX_CLIP_DEPTH) { st.skipped++; break; }
          let x = list[a], y = list[a + 1], w = list[a + 2], h = list[a + 3];
          if (w < 0) { x += w; w = -w; }
          if (h < 0) { y += h; h = -h; }
          c.save();
          g.save();
          c.beginPath();
          c.rect(x, y, w, h);
          c.clip();
          g.beginPath();
          g.rect(x, y, w, h);
          g.clip();
          this.clipDepth++;
          break;
        }
        case OP.CLIP_RESET:
          this._flush();
          this._unclip();
          break;
        default:
          st.unknown++;
      }
    }
    this._flush();
    this._unclip();

    if (this.glowDirty) {
      c.save();
      c.setTransform(1, 0, 0, 1, 0, 0);
      c.globalCompositeOperation = 'lighter';
      c.globalAlpha = 1;
      c.filter = this.filter;
      c.imageSmoothingEnabled = true;
      c.drawImage(this.glowCanvas, 0, 0, this.glowW, this.glowH, 0, 0, this.pxW, this.pxH);
      c.restore();
    }
    st.ok = true;
    return st;
  }
}
