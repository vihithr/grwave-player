// Audio features shared by every scene (Phase 2b design, visual-design.md §8).
// Computed once per frame by the core from the analysis outputs; scenes only read them.
// All values are frame-rate independent (time constants in seconds, integrated with dt).
// Contract owned by the lead: add fields at the end only.
#pragma once

#include "analysis/bands.h"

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
    void step(const float* bands, const float* levels, const float* l, const float* r, int n,
              const float* edges_hz, float dt, bool playing, Features& out);

private:
    float slow_[kBandCount] = {};   // ~90 ms spectrum follower for flux
    float onset_base_ = 0.0f;
    float onset_mean_ = 0.0f;
    float onset_refr_ = 0.0f;
    float energy_avg_ = 0.0f;
    bool avg_init_ = false;
    bool primed_ = false;
};

}  // namespace grwave
