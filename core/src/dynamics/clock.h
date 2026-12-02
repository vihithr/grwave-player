// Elastic clock: music changes the speed, the phase never jumps.
// Adapted from the author's prior MIT project (see README Provenance).
// clock += dt * (base + a * hold + b * hit); frozen while not playing.
#pragma once

namespace grwave {

struct ElasticClock {
    float t = 0.0f;
    void step(float dt, bool playing, float base, float a = 0.0f, float hold = 0.0f,
              float b = 0.0f, float hit = 0.0f) {
        if (!playing || dt <= 0.0f) return;
        t += dt * (base + a * hold + b * hit);
    }
    void reset() { t = 0.0f; }
};

}  // namespace grwave
