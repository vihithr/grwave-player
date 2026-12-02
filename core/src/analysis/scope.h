// Oscilloscope capture: triggered, decimated L/R traces plus a short phosphor history.
#pragma once

#include "analysis/params.h"

namespace grwave {

struct ScopeTraces {
    // traces[0] = current frame, traces[1..kScopeTrail] = older frames. Values -1..1.
    float points[kScopeTrail + 1][2][kScopePoints];
    int valid;  // how many entries of points[] hold real data (0 after reset)
};

class Scope {
public:
    void reset();
    // Shifts history and captures a new trace from the window. No allocation.
    void capture(const float* left, const float* right, int n, bool silent);
    const ScopeTraces& traces() const { return t_; }

private:
    ScopeTraces t_{};
};

}  // namespace grwave
