// Audio features shared by every scene (Phase 2b design, visual-design.md §8).
// Computed once per frame by the core from the analysis outputs; scenes only read them.
// All values are frame-rate independent (time constants in seconds, integrated with dt).
// Contract owned by the lead: add fields at the end only.
#pragma once

#include "analysis/bands.h"
#include "analysis/tempo.h"
#include "dynamics/ballistics.h"

namespace grwave {

struct Features {
    const float* band;    // kBandCount, 0..1 (same array as Frame::bands, data never distorted)
    float rms_l, rms_r;   // 0..1, Phase 1 level mapping
    float peak_l, peak_r; // 0..1
    float crest;          // 0..1, peak-to-RMS ratio mapped (0 = flat/compressed, 1 = very punchy)
    float low, mid, high; // 0..1 energy in ~30-250 Hz, 250 Hz-4 kHz, 4-16 kHz
    float onset;          // 0..1 low-band onset strength, decays within ~150 ms
    bool  beat;           // true on the frame an onset crosses its trigger threshold
    float flux;           // 0..1 smoothed positive spectral change
    float centroid;       // 0..1 spectral brightness (band-index centroid / (kBandCount - 1))
    float corr;           // -1..1 L/R correlation (1 = mono, 0 = wide, <0 = out of phase)
    float width;          // 0..1 stereo width (0 = mono)
    float pan;            // -1..1 balance (-1 = all left)
    float loud_rel;       // 0..1 loudness relative to the track's own running average (0.5 = average)
    float quiet_s;        // seconds the signal has been near silence (0 while playing loudly)

    // ---- Phase 2c additions (lead contract, P-B fills them; see phase2c design + prior-study §3) ----
    // Envelope bus. Attack/release in ms, integrated with dt. 0..1.
    float low_floor;      // low-band baseline, 180 ms up / 1.1 s down
    float low_hold;       // low sustain, 45 / 750 ms
    float low_hit;        // low rise over low_floor, 22 / 240 ms (geometry kicks)
    float mid_hold;       // mid sustain, ~60 / 600 ms
    float mid_hit;        // mid attack, 18 / 180 ms
    float high_spark;     // high transient, 15 / 140 ms
    // Per-channel (left/right independent).
    float env_l, env_r;   // channel meter envelope, 25 / 260 ms (wings)
    float hit_l, hit_r;   // channel onset on top of env, 12 / 210 ms
    float env_peak_l, env_peak_r; // peak tick: hold 0.8 s then fall 0.55 /s
    bool  clip_l, clip_r; // latched 1 s after a sample >= 0.999
    float xy_gain;        // auto gain for X/Y traces, 120 ms up / 1.6 s down
    // Tempo. bpm = 0 and conf < 0.5 until locked; beat_phase 0..1 within the beat.
    float bpm;
    float bpm_conf;       // 0..1
    float beat_phase;
    int   beat_in_bar;    // 0..3 (4/4 assumed)
    int   bar;            // bars since track start / lock, 0 before lock
    bool  downbeat;       // true on the frame beat_in_bar wraps to 0
    float phrase_lift;    // 0..1, smoothed 4-8 s loudness slope (0.5 = flat)
    float tail;           // 0..1, time since last low_hit normalised over ~1.5 s
    float lu_short;       // short-term loudness ~3 s, in LU-like dB (approximation), e.g. -14
    // Transport facts the core derived this frame.
    bool  playing;        // host state == playing
    bool  jumped;         // true on the frame a seek / discontinuity cleared histories

    // ---- Phase 2c final wave (workstream L)
    float kick_now;       // 0..1 instantaneous low attack from the newest ~6 ms of the window; no smoothing, low_hit takes it as its rising edge
};

void features_reset(Features& f);

// ---- S-A addition (end of contract): the per-context extractor that fills Features once a frame.
class FeatureExtractor {
public:
    // Clears every follower; out is reset to silence (band pointer kept).
    void reset(Features& out);

    // bands: kBandCount smoothed values 0..1 (stored into out.band, not copied).
    // levels: [rmsL, rmsR, peakL, peakR] 0..1. l / r: the raw input window (n samples) or null.
    // edges_hz: kBandCount + 1 band edges. playing: false treats the raw window as silence.
    // position_s (Phase 2c): the host's playhead; < 0 = unknown. While playing, a jump of more than 0.1 s
    // back or 1 s forward clears the envelopes and the tempo history and sets out.jumped for this frame.
    void step(const float* bands, const float* levels, const float* l, const float* r, int n,
              const float* edges_hz, float dt, bool playing, Features& out, float position_s = -1.0f);

    // Sample rate of the raw window (loudness filters). Idempotent; default 48000.
    void set_sample_rate(int sr);

    // True when step() with these arguments would treat the playhead as a seek, so the caller can clear its own
    // followers before analysing the new audio. Does not change state.
    bool detect_jump(bool playing, float position_s) const;

    // True for ~0.1 s after a seek: the input window is stale, the caller feeds silence.
    bool seek_hold() const { return seek_hold_ > 0.0f; }

private:
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };
    void clear_for_jump(Features& out);
    double k_weighted_ms(const float* x, int n) const;

    float slow_[kBandCount] = {};   // ~90 ms spectrum follower for flux
    float onset_base_ = 0.0f;
    float onset_mean_ = 0.0f;
    float onset_refr_ = 0.0f;
    float energy_avg_ = 0.0f;
    bool avg_init_ = false;
    bool primed_ = false;

    // ---- Phase 2c
    bool hprimed_ = false;          // envelope floors take the first value instead of rising from 0
    float low_mid_ = 0.0f, mid_floor_ = 0.0f, mid_mid_ = 0.0f, high_floor_ = 0.0f, high_mid_ = 0.0f;
    float ref_hit_ = 0.0f, ref_mid_ = 0.0f, ref_spark_ = 0.0f;   // recent strongest raw hits (scale)
    float lo_avg_ = 0.0f;
    bool lo_avg_init_ = false;
    LinearPeak peak_[2];
    float clip_t_[2] = {0.0f, 0.0f};
    float since_hit_ = 99.0f;
    float ms_fast_ = 0.0f, ms_slow_ = 0.0f, ms_short_ = 0.0f;
    bool ms_init_ = false;
    static constexpr int kLoudBlocks = 30;
    float blk_e_[kLoudBlocks] = {}, blk_t_[kLoudBlocks] = {};   // 3 s sliding window of 0.1 s blocks
    int blk_n_ = 0, blk_head_ = 0;
    float open_e_ = 0.0f, open_t_ = 0.0f;
    float settle_ = 0.15f;          // seconds after a reset / seek before loudness is measured
    int sample_rate_ = 0;
    Biquad shelf_, hpf_, kick_lp_;   // kick_lp_: ~150 Hz low pass of the fast kick path
    float seek_hold_ = 0.0f;
    float ref_kick_ = 0.0f;          // recent strongest kick rise (10 s release)
    float kick_fast(const float* l, const float* r, int n, float dt);
    double kick_s1_ = 0.0, kick_s2_ = 0.0;   // streaming state of the fast kick path (filter, fast / slow follower)
    float env_fast_ = 0.0f, env_slow_ = 0.0f;
    float last_pos_ = 0.0f;
    bool pos_seen_ = false;
    TempoTracker tempo_;
};

}  // namespace grwave
