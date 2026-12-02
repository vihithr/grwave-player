// Control rail: transport keys, fader, time / seek, playlist drawer contents,
// file picker, drag & drop, messages and the transport keyboard map (R4.3).
// Rail fade and the drawer itself live in rail.js; scenes in scene-picker.js.

import { formatTime } from './format.js';
import { playSelected } from './canvas-input.js';

const SEEK_STEPS = 1000;
const MESSAGE_TTL_MS = 10000;
const MAX_MESSAGES = 4;

export class Controls {
  /**
   * @param {Document} doc
   * @param {import('../player.js').Player} player
   */
  constructor(doc, player) {
    this.doc = doc;
    this.player = player;
    const $ = (id) => doc.getElementById(id);
    this.chassis = $('chassis');
    this.btnPlay = $('btn-play');
    this.btnPause = $('btn-pause');
    this.btnStop = $('btn-stop');
    this.btnPrev = $('btn-prev');
    this.btnNext = $('btn-next');
    this.btnMute = $('btn-mute');
    this.btnSummon = $('btn-summon');
    this.btnAdd = $('btn-add');
    this.btnExorcise = $('btn-exorcise');
    this.volume = $('volume');
    this.volReadout = $('vol-readout');
    this.seek = $('seek');
    this.nowTitle = $('now-title');
    this.nowLabel = $('now-label');
    this.list = $('playlist');
    this.count = $('count');
    this.messages = $('messages');
    this.fileInput = $('file-input');

    this._seeking = false;
    this._lastSecKey = -1;
    this._lastSeekValue = -1;
    this._renderedVersion = -1;
    this._renderedKey = '';
    this._lastTitle = null;
    this._lastStatus = '';
    this._dragDepth = 0;

    this._bind();
    this.render();
    player.onChange(() => this.render());
    player.onMessage((text, kind) => this.showMessage(text, kind));
  }

  // -- wiring -------------------------------------------------------------

  _bind() {
    const p = this.player;
    const doc = this.doc;

    this.btnPlay.addEventListener('click', () => p.play());
    this.btnPause.addEventListener('click', () => p.pause());
    this.btnStop.addEventListener('click', () => p.stop());
    this.btnPrev.addEventListener('click', () => p.prev());
    this.btnNext.addEventListener('click', () => p.next());
    this.btnMute.addEventListener('click', () => p.toggleMute());

    this.volume.addEventListener('input', () => p.setVolume(this.volume.valueAsNumber / 100));

    this.seek.addEventListener('pointerdown', () => { this._seeking = true; });
    this.seek.addEventListener('input', () => {
      this._seeking = true;
      this._paintSeek(this.seek.valueAsNumber);
      const dur = p.engine.duration;
      this.seek.setAttribute('aria-valuetext', `${formatTime((this.seek.valueAsNumber / SEEK_STEPS) * dur)} of ${formatTime(dur)}`);
      this._lastSecKey = -1;
    });
    this.seek.addEventListener('change', () => {
      p.seekTo((this.seek.valueAsNumber / SEEK_STEPS) * p.engine.duration);
      this._seeking = false;
    });
    const endSeek = () => { this._seeking = false; };
    doc.defaultView.addEventListener('pointerup', endSeek);
    doc.defaultView.addEventListener('pointercancel', endSeek);
    doc.defaultView.addEventListener('blur', endSeek);

    // playlist (event delegation)
    this.list.addEventListener('click', (e) => {
      const rm = e.target.closest('.rm');
      if (rm) { p.removeAt(Number(rm.dataset.index)); return; }
      const trk = e.target.closest('.trk');
      if (trk && trk.getAttribute('aria-disabled') !== 'true') p.playIndex(Number(trk.dataset.index));
    });

    // import
    this.btnSummon.addEventListener('click', () => this.openPicker());
    if (this.btnAdd) this.btnAdd.addEventListener('click', () => this.openPicker());
    this.btnExorcise.addEventListener('click', () => p.exorcise());
    this.fileInput.addEventListener('change', () => {
      const files = Array.from(this.fileInput.files || []);
      this.fileInput.value = '';
      p.addFiles(files);
    });

    this._bindDrop();
    doc.addEventListener('keydown', (e) => this._onKey(e));
  }

  /** Open the audio file picker (multiple). Call from a user gesture (click / key). */
  openPicker() {
    this.fileInput.click();
  }

