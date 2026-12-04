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
    // Song lifecycle (final wave): the track-relative loudness read from the overview, 0 without one.
    float profile = 0.0f;           // profile drive 0..1 at the playhead (the track's own scale)
    float profile_conf = 0.0f;      // 0..1, 0 = no overview / flat dynamics / duration mismatch
    float profile_top = 0.0f;       // 1 while the playhead is in the track's loudest ~8 %
    float profile_range_db = 0.0f;  // percentile 10..95 spread of the track's peak profile (debug)
    // Song map (Phase 2d, ABI v5): what the plan says about the playhead. All neutral without a valid map.
    int section = -1;               // SectionLabel id of the section at the playhead, -1 none
    float section_t = 0.0f;         // 0..1 progress through that section
    int bars_to_climax = -1;        // bars until the next CLIMAX section starts, -1 none within 32 bars
    float anticip = 0.0f;           // 0..1 anticipation ramp before a planned rise
    float map_conf = 0.0f;          // 0 = fallback / no map, 1 = bar grid locked and map valid
    float bpm_map = 0.0f;           // BPM of the map's bar grid, 0 none
    int climax_index = 0;           // 1-based index of the CLIMAX the playhead is in or has passed, 0 none
    int climax_count = 0;           // CLIMAX sections in the track
    int hold_bars_left = -1;        // bars left in the current POSSESSED hold, -1 none
};

struct SongMap;   // analysis/songmap.h

class Activation {
public:
    // Clears every follower, envelope, dwell and cooldown; output is DORMANT immediately.
    void reset();

    // bands: kBandCount values 0..1; levels: [rmsL, rmsR, peakL, peakR] 0..1. Either may be null
    // (missing analysis is silence), and non-finite values are treated as 0.
    // playing: false when paused or stopped (drive is forced to 0 so the state releases).
    // phrase_lift: Features::phrase_lift (0.5 = flat); a building phrase pushes the drive up, a fading one down.
    // position_s / duration_s (final wave): the host's playhead and the track length, used to read the overview
    // profile; position_s < 0 or duration_s <= 0 = unknown (no profile).
    // sm: the song map runtime parameters (nullptr = defaults); only read while a valid song map drives the state.
    void step(const float* bands, const float* levels, float dt, bool playing, bool reduced_motion,
              const ActivationParams& p, float phrase_lift = 0.5f, float position_s = -1.0f, float duration_s = 0.0f,
              const SongMapParams* sm = nullptr);

    // Song lifecycle: the whole-track overview ([peakL, peakR] x points, 0..1) for a track of length duration_s
    // (0 = take the length from the first step). Survives reset(); points <= 0 clears it. The profile is only used
    // while step() sees a duration within 1 % (or 0.5 s) of the one given here, so a stale overview never scales
    // another track.
    void set_profile(const float* pairs, int points, float duration_s);

    // Song map (Phase 2d): the finished map owned by the context (nullptr or !valid = fall back to the live drive).
    // The pointer is only stored here (it survives reset()). step() follows the plan while the map is valid and its
    // duration matches the host's (1 % or 0.5 s); otherwise the live machine runs untouched. A map that turns valid
    // mid-play takes over at the next bar edge.
    void set_songmap(const SongMap* map) { songmap_ = map; }

    const ActivationOut& out() const { return out_; }

private:
    const SongMap* songmap_ = nullptr;
    void update_plan(const SongMap& m, const SongMapParams& sm, float dt, bool playing, bool reduced_motion,
                     const ActivationParams& p, float position_s, bool takeover);
    void clear_plan_outputs();

    // Plan-driven machine state (song map). Cleared by reset().
    bool plan_on_ = false;        // the plan drove the previous frame
    float prev_pos_ = -1.0f;
    int pm_bar_ = -1;             // bar of the previous frame
    int pm_state_ = kDormant;     // state in force from the plan (changes at bar edges)
    float surge_lin_ = 0.0f;      // linear surge envelope before smoothing (rise)
    float surge_base_ = 0.0f;     // surge from the rise / release (the output is max(base, pre))
    float surge_pre_ = 0.0f;      // build-up before the drop
    float rel_s0_ = 0.0f, rel_x_ = 0.0f, rel_t_ = 0.0f;   // release: start value, progress 0..1, duration in s
    bool rising_ = false, releasing_ = false;
    float snap_t_ = 0.0f;         // seconds left of the post-seek fast easing
    float plan_lvl_ = 0.0f;       // smoothed plan level 0..1
    float anticip_s_ = 0.0f;      // smoothed anticipation
    void update_signals(const float* bands, const float* levels, float dt, bool playing,
                        const ActivationParams& p, float phrase_lift);
    void update_machine(float dt, bool playing, bool reduced_motion, const ActivationParams& p);
    void build_profile(const ActivationParams& p);
    void read_profile(const ActivationParams& p, float position_s, float duration_s);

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
    bool holding_ = false;        // the burst is pinned at full surge (sustained climax, needs a profile)
    float hold_t_ = 0.0f;         // seconds held so far
    float below_t_ = 0.0f;        // seconds A has been under the leave threshold (grace)
    float played_t_ = 0.0f;       // seconds played since reset (share budget)
    float poss_t_ = 0.0f;         // seconds in POSSESSED since reset (share budget)
    float cur_dur_ = 0.0f;        // track length from the host, 0 = unknown
    float cooldown_ = 0.0f;
    float flash_t_ = 0.0f;        // seconds of flash left
    float flash_gap_ = 0.0f;      // seconds until the next flash may start
    float reveal_[2] = {0.0f, 0.0f};

    // Song lifecycle profile (kept across reset()).
    static constexpr int kProfileMax = 1024;   // = face::kOverviewMaxPoints
    float prof_raw_[kProfileMax] = {};         // peak dB per overview point
    float prof_sm_[kProfileMax] = {};          // causal mean over profile_window_s
    int prof_n_ = 0;
    float prof_dur_ = 0.0f;
    bool prof_built_ = false;
    float prof_db_[5] = {};                    // anchors: min, lo, mid, top percentile, max (dB)
    float prof_range_db_ = 0.0f;
    float prof_level_ = 0.0f, prof_conf_ = 0.0f;   // this frame
    bool prof_top_ = false;
    bool prof_hold_ = false;                   // level above the hold percentile (wider than the loudest section)
    float prof_hold_db_ = 0.0f;
    float prof_hold_t_ = 0.0f;                 // seconds left of the held flag
    float prof_top_t_ = 0.0f;                  // seconds left of the held loudest-section flag
};

}  // namespace grwave
