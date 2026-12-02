// Frame-rate independent meter dynamics. All constants are seconds, integrated with real dt.
#pragma once

#include "analysis/bands.h"
#include "analysis/levels.h"
#include "analysis/params.h"

namespace grwave {

// One-pole follower step: exact for any dt.
float follow(float current, float target, float dt, float tau);

// Peak cap with hold, then constant-acceleration fall (exact kinematics, frame-rate independent).
struct GravityPeak {
    float value = 0.0f;
    float hold = 0.0f;
    float velocity = 0.0f;
    void step(float input, float dt, float hold_s, float gravity);
};

// Peak marker with hold, then linear fall.
struct LinearPeak {
    float value = 0.0f;
    float hold = 0.0f;
    void step(float input, float dt, float hold_s, float fall_rate);
};

class Ballistics {
public:
    void reset();
    void step(const float* band_targets, const RawLevels& raw, float dt, const Params& p);

    const float* bands() const { return bands_; }
    const float* peaks() const { return peaks_; }
    const float* levels() const { return levels_; }  // rmsL, rmsR, peakL, peakR

private:
    float bands_[kBandCount] = {};
    float peaks_[kBandCount] = {};
    GravityPeak band_peak_[kBandCount];
    LinearPeak level_peak_[2];
    float levels_[4] = {};
};

}  // namespace grwave
