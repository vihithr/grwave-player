// "Ghost" afterimages: snapshots of the band shape that age, drift upward and fade.
#pragma once

#include "analysis/bands.h"

namespace grwave {

constexpr int kGhostSlots = 4;

struct Ghost {
    float bands[kBandCount];
    float age;     // seconds since capture
    bool live;
};

class Afterimage {
public:
    void reset();
    // Ages ghosts by dt and captures the current shape every interval_s. No allocation.
    void step(const float* bands, float dt, float interval_s, float life_s, bool enabled);

    const Ghost* ghosts() const { return ghosts_; }

private:
    Ghost ghosts_[kGhostSlots] = {};
    float since_capture_ = 0.0f;
    int next_ = 0;
};

}  // namespace grwave
