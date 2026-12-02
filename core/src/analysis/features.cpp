// Audio features (visual-design.md §8). One pass over the bands and the raw window per frame;
// every follower is integrated with dt, so the values do not depend on the frame rate.
#include "analysis/features.h"

#include <cmath>

namespace grwave {

namespace {

float sane(float v) { return std::isfinite(v) ? v : 0.0f; }
float sane01(float v) { return std::isfinite(v) ? (v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f) : 0.0f; }
float clamp_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float follow(float dt, float tau) { return tau > 1e-4f ? 1.0f - std::exp(-dt / tau) : 1.0f; }
void ease(float& v, float target, float dt, float tau) { v += (target - v) * follow(dt, tau); }

// Tunables (kept local: no UI exposes them yet).
constexpr int kOnsetBandHi = 7;          // bands 0..7: ~30-120 Hz
constexpr float kOnsetBaseS = 0.25f;     // low-band baseline follower
constexpr float kOnsetMeanS = 4.0f;      // running mean of the rise
constexpr float kOnsetFloor = 0.03f;
constexpr float kOnsetDecayS = 0.05f;    // e^-3 after 150 ms
constexpr float kBeatOn = 0.5f;          // onset 0..1 crossing that fires `beat`
constexpr float kBeatRefractoryS = 0.12f;
constexpr float kFluxSlowS = 0.09f;
constexpr float kFluxGain = 7.0f;
constexpr float kCrestLoDb = 4.0f;       // crest 0 at <= 4 dB (square-ish / brickwall)
constexpr float kCrestSpanDb = 14.0f;    // crest 1 at >= 18 dB
constexpr float kLoudAvgS = 12.0f;
constexpr float kLoudRelGain = 3.0f;
constexpr float kQuietEnergy = 0.06f;    // same threshold the Contest Director uses

}  // namespace

void features_reset(Features& f) {
    const float* band = f.band;
    f = Features{};
    f.band = band;
    f.corr = 1.0f;
    f.loud_rel = 0.5f;
}

void FeatureExtractor::reset(Features& out) {
    for (float& v : slow_) v = 0.0f;
    onset_base_ = onset_mean_ = onset_refr_ = 0.0f;
    energy_avg_ = 0.0f;
    avg_init_ = false;
    primed_ = false;
    features_reset(out);
}

void FeatureExtractor::step(const float* bands, const float* levels, const float* l, const float* r, int n,
                            const float* edges_hz, float dt, bool playing, Features& o) {
    if (!(dt >= 0.0f)) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    o.band = bands;

    // ---- levels
    o.rms_l = levels ? sane01(levels[0]) : 0.0f;
    o.rms_r = levels ? sane01(levels[1]) : 0.0f;
    o.peak_l = levels ? sane01(levels[2]) : 0.0f;
    o.peak_r = levels ? sane01(levels[3]) : 0.0f;
    const float energy = 0.5f * (o.rms_l + o.rms_r);

    // ---- three ranges and the centroid from the 0..1 bands
    float sum[3] = {0, 0, 0};
    int cnt[3] = {0, 0, 0};
    float wsum = 0.0f, bsum = 0.0f;
    float rise_lo = 0.0f;
    float flux = 0.0f;
    for (int b = 0; b < kBandCount; ++b) {
        const float v = bands ? sane01(bands[b]) : 0.0f;
        const float hz = edges_hz ? std::sqrt(edges_hz[b] * edges_hz[b + 1]) : 1000.0f;
        const int k = hz < 250.0f ? 0 : (hz < 4000.0f ? 1 : 2);
        sum[k] += v;
        ++cnt[k];
        wsum += v * static_cast<float>(b);
        bsum += v;
        if (b <= kOnsetBandHi) rise_lo += v;
        if (!primed_) slow_[b] = v;
        const float d = v - slow_[b];
        if (d > 0.0f) flux += d;
        ease(slow_[b], v, dt, kFluxSlowS);
    }
    primed_ = true;
    const float lo_t = cnt[0] ? sum[0] / static_cast<float>(cnt[0]) : 0.0f;
    const float mi_t = cnt[1] ? sum[1] / static_cast<float>(cnt[1]) : 0.0f;
    const float hi_t = cnt[2] ? sum[2] / static_cast<float>(cnt[2]) : 0.0f;
    o.low = lo_t;
    o.mid = mi_t;
    o.high = hi_t;
    const float cen_t = bsum > 0.05f ? wsum / bsum / static_cast<float>(kBandCount - 1) : o.centroid;
    ease(o.centroid, cen_t, dt, 0.12f);

    // ---- flux: mean positive distance above a ~90 ms follower (steady material reads ~0)
    const float flux_t = clamp_(flux / static_cast<float>(kBandCount) * kFluxGain, 0.0f, 1.0f);
    ease(o.flux, flux_t, dt, flux_t > o.flux ? 0.03f : 0.25f);

    // ---- onset: low-band rise over its slow baseline / running mean of that rise
    const float low = rise_lo / static_cast<float>(kOnsetBandHi + 1);
    const float rise = low > onset_base_ ? low - onset_base_ : 0.0f;
    ease(onset_base_, low, dt, kOnsetBaseS);
    ease(onset_mean_, rise, dt, kOnsetMeanS);
    const float ratio = rise / (onset_mean_ > kOnsetFloor ? onset_mean_ : kOnsetFloor);
    const float on_t = playing ? clamp_((ratio - 1.0f) / 3.0f, 0.0f, 1.0f) : 0.0f;
    const float prev_onset = o.onset;
    o.onset = on_t > o.onset ? on_t : o.onset * std::exp(-dt / kOnsetDecayS);
    onset_refr_ = onset_refr_ > dt ? onset_refr_ - dt : 0.0f;
    o.beat = false;
    if (o.onset >= kBeatOn && prev_onset < kBeatOn && onset_refr_ <= 0.0f && dt > 0.0f) {
        o.beat = true;
        onset_refr_ = kBeatRefractoryS;
    }

    // ---- raw window: crest, correlation, width, pan
    double sl = 0, sr = 0, slr = 0, sm = 0, ss = 0;
    float pk = 0.0f;
    if (playing && l && r && n > 0) {
        for (int i = 0; i < n; ++i) {
            const float a = sane(l[i]), b = sane(r[i]);
            sl += static_cast<double>(a) * a;
            sr += static_cast<double>(b) * b;
            slr += static_cast<double>(a) * b;
            const float m = 0.5f * (a + b), s = 0.5f * (a - b);
            sm += static_cast<double>(m) * m;
            ss += static_cast<double>(s) * s;
            const float am = std::fabs(a) > std::fabs(b) ? std::fabs(a) : std::fabs(b);
            if (am > pk) pk = am;
        }
    }
    const double tot = sl + sr;
    const bool audible = n > 0 && tot / n > 1e-8;   // about -80 dBFS
    float crest_t = 0.0f, corr_t = 1.0f, width_t = 0.0f, pan_t = 0.0f;
    if (audible) {
        const float rms = static_cast<float>(std::sqrt(tot / (2.0 * n)));
        const float cdb = 20.0f * std::log10((pk > 1e-9f ? pk : 1e-9f) / (rms > 1e-9f ? rms : 1e-9f));
        crest_t = clamp_((cdb - kCrestLoDb) / kCrestSpanDb, 0.0f, 1.0f);
        const double den = std::sqrt(sl * sr);
        corr_t = den > 1e-12 ? clamp_(static_cast<float>(slr / den), -1.0f, 1.0f) : 1.0f;
        const double mrms = std::sqrt(sm), srms = std::sqrt(ss);
        width_t = mrms > 1e-9 ? clamp_(static_cast<float>(srms / mrms), 0.0f, 1.0f) : (srms > 1e-9 ? 1.0f : 0.0f);
        const float al = static_cast<float>(std::sqrt(sl)), ar = static_cast<float>(std::sqrt(sr));
        pan_t = clamp_((ar - al) / (al + ar), -1.0f, 1.0f);
    }
    ease(o.crest, crest_t, dt, 0.3f);
    ease(o.corr, corr_t, dt, 0.15f);
    ease(o.width, width_t, dt, 0.15f);
    ease(o.pan, pan_t, dt, 0.2f);

    // ---- loudness relative to this track's own running average; quiet timer
    if (!avg_init_) {
        if (energy > 0.05f) {
            energy_avg_ = energy;
            avg_init_ = true;
        }
    } else if (playing) {
        ease(energy_avg_, energy, dt, kLoudAvgS);
    }
    const float rel_t = avg_init_ ? clamp_(0.5f + (energy - energy_avg_) * kLoudRelGain, 0.0f, 1.0f) : 0.5f;
    ease(o.loud_rel, rel_t, dt, 0.1f);
    o.quiet_s = energy < kQuietEnergy ? o.quiet_s + dt : 0.0f;
}

}  // namespace grwave
