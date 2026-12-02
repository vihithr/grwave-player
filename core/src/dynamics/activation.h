// Activation state machine (Phase 2 design §2): DORMANT / AWAKE / MANIFEST / POSSESSED.
// One instance per context, stepped once per frame from the analysis output only.
// Everything is expressed in seconds and integrated with real dt (frame-rate independent).
#pragma once

#include "analysis/bands.h"
#include "analysis/params.h"

namespace grwave {

enum ActivationState { kDormant = 0, kAwake = 1, kManifest = 2, kPossessed = 3 };

struct ActivationOut {
    int state = kDormant;
    float reveal_awake = 0.0f;      // reveal_1: eases to 1 when state >= AWAKE
    float reveal_manifest = 0.0f;   // reveal_2: eases to 1 when state >= MANIFEST
    float surge = 0.0f;             // POSSESSED burst envelope 0..1
    float flash = 0.0f;             // 0..1, nonzero only for flash_s at a surge rise
    float drive = 0.0f;
    float energy = 0.0f;
    float onset = 0.0f;
    float hi_density = 0.0f;
    float width = 0.0f;
    float follow = 0.0f;            // A: slow follower of drive (debug / tests)
    float cooldown = 0.0f;          // seconds left before POSSESSED may re-enter
};

class Activation {
public:
    // Clears every follower, envelope, dwell and cooldown; output is DORMANT immediately.
    void reset();

    // bands: kBandCount values 0..1; levels: [rmsL, rmsR, peakL, peakR] 0..1. Either may be null
    // (missing analysis is silence), and non-finite values are treated as 0.
    // playing: false when paused or stopped (drive is forced to 0 so the state releases).
    // phrase_lift: Features::phrase_lift (0.5 = flat); a building phrase pushes the drive up, a fading one down.
    void step(const float* bands, const float* levels, float dt, bool playing, bool reduced_motion,
              const ActivationParams& p, float phrase_lift = 0.5f);

    const ActivationOut& out() const { return out_; }

private:
    void update_signals(const float* bands, const float* levels, float dt, bool playing,
                        const ActivationParams& p, float phrase_lift);
    void update_machine(float dt, bool playing, bool reduced_motion, const ActivationParams& p);

    ActivationOut out_;
    float energy_avg_ = 0.0f;
    bool avg_init_ = false;
    float hi_avg_ = 0.0f;
    float sig_t_ = 0.0f;          // seconds of audible signal since reset (warm-up gate)
    float low_s_ = 0.0f, low_min_ = 0.0f;   // smoothed low band and its slowly rising recent minimum (drop detector)
    bool low_init_ = false;
    bool drop_ = false;
    bool hi_init_ = false;
    float onset_base_ = 0.0f;
    float onset_mean_ = 0.0f;
    float a_ = 0.0f;
    int base_ = kDormant;         // DORMANT..MANIFEST (POSSESSED is the burst on top)
    float dwell_ = 0.0f;
    float climax_ = 0.0f;
    bool burst_ = false;
    float burst_t_ = 0.0f;
    float cooldown_ = 0.0f;
    float flash_t_ = 0.0f;        // seconds of flash left
    float flash_gap_ = 0.0f;      // seconds until the next flash may start
    float reveal_[2] = {0.0f, 0.0f};
};

}  // namespace grwave