  _bindDrop() {
    const win = this.doc.defaultView;
    const body = this.doc.body;
    const hasFiles = (e) => {
      const t = e.dataTransfer && e.dataTransfer.types;
      return !!t && Array.prototype.indexOf.call(t, 'Files') >= 0;
    };
    const hide = () => {
      this._dragDepth = 0;
      body.classList.remove('is-dragging');
    };
    win.addEventListener('dragenter', (e) => {
      if (!hasFiles(e)) return;
      e.preventDefault();
      this._dragDepth++;
      body.classList.add('is-dragging');
    });
    win.addEventListener('dragover', (e) => {
      if (!hasFiles(e)) return;
      e.preventDefault();
      e.dataTransfer.dropEffect = 'copy';
    });
    win.addEventListener('dragleave', (e) => {
      if (!hasFiles(e)) return;
      this._dragDepth = Math.max(0, this._dragDepth - 1);
      if (this._dragDepth === 0) body.classList.remove('is-dragging');
    });
    win.addEventListener('drop', (e) => {
      if (!hasFiles(e)) return;
      e.preventDefault();
      hide();
      this.player.addFiles(e.dataTransfer.files);
    });
    win.addEventListener('dragend', hide);
    win.addEventListener('blur', hide);
  }

  _onKey(e) {
    if (e.defaultPrevented || e.ctrlKey || e.altKey || e.metaKey) return;
    const t = e.target;
    const tag = t && t.tagName;
    if (tag === 'TEXTAREA' || tag === 'SELECT' || (tag === 'INPUT' && t.type !== 'range' && t.type !== 'checkbox')) return;
    const p = this.player;
    // On a focused button Space/Enter must keep activating that button.
    const onButton = tag === 'BUTTON' || tag === 'A' || (t && t.getAttribute && t.getAttribute('role') === 'button');

    switch (e.code) {
      case 'Space':
        if (onButton) return;
        e.preventDefault();
        if (!e.repeat) p.togglePlay();
        return;
      case 'ArrowLeft':
        e.preventDefault();
        p.seekBy(-5);
        return;
      case 'ArrowRight':
        e.preventDefault();
        p.seekBy(5);
        return;
      case 'ArrowUp':
        e.preventDefault();
        p.volumeBy(0.05);
        return;
      case 'ArrowDown':
        e.preventDefault();
        p.volumeBy(-0.05);
        return;
      case 'Enter':
      case 'NumpadEnter':
        // Enter on the page itself (nothing focused) plays, like Enter on the face (QA #15).
        if (e.repeat || !(t === this.doc.body || t === this.doc.documentElement || !t)) return;
        e.preventDefault();
        playSelected(p);
        return;
      default:
    }
    if (e.repeat) return;
    switch (e.key.length === 1 ? e.key.toLowerCase() : '') {
      case 'n': e.preventDefault(); p.next(); break;
      case 'p': e.preventDefault(); p.prev(); break;
      case 'x': e.preventDefault(); p.stop(); break; // S is next scene (scene-picker.js)
      case 'm': e.preventDefault(); p.toggleMute(); break;
      default:
    }
  }

  // -- rendering ----------------------------------------------------------

  /** Re-render everything that depends on player state (not per-frame). */
  render() {
    const p = this.player;
    const e = p.engine;
    const status = p.status;

    this.chassis.dataset.play = status;
    this.btnPlay.setAttribute('aria-pressed', String(status === 'playing'));
    this.btnPlay.setAttribute('aria-label', status === 'playing' ? 'Playing' : status === 'loading' ? 'Summoning' : 'Play');
    this.btnPause.setAttribute('aria-pressed', String(status === 'paused'));
    this.btnMute.setAttribute('aria-pressed', String(e.muted));

    const vol = Math.round(e.volume * 100);
    if (this.volume.valueAsNumber !== vol) this.volume.value = String(vol);
    this.volume.style.setProperty('--p', `${vol}%`);
    this.volume.setAttribute('aria-valuetext', `${vol} percent${e.muted ? ', muted' : ''}`);
    this.volReadout.textContent = String(vol).padStart(3, '0');

    const hasTape = !!e.buffer;
    if (this.seek.disabled === hasTape) this.seek.disabled = !hasTape;

    // now playing line
    const cur = p.current;
    let title;
    let label = 'NOW SUMMONING';
    if (status === 'loading') { title = `${cur ? cur.title : ''}…`; label = 'SUMMONING'; }
    else if (status === 'stopped' && !hasTape) { title = cur ? `${cur.title} — press Play` : 'silence'; label = 'READY'; }
    else if (status === 'paused') { title = cur ? cur.title : ''; label = 'HELD'; }
    else title = cur ? cur.title : '';
    if (title !== this._lastTitle) { this.nowTitle.textContent = title; this._lastTitle = title; }
    if (label !== this.nowLabel.textContent) this.nowLabel.textContent = label;

    this._renderList();
    this._lastSecKey = -1; // force a clock refresh on the next tick
  }

