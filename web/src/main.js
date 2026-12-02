// Bootstrap: core (WASM, mock fallback) + painter + engine + player + rail controls, then the rAF loop.

import { Painter } from './render/painter.js';
import { applyPaletteCss, getPalette } from './render/palettes.js';
import { loadWasmCore } from './core/wasm-core.js';
import { createMockCore } from './core/mock-core.js';
import { Engine, STATE } from './audio/engine.js';
import { Playlist } from './audio/playlist.js';
import { Player } from './player.js';
import { Controls } from './ui/controls.js';
import { ArchetypePicker } from './ui/archetype-picker.js';
import { ScenePicker } from './ui/scene-picker.js';
import { Rail } from './ui/rail.js';
import { CanvasInput } from './ui/canvas-input.js';

const SAMPLE_RATE = 44100;
const MAX_DT = 0.1;
const MAX_CANVAS_PIXELS = 4.2e6;
const PARAM_REDUCED_MOTION = 5;
const PARAM_TIME = 6;

async function loadCore() {
  try {
    return await loadWasmCore({ sampleRate: SAMPLE_RATE });
  } catch (err) {
    console.warn('GRwave: WASM core unavailable, using the offline mock face.', err);
    return createMockCore({ sampleRate: SAMPLE_RATE });
  }
}

async function boot() {
  const doc = document;
  const chassis = doc.getElementById('chassis');
  const canvas = doc.getElementById('face');
  const note = doc.getElementById('face-note');

  const palette = getPalette();
  applyPaletteCss(palette);
  const painter = new Painter(canvas, { palette });

  const core = await loadCore();
  chassis.dataset.core = core.kind;
  if (core.kind === 'mock') note.textContent = 'Core offline: backup face';
  else note.hidden = true;

  const engine = new Engine({
    sampleRate: SAMPLE_RATE,
    // A new sample rate re-creates the core context, which drops what the host sent it.
    onContext: (ctx) => {
      const rate = core.sampleRate;
      core.setSampleRate(ctx.sampleRate);
      if (core.sampleRate !== rate) player.syncCore();
    },
  });
  const playlist = new Playlist();
  const player = new Player({ engine, core, playlist });
  const controls = new Controls(doc, player);
  const picker = new ArchetypePicker(doc, core, { palette });
  const scenes = new ScenePicker(doc, core);
  const rail = new Rail(doc);
  const canvasInput = new CanvasInput(canvas, core, player, { onAdd: () => controls.openPicker() });
  controls.onMessageShown = () => rail.wake();

  // -- viewport ---------------------------------------------------------
  let lastW = 0;
  let lastH = 0;
  let lastDpr = 0;
  let lastRawDpr = 0;
  const resize = () => {
    lastRawDpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    if (w < 1 || h < 1) return;
    let dpr = Math.min(window.devicePixelRatio || 1, 3);
    dpr = Math.max(1, Math.min(dpr, Math.sqrt(MAX_CANVAS_PIXELS / (w * h))));
    if (w === lastW && h === lastH && dpr === lastDpr) return;
    lastW = w;
    lastH = h;
    lastDpr = dpr;
    painter.resize(w, h, dpr);
    core.setViewport(w, h, dpr);
  };
  resize();
  new ResizeObserver(resize).observe(canvas);

  // -- motion preference -------------------------------------------------
  const motionQuery = window.matchMedia('(prefers-reduced-motion: reduce)');
  let reduced = motionQuery.matches ? 1 : 0;
  motionQuery.addEventListener('change', (e) => { reduced = e.matches ? 1 : 0; });

  // -- frame loop --------------------------------------------------------
  let last = performance.now();
  let errors = 0;
  const frame = (now) => {
    requestAnimationFrame(frame);
    const dt = Math.min(Math.max((now - last) / 1000, 0), MAX_DT);
    last = now;
    if ((window.devicePixelRatio || 1) !== lastRawDpr) resize();

    try {
      const state = engine.state;
      if (state === STATE.PLAYING) engine.pull(core.inputL, core.inputR);
      else { core.inputL.fill(0); core.inputR.fill(0); } // paused / stopped: feed silence, the core decays or freezes
      const pos = engine.position;
      const dur = engine.duration;

      core.setParam(PARAM_REDUCED_MOTION, reduced);
      core.setParam(PARAM_TIME, (now / 1000) % 3600);
      core.setTrackInfo(player.title, pos, dur);
      core.frame(dt, state);
      painter.paint(core.drawList, core.drawLength, core.strings, core.stringsLength);
      controls.tick(pos, dur);
      picker.update(now);
      scenes.update(now);
      rail.update(now);
      canvasInput.update();
    } catch (err) {
      if (errors++ < 3) console.error('GRwave frame error', err);
    }
  };
  requestAnimationFrame((t) => { last = t; frame(t); });

  // Warm the demo track shortly after first paint so the first Play is near-instant.
  // The OfflineAudioContext render runs off the main thread; a click before it finishes
  // simply shares the same promise and shows the "Summoning" state.
  window.setTimeout(() => {
    playlist.ensureBuffer(playlist.items[0], SAMPLE_RATE).then(() => player.refresh(), () => {});
  }, 1200);

  // Debug / test handle (read-only use).
  window.__grwave = { core, engine, player, painter, picker, scenes, rail, canvasInput };
}

boot().catch((err) => {
  console.error('GRwave failed to start', err);
  const note = document.getElementById('face-note');
  if (note) { note.hidden = false; note.textContent = 'The instrument failed to wake: ' + (err && err.message ? err.message : err); }
});
