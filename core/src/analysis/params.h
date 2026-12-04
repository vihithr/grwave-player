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
    kParamShowMode = 9,         // 0 manual scene, 1 Show mode (scenes rotate on phrase boundaries)
    kParamShowMinScene = 10,    // seconds, Show mode minimum per scene (>= 4)
};

// Activation state machine (Phase 2 design §2).
struct ActivationParams {
    // drive = w_energy * energy_n + w_hi * hi_n + w_onset * min(onset / onset_norm, 1) + w_width * width
    // Phase 2b retune (measured on the bundled orchestral recordings and two user tracks, at the default
    // 0.8 volume and at full volume): both loudness and brightness are mostly RELATIVE to the track's own
    // running average (rel_center at the average), so a dull 1925 orchestra reaches MANIFEST in its loud
    // passages, a brickwalled electronic master still moves between AWAKE and MANIFEST, and the volume
    // slider (the core hears the post-volume signal) barely changes the result.
    // Weights were tuned on recorded demo and AI-track band data: absolute RMS level is nearly flat on
    // mastered music (0.4..0.75 on the -60 dB scale), so brightness and section-relative loudness carry
    // the transformation.
    float w_energy = 0.50f;
    float w_hi = 0.36f;
    float w_onset = 0.11f;
    float w_width = 0.05f;
    // Phase 2c: a building phrase (phrase_lift > 0.5) adds up to w_lift to the drive; a fading one adds nothing
    // (symmetric lift made DORMANT share and transitions grow in the offline runs, see the P-B report).
    float w_lift = 0.30f;
    float warmup_s = 10.0f;          // seconds of signal before POSSESSED may start and the drive is uncapped
    float warm_cap = 0.62f;          // drive cap at the start of the warm-up (MANIFEST still reachable)
    // Drop route to POSSESSED (works from AWAKE or MANIFEST): the smoothed low band is drop_rise above its own
    // minimum over the last ~drop_tau_s while a low onset above drop_onset lands.
    float drop_rise = 0.30f;
    float drop_onset = 1.5f;
    float drop_tau_s = 5.0f;
    float onset_norm = 3.0f;

    // energy_n = energy_abs_mix * map(energy) + (1 - energy_abs_mix) * relative loudness.
    // map(): energy_lo..energy_lo + energy_span -> 0..1. Relative = 0.5 at the track's slow average
    // (energy_avg_s), so a quiet master still transforms in its louder sections.
    float energy_lo = 0.45f;
    float energy_span = 0.40f;
    float energy_abs_mix = 0.2f;
    float energy_avg_s = 12.0f;
    float energy_rel_gain = 4.0f;

    // onset = low-band rise over its slow baseline, divided by its running mean
    int onset_band_hi = 7;           // bands 0..onset_band_hi
    float onset_base_s = 0.25f;      // low-band baseline follower
    float onset_mean_s = 4.0f;       // running mean of the rise
    float onset_floor = 0.03f;       // minimum denominator, keeps jitter from reading as onsets

    // hi_density = mean of bands hi_band_lo..42, mapped hi_lo..hi_lo + hi_span -> 0..1 inside drive
    int hi_band_lo = 30;
    float hi_lo = 0.03f;
    float hi_span = 0.17f;
    float hi_abs_mix = 0.2f;         // hi_n = mix * absolute map + (1 - mix) * relative to the track average
    float hi_rel_gain = 0.8f;        // relative brightness: 0.5 + (hi - avg) / avg * gain
    float hi_rel_floor = 0.02f;
    float rel_center = 0.25f;        // value of both relative terms at the track's own average
    float rise_s = 0.6f;             // follower A of drive
    float fall_s = 2.0f;

    float awake_enter = 0.20f;
    float awake_leave = 0.12f;
    float manifest_enter = 0.48f;
    float manifest_leave = 0.36f;
    float min_dwell_s = 4.0f;

    float surge_onset = 2.5f;        // surge = onset > surge_onset AND A > surge_level
    float surge_level = 0.56f;
    float climax_level = 0.70f;      // climax = A > climax_level held for climax_hold_s
    float climax_hold_s = 2.0f;
    float possess_after_manifest_s = 3.0f;   // POSSESSED needs this long in MANIFEST first

    float burst_rise_s = 0.15f;
    float burst_hold_s = 1.6f;
    float burst_fall_s = 1.2f;
    float cooldown_s = 6.0f;

