// Stable target lock: a reticle that dwells on its target instead of jittering between two near-equal peaks.
// Adapted from the author's prior MIT project (see README Provenance).
// It dwells for dwell_s, switches only when the challenger beats the incumbent by `margin`, and damps the
// drawn position with a first-order follower (tau ~ 65 ms, the prior 0.22 lerp at 60 fps), so it is
// frame-rate independent and has no heap. Lives inside SceneCtx::mem.
#pragma once

#include <cmath>

namespace grwave {

struct StableLock {
    int target = -1;     // -1 = nothing locked
    float hold = 0.0f;   // seconds left before the target may change
    float sx = 0.0f, sy = 0.0f;
    bool has_pos = false;

    void reset() { *this = StableLock{}; }

    // best_idx / best_val: the strongest candidate this frame; cur_val: the incumbent's current value.
    // Below min_thresh the lock is released once the dwell has expired. Returns the locked index or -1.
    int update(int best_idx, float best_val, float cur_val, float dt, float min_thresh,
               float dwell_s = 0.6f, float margin = 1.25f) {
        if (dt > 0.0f && hold > 0.0f) hold = hold > dt ? hold - dt : 0.0f;
        if (best_val < min_thresh) {
            if (hold <= 0.0f) target = -1;
            return target;
        }
        if (target < 0) {
            target = best_idx;
            hold = dwell_s;
        } else if (best_idx != target && hold <= 0.0f && best_val > cur_val * margin) {
            target = best_idx;
            hold = dwell_s;
        }
        return target;
    }

    // Damped drawn position (tau seconds).
    void smooth(float x, float y, float dt, float tau = 0.065f) {
        if (!has_pos) {
            sx = x;
            sy = y;
            has_pos = true;
        } else if (dt > 0.0f) {
            const float a = tau > 1e-4f ? 1.0f - std::exp(-dt / tau) : 1.0f;
            sx += (x - sx) * a;
            sy += (y - sy) * a;
        }
    }
};

}  // namespace grwave
