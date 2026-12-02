// Fixed-size history ring filled on a clock (rows per second), no heap.
// Adapted from the author's prior MIT project (see README Provenance).
// Lives inside SceneCtx::mem. push_on_clock() pushes at most kMaxCatchUp rows per call so a
// long frame never floods the ring; the fractional phase carries over between frames.
#pragma once

#include <cstring>

namespace grwave {

template <int Rows, int Cols, typename T = float>
struct HistoryRing {
    static constexpr int kRows = Rows;
    static constexpr int kCols = Cols;
    static constexpr int kMaxCatchUp = 8;

    T data[Rows][Cols];
    int head = 0;       // index of the newest row
    int count = 0;      // valid rows, <= Rows
    float phase = 0.0f; // fractional rows pending

    void clear() {
        std::memset(data, 0, sizeof(data));
        head = 0;
        count = 0;
        phase = 0.0f;
    }

    // Row k rows ago (0 = newest). Caller checks k < count.
    const T* row(int k) const { return data[(head - k + Rows * 2) % Rows]; }

    void push(const T* src) {
        head = (head + 1) % Rows;
        std::memcpy(data[head], src, sizeof(T) * Cols);
        if (count < Rows) ++count;
    }

    // Push src as many times as the clock says (rate rows/s). Returns rows pushed.
    // Frozen when !playing.
    int push_on_clock(const T* src, float dt, float rate, bool playing) {
        if (!playing || dt <= 0.0f || rate <= 0.0f) return 0;
        phase += dt * rate;
        int n = 0;
        while (phase >= 1.0f && n < kMaxCatchUp) {
            push(src);
            phase -= 1.0f;
            ++n;
        }
        if (phase >= 1.0f) phase = 0.0f;  // drop the backlog after a stall
        return n;
    }
};

}  // namespace grwave
