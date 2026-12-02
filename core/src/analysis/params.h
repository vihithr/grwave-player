// Tunable analysis / dynamics / layout parameters. One header so a UI can expose them later.
#pragma once

namespace grwave {

// Param ids accepted by grwave_set_param (design §2).
enum ParamId {
    kParamAttack = 0,
    kParamRelease = 1,
    kParamPeakHold = 2,
    kParamPeakGravity = 3,
    kParamDbFloor = 4,
    kParamReducedMotion = 5,
    kParamTime = 6,
};

struct Params {
    // Exposed through grwave_set_param.
    float attack_s = 0.012f;
    float release_s = 0.28f;
    float peak_hold_s = 0.45f;
    float peak_gravity = 2.2f;   // units / s^2
    float db_floor = -72.0f;
    bool reduced_motion = false;

    // Internal defaults (not yet exposed).
    float band_lo_hz = 30.0f;
    float band_hi_hz = 16000.0f;
    float tilt_db_per_oct = 3.0f;   // applied above tilt_pivot_hz
    float tilt_pivot_hz = 1000.0f;

    float level_db_floor = -60.0f;  // VU / peak meter range
    float vu_integration_s = 0.3f;
    float level_peak_hold_s = 1.2f;
    float level_peak_fall = 1.5f;   // units / s, linear
    float signal_lamp_db = -40.0f;

    float ghost_life_s = 0.6f;
    float ghost_interval_s = 0.15f;
};

constexpr int kDefaultWindow = 2048;
constexpr int kMinWindow = 256;
constexpr int kMaxWindow = 16384;
constexpr int kScopePoints = 256;
constexpr int kScopeTrail = 3;      // previous frames kept for phosphor persistence
constexpr int kDrawListCapacity = 64 * 1024;   // floats
constexpr int kStringCapacity = 8 * 1024;      // bytes
constexpr int kTitleCapacity = 512;            // bytes incl. terminator
constexpr float kMaxDt = 0.25f;

}  // namespace grwave
