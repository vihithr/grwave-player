// Tempo tracker (Phase 2c): BPM from the autocorrelation of an onset envelope, a phase-locked beat
// clock, a confidence gate and a bar counter with a downbeat pick. New work (the author's prior player
// has no tempo logic). No heap: every buffer is a fixed member, so it lives inside FeatureExtractor.
//
// The caller feeds one onset strength and one accent value per frame; the tracker resamples them to
// a fixed 100 Hz hop grid (frame-rate independent) and re-estimates four times a second.
#pragma once

namespace grwave {

struct TempoOut {
    float bpm = 0.0f;        // 0 until locked
    float conf = 0.0f;       // 0..1; < 0.5 until locked, >= 0.5 while locked
    float phase = 0.0f;      // 0..1 within the beat, 0 at the beat
    int beat_in_bar = 0;     // 0..3 (4/4 assumed)
    int bar = 0;             // 0 before lock, 1 at lock, +1 on every downbeat
    bool downbeat = false;   // true on the frame beat_in_bar wraps to 0
    bool locked = false;
};

class TempoTracker {
public:
    static constexpr int kRing = 600;       // 6 s of hops
    static constexpr int kMaxLagScan = 402; // 4 x the slowest tempo's lag (+2)

    void reset();

    // onset: 0..1 beat-position strength. accent: 0..1 low-end weight, used to find the bar's first beat.
    // While !playing nothing advances: the grid, the ring and the outputs are held (resume continues in phase).
    // audible: false near silence. A lock coasts through up to 8 bars of audible low-confidence material
    // (a breakdown) but is released after 2 s of silence.
    void step(float dt, bool playing, float onset, float accent, bool audible = true);

    const TempoOut& out() const { return out_; }

private:
    void push_hop();
    void estimate();
    void lock(float period, float p_hops, bool keep_bar);
    void on_beat(float hops_ago);
    void pick_downbeat(bool at_lock);
    float accent_at(float hops_ago) const;
    float best_phase(float period, bool use_prior, float p_pred, int cnt, float* score) const;

    TempoOut out_;
    float ring_[kRing] = {};     // onset envelope, chronological index = (head_ - 1 - i) mod kRing for i hops ago
    float acc_[kRing] = {};      // accent envelope, same indexing
    int head_ = 0;
    int filled_ = 0;
    float hop_acc_ = 0.0f;
    float pend_on_ = 0.0f, pend_ac_ = 0.0f;
    int since_update_ = 0;

    // estimator scratch (chronological copy, oldest first)
    float x_[kRing] = {};
    float xs_[kRing] = {};
    float r_[kMaxLagScan + 1] = {};

    // candidate / lock state
    float cand_lag_ = 0.0f;
    int stable_ = 0;
    int other_ = 0;          // consecutive confident updates that disagree with the locked period
    float other_lag_ = 0.0f;
    float conf_s_ = 0.0f;
    float weak_s_ = 0.0f;
    float solid_s_ = 0.0f;   // seconds of confident tracking since the lock
    bool audible_ = true;
    bool locked_ = false;
    float period_ = 50.0f;   // hops per beat
    float phase_ = 0.0f;
    int beat_idx_ = 0;
    float acc4_[4] = {};
    int n4_[4] = {};
    int down_ = 0;           // slot of the downbeat
    int bar_ = 0;
};

}  // namespace grwave