    // POSSESSED hold (sustained climax): with a track profile the burst, once entered, is held while the playhead is
    // in the track's loudest section AND the follow signal A stays above climax_level - possess_leave_margin; dips
    // shorter than possess_grace_s are bridged; possess_max_hold_s forces the release. Then burst_fall_s and cooldown_s.
    // Without a profile (live input, flat dynamics) the short burst above is unchanged.
    float possess_leave_margin = 0.25f;
    float possess_grace_s = 1.5f;
    float possess_max_hold_s = 1.0e6f;   // no limit: a hold lasts the whole climax (owner, 2026-12-04)
    float possess_hold_pct = 0.80f;   // a hold lasts while the (smoothed) level is above this percentile of the track (entry still needs the top one)
    // Share budget: no new POSSESSED entry once possessed time / played time exceeds possess_share_max (after
    // possess_share_after_s of signal); a hold is also released when it would push the possessed time past
    // possess_share_cap of the track length.
    float possess_share_max = 0.22f;
    float possess_share_after_s = 30.0f;
    float possess_share_cap = 0.23f;
    float reveal_s = 0.35f;          // reveal_k easing
    float flash_s = 0.12f;           // flash length at surge rise
    float flash_gap_s = 0.34f;       // minimum gap between flashes (<= 3 per second)

    // ---- Song lifecycle (Phase 2c final wave): the whole-track overview sets the SCALE of the track's loudness.
    // The overview's peak envelope (dB, causal mean over profile_window_s) is read at the playhead and mapped through
    // the track's own percentiles to a drive value: quietest passages -> DORMANT, intro / verse -> AWAKE, chorus /
    // drop -> MANIFEST, the loudest sustained section (above profile_top_pct) -> the POSSESSED route. Nothing ahead of
    // the playhead is read. Without an overview (live input, decode pending) or on flat dynamics the drive is unchanged.
    float profile_mix = 0.80f;       // weight of the profile level in the drive (the live drive keeps the rest)
    float profile_window_s = 1.5f;   // causal smoothing of the peak envelope
    float profile_lo_pct = 0.20f;    // percentile mapped to profile_lo_a (the DORMANT / AWAKE edge)
    float profile_mid_pct = 0.55f;   // percentile mapped to profile_mid_a (the AWAKE / MANIFEST edge)
    float profile_top_pct = 0.92f;   // percentile mapped to profile_top_a: above it the track is at its loudest
    float profile_lo_a = 0.14f;
    float profile_mid_a = 0.38f;
    float profile_top_a = 0.72f;
    float profile_top_hold_s = 4.0f; // the loudest-section flag is held this long after the level drops below it
    float profile_fall_scale = 0.6f; // fall_s is scaled by this while a profile is active
    float profile_range_lo_db = 3.5f;     // percentile 10..95 spread below which the profile is ignored (flat dynamics)
    float profile_range_span_db = 2.0f;   // ... and above which it counts fully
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

// Show Director (Phase 2b design).
struct ShowParams {
    float min_scene_s = 24.0f;      // Show mode: a scene stays at least this long ...
    float grace_s = 8.0f;           // ... then waits this long for a phrase boundary, else cuts on time
    float boundary_onset = 1.6f;    // phrase boundary: activation onset ratio above this on a beat ...
    float boundary_flux = 0.5f;     // ... or a spectral change (new chord / section) above this ...
    float boundary_quiet_s = 0.5f;  // ... or this long near silence
    float contest_gap_s = 3.0f;     // never cut within this long of an archetype switch
    float boot_s = 2.4f;            // first play
    float relock_s = 0.9f;          // play again after SIGNAL LOST
    float lost_s = 3.2f;            // SIGNAL LOST hold when nothing plays next
    float lost_min_s = 1.4f;        // shown at least this long even when the next track starts
    float cut_s = 0.33f;            // scene-enter progress (SceneCtx::cut_t) after a cut
    float card_s = 1.8f;            // scene title card after a cut
    float end_window_s = 1.5f;      // reset within this long of the track end = natural end
};

// Song map (Phase 2d): the whole-track analysis (SongMapBuilder) and the plan-driven activation.
// Names and defaults mirror the research prototype's P dict one to one.
struct SongMapParams {
    float silence_db = -50.0f;          // a bar whose level is below this is silent

