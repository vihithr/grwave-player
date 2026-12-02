// Whole-track overview: a per-channel peak envelope for the face's progress bar.
//
// computeOverview(buffer, points) -> Float32Array(points * 2) of [peakL, peakR] pairs, 0..1.
// Each point is max(|sample|) over its slice of the track, so the bar never overstates a level.
// A mono buffer gives L = R.
//
// The scan reads every sample (a 3-minute stereo track is ~16 M reads), so the host runs it as a
// time-sliced job: createOverviewJob().step(budgetMs) works bin by bin and returns when the budget
// is spent. computeOverviewAsync() drives that on idle callbacks (setTimeout where there are none)
// with a 2 ms slice, so no frame loses more than a few milliseconds to it.

export const OVERVIEW_POINTS = 512;
const SLICE_MS = 2;
const IDLE_TIMEOUT_MS = 200;

const clock = () => (typeof performance !== 'undefined' ? performance.now() : Date.now());

/**
 * @param {{length: number, numberOfChannels: number, getChannelData: (c: number) => Float32Array}} buffer
 * @param {number} [points]
 */
export function createOverviewJob(buffer, points = OVERVIEW_POINTS, now = clock) {
  const n = buffer.length | 0;
  const left = n > 0 ? buffer.getChannelData(0) : null;
  const right = n > 0 && buffer.numberOfChannels > 1 ? buffer.getChannelData(1) : left;
  const out = new Float32Array(points * 2);
  let bin = 0;
  return {
    out,
    get done() { return bin >= points; },
    /** Process bins until `budgetMs` has elapsed (always at least one). Returns true when finished. */
    step(budgetMs = SLICE_MS) {
      const t0 = now();
      while (bin < points) {
        if (left) {
          const a = Math.floor((bin * n) / points);
          let b = Math.floor(((bin + 1) * n) / points);
          if (b <= a) b = Math.min(a + 1, n);
          let pl = 0;
          let pr = 0;
          for (let i = a; i < b; i++) {
            const l = left[i];
            const r = right[i];
            const al = l < 0 ? -l : l;
            const ar = r < 0 ? -r : r;
            if (al > pl) pl = al;
            if (ar > pr) pr = ar;
          }
          out[bin * 2] = pl > 1 ? 1 : pl;
          out[bin * 2 + 1] = pr > 1 ? 1 : pr;
        }
        bin++;
        if (bin < points && now() - t0 >= budgetMs) return false;
      }
      return true;
    },
  };
}

/** Synchronous variant: tests and small buffers. */
export function computeOverview(buffer, points = OVERVIEW_POINTS) {
  const job = createOverviewJob(buffer, points);
  job.step(Infinity);
  return job.out;
}

function defaultSchedule(fn) {
  const g = globalThis;
  if (typeof g.requestIdleCallback === 'function') g.requestIdleCallback(fn, { timeout: IDLE_TIMEOUT_MS });
  else g.setTimeout(fn, 0);
}

/**
 * Compute off the hot path. Resolves with the peaks, or null when `cancelled()` turned true first.
 * @param {object} buffer
 * @param {number} [points]
 * @param {{cancelled?: () => boolean, schedule?: (fn: () => void) => void, budgetMs?: number, now?: () => number}} [opts]
 */
export function computeOverviewAsync(buffer, points = OVERVIEW_POINTS, opts = {}) {
  const { cancelled = () => false, schedule = defaultSchedule, budgetMs = SLICE_MS, now = clock } = opts;
  return new Promise((resolve, reject) => {
    let job;
    try { job = createOverviewJob(buffer, points, now); } catch (e) { reject(e); return; }
    const run = () => {
      if (cancelled()) { resolve(null); return; }
      try {
        if (job.step(budgetMs)) resolve(job.out);
        else schedule(run);
      } catch (e) {
        reject(e);
      }
    };
    schedule(run);
  });
}
