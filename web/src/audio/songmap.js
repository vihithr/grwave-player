// Song map feeder: streams a decoded track into the core's song-map builder in idle time.
//
// createSongMapJob(buffer, core, opts) -> { step(budgetMs), cancel(), progress, state }.
// The core exposes songmapBegin / songmapBuffer / songmapFeed / songmapStep / songmapClear (ABI v5).
// The job copies the channels into the core's chunk buffer (kSongMapChunk frames at a time), then calls
// songmapStep until the analysis reports done. One chunk copy + feed, or one songmapStep call, is the
// smallest unit; step(budgetMs) checks the clock between units, so a slice never overruns by more than one unit.
// A mono buffer feeds the same data to both channels.

export const SONGMAP_CHUNK = 16384;     // GRWAVE_SONGMAP_CHUNK
export const SONGMAP_WORK_UNITS = 6;    // work units per songmapStep call
export const SONGMAP_RATE = 48000;      // analysis rate on every device (the native tools use the same)
const SLICE_MS = 4;
const IDLE_TIMEOUT_MS = 200;

/**
 * Resolves to the buffer resampled to SONGMAP_RATE (stereo kept, mono stays mono), or the buffer itself when it is
 * already at that rate or OfflineAudioContext is missing / fails. The copy lives only as long as the job.
 */
export async function resampleForSongMap(buffer) {
  if (!buffer || buffer.sampleRate === SONGMAP_RATE) return buffer;
  const Ctx = typeof OfflineAudioContext !== 'undefined' ? OfflineAudioContext
    : (typeof webkitOfflineAudioContext !== 'undefined' ? webkitOfflineAudioContext : null);   // eslint-disable-line no-undef
  if (!Ctx) return buffer;
  try {
    const ch = Math.min(2, buffer.numberOfChannels);
    const len = Math.max(1, Math.ceil(buffer.duration * SONGMAP_RATE));
    const ctx = new Ctx(ch, len, SONGMAP_RATE);
    const src = ctx.createBufferSource();
    src.buffer = buffer;
    src.connect(ctx.destination);
    src.start(0);
    return await ctx.startRendering();
  } catch {
    return buffer;
  }
}

const clock = () => (typeof performance !== 'undefined' ? performance.now() : Date.now());

/**
 * @param {{length: number, sampleRate: number, duration?: number, numberOfChannels: number, getChannelData: (c: number) => Float32Array}} buffer
 * @param {object} core wrapper with the songmap* methods
 * @param {{now?: () => number}} [opts]
 */
export function createSongMapJob(buffer, core, opts = {}) {
  const now = opts.now || clock;
  const n = buffer && buffer.length > 0 ? buffer.length | 0 : 0;
  const sr = buffer ? buffer.sampleRate : 0;
  let phase = 'begin';          // begin -> feed -> analyse -> done | failed | cancelled
  let pos = 0;
  let left = null;
  let right = null;

  const fail = () => {
    if (phase !== 'failed') { phase = 'failed'; safeClear(); }
    return 'failed';
  };
  const safeClear = () => { try { core.songmapClear(); } catch { /* core gone */ } };

  /** One unit of work; returns false when the job is finished (done / failed). */
  const unit = () => {
    if (phase === 'begin') {
      if (n === 0 || !(sr > 0)) { fail(); return false; }
      const dur = Number.isFinite(buffer.duration) && buffer.duration > 0 ? buffer.duration : n / sr;
      if (core.songmapBegin(sr, dur) < 0) { fail(); return false; }
      left = buffer.getChannelData(0);
      right = buffer.numberOfChannels > 1 ? buffer.getChannelData(1) : left;
      phase = 'feed';
    } else if (phase === 'feed') {
      const len = Math.min(SONGMAP_CHUNK, n - pos);
      // Fetch the heap views per chunk: they are invalidated if the heap ever grows.
      const bl = core.songmapBuffer(0);
      const br = core.songmapBuffer(1);
      if (!bl || !br) { fail(); return false; }
      bl.set(left.subarray(pos, pos + len));
      if (right === left) br.set(bl.subarray(0, len)); else br.set(right.subarray(pos, pos + len));
      core.songmapFeed(len);
      pos += len;
      if (pos >= n) phase = 'analyse';
    } else if (phase === 'analyse') {
      const r = core.songmapStep(SONGMAP_WORK_UNITS);
      if (r < 0) { fail(); return false; }
      if (r === 0) { phase = 'done'; return false; }
    }
    return true;
  };

  return {
    get state() { return phase; },
    /** 0..1: feeding is 90 % of the bar, the finalizing steps the rest. */
    get progress() {
      if (phase === 'done') return 1;
      if (phase === 'begin' || phase === 'failed' || phase === 'cancelled') return 0;
      return n > 0 ? 0.9 * (pos / n) : 0;
    },
    /** Work until `budgetMs` has elapsed (always at least one unit). 'running' | 'done' | 'failed' | 'cancelled'. */
    step(budgetMs = SLICE_MS) {
      if (phase === 'done' || phase === 'failed' || phase === 'cancelled') return phase;
      const t0 = now();
      try {
        do {
          if (!unit()) return phase === 'done' ? 'done' : 'failed';
        } while (now() - t0 < budgetMs);
      } catch {
        return fail();
      }
      return 'running';
    },
    /** Stop feeding and drop whatever the core holds for this job. */
    cancel() {
      if (phase === 'failed' || phase === 'cancelled') return;
      const began = phase !== 'begin';
      phase = 'cancelled';
      if (began) safeClear();
    },
  };
}

function defaultSchedule(fn) {
  const g = globalThis;
  if (typeof g.requestIdleCallback === 'function') g.requestIdleCallback(fn, { timeout: IDLE_TIMEOUT_MS });
  else g.setTimeout(fn, 0);
}

/**
 * Drive a job on idle callbacks. Resolves with its final state ('done' | 'failed' | 'cancelled').
 * @param {ReturnType<typeof createSongMapJob>} job
 * @param {{schedule?: (fn: () => void) => void, budgetMs?: number}} [opts]
 */
export function runSongMapJob(job, opts = {}) {
  const { schedule = defaultSchedule, budgetMs = SLICE_MS } = opts;
  return new Promise((resolve) => {
    const run = () => {
      const s = job.step(budgetMs);
      if (s === 'running') schedule(run); else resolve(s);
    };
    schedule(run);
  });
}
