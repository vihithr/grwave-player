// Tempo tracker. See tempo.h.
//
// Estimator (every 0.25 s once 3 s of onset history exist):
//   1. mean-removed autocorrelation of the last <= 6 s of onset envelope (100 Hz hops), lags 33..100 hops
//      (182..60 BPM) plus 2x and 4x lags for harmonic support;
//   2. score(L) = r[L] + r[2L]/2 + r[4L]/4, weighted by a log-Gaussian that prefers ~115 BPM
//      (about 80..160 BPM wins octave ties); peak interpolated, then refined on the 4x / 2x lag;
//   3. confidence = height of the winning score, gated by agreement over consecutive estimates.
// Beat clock: a phase accumulator advanced by real dt; every estimate nudges it toward the best comb
// fit of the envelope (PLL-style, gain 0.3 per update, mild prior toward the predicted phase).
// Downbeat: the beat slot (of 4) with the strongest accent, switching only on a clear margin.
#include "analysis/tempo.h"

#include <cmath>

namespace grwave {

namespace {

constexpr float kHop = 0.01f;            // 100 Hz hop grid
constexpr int kUpdateHops = 25;          // re-estimate every 0.25 s
constexpr int kMinFill = 300;            // 3 s before the first estimate
constexpr int kMinLag = 33;              // 181.8 BPM
constexpr int kMaxLag = 100;             // 60 BPM
constexpr float kPreferLag = 50.0f;      // 120 BPM
constexpr float kPreferSigma = 0.55f;    // octaves
constexpr float kLockConf = 0.50f;
constexpr float kKeepConf = 0.20f;
// Detection latency of the onset envelope (analysis window + band attack, measured on click and kick trains):
// the beat clock is placed this much before the detected onsets so beat_phase wraps on the audible beat.
constexpr float kLatencyHops = 2.3f;
constexpr float kCoastBars = 8.0f;       // coast on the locked tempo through a breakdown this long
constexpr float kSolidConf = 0.50f;      // a lock is "solid" after this much confident time ...
constexpr float kSolidS = 8.0f;          // ... in seconds, and only a solid lock coasts
float maxf_(float a, float b) { return a > b ? a : b; }
constexpr float kPi = 3.14159265358979f;

float lerp_at(const float* a, int cnt, float pos) {
    if (!(pos >= 0.0f) || pos > static_cast<float>(cnt - 1)) return 0.0f;
    const int i = static_cast<int>(pos);
    const float f = pos - static_cast<float>(i);
    const float b = i + 1 < cnt ? a[i + 1] : a[i];
    return a[i] + (b - a[i]) * f;
}

// Vertex offset of the parabola through (-1, a) (0, b) (1, c), clamped to +-0.5.
float parabola(float a, float b, float c) {
    const float den = a - 2.0f * b + c;
    if (den > -1e-9f) return 0.0f;
    const float d = 0.5f * (a - c) / den;
    return d < -0.5f ? -0.5f : (d > 0.5f ? 0.5f : d);
}

}  // namespace

void TempoTracker::reset() {
    out_ = TempoOut{};
    for (float& v : ring_) v = 0.0f;
    for (float& v : acc_) v = 0.0f;
    head_ = filled_ = 0;
    hop_acc_ = 0.0f;
    pend_on_ = pend_ac_ = 0.0f;
    since_update_ = 0;
    cand_lag_ = 0.0f;
    stable_ = other_ = 0;
    other_lag_ = 0.0f;
    conf_s_ = 0.0f;
    weak_s_ = 0.0f;
    solid_s_ = 0.0f;
    locked_ = false;
    period_ = 50.0f;
    phase_ = 0.0f;
    beat_idx_ = 0;
    for (int i = 0; i < 4; ++i) { acc4_[i] = 0.0f; n4_[i] = 0; }
    down_ = 0;
    bar_ = 0;
}

void TempoTracker::push_hop() {
    ring_[head_] = pend_on_;
    acc_[head_] = pend_ac_;
    head_ = (head_ + 1) % kRing;
    if (filled_ < kRing) ++filled_;
}

float TempoTracker::accent_at(float hops_ago) const {
    // Mean accent over the ~100 ms after the beat: an area, not a peak, so the value does not depend on
    // how the 100 Hz hops happened to fall on the onset spike.
    const int c = static_cast<int>(hops_ago + 0.5f);
    float s = 0.0f;
    int n = 0;
    for (int i = c - 10; i <= c + 1; ++i) {
        ++n;
        if (i < 0 || i >= filled_) continue;
        s += acc_[((head_ - 1 - i) % kRing + kRing) % kRing];
    }
    return s / static_cast<float>(n);
}

float TempoTracker::best_phase(float period, bool use_prior, float p_pred, int cnt, float* score) const {
    int k_terms = static_cast<int>((static_cast<float>(cnt - 1) - period - 2.0f) / period);
    if (k_terms > 8) k_terms = 8;
    if (k_terms < 3) { if (score) *score = 0.0f; return 0.0f; }
    const int pmax = static_cast<int>(std::ceil(period));
    float sc[kMaxLag + 4];
    int best = 0;
    float best_v = -1.0f;
    for (int p = 0; p < pmax && p < kMaxLag + 3; ++p) {
        float s = 0.0f, w = 1.0f;
        for (int k = 0; k < k_terms; ++k) {
            const float ago = static_cast<float>(p) + static_cast<float>(k) * period;
            s += w * lerp_at(xs_, cnt, static_cast<float>(cnt - 1) - ago);
            w *= 0.92f;
        }
        if (use_prior) s *= 1.0f + 0.4f * std::cos(2.0f * kPi * (static_cast<float>(p) + kLatencyHops - p_pred) / period);
        sc[p] = s;
        if (s > best_v) { best_v = s; best = p; }
    }
    const int np = pmax < kMaxLag + 3 ? pmax : kMaxLag + 3;
    const float a = sc[(best + np - 1) % np], b = sc[best], c = sc[(best + 1) % np];
    float p = static_cast<float>(best) + parabola(a, b, c) + kLatencyHops;
    while (p < 0.0f) p += period;
    while (p >= period) p -= period;
    if (score) *score = best_v;
    return p;
}

void TempoTracker::pick_downbeat(bool at_lock) {
    int best = 0, second = -1;
    for (int i = 1; i < 4; ++i) if (acc4_[i] > acc4_[best]) best = i;
    for (int i = 0; i < 4; ++i) if (i != best && (second < 0 || acc4_[i] > acc4_[second])) second = i;
    if (at_lock) {
        down_ = acc4_[best] > acc4_[second] * 1.15f + 0.01f ? best : 0;
    } else if (best != down_ && acc4_[best] > acc4_[down_] * 1.3f + 0.02f) {
        down_ = best;
    }
}

void TempoTracker::lock(float period, float p_hops, bool keep_bar) {
    period_ = period;
    phase_ = p_hops / period;
    if (phase_ < 0.0f) phase_ = 0.0f;
    if (phase_ >= 1.0f) phase_ = 0.9999f;
    beat_idx_ = 0;
    // The beats already in the buffer vote for the bar's first beat: beat k back sits in slot (-k) & 3.
    float sum4[4] = {0, 0, 0, 0};
    int n4[4] = {0, 0, 0, 0};
    for (int k = 0; k < 8; ++k) {
        const float ago = p_hops + static_cast<float>(k) * period;
        if (ago > static_cast<float>(filled_ - 4)) break;
        const int slot = (-k) & 3;
        sum4[slot] += accent_at(ago - kLatencyHops);
        ++n4[slot];
    }
    for (int i = 0; i < 4; ++i) {
        n4_[i] = n4[i];
        acc4_[i] = n4[i] ? sum4[i] / static_cast<float>(n4[i]) : 0.0f;
    }
    pick_downbeat(true);
    if (!keep_bar || bar_ < 1) bar_ = 1;
    locked_ = true;
    other_ = 0;
    weak_s_ = 0.0f;
    if (!keep_bar) solid_s_ = 0.0f;
    out_.beat_in_bar = (beat_idx_ - down_ + 4) & 3;
}

void TempoTracker::on_beat(float hops_ago) {
    ++beat_idx_;
    const int slot = beat_idx_ & 3;
    const float v = accent_at(hops_ago - kLatencyHops);
    acc4_[slot] = n4_[slot] ? 0.88f * acc4_[slot] + 0.12f * v : v;
    if (n4_[slot] < 1000) ++n4_[slot];
    pick_downbeat(false);
    out_.beat_in_bar = (beat_idx_ - down_ + 4) & 3;
    if (out_.beat_in_bar == 0) {
        ++bar_;
        out_.downbeat = true;
    }
}

void TempoTracker::estimate() {
    const int cnt = filled_;
    if (cnt < kMinFill) return;
    double mean = 0.0;
    for (int j = 0; j < cnt; ++j) {
        const float v = ring_[((head_ - cnt + j) % kRing + kRing) % kRing];   // oldest first
        x_[j] = v;
        mean += v;
    }
    mean /= cnt;
    double e = 0.0;
    for (int j = 0; j < cnt; ++j) {
        x_[j] -= static_cast<float>(mean);
        e += static_cast<double>(x_[j]) * x_[j];
    }
    const float r0 = static_cast<float>(e / cnt);
    const bool ok = r0 > 1e-4f;
    float conf_t = 0.0f;
    float lag_f = 0.0f;

    if (ok) {
        const int lagmax = cnt / 2 < kMaxLagScan ? cnt / 2 : kMaxLagScan;
        for (int L = kMinLag - 2; L <= lagmax; ++L) {
            double s = 0.0;
            for (int i = L; i < cnt; ++i) s += static_cast<double>(x_[i]) * x_[i - L];
            r_[L] = static_cast<float>(s / (cnt - L)) / r0;
        }
        float sc[kMaxLag + 2] = {};
        for (int L = kMinLag - 1; L <= kMaxLag + 1 && L <= lagmax; ++L) {
            float sum = r_[L] > 0.0f ? r_[L] : 0.0f, ws = 1.0f;
            if (2 * L <= lagmax) { sum += 0.5f * (r_[2 * L] > 0.0f ? r_[2 * L] : 0.0f); ws += 0.5f; }
            if (4 * L <= lagmax) { sum += 0.25f * (r_[4 * L] > 0.0f ? r_[4 * L] : 0.0f); ws += 0.25f; }
            sc[L] = sum / ws;
        }
        int best_L = 0;
        float best_v = 0.0f;
        for (int L = kMinLag; L <= kMaxLag && L <= lagmax; ++L) {
            if (sc[L] < sc[L - 1] || sc[L] < sc[L + 1]) continue;
            const float oct = std::log2(static_cast<float>(L) / kPreferLag) / kPreferSigma;
            const float v = sc[L] * std::exp(-0.5f * oct * oct);
            if (v > best_v) { best_v = v; best_L = L; }
        }
        if (best_L > 0) {
            lag_f = static_cast<float>(best_L) + parabola(r_[best_L - 1], r_[best_L], r_[best_L + 1]);
            // Refine on the 4x then 2x lag: the same timing error is divided by k.
            for (int k = 4; k >= 2; k /= 2) {
                const int centre = static_cast<int>(lag_f * static_cast<float>(k) + 0.5f);
                const int span = static_cast<int>(0.6f * static_cast<float>(k)) + 1;
                if (centre + span + 1 > lagmax) continue;
                int pk = centre - span;
                for (int i = centre - span; i <= centre + span; ++i) if (r_[i] > r_[pk]) pk = i;
                if (pk == centre - span || pk == centre + span) continue;
                if (r_[pk] < 0.4f * r_[best_L]) continue;
                lag_f = (static_cast<float>(pk) + parabola(r_[pk - 1], r_[pk], r_[pk + 1])) / static_cast<float>(k);
                break;
            }
            float ps = sc[best_L];
            conf_t = (ps - 0.12f) / 0.40f;
            conf_t = conf_t < 0.0f ? 0.0f : (conf_t > 1.0f ? 1.0f : conf_t);
        }
    }
    const bool have = ok && lag_f > 0.0f;

    if (have) {
        if (cand_lag_ > 0.0f && std::fabs(lag_f - cand_lag_) < 0.03f * cand_lag_) {
            ++stable_;
            cand_lag_ += 0.5f * (lag_f - cand_lag_);
        } else {
            cand_lag_ = lag_f;
            stable_ = 1;
        }
    } else {
        stable_ = 0;
        conf_t = 0.0f;
    }
    conf_s_ += 0.5f * (conf_t - conf_s_);

    // Phase search works on a smoothed positive part of the envelope.
    for (int j = 0; j < cnt; ++j) {
        const float a = x_[j] > 0.0f ? x_[j] : 0.0f;
        const float b = j > 0 && x_[j - 1] > 0.0f ? x_[j - 1] : 0.0f;
        const float c = j + 1 < cnt && x_[j + 1] > 0.0f ? x_[j + 1] : 0.0f;
        xs_[j] = 0.5f * a + 0.25f * (b + c);
    }

    if (!locked_) {
        if (have && conf_t >= kLockConf && stable_ >= 4) {
            const float p = best_phase(cand_lag_, false, 0.0f, cnt, nullptr);
            lock(cand_lag_, p, false);
        }
    } else {
        if (have && std::fabs(lag_f - period_) < 0.03f * period_ && conf_t >= kKeepConf) {
            period_ += 0.25f * (lag_f - period_);
            const float p_pred = phase_ * period_;
            const float p_best = best_phase(period_, true, p_pred, cnt, nullptr);
            float err = p_best - p_pred;
            if (err > 0.5f * period_) err -= period_;
            if (err < -0.5f * period_) err += period_;
            phase_ += 0.3f * err / period_;
            if (phase_ < 0.0f) phase_ += 1.0f;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            other_ = 0;
        } else if (have && conf_t >= kLockConf && std::fabs(lag_f - period_) > 0.06f * period_) {
            if (other_lag_ > 0.0f && std::fabs(lag_f - other_lag_) < 0.03f * other_lag_) {
                ++other_;
            } else {
                other_ = 1;
                other_lag_ = lag_f;
            }
            if (other_ >= 8) {   // a new tempo held for 2 s: re-lock, keep the bar count running
                const float p = best_phase(other_lag_, false, 0.0f, cnt, nullptr);
                lock(other_lag_, p, true);
            }
        }
        weak_s_ = conf_t < kKeepConf ? weak_s_ + 0.25f : 0.0f;
        // Only a lock that has been solid (confident for a while, kSolidS) coasts: a shaky lock on material with
        // no steady beat lets go after 2 s, as before.
        if (conf_t >= kSolidConf) solid_s_ += 0.25f;
        const bool solid = solid_s_ >= kSolidS;
        const float coast_s = audible_ && solid ? maxf_(2.0f, kCoastBars * 4.0f * period_ * kHop) : 2.0f;
        if (weak_s_ >= coast_s) {
            locked_ = false;
            out_.beat_in_bar = 0;
            stable_ = 0;
            cand_lag_ = 0.0f;
            bar_ = 0;
        }
    }
}

void TempoTracker::step(float dt, bool playing, float onset, float accent, bool audible) {
    audible_ = audible;
    out_.downbeat = false;
    if (!playing || !(dt > 0.0f)) return;
    if (!(onset > 0.0f)) onset = 0.0f;
    if (!(accent > 0.0f)) accent = 0.0f;
    if (onset > pend_on_) pend_on_ = onset;
    if (accent > pend_ac_) pend_ac_ = accent;
    hop_acc_ += dt;
    while (hop_acc_ >= kHop) {
        hop_acc_ -= kHop;
        push_hop();
        pend_on_ = onset;
        pend_ac_ = accent;
        if (++since_update_ >= kUpdateHops) {
            since_update_ = 0;
            estimate();
        }
    }
    if (locked_) {
        phase_ += dt / (period_ * kHop);
        while (phase_ >= 1.0f) {
            phase_ -= 1.0f;
            on_beat(phase_ * period_);
        }
    }
    out_.locked = locked_;
    out_.bar = locked_ ? bar_ : 0;
    out_.phase = locked_ ? phase_ : 0.0f;
    out_.bpm = locked_ ? 60.0f / (period_ * kHop) : 0.0f;
    const float c = conf_s_ < 0.0f ? 0.0f : (conf_s_ > 1.0f ? 1.0f : conf_s_);
    out_.conf = locked_ ? (c > 0.5f ? c : 0.5f) : (c < 0.49f ? c : 0.49f);
}

}  // namespace grwave
