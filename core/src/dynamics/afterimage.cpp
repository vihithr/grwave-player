#include "dynamics/afterimage.h"

namespace grwave {

void Afterimage::reset() {
    for (Ghost& g : ghosts_) {
        for (float& b : g.bands) b = 0.0f;
        g.age = 0.0f;
        g.live = false;
    }
    since_capture_ = 0.0f;
    next_ = 0;
}

void Afterimage::step(const float* bands, float dt, float interval_s, float life_s, bool enabled) {
    if (!enabled) {
        reset();
        return;
    }
    for (Ghost& g : ghosts_) {
        if (!g.live) continue;
        g.age += dt;
        if (g.age >= life_s) g.live = false;
    }
    since_capture_ += dt;
    if (since_capture_ < interval_s) return;
    since_capture_ -= interval_s;
    if (since_capture_ > interval_s) since_capture_ = 0.0f;  // long stall: don't burst-capture

    float energy = 0.0f;
    for (int b = 0; b < kBandCount; ++b) energy += bands[b];
    if (energy / kBandCount < 0.02f) return;  // silence leaves no ghosts

    Ghost& g = ghosts_[next_];
    next_ = (next_ + 1) % kGhostSlots;
    for (int b = 0; b < kBandCount; ++b) g.bands[b] = bands[b];
    g.age = 0.0f;
    g.live = true;
}

}  // namespace grwave
