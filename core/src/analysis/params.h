// Tunable analysis / dynamics / activation / layout parameters.
// One header so a UI can expose them later. All time constants are seconds.
#pragma once

namespace grwave {

// Param ids accepted by grwave_set_param.
enum ParamId {
    kParamAttack = 0,
    kParamRelease = 1,
    kParamPeakHold = 2,
    kParamPeakGravity = 3,
    kParamDbFloor = 4,
    kParamReducedMotion = 5,
    kParamTime = 6,
    kParamContestMode = 7,
    kParamContestPeriod = 8,
};

// Activation state machine (Phase 2 design §2).
struct ActivationParams {
    // drive = w_energy * energy_n + w_hi * bright + w_onset * min(onset / onset_norm, 1) + w_width * width
    // Weights were tuned on recorded demo and AI-track band data: absolute RMS level is nearly flat on
    // mastered music (0.4..0.75 on the -60 dB scale), so brightness and section-relative loudness carry
    // the transformation.
    float w_energy = 0.36f;
    float w_hi = 0.46f;
    float w_onset = 0.12f;
    float w_width = 0.06f;
    float onset_norm = 3.0f;

    // energy_n = energy_abs_mix * map(energy) + (1 - energy_abs_mix) * relative loudness.
    // map(): energy_lo..energy_lo + energy_span -> 0..1. Relative = 0.5 at the track's slow average
    // (energy_avg_s), so a quiet master still transforms in its louder sections.
    float energy_lo = 0.45f;
    float energy_span = 0.40f;
    float energy_abs_mix = 0.6f;
    float energy_avg_s = 12.0f;
    float energy_rel_gain = 3.0f;

    // onset = low-band rise over its slow baseline, divided by its running mean
    int onset_band_hi = 7;           // bands 0..onset_band_hi
    float onset_base_s = 0.25f;      // low-band baseline follower
    float onset_mean_s = 4.0f;       // running mean of the rise
    float onset_floor = 0.03f;       // minimum denominator, keeps jitter from reading as onsets

    // hi_density = mean of bands hi_band_lo..42, mapped hi_lo..hi_lo + hi_span -> 0..1 inside drive
    int hi_band_lo = 30;
    float hi_lo = 0.03f;
    float hi_span = 0.17f;
    float rise_s = 0.6f;             // follower A of drive
    float fall_s = 2.0f;

    float awake_enter = 0.20f;
    float awake_leave = 0.12f;
    float manifest_enter = 0.48f;
    float manifest_leave = 0.36f;
    float min_dwell_s = 1.2f;

    float surge_onset = 2.5f;        // surge = onset > surge_onset AND A > surge_level
    float surge_level = 0.62f;
    float climax_level = 0.78f;      // climax = A > climax_level held for climax_hold_s
    float climax_hold_s = 2.0f;
    float possess_after_manifest_s = 3.0f;   // POSSESSED needs this long in MANIFEST first

    float burst_rise_s = 0.15f;
    float burst_hold_s = 1.6f;
    float burst_fall_s = 1.2f;
    float cooldown_s = 10.0f;

    float reveal_s = 0.35f;          // reveal_k easing
    float flash_s = 0.12f;           // flash length at surge rise
    float flash_gap_s = 0.34f;       // minimum gap between flashes (<= 3 per second)
};

// Contest Director (Phase 2 design §4).
struct ContestParams {
    float period_s = 32.0f;
    float grace_s = 4.0f;            // switch at period + grace regardless of phrase
    float onset_switch = 2.0f;       // phrase boundary: onset above this
    float quiet_energy = 0.06f;      // phrase boundary: energy below this ...
    float quiet_s = 0.5f;            // ... for this long
    float transition_s = 0.35f;
    float transition_reduced_s = 0.2f;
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

    ActivationParams act;
    ContestParams contest;
};

constexpr int kDefaultWindow = 2048;
constexpr int kMinWindow = 256;
constexpr int kMaxWindow = 16384;
constexpr int kScopePoints = 256;
constexpr int kScopeTrail = 3;      // previous frames kept for phosphor persistence
constexpr int kDrawListCapacity = 128 * 1024;  // floats
constexpr int kStringCapacity = 8 * 1024;      // bytes
constexpr int kTitleCapacity = 512;            // bytes incl. terminator
constexpr float kMaxDt = 0.25f;

}  // namespace grwave
