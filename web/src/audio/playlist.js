// Playlist model + file import.
//
// Items: { id, kind: 'demo'|'file', title, label, file, buffer, duration, status }
//   status: 'ready' | 'decoding' | 'error'
//
// Decoding uses a throwaway OfflineAudioContext, so import works before any user
// gesture has created the real AudioContext. decodeAudioData is async and runs
// off the main thread; files are decoded one at a time to bound memory.
// Decoded PCM is large, so only the most recently used MAX_CACHED file buffers
// stay in memory; evicted items are re-decoded from their File on demand.

const MAX_CACHED = 4;
const MAX_ITEMS = 200;
const MAX_FILE_BYTES = 300 * 1024 * 1024;
export const DEMO_TITLE_HINT = 'Moth Hymn for a Dying Valve';

let nextId = 1;

function stripExtension(name) {
  const dot = name.lastIndexOf('.');
  const base = dot > 0 ? name.slice(0, dot) : name;
  return base.trim() || name;
}

function demoLabel(title) {
  return `GRʷAVE Demo — ${title} (synthesized)`;
}

// Bundled audio files shipped with the site (see ASSETS.md for provenance).
// They are permanent like the synthesized demo (kind 'demo') but fetched from a URL.
const MM3 = 'AI-generated · MiniMax Music 3';
export const BUNDLED_TRACKS = [
  { file: 'mm3-possession-protocol.opus', title: 'Possession Protocol [AI]', credit: MM3, duration: 162.11 },
  { file: 'mm3-seance-frequency.opus', title: 'Séance Frequency [AI]', credit: MM3, duration: 73.41 },
  { file: 'mm3-lantern-jig.opus', title: 'Lantern Jig [AI]', credit: MM3, duration: 51.41 },
  { file: 'pd-danse-macabre-stokowski-1925.opus', title: 'Saint-Saëns — Danse macabre', credit: 'Stokowski 1925, public domain', duration: 180.01 },
  { file: 'pd-hall-mountain-king-musopen.opus', title: 'Grieg — In the Hall of the Mountain King', credit: 'Musopen, public domain', duration: 154.01 },
  { file: 'pd-chopin-funeral-march-xenopoulos.opus', title: 'Chopin — Marche funèbre', credit: 'Xenopoulos, CC0', duration: 180.03 },
];

function bundledLabel(t) {
  return `${t.title} (${t.credit})`;
}

export class Playlist {
  constructor() {
    this.items = [];
    this.version = 0;
    this._decoder = null;
    this._chain = Promise.resolve();
    this._cached = []; // file items holding a decoded buffer, oldest first
    this._demoPromise = null;
    this.items.push({
      id: nextId++,
      kind: 'demo',
      title: DEMO_TITLE_HINT,
      label: demoLabel(DEMO_TITLE_HINT),
      file: null,
      buffer: null,
      duration: 0,
      status: 'ready',
    });
    for (const t of BUNDLED_TRACKS) {
      this.items.push({
        id: nextId++,
        kind: 'demo',
        title: t.title,
        label: bundledLabel(t),
        url: new URL(`../../audio/${t.file}`, import.meta.url).href,
        file: null,
        buffer: null,
        duration: t.duration,
        status: 'ready',
      });
    }
  }

  /** Number of permanent items (synthesized demo + bundled tracks). */
  get permanentCount() {
    return this.items.filter((it) => it.kind === 'demo').length;
  }

  async _fetchDecode(item) {
    const res = await fetch(item.url);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    return this._getDecoder().decodeAudioData(await res.arrayBuffer());
  }

  _touch() {
    this.version++;
  }

  _getDecoder() {
    if (!this._decoder) {
      const OAC = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;
      if (!OAC) throw new Error('Web Audio is not supported in this browser');
      this._decoder = new OAC(2, 1, 44100);
    }
    return this._decoder;
  }

  async _decode(file) {
    const data = await file.arrayBuffer();
    return this._getDecoder().decodeAudioData(data);
  }

  indexOf(item) {
    return this.items.indexOf(item);
  }

