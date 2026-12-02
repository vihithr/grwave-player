#include "dynamics/ballistics.h"

#include <cmath>

namespace grwave {

float follow(float current, float target, float dt, float tau) {
    if (dt <= 0.0f) return current;
    if (tau <= 1e-6f) return target;
    return current + (target - current) * (1.0f - std::exp(-dt / tau));
}

void GravityPeak::step(float input, float dt, float hold_s, float gravity) {
    if (input >= value) {
        value = input;
        hold = hold_s;
        velocity = 0.0f;
        return;
    }
    float t = dt;
    if (hold > 0.0f) {
        if (hold >= t) { hold -= t; return; }
        t -= hold;  // fall only for the part of dt after the hold expired
        hold = 0.0f;
    }
    value -= velocity * t + 0.5f * gravity * t * t;
    velocity += gravity * t;
    if (value <= input) {
        value = input;
        velocity = 0.0f;
    }
}

void LinearPeak::step(float input, float dt, float hold_s, float fall_rate) {
    if (input >= value) {
        value = input;
        hold = hold_s;
        return;
    }
    float t = dt;
    if (hold > 0.0f) {
        if (hold >= t) { hold -= t; return; }
        t -= hold;
        hold = 0.0f;
    }
    value -= fall_rate * t;
    if (value < input) value = input;
}

void Ballistics::reset() {
    for (int b = 0; b < kBandCount; ++b) {
        bands_[b] = 0.0f;
        peaks_[b] = 0.0f;
        band_peak_[b] = GravityPeak{};
    }
    level_peak_[0] = LinearPeak{};
    level_peak_[1] = LinearPeak{};
    for (float& l : levels_) l = 0.0f;
}

void Ballistics::step(const float* targets, const RawLevels& raw, float dt, const Params& p) {
    for (int b = 0; b < kBandCount; ++b) {
        const float t = targets[b];
        const float tau = t >= bands_[b] ? p.attack_s : p.release_s;
        bands_[b] = follow(bands_[b], t, dt, tau);
        band_peak_[b].step(bands_[b], dt, p.peak_hold_s, p.peak_gravity);
        peaks_[b] = band_peak_[b].value;
    }
    for (int c = 0; c < 2; ++c) {
        levels_[c] = follow(levels_[c], raw.rms[c], dt, p.vu_integration_s);
        level_peak_[c].step(raw.peak[c], dt, p.level_peak_hold_s, p.level_peak_fall);
        levels_[2 + c] = level_peak_[c].value;
    }
}

}  // namespace grwave
