// Audio features (visual-design.md §8). One pass over the bands and the raw window per frame;
// every follower is integrated with dt, so the values do not depend on the frame rate.
//
// Phase 2c adds the envelope bus, per-channel envelopes, clip latch, XY gain, tempo, phrase lift, tail,
// short-term loudness and the transport rules (pause decay, seek clear). The envelope bus and the
// per-channel meters are adapted from the author's prior MIT project (see README Provenance):
// "rise over a slower floor plus rise since a moment ago", attack/release pairs in milliseconds,
// the 0.8 s hold and 0.55 /s fall of the peak tick and the 1 s clip latch. The bands are GRʷAVE's own
// (Hz ranges, not indices); the tempo tracker and the loudness filters are new work.
#include "analysis/features.h"

#include <cmath>

namespace grwave {

namespace {

float sane(float v) { return std::isfinite(v) ? v : 0.0f; }
float sane01(float v) { return std::isfinite(v) ? (v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f) : 0.0f; }
float clamp_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float follow(float dt, float tau) { return tau > 1e-4f ? 1.0f - std::exp(-dt / tau) : 1.0f; }
void ease(float& v, float target, float dt, float tau) { v += (target - v) * follow(dt, tau); }
// Attack when the target is above the value, release when below.
void ease2(float& v, float target, float dt, float atk, float rel) { ease(v, target, dt, target > v ? atk : rel); }
float pos0(float v) { return v > 0.0f ? v : 0.0f; }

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

// Phase 2c
constexpr float kHitHiHz = 120.0f;       // low_hit source: bands centred below this
constexpr float kRestTau = 0.16f;        // pause: everything decays to rest with this time constant
constexpr float kMeterWindow = 1024;     // newest samples per channel meter (~21-23 ms)
constexpr float kMeterLoDb = -54.0f;     // channel meter: -54 dB -> 0 ...
constexpr float kMeterHiDb = -6.0f;      // ... -6 dB -> 1 (ordinary music rides 0.5..0.85)
constexpr float kHitRef = 0.15f;         // smallest reference a hit is scaled against
constexpr float kRefReleaseS = 10.0f;
constexpr float kTailS = 1.5f;
constexpr int kBlocks = 30;              // 30 x 0.1 s = the 3 s short-term window
constexpr float kBlockS = 0.1f;
constexpr float kSettleS = 0.15f;
constexpr float kLiftFastS = 2.0f;
constexpr float kLiftSlowS = 6.0f;
constexpr float kLiftSpanDb = 3.0f;      // +-3 dB between the 2 s and 6 s loudness = full lift / drop
constexpr float kPi = 3.14159265358979f;
constexpr double kKickLpHz = 150.0;      // fast kick path low pass
constexpr float kSeekHoldS = 0.1f;       // after a seek the host's analyser window still holds the old passage
constexpr float kKickAbs = 0.012f;       // smallest low-passed rms (about -38 dBFS) the steep-ratio rule reacts to
constexpr float kKickRef = 0.02f;        // smallest rise (linear amplitude) a kick is scaled against

}  // namespace

void features_reset(Features& f) {
    const float* band = f.band;
    f = Features{};
    f.band = band;
    f.corr = 1.0f;
    f.loud_rel = 0.5f;
    f.xy_gain = 1.0f;
    f.phrase_lift = 0.5f;
    f.tail = 1.0f;
    f.lu_short = -70.0f;
}

void FeatureExtractor::set_sample_rate(int sr) {
    if (sr < 8000 || sr > 768000) sr = 48000;
    if (sr == sample_rate_) return;
    sample_rate_ = sr;
    // ITU-R BS.1770 K-weighting (stage 1 high shelf, stage 2 high pass), designed for any rate.
    const double fs = static_cast<double>(sr);
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / fs);
        const double Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf_.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelf_.b1 = 2.0 * (K * K - Vh) / a0;
        shelf_.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf_.a1 = 2.0 * (K * K - 1.0) / a0;
        shelf_.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(kPi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        hpf_.b0 = 1.0;
        hpf_.b1 = -2.0;
        hpf_.b2 = 1.0;
        hpf_.a1 = 2.0 * (K * K - 1.0) / a0;
        hpf_.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {   // fast kick path: 2nd-order Butterworth low pass
        const double w0 = 2.0 * kPi * kKickLpHz / fs, c = std::cos(w0), al = std::sin(w0) / (2.0 * 0.7071067811865476);
        const double a0 = 1.0 + al;
        kick_lp_.b0 = (1.0 - c) * 0.5 / a0;
        kick_lp_.b1 = (1.0 - c) / a0;
        kick_lp_.b2 = kick_lp_.b0;
        kick_lp_.a1 = -2.0 * c / a0;
        kick_lp_.a2 = (1.0 - al) / a0;
    }
}

// Fast kick path: a streaming detector on the NEW samples of each frame (the last dt * sr of the window), through a
// ~150 Hz low pass, a fast follower (1.5 ms up / 14 ms down) against a slow one (60 ms). A kick lifts the fast follower
// within a few ms while the slow one lags, so the frame whose window first holds the attack reports it; a sustained bass
// note keeps the two together and reports nothing. Scaled by the strongest recent rise (10 s release) like the other hits.
// The 2048-sample band path needs 2-3 frames to show the same kick.
float FeatureExtractor::kick_fast(const float* l, const float* r, int n, float dt) {
    if (!l || !r || n <= 0) return 0.0f;
    const double sr = static_cast<double>(sample_rate_ > 0 ? sample_rate_ : 48000);
    int fresh = static_cast<int>(static_cast<double>(dt) * sr + 0.5);
    fresh = fresh < 1 ? 1 : (fresh > n ? n : fresh);
    const float ka = 1.0f - std::exp(static_cast<float>(-1.0 / (0.0015 * sr)));
    const float kr = 1.0f - std::exp(static_cast<float>(-1.0 / (0.014 * sr)));
    const float ks = 1.0f - std::exp(static_cast<float>(-1.0 / (0.060 * sr)));
    float best = 0.0f, steep_best = 0.0f;
    double s1 = kick_s1_, s2 = kick_s2_;
    float ef = env_fast_, es = env_slow_;
    for (int i = n - fresh; i < n; ++i) {
        const double v = 0.5 * (static_cast<double>(sane(l[i])) + static_cast<double>(sane(r[i])));
        const double y = kick_lp_.b0 * v + s1;
        s1 = kick_lp_.b1 * v - kick_lp_.a1 * y + s2;
        s2 = kick_lp_.b2 * v - kick_lp_.a2 * y;
        const float a = static_cast<float>(std::fabs(y));
        ef += (a - ef) * (a > ef ? ka : kr);
        es += (a - es) * ks;
        const float rise = ef - 1.65f * es;
        if (rise > best) best = rise;
        if (ef > kKickAbs && ef > 3.0f * es) {
            const float s = clamp_((ef / (es > 1e-5f ? es : 1e-5f) - 3.0f) / 3.0f, 0.0f, 1.0f);
            if (s > steep_best) steep_best = s;
        }
    }
    kick_s1_ = s1;
    kick_s2_ = s2;
    env_fast_ = ef;
    env_slow_ = es;
    if (best > ref_kick_) ref_kick_ = best;   // the release is applied once per frame in step()
    const float ref = ref_kick_ > kKickRef ? ref_kick_ : kKickRef;
    const float scaled = clamp_((best / ref - 0.15f) / 0.6f, 0.0f, 1.0f);
    // The first frame that holds only the first millisecond of a kick has a small absolute rise but a large ratio
    // against the quiet before it: that frame already counts as a hit (up to 0.8), the next one reaches the full value.
    const float steep = 0.8f * steep_best;
    return scaled > steep ? scaled : steep;
}
bool FeatureExtractor::detect_jump(bool playing, float position_s) const {
    return playing && position_s >= 0.0f && std::isfinite(position_s) && pos_seen_ &&
           (position_s + 0.1f < last_pos_ || position_s - last_pos_ > 1.0f);
}

// Mean square of the K-weighted window (the filters restart each frame; the first samples are skipped).
double FeatureExtractor::k_weighted_ms(const float* x, int n) const {
    double s1 = 0, s2 = 0, h1 = 0, h2 = 0, acc = 0;
    const int skip = n >= 1024 ? 256 : 0;
    for (int i = 0; i < n; ++i) {
        const double v = static_cast<double>(sane(x[i]));
        const double y = shelf_.b0 * v + s1;
        s1 = shelf_.b1 * v - shelf_.a1 * y + s2;
        s2 = shelf_.b2 * v - shelf_.a2 * y;
        const double z = hpf_.b0 * y + h1;
        h1 = hpf_.b1 * y - hpf_.a1 * z + h2;
        h2 = hpf_.b2 * y - hpf_.a2 * z;
        if (i >= skip) acc += z * z;
    }
    return n > skip ? acc / (n - skip) : 0.0;
}

void FeatureExtractor::reset(Features& out) {
    for (float& v : slow_) v = 0.0f;
    onset_base_ = onset_mean_ = onset_refr_ = 0.0f;
    energy_avg_ = 0.0f;
    avg_init_ = false;
    primed_ = false;
    hprimed_ = false;
    ref_hit_ = ref_mid_ = ref_spark_ = 0.0f;
    ref_kick_ = 0.0f;
    seek_hold_ = 0.0f;
    kick_s1_ = kick_s2_ = 0.0;
    env_fast_ = env_slow_ = 0.0f;
    lo_avg_ = 0.0f;
    lo_avg_init_ = false;
    low_mid_ = mid_floor_ = mid_mid_ = high_floor_ = high_mid_ = 0.0f;
    peak_[0] = LinearPeak{};
    peak_[1] = LinearPeak{};
    clip_t_[0] = clip_t_[1] = 0.0f;
    since_hit_ = 99.0f;
    ms_fast_ = ms_slow_ = ms_short_ = 0.0f;
    ms_init_ = false;
    settle_ = kSettleS;
    blk_n_ = blk_head_ = 0;
    open_e_ = open_t_ = 0.0f;
    pos_seen_ = false;
    last_pos_ = 0.0f;
    tempo_.reset();
    features_reset(out);
}

// Seek / discontinuity: drop every envelope and history, keep the track's long-term loudness average.
void FeatureExtractor::clear_for_jump(Features& out) {
    const float ea = energy_avg_;
    const bool ai = avg_init_;
    const float lp = last_pos_;
    reset(out);
    energy_avg_ = ea;
    avg_init_ = ai;
    last_pos_ = lp;
    pos_seen_ = true;
    seek_hold_ = kSeekHoldS;
}

void FeatureExtractor::step(const float* bands, const float* levels, const float* l, const float* r, int n,
                            const float* edges_hz, float dt, bool playing, Features& o, float position_s) {
    if (!(dt >= 0.0f)) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    if (sample_rate_ == 0) set_sample_rate(48000);
    seek_hold_ = seek_hold_ > dt ? seek_hold_ - dt : 0.0f;

    // ---- transport: seek detection from the playhead (only while playing, so a seek made while paused
    // is seen on the first playing frame)
    bool jumped = false;
    if (playing && position_s >= 0.0f && std::isfinite(position_s)) {
        if (pos_seen_ && (position_s + 0.1f < last_pos_ || position_s - last_pos_ > 1.0f)) jumped = true;
        last_pos_ = position_s;
        pos_seen_ = true;
    }
    if (jumped) clear_for_jump(o);
    o.jumped = jumped;
    o.playing = playing;
    o.band = bands;
    const float rest = std::exp(-dt / kRestTau);   // pause decay factor for this frame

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
    float hit_sum = 0.0f;
    int hit_cnt = 0;
    for (int b = 0; b < kBandCount; ++b) {
        const float v = bands ? sane01(bands[b]) : 0.0f;
        const float hz = edges_hz ? std::sqrt(edges_hz[b] * edges_hz[b + 1]) : 1000.0f;
        const int k = hz < 250.0f ? 0 : (hz < 4000.0f ? 1 : 2);
        sum[k] += v;
        ++cnt[k];
        if (hz < kHitHiHz) {
            hit_sum += v;
            ++hit_cnt;
        }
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

    // ---- raw window: crest, correlation, width, pan, channel meters, clip latch, XY peak
    double sl = 0, sr = 0, slr = 0, sm = 0, ss = 0, ml = 0, mr = 0;
    float pk = 0.0f, pk_xy = 0.0f;
    bool clip[2] = {false, false};
    const int meter_from = n > static_cast<int>(kMeterWindow) ? n - static_cast<int>(kMeterWindow) : 0;
    if (playing && l && r && n > 0) {
        for (int i = 0; i < n; ++i) {
            const float a = sane(l[i]), b = sane(r[i]);
            sl += static_cast<double>(a) * a;
            sr += static_cast<double>(b) * b;
            slr += static_cast<double>(a) * b;
            const float m = 0.5f * (a + b), s = 0.5f * (a - b);
            sm += static_cast<double>(m) * m;
            ss += static_cast<double>(s) * s;
            const float aa = std::fabs(a), ab = std::fabs(b);
            const float am = aa > ab ? aa : ab;
            if (am > pk) pk = am;
            if (aa >= 0.999f) clip[0] = true;
            if (ab >= 0.999f) clip[1] = true;
            const float px = std::fabs((a - b) * 0.92f), py = std::fabs((a + b) * 0.72f);
            if (px > pk_xy) pk_xy = px;
            if (py > pk_xy) pk_xy = py;
            if (i >= meter_from) {
                ml += static_cast<double>(a) * a;
                mr += static_cast<double>(b) * b;
            }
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

    // ================= Phase 2c =================

    // ---- envelope bus: rise over a slower floor plus rise over a ~60 ms follower (frame-rate independent)
    const float hit_src = hit_cnt ? hit_sum / static_cast<float>(hit_cnt) : 0.0f;
    if (!hprimed_) {
        o.low_floor = low_mid_ = hit_src;
        mid_floor_ = mid_mid_ = mi_t;
        high_floor_ = high_mid_ = hi_t;
        hprimed_ = true;
    }
    float kick_t = 0.0f;      // fast-path low attack 0..1 (newest ~6 ms of the window)
    if (playing) {
        ref_kick_ *= std::exp(-dt / kRefReleaseS);
        // The detector always runs (its followers need every sample), but after a reset / seek the window can still
        // hold the previous audio, so its answer is ignored while settling.
        const float k = kick_fast(l, r, n, dt);
        if (settle_ <= 0.0f) kick_t = k;
    } else {
        kick_s1_ = kick_s2_ = 0.0;
        env_fast_ = env_slow_ = 0.0f;
    }
    o.kick_now = kick_t;
    float hit_t = 0.0f;       // instantaneous low hit 0..1, track-scaled (feeds tail)
    float hit_tempo = 0.0f;   // unscaled hit for the tempo tracker: scaling lifts small noise hits and costs lock confidence
    if (playing) {
        // Raw rises are small on compressed masters and on orchestral music (p99 0.2..0.5), so each hit
        // is scaled by that track's own recent strongest hit (10 s release, floor kHitRef): the strongest
        // hits reach ~1 on any material, while near-silence is not amplified.
        const float hit_raw = pos0(hit_src - o.low_floor) * 1.55f + pos0(hit_src - low_mid_) * 0.85f;
        const float mid_raw = pos0(mi_t - mid_floor_) * 1.60f + pos0(mi_t - mid_mid_) * 0.90f;
        const float spark_raw = pos0(hi_t - high_floor_) * 1.80f + pos0(hi_t - high_mid_) * 1.00f;
        ease2(ref_hit_, hit_raw, dt, 0.0f, kRefReleaseS);
        ease2(ref_mid_, mid_raw, dt, 0.0f, kRefReleaseS);
        ease2(ref_spark_, spark_raw, dt, 0.0f, kRefReleaseS);
        hit_tempo = clamp_(hit_raw, 0.0f, 1.0f);
        hit_t = clamp_(hit_raw / (ref_hit_ > kHitRef ? ref_hit_ : kHitRef), 0.0f, 1.0f);
        const float mid_t = clamp_(mid_raw / (ref_mid_ > kHitRef ? ref_mid_ : kHitRef), 0.0f, 1.0f);
        const float spark_t = clamp_(spark_raw / (ref_spark_ > kHitRef ? ref_spark_ : kHitRef), 0.0f, 1.0f);
        // Sustained low: half absolute, half relative to the track's own 12 s average, so a bass-heavy
        // master still moves the held tension.
        if (!lo_avg_init_) { lo_avg_ = lo_t; lo_avg_init_ = lo_t > 0.05f; }
        else ease(lo_avg_, lo_t, dt, 12.0f);
        const float hold_t = clamp_(0.5f * clamp_((lo_t - 0.30f) / 0.5f, 0.0f, 1.0f) +
                                    0.5f * clamp_(0.5f + (lo_t - lo_avg_) * 3.5f, 0.0f, 1.0f), 0.0f, 1.0f);
        ease2(o.low_floor, hit_src, dt, 0.18f, 1.1f);
        ease(low_mid_, hit_src, dt, 0.06f);
        ease2(mid_floor_, mi_t, dt, 0.16f, 0.9f);
        ease(mid_mid_, mi_t, dt, 0.06f);
        ease2(high_floor_, hi_t, dt, 0.14f, 0.8f);
        ease(high_mid_, hi_t, dt, 0.06f);
        ease2(o.low_hit, hit_t, dt, 0.022f, 0.24f);
        // Fast path: a kick's attack is not smoothed. low_hit takes kick_now as its rising edge and releases as before.
        if (kick_t > o.low_hit) o.low_hit = kick_t;
        ease2(o.low_hold, hold_t, dt, 0.045f, 0.75f);
        ease2(o.mid_hit, mid_t, dt, 0.018f, 0.18f);
        ease2(o.mid_hold, mi_t, dt, 0.06f, 0.6f);
        ease2(o.high_spark, spark_t, dt, 0.015f, 0.14f);
    } else {
        float* fall[] = {&o.low_floor, &o.low_hit, &o.low_hold, &o.mid_hit, &o.mid_hold, &o.high_spark,
                         &low_mid_, &mid_floor_, &mid_mid_, &high_floor_, &high_mid_};
        for (float* v : fall) {
            *v *= rest;
            if (*v < 0.002f) *v = 0.0f;
        }
    }

    // ---- per-channel meters: dB of the newest ~21 ms, 25 / 260 ms; hit on top, 12 / 210 ms
    {
        const double cnt_m = static_cast<double>(n - meter_from > 0 ? n - meter_from : 1);
        float* env[2] = {&o.env_l, &o.env_r};
        float* hit[2] = {&o.hit_l, &o.hit_r};
        const double ms[2] = {ml / cnt_m, mr / cnt_m};
        for (int c = 0; c < 2; ++c) {
            if (playing) {
                const float db = ms[c] > 1e-12 ? 10.0f * std::log10(static_cast<float>(ms[c])) : -120.0f;
                const float m = clamp_((db - kMeterLoDb) / (kMeterHiDb - kMeterLoDb), 0.0f, 1.0f);
                const float prev = *env[c];
                ease2(*env[c], m, dt, 0.025f, 0.26f);
                ease2(*hit[c], clamp_(4.0f * (m - prev), 0.0f, 1.0f), dt, 0.012f, 0.21f);
                peak_[c].step(*env[c], dt, 0.8f, 0.55f);
            } else {
                *env[c] *= rest;
                *hit[c] *= rest;
                if (*env[c] < 0.002f) *env[c] = 0.0f;
                if (*hit[c] < 0.002f) *hit[c] = 0.0f;
                peak_[c].value *= rest;
                peak_[c].hold = 0.0f;
                if (peak_[c].value < 0.002f) peak_[c].value = 0.0f;
            }
        }
        o.env_peak_l = peak_[0].value;
        o.env_peak_r = peak_[1].value;
    }

    // ---- clip latch: 1 s after a sample >= 0.999
    for (int c = 0; c < 2; ++c) clip_t_[c] = clip[c] ? 1.0f : pos0(clip_t_[c] - dt);
    o.clip_l = clip_t_[0] > 0.0f;
    o.clip_r = clip_t_[1] > 0.0f;

    // ---- XY auto gain: opens in 120 ms on quiet material, closes in 1.6 s after a loud spike
    if (playing) {
        const float target = pk_xy > 1e-4f ? clamp_(0.85f / pk_xy, 0.5f, 4.0f) : 1.0f;
        ease2(o.xy_gain, target, dt, 0.12f, 1.6f);
    }

    // ---- short-term loudness (K-weighted, a true 3 s sliding window of 0.1 s blocks) and phrase lift (2 s against 6 s).
    // The first 0.15 s after a reset / seek is not measured: the host's analyser window can still hold the
    // previous track's audio, and linear power would carry it for seconds.
    if (playing && settle_ > 0.0f) settle_ -= dt;
    else if (playing && l && r && n > 0) {
        const float ms = static_cast<float>(k_weighted_ms(l, n) + k_weighted_ms(r, n));
        if (!ms_init_) {
            ms_fast_ = ms_slow_ = ms;
            ms_init_ = ms > 1e-9f;
        } else {
            ease(ms_fast_, ms, dt, kLiftFastS);
            ease(ms_slow_, ms, dt, kLiftSlowS);
        }
        open_e_ += ms * dt;
        open_t_ += dt;
        if (open_t_ >= kBlockS) {
            blk_e_[blk_head_] = open_e_;
            blk_t_[blk_head_] = open_t_;
            blk_head_ = (blk_head_ + 1) % kBlocks;
            if (blk_n_ < kBlocks) ++blk_n_;
            open_e_ = open_t_ = 0.0f;
        }
        float e = open_e_, t = open_t_;
        for (int i = 0; i < blk_n_; ++i) { e += blk_e_[i]; t += blk_t_[i]; }
        ms_short_ = t > 0.0f ? e / t : 0.0f;
    }
    if (playing) {
        o.lu_short = ms_short_ > 1e-7f ? clamp_(-0.691f + 10.0f * std::log10(ms_short_), -70.0f, 6.0f) : -70.0f;
        const float diff_db = 10.0f * std::log10((ms_fast_ + 1e-9f) / (ms_slow_ + 1e-9f));
        const float lift_t = 0.5f + 0.5f * clamp_(diff_db / kLiftSpanDb, -1.0f, 1.0f);
        ease(o.phrase_lift, lift_t, dt, 0.8f);
    } else {
        ease(o.lu_short, -70.0f, dt, kRestTau);
    }

    // ---- tail: time since the last low hit over ~1.5 s (keeps counting while paused, so it ends at 1)
    since_hit_ = (hit_t > 0.35f || kick_t > 0.35f) ? 0.0f : since_hit_ + dt;
    o.tail = clamp_(since_hit_ / kTailS, 0.0f, 1.0f);

    // ---- tempo: onset strength from the low hit and the spectral flux, accent from the low hit
    tempo_.step(dt, playing, clamp_(0.7f * hit_tempo + 0.3f * flux_t, 0.0f, 1.0f), hit_tempo, o.quiet_s < 1.0f);
    const TempoOut& t = tempo_.out();
    o.bpm = t.bpm;
    o.bpm_conf = t.conf;
    o.beat_phase = t.phase;
    o.beat_in_bar = t.beat_in_bar;
    o.bar = t.bar;
    o.downbeat = t.downbeat;
}

}  // namespace grwave
