#include "analysis/scope.h"

#include <cstring>

namespace grwave {

void Scope::reset() { std::memset(&t_, 0, sizeof(t_)); }

void Scope::capture(const float* left, const float* right, int n, bool silent) {
    std::memmove(&t_.points[1], &t_.points[0], sizeof(t_.points[0]) * kScopeTrail);
    if (t_.valid < kScopeTrail + 1) ++t_.valid;

    if (silent || n < kScopePoints * 2) {
        std::memset(&t_.points[0], 0, sizeof(t_.points[0]));
        return;
    }
    // Show half the window, starting at a rising zero crossing of the mono sum so the trace holds still.
    const int span = n / 2;
    int start = 0;
    float prev = left[0] + right[0];
    for (int i = 1; i < n - span; ++i) {
        const float cur = left[i] + right[i];
        if (prev <= 0.0f && cur > 0.0f) { start = i; break; }
        prev = cur;
    }
    const int step = span / kScopePoints;
    const float inv = 1.0f / static_cast<float>(step);
    const float* ch[2] = {left, right};
    for (int c = 0; c < 2; ++c) {
        const float* x = ch[c] + start;
        float* out = t_.points[0][c];
        for (int p = 0; p < kScopePoints; ++p) {
            float acc = 0.0f;
            for (int k = 0; k < step; ++k) acc += x[p * step + k];
            float v = acc * inv;
            if (!(v == v)) v = 0.0f;
            out[p] = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
        }
    }
}

}  // namespace grwave
