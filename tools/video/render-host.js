// Scratch-only render host for the demo video (not part of the repo).
// render.html = index.html + this classic script, loaded BEFORE src/main.js.
// It stops the page's rAF loop, then steps the real core deterministically at 60 fps from the
// decoded track and paints with the real painter. The host calls (track info, playlist, overview,
// reset on track change) stay the real Player's: tracks are loaded with player.playIndex().
(function () {
  'use strict';
  window.requestAnimationFrame = () => 0;   // main.js's frame loop never runs
  const FPS = 60, DT = 1 / FPS, N = 2048;
  const PARAM_REDUCED_MOTION = 5, PARAM_TIME = 6;
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const R = { t: 0, vt: 0, state: 0, idx: -1, reduced: 0 };
  window.__R = R;

  R.ready = async () => {
    for (let i = 0; i < 300 && !(window.__grwave && window.__grwave.core); i++) await sleep(100);
    const g = (R.g = window.__grwave);
    R.canvas = document.getElementById('face');
    R.fit();
    return { kind: g.core.kind, v4: g.core.hasV4, items: g.player.items.map((x) => x.title), w: R.canvas.width, h: R.canvas.height };
  };
  // canvas 960x540 CSS at dpr 2 -> 1920x1080 backing (the page is emulated at 960x540 @2x)
  R.fit = () => { const g = R.g; g.painter.resize(960, 540, 2); g.core.setViewport(960, 540, 2); };

  // load item i through the real player, then stop the realtime engine (we feed the core ourselves)
  R.load = async (i) => {
    const g = R.g;
    g.player.playIndex(i);
    for (let k = 0; k < 600; k++) { if (g.engine.buffer && !g.player.loading && g.player.index === i) break; await sleep(100); }
    g.engine.pause();
    const item = g.player.current;
    for (let k = 0; k < 300 && !item.overview; k++) await sleep(50);
    // the song map (per-track section analysis) runs on idle callbacks; wait so activation uses it
    const smDone = () => ['done', 'failed', 'cancelled'].includes(g.player.songMapState);
    for (let k = 0; k < 600 && !smDone(); k++) await sleep(50);
    const b = g.engine.buffer;
    R.idx = i; R.L = b.getChannelData(0); R.R = b.numberOfChannels > 1 ? b.getChannelData(1) : R.L;
    R.sr = b.sampleRate; R.dur = b.duration; R.title = g.player.title; R.t = 0;
    return { i, title: R.title, sr: R.sr, dur: R.dur, overview: !!item.overview, songMap: g.player.songMapState };
  };

  R.fill = (t) => {
    const c = R.g.core, s1 = Math.round(t * R.sr), L = R.L, Rr = R.R, n = L.length;
    for (let i = 0; i < N; i++) { const j = s1 - N + i; c.inputL[i] = j >= 0 && j < n ? L[j] : 0; c.inputR[i] = j >= 0 && j < n ? Rr[j] : 0; }
  };
  // one host frame, as main.js does it; state 1 playing (position advances), 2 paused, 0 stopped
  R.step = () => {
    const c = R.g.core;
    if (R.state === 1) { R.t += DT; R.fill(R.t); } else { c.inputL.fill(0); c.inputR.fill(0); }
    R.vt += DT;
    c.setParam(PARAM_REDUCED_MOTION, R.reduced);
    c.setParam(PARAM_TIME, R.vt % 3600);
    c.setTrackInfo(R.title, R.t, R.dur);
    c.frame(DT, R.state);
  };
  R.paint = () => { const c = R.g.core; R.g.painter.paint(c.drawList, c.drawLength, c.strings, c.stringsLength); };

  // bounding boxes (CSS px of the 960x540 face) of every hit-test region, by kind:index
  R.hitBoxes = () => {
    const c = R.g.core, boxes = {};
    for (let y = 0; y < 540; y += 2) for (let x = 0; x < 960; x += 2) {
      const h = c.hitTest(x, y);
      if (h.kind === 'none') continue;
      const k = h.kind + ':' + h.index, b = boxes[k] || (boxes[k] = [x, y, x, y]);
      b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], y); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], y);
    }
    return boxes;
  };
  R.scenes = () => { const c = R.g.core, n = c.sceneCount(), o = []; for (let i = 0; i < n; i++) o.push(c.sceneCode(i) + ' ' + c.sceneName(i)); return o; };

  // ---------------------------------------------------------------- compositor (video layers)
  const W = 1920, H = 1080;
  const comp = document.createElement('canvas'); comp.width = W; comp.height = H;
  const cx = comp.getContext('2d');
  const css = (n) => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
  const MONO = '"Cascadia Mono", Consolas, monospace', DISP = 'Bahnschrift, "Arial Narrow", Arial, sans-serif';
  const pixCache = new Map();
  // hard-edged pixel text: draw small, threshold alpha to 0/1, scale up with nearest neighbour
  const pixText = (text, px, scale, color, font = MONO, weight = '400', spacing = 0) => {
    const key = [text, px, scale, color, font, weight, spacing].join('|');
    let c = pixCache.get(key);
    if (c) return c;
    // drawn at the final size (a small font scaled up broke the glyphs); the threshold keeps edges hard
    px *= scale; spacing *= scale; scale = 1;
    const s = document.createElement('canvas'), g = s.getContext('2d');
    const f = `${weight} ${px}px ${font}`;
    g.font = f;
    const w = Math.ceil(g.measureText(text).width + spacing * text.length) + 2, h = Math.ceil(px * 1.35);
    s.width = w; s.height = h;
    g.font = f; g.textBaseline = 'alphabetic'; g.fillStyle = '#fff';
    if (spacing) { let x = 1; for (const ch of text) { g.fillText(ch, x, Math.round(px * 1.0)); x += g.measureText(ch).width + spacing; } }
    else g.fillText(text, 1, Math.round(px * 1.0));
    const d = g.getImageData(0, 0, w, h), p = d.data;
    const [r, gg, b] = parseColor(color);
    for (let i = 0; i < p.length; i += 4) { const on = p[i + 3] >= 110; p[i] = r; p[i + 1] = gg; p[i + 2] = b; p[i + 3] = on ? 255 : 0; }
    g.putImageData(d, 0, 0);
    c = document.createElement('canvas'); c.width = w * scale; c.height = h * scale;
    const g2 = c.getContext('2d'); g2.imageSmoothingEnabled = false; g2.drawImage(s, 0, 0, w * scale, h * scale);
    if (pixCache.size > 400) pixCache.clear();
    pixCache.set(key, c);
    return c;
  };
  const parseColor = (c) => {
    if (c.startsWith('#')) { const h = c.length === 4 ? c.replace(/#(.)(.)(.)/, '#$1$1$2$2$3$3') : c; return [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16)); }
    const m = c.match(/[\d.]+/g) || [255, 255, 255]; return m.slice(0, 3).map(Number);
  };
  const pal = () => ({ bg: css('--bg') || '#050608', ink: css('--ink') || '#e6f0f5', dim: css('--hud-dim') || '#5b6675', acc: css('--accent') || '#8fe8ff', line: css('--line') || '#1a2028', warn: '#ff4a3d' });
  // chamfered plate, flat fill, 1 px (2 px at 2x) hairline
  const plate = (x, y, w, h, fill, stroke, ch = 10) => {
    cx.beginPath(); cx.moveTo(x + ch, y); cx.lineTo(x + w, y); cx.lineTo(x + w, y + h - ch); cx.lineTo(x + w - ch, y + h); cx.lineTo(x, y + h); cx.lineTo(x, y + ch); cx.closePath();
    if (fill) { cx.fillStyle = fill; cx.fill(); }
    if (stroke) { cx.lineWidth = 2; cx.strokeStyle = stroke; cx.stroke(); }
  };
  const put = (img, x, y, align = 'l') => { const xx = align === 'c' ? x - img.width / 2 : align === 'r' ? x - img.width : x; cx.drawImage(img, Math.round(xx), Math.round(y)); return img.width; };

  // caption: {text, sub, kind: 'cap'|'key'|'music'|'state', x, y, a (0..1 reveal)}
  const drawCaption = (k, P) => {
    if (k.kind === 'music') {   // small disclosure line, top-left under the header strip
      const t = pixText(k.text, 10, 2, P.ink), s = pixText(k.sub || 'Music: AI-generated with MiniMax Music 3', 10, 2, P.dim);
      const w = Math.max(t.width, s.width) + 36, x = k.x ?? 24, y = k.y ?? 96;
      plate(x, y, w, 76, 'rgba(2,3,4,0.88)', P.line, 8);
      cx.fillStyle = P.acc; cx.fillRect(x, y + 10, 4, 56);
      put(t, x + 20, y + 10); put(s, x + 20, y + 42);
      return;
    }
    if (k.kind === 'key') {   // key caps strip: [{key, label}]
      let x = k.x ?? 24; const y = k.y ?? 736;   // above the main caption plate
      for (const it of k.keys) {
        const kt = pixText(it.key, 11, 2, P.bg, MONO, '700'), lt = pixText(it.label, 10, 2, P.ink);
        const kw = Math.max(kt.width + 16, 44);
        plate(x, y, kw + lt.width + 26, 44, 'rgba(2,3,4,0.9)', P.line, 6);
        cx.fillStyle = P.acc; cx.fillRect(x + 4, y + 4, kw, 36);
        put(kt, x + 4 + kw / 2, y + 6, 'c'); put(lt, x + kw + 14, y + 8);
        x += kw + lt.width + 40;
      }
      return;
    }
    // main caption: code tag + text, bottom-left above the face's overview strip
    const big = pixText(k.text, 12, 3, P.ink, MONO, '700');
    const n = k.a == null ? 1 : Math.max(0, Math.min(1, k.a));
    const tag = k.tag ? pixText(k.tag, 10, 2, P.bg, MONO, '700') : null;
    const sub = k.sub ? pixText(k.sub, 10, 2, P.dim) : null;
    const w = Math.max(big.width, sub ? sub.width : 0) + (tag ? tag.width + 40 : 0) + 44;
    const h = sub ? 106 : 70, x = k.x ?? 24, y = (k.y ?? 900) - h;
    plate(x, y, w, h, 'rgba(2,3,4,0.9)', P.line, 10);
    let tx = x + 20;
    if (tag) { cx.fillStyle = k.kind === 'state' ? P.acc : P.acc; cx.fillRect(tx, y + 16, tag.width + 16, 38); put(tag, tx + 8, y + 18); tx += tag.width + 36; }
    // type-on reveal: crop the text image
    const vw = Math.round(big.width * n);
    if (vw > 0) cx.drawImage(big, 0, 0, vw, big.height, tx, y + 10, vw, big.height);
    if (sub && n >= 1) put(sub, tx, y + 66);
  };
  // reticle: a hard crosshair marking a click on the face (CSS px of the 960x540 face)
  const drawReticle = (r, P) => {
    const x = Math.round(r.x * 2), y = Math.round(r.y * 2), s = 26 + Math.round(18 * (1 - (r.a ?? 1)));
    cx.strokeStyle = P.warn; cx.lineWidth = 3;
    cx.strokeRect(x - s, y - s, 2 * s, 2 * s);
    cx.fillStyle = P.warn; cx.fillRect(x - 2, y - s - 14, 4, 22); cx.fillRect(x - 2, y + s - 8, 4, 22); cx.fillRect(x - s - 14, y - 2, 22, 4); cx.fillRect(x + s - 8, y - 2, 22, 4);
    if (r.label) { const t = pixText(r.label, 10, 2, P.warn, MONO, '700'); put(t, x + s + 16, y - s - 2); }
  };
  // full-frame cards (title / end), drawn by the video, not by the player
  const drawCard = (card, P) => {
    cx.fillStyle = P.bg; cx.fillRect(0, 0, W, H);
    cx.fillStyle = 'rgba(255,255,255,0.025)'; for (let y = 0; y < H; y += 6) cx.fillRect(0, y, W, 2);   // scanlines
    cx.strokeStyle = P.line; cx.lineWidth = 2;
    for (let x = 120; x < W; x += 120) { cx.beginPath(); cx.moveTo(x, 1040); cx.lineTo(x, 1040 - (x % 600 === 0 ? 24 : 10)); cx.stroke(); }
    plate(60, 60, W - 120, H - 120, null, P.line, 28);
    const t = card.t || 0;   // seconds since the card started
    for (const l of card.lines) {
      if (t < (l.at || 0)) continue;
      const font = l.disp ? DISP : MONO, img = pixText(l.text, l.px, l.scale, P[l.color || 'ink'], font, l.weight || '400', l.spacing || 0);
      const n = l.type ? Math.min(1, (t - (l.at || 0)) / l.type) : 1;
      const vw = Math.round(img.width * n), x = l.align === 'l' ? l.x : Math.round(W / 2 - img.width / 2);
      if (vw > 0) cx.drawImage(img, 0, 0, vw, img.height, x, l.y, vw, img.height);
      if (l.bar) { cx.fillStyle = P.acc; cx.fillRect(x, l.y + img.height + 8, Math.round(img.width * Math.min(1, (t - (l.at || 0)) / 0.6)), 4); }
    }
  };

  R.overlay = null;   // ImageBitmap of the drop overlay (transparent page screenshot)
  R.setOverlay = async (dataUrl) => { const im = new Image(); im.src = dataUrl; await im.decode(); R.overlay = im; return [im.width, im.height]; };
  R.addOwnFile = async (url, name) => {
    const b = await (await fetch(url)).blob();
    await R.g.player.addFiles([new File([b], name, { type: 'audio/wav' })]);
    for (let k = 0; k < 100 && !R.g.player.items.some((x) => x.title === name.replace(/\.[^.]+$/, '') && x.status === 'ready'); k++) await sleep(50);
    return R.g.player.items.length;
  };

  // run one op before a frame
  R.op = async (o) => {
    const c = R.g.core;
    switch (o.op) {
      case 'load': await R.load(o.i); break;
      case 'reset': c.reset(); break;                          // what the host does on stop / natural end
      case 'state': R.state = o.s; break;
      case 'preroll': { const s0 = R.state; R.state = 1; while (R.t < o.to - 1e-6) R.step(); R.state = s0; break; }   // play through unseen
      case 'seek': R.t = o.to; break;                          // engine.seek(): the position jumps
      case 'arch': c.setContest(false, 32); c.setArchetype(o.id); break;   // the picker's setArchetype path
      case 'contest': c.setContest(!!o.on, o.period || 32); break;
      case 'scene': c.setScene(o.id); break;
      case 'show': c.setShow(!!o.on); break;
      case 'showItem': c.showItem(o.i); break;
      case 'addfile': await R.addOwnFile(o.url, o.name); break;
      default: throw new Error('op ' + o.op);
    }
  };

  // frames(specs): each spec {ops, face, card, caps, reticle, overlay} -> PNG data URLs (one per spec)
  // plus a per-frame log [t, state, activationState, archetype, scene, low_hit, phase]
  R.frames = async (specs) => {
    const out = [], log = [];
    for (const sp of specs) {
      for (const o of sp.ops || []) await R.op(o);
      const P = pal();
      if (sp.face !== false) {
        R.step();
        R.paint();
        const c = R.g.core, d = c.debugFeatures(), a = c.activation(), st = c.stage(), sh = c.showState();
        log.push([+R.t.toFixed(4), R.state, a[0] | 0, st[0] | 0, sh[0] | 0, +d.low_hit.toFixed(3), sh[5] | 0, R.idx]);
        cx.drawImage(R.canvas, 0, 0, W, H);
      } else { log.push(null); }
      if (sp.overlay && R.overlay) { cx.globalAlpha = sp.overlay; cx.drawImage(R.overlay, 0, 0, W, H); cx.globalAlpha = 1; }
      if (sp.card) { cx.globalAlpha = sp.card.alpha ?? 1; drawCard(sp.card, P); cx.globalAlpha = 1; }
      for (const k of sp.caps || []) drawCaption(k, P);
      if (sp.reticle) drawReticle(sp.reticle, P);
      out.push(comp.toDataURL('image/png'));
    }
    return { out, log };
  };

  // analysis: step the whole track from a reset, sample every `every` frames
  R.analyze = (from = 0, to = 1e9, every = 15) => {
    const c = R.g.core, rows = [];
    c.reset(); R.t = from; R.state = 1;
    const end = Math.min(to, R.dur);
    let f = 0, lastPhase = 0;
    const beats = [], hits = [];
    while (R.t < end) {
      R.step();
      const d = c.debugFeatures();
      if (d.beat_phase < lastPhase - 0.5) beats.push(+R.t.toFixed(3));
      lastPhase = d.beat_phase;
      if (d.low_hit > 0.5 && !(R._ph > 0.5)) hits.push(+R.t.toFixed(3));
      R._ph = d.low_hit;
      if (f++ % every === 0) {
        const a = c.activation(), s = c.showState(), lv = c.levels();
        rows.push([+R.t.toFixed(2), a[0] | 0, +a[1].toFixed(2), +a[2].toFixed(2), +a[4].toFixed(2), +d.bpm.toFixed(1), +d.bpm_conf.toFixed(2), s[5] | 0, +lv[0].toFixed(2)]);
      }
    }
    return { rows, beats, hits };
  };
})();