  /**
   * Import files one after another. Returns after all are processed.
   * @param {File[]} files
   * @param {{onError?: (msg: string) => void, onChange?: () => void}} [hooks]
   */
  addFiles(files, hooks = {}) {
    const list = Array.from(files);
    const run = async () => {
      let added = 0;
      for (const file of list) {
        if (this.items.length >= MAX_ITEMS) {
          hooks.onError?.(`Playlist is full (${MAX_ITEMS} items). Skipped ${file.name}.`);
          continue;
        }
        if (file.size > MAX_FILE_BYTES) {
          hooks.onError?.(`${file.name}: too large to decode (limit ${MAX_FILE_BYTES >> 20} MB).`);
          continue;
        }
        const item = {
          id: nextId++,
          kind: 'file',
          title: stripExtension(file.name),
          label: stripExtension(file.name),
          file,
          buffer: null,
          duration: 0,
          status: 'decoding',
        };
        this.items.push(item);
        this._touch();
        hooks.onChange?.();
        try {
          const buffer = await this._decode(file);
          if (!this.items.includes(item)) continue; // removed while decoding
          item.duration = buffer.duration;
          item.status = 'ready';
          this._remember(item, buffer, null);
          added++;
        } catch {
          const at = this.items.indexOf(item);
          if (at >= 0) this.items.splice(at, 1);
          hooks.onError?.(`${file.name}: cannot be decoded (unsupported or damaged audio).`);
        }
        this._touch();
        hooks.onChange?.();
      }
      return added;
    };
    const p = this._chain.then(run, run);
    this._chain = p.catch(() => {});
    return p;
  }

  _remember(item, buffer, protect) {
    item.buffer = buffer;
    const at = this._cached.indexOf(item);
    if (at >= 0) this._cached.splice(at, 1);
    this._cached.push(item);
    while (this._cached.length > MAX_CACHED) {
      const idx = this._cached.findIndex((it) => it !== protect && it !== item);
      if (idx < 0) break;
      const [old] = this._cached.splice(idx, 1);
      old.buffer = null;
    }
  }

  /**
   * Return a decoded AudioBuffer for the item, decoding / synthesizing if needed.
   * @param {object} item
   * @param {number} sampleRate rate for synthesizing the demo track
   */
  async ensureBuffer(item, sampleRate) {
    if (item.buffer) {
      if (item.kind === 'file') this._remember(item, item.buffer, item);
      return item.buffer;
    }
    if (item.url) {
      const buffer = await this._fetchDecode(item);
      item.duration = buffer.duration;
      this._remember(item, buffer, item);
      return buffer;
    }
    if (item.kind === 'demo') {
      if (!this._demoPromise) {
        this._demoPromise = import('./demo-track.js')
          .then((m) => m.renderDemoTrack(sampleRate))
          .catch((e) => {
            this._demoPromise = null;
            throw e;
          });
      }
      const { buffer, title } = await this._demoPromise;
      item.buffer = buffer;
      item.duration = buffer.duration;
      item.title = title;
      item.label = demoLabel(title);
      this._touch();
      return buffer;
    }
    const buffer = await this._decode(item.file);
    item.duration = buffer.duration;
    this._remember(item, buffer, item);
    return buffer;
  }

  /** Remove a file item. The demo is permanent (R2.5). Returns true if removed. */
  remove(index) {
    const item = this.items[index];
    if (!item || item.kind === 'demo') return false;
    this.items.splice(index, 1);
    const c = this._cached.indexOf(item);
    if (c >= 0) this._cached.splice(c, 1);
    item.buffer = null;
    this._touch();
    return true;
  }

  /** Remove every file item, keeping the demo. */
  clear() {
    const keep = this.items.filter((it) => it.kind === 'demo');
    const changed = keep.length !== this.items.length;
    for (const it of this.items) if (it.kind !== 'demo') it.buffer = null;
    this.items = keep;
    this._cached = this._cached.filter((it) => it.kind === 'demo');
    if (changed) this._touch();
    return changed;
  }
}