    // Intensity: floors of sigma for the z-scores (physical units), so a flat track gets small z, not inflated noise.
    // Order of every 7-element array: loud, low, high, cent, ons, width, peaks.
    float floor[7] = {2.0f, 2.5f, 2.5f, 0.15f, 0.6f, 0.03f, 1.2f};
    // Intensity weights (prototype dict `w`).
    float w_loud = 0.30f, w_low = 0.16f, w_high = 0.16f, w_cent = 0.08f, w_ons = 0.12f, w_peaks = 0.12f, w_width = 0.06f;

    // Tempo
    float tempo_lo = 78.0f, tempo_hi = 185.0f;   // BPM search range
    float tempo_prior_bpm = 125.0f;
    float tempo_prior_oct = 1.0f;                // width of the log2 prior, in octaves
    float dp_alpha = 100.0f;                     // beat tracker transition penalty
    float lock_conf = 0.12f;                     // normalised autocorrelation at the beat lag to call the grid locked

    // Segmentation
    int seg_k[2] = {8, 4};                       // checkerboard half-sizes in bars
    int min_section_bars = 4;
    int max_section_bars = 16;

    // Labelling
    float climax_z = 0.35f;
    float climax_sd = 0.6f;
    float climax_outlier_sd = 1.0f;
    float flat_sd = 0.2f;
    float soft_sd = 0.3f;
    float soft_contrast = 0.8f;
    float climax_near = 0.35f;
    float climax_contrast = 0.5f;
    float climax_min_s = 6.0f;
    int hold_min_bars = 8;
    float hold_min_s = 6.0f;
    int merge_gap_bars = 2;
    int build_lens[4] = {16, 12, 8, 4};
    float build_slope = 0.035f;
    float build_rise = 0.35f;
    float outro_max_s = 30.0f;                   // OUTRO only within this long of the track end
    float manifest_s = 0.15f;                    // section score threshold for MANIFEST
    float awake_s = -0.6f;                       // section score threshold for AWAKE
    int manifest_lead_bars = 2;                  // POSSESSED is always entered from MANIFEST: at least this many bars
    float manifest_lead_s = 4.0f;                // ... and at least this long (one state dwell), at most 4 bars
    int manifest_tail_bars = 1;                  // and left through MANIFEST for this many bars
    float ceiling = 0.60f;                       // safety only: drops whole weak regions, never shortens one

    // Accelerando (local tempo trend)
    float rt_win_s = 10.0f, rt_hop_s = 2.0f, rt_sep_s = 12.0f;
    int rt_bpo = 24;                             // bins per octave
    float rt_f0 = 0.8f, rt_f1 = 12.0f;           // Hz range of the modulation spectrum
    int rt_maxshift = 10;
    float rt_span_s = 12.0f, rt_dead = 0.06f, rt_scale = 0.06f, rt_pos = 0.04f, rt_min_run_s = 24.0f;
    float w_acc = 0.30f;                         // weight of the rate trend in the intensity
    float acc_r = 0.15f;                         // rate trend that counts as an accelerando in the build cue

    // Peak guarantee
    bool peak_on = true;
    float peak_sd = 1.0f, peak_sd_floor = 0.15f, peak_db = 1.5f;

    // Jump-gated smoothing of the bar intensity: neighbour weight smooth_nb * exp(-d^2 / (2 smooth_sigma^2))
    float smooth_nb = 0.25f, smooth_sigma = 0.45f;

    // Decision margin on the climax / soft / build rules
    float margin = 0.04f;

    // Runtime (design 14)
    float rise_beats = 1.0f;         // plan state rise time, in beats
    float fall_beats = 4.0f;         // plan state fall time, in beats: twice the rise, so the costume comes off slower
    float surge_fall_bars = 2.0f;    // ease-out release of the surge after a POSSESSED region
    float surge_fall_quiet_bars = 1.0f;   // ... when the region is followed by a quiet bar (BREAK / OUTRO / intensity drop)
    float surge_release_pow = 1.5f;       // release curve (1 - x)^pow: fast first, slow tail
    float quiet_drop = 1.0f;              // bar_i drop from the last region bar that counts as quiet
    float surge_pre_max = 0.25f;          // build-up before a planned POSSESSED entry: surge follows anticip up to this
    float surge_pre_bars = 2.0f;          // ... during this many bars before the entry
    float surge_pre_tau_beats = 1.0f;
    float plan_mix = 0.6f;           // weight of the plan state against the live drive
    float reveal_lead_beats = 0.5f;  // the reveal starts this long before the planned bar edge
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
    ShowParams show;
    SongMapParams songmap;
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