  _renderList() {
    const p = this.player;
    const items = p.items;
    const key = `${p.playlist.version}|${p.index}|${p.status === 'loading' ? 'L' : ''}`;
    if (key === this._renderedKey) return;
    this._renderedKey = key;

    const doc = this.doc;
    const frag = doc.createDocumentFragment();
    let currentEl = null;
    items.forEach((item, i) => {
      const li = doc.createElement('li');
      const btn = doc.createElement('button');
      btn.type = 'button';
      btn.className = 'trk';
      btn.dataset.index = String(i);
      const decoding = item.status === 'decoding';
      if (decoding) btn.setAttribute('aria-disabled', 'true');
      if (i === p.index) { btn.setAttribute('aria-current', 'true'); currentEl = btn; }
      btn.setAttribute('aria-label', `${decoding ? 'Decoding ' : 'Play '}${item.label}`);
      const no = doc.createElement('span');
      no.className = 'no';
      no.textContent = String(i + 1).padStart(2, '0');
      const name = doc.createElement('span');
      name.className = 'name';
      name.textContent = item.label;
      name.title = item.label;
      const dur = doc.createElement('span');
      dur.className = 'dur';
      dur.textContent = decoding ? '…' : item.duration > 0 ? formatTime(item.duration) : '--:--';
      btn.append(no, name, dur);
      li.append(btn);
      if (item.kind !== 'demo') {
        const rm = doc.createElement('button');
        rm.type = 'button';
        rm.className = 'rm';
        rm.dataset.index = String(i);
        rm.setAttribute('aria-label', `Remove ${item.title} from playlist`);
        rm.title = 'Remove';
        rm.textContent = '×';
        li.append(rm);
      }
      frag.append(li);
    });
    this.list.replaceChildren(frag);
    const n = items.length;
    this.count.textContent = `${n} ${n === 1 ? 'soul' : 'souls'}`;
    this.btnExorcise.disabled = n <= p.playlist.permanentCount;
    if (currentEl) {
      // Scroll only the list itself; scrollIntoView() would also scroll the page past the face.
      const lr = this.list.getBoundingClientRect();
      const er = currentEl.getBoundingClientRect();
      if (er.top < lr.top) this.list.scrollTop -= lr.top - er.top;
      else if (er.bottom > lr.bottom) this.list.scrollTop += er.bottom - lr.bottom;
    }
  }

  /** Per-frame: cheap, allocation-free unless the visible second changed. */
  tick(position, duration) {
    const secKey = Math.floor(position) * 100000 + Math.floor(duration);
    if (secKey !== this._lastSecKey && !this._seeking) {
      this._lastSecKey = secKey;
      if (duration > 0) {
        this.seek.setAttribute('aria-valuetext', `${formatTime(position)} of ${formatTime(duration)}`);
      }
    }
    if (!this._seeking) {
      const v = duration > 0 ? Math.round((position / duration) * SEEK_STEPS) : 0;
      if (v !== this._lastSeekValue) {
        this._lastSeekValue = v;
        this.seek.value = String(v);
        this._paintSeek(v);
      }
    }
  }

  _paintSeek(v) {
    this.seek.style.setProperty('--p', `${(v / SEEK_STEPS) * 100}%`);
  }

  showMessage(text, kind = 'info') {
    const doc = this.doc;
    const el = doc.createElement('p');
    el.className = `msg ${kind === 'error' ? 'error' : ''}`.trim();
    el.textContent = text;
    el.title = 'Click to dismiss';
    const remove = () => el.remove();
    el.addEventListener('click', remove);
    this.messages.append(el);
    if (this.onMessageShown) this.onMessageShown();
    while (this.messages.children.length > MAX_MESSAGES) this.messages.firstElementChild.remove();
    doc.defaultView.setTimeout(remove, MESSAGE_TTL_MS);
  }
}
