#include "dynamics/activation.h"

#include <cmath>

#include "render/geom.h"

namespace grwave {

namespace {

// Non-finite input is silence (unit() alone would clamp +inf to 1).
float sane(float v) { return std::isfinite(v) ? unit(v) : 0.0f; }

float follow_alpha(float dt, float tau) { return tau > 1e-4f ? 1.0f - std::exp(-dt / tau) : 1.0f; }

}  // namespace

void Activation::reset() {
    out_ = ActivationOut{};
    energy_avg_ = 0.0f;
    avg_init_ = false;
    sig_t_ = 0.0f;
    low_s_ = low_min_ = 0.0f;
    low_init_ = false;
    drop_ = false;
    hi_avg_ = 0.0f;
    hi_init_ = false;
    onset_base_ = 0.0f;
    onset_mean_ = 0.0f;
    a_ = 0.0f;
    base_ = kDormant;
    dwell_ = ActivationParams{}.min_dwell_s;   // the first rise is not held back
    climax_ = 0.0f;
    burst_ = false;
    burst_t_ = 0.0f;
    cooldown_ = 0.0f;
    flash_t_ = 0.0f;
    flash_gap_ = 0.0f;
    reveal_[0] = reveal_[1] = 0.0f;
}

void Activation::step(const float* bands, const float* levels, float dt, bool playing, bool reduced_motion,
                      const ActivationParams& p, float phrase_lift) {
    if (!(dt >= 0.0f)) dt = 0.0f;   // also catches NaN
    if (dt > kMaxDt) dt = kMaxDt;
    update_signals(bands, levels, dt, playing, p, std::isfinite(phrase_lift) ? clampf(phrase_lift, 0.0f, 1.0f) : 0.5f);
    update_machine(dt, playing, reduced_motion, p);
}

void Activation::update_signals(const float* bands, const float* levels, float dt, bool playing,
                                const ActivationParams& p, float phrase_lift) {
    const float lv_l = levels ? sane(levels[0]) : 0.0f;
    const float lv_r = levels ? sane(levels[1]) : 0.0f;
    const float energy = 0.5f * (lv_l + lv_r);
    // Running averages start as a cumulative mean and only reach their full time constant after that long
    // (otherwise a quiet fade-in makes everything after it read "louder than average" for ~12 s).
    if (playing && energy > 0.05f) sig_t_ += dt;
    const float avg_tau = minf(p.energy_avg_s, maxf(1.0f, sig_t_));
    const float mean_tau = minf(p.onset_mean_s, maxf(0.5f, sig_t_));

    // Loudness: absolute map blended with loudness relative to this track's own slow average.
    if (!avg_init_) {
        if (energy > 0.05f) { energy_avg_ = energy; avg_init_ = true; }
    } else {
        energy_avg_ += (energy - energy_avg_) * follow_alpha(dt, avg_tau);
    }
    const float e_abs = clamp01((energy - p.energy_lo) / maxf(p.energy_span, 1e-3f));
    const float e_rel = avg_init_ ? clamp01(p.rel_center + (energy - energy_avg_) * p.energy_rel_gain) : p.rel_center;
    const float energy_n = p.energy_abs_mix * e_abs + (1.0f - p.energy_abs_mix) * e_rel;
    // Low-band onset: rise over a slow baseline, divided by the running mean of that rise.
    float low = 0.0f;
    float hi = 0.0f;
    if (bands) {
        for (int i = 0; i <= p.onset_band_hi; ++i) low += sane(bands[i]);
        low /= static_cast<float>(p.onset_band_hi + 1);
        float s = 0.0f;
        for (int i = p.hi_band_lo; i < kBandCount; ++i) s += sane(bands[i]);
        hi = s / static_cast<float>(kBandCount - p.hi_band_lo);
    }
    const float rise = maxf(0.0f, low - onset_base_);
    onset_base_ += (low - onset_base_) * follow_alpha(dt, p.onset_base_s);
    onset_mean_ += (rise - onset_mean_) * follow_alpha(dt, mean_tau);
    const float onset = clampf(rise / maxf(onset_mean_, p.onset_floor), 0.0f, 10.0f);
    // Drop: the smoothed low band climbs well above its own recent minimum (a breakdown ends, the bass returns)
    // while a low onset lands. Works on brickwalled masters where loudness never moves.
    if (playing) {
        if (!low_init_) { low_s_ = low_min_ = low; low_init_ = true; }
        low_s_ += (low - low_s_) * follow_alpha(dt, 0.4f);
        if (low_s_ < low_min_) low_min_ = low_s_;
        else low_min_ += (low_s_ - low_min_) * follow_alpha(dt, p.drop_tau_s);
    }
    drop_ = playing && onset > p.drop_onset && (low_s_ - low_min_) > p.drop_rise;

    const float sum = lv_l + lv_r;
    const float width = sum > 1e-4f ? clamp01(std::fabs(lv_l - lv_r) / sum) : 0.0f;

    // Brightness: absolute map blended with brightness relative to this track's own slow average, so a
    // dull historical recording is not locked out and a bright loud master does not saturate.
    if (!hi_init_) {
        if (energy > 0.05f && hi > 0.005f) { hi_avg_ = hi; hi_init_ = true; }
    } else if (playing) {
        hi_avg_ += (hi - hi_avg_) * follow_alpha(dt, avg_tau);
    }
    const float h_abs = clamp01((hi - p.hi_lo) / maxf(p.hi_span, 1e-3f));
    const float h_rel = hi_init_ ? clamp01(p.rel_center + (hi - hi_avg_) / maxf(hi_avg_, p.hi_rel_floor) * p.hi_rel_gain) : p.rel_center;
    const float hi_n = p.hi_abs_mix * h_abs + (1.0f - p.hi_abs_mix) * h_rel;

    float drive = p.w_energy * energy_n + p.w_hi * hi_n + p.w_onset * minf(onset / p.onset_norm, 1.0f) + p.w_width * width;
    // Phase 2c: a building phrase (loudness over the last 2 s above the last 6 s) reveals the costume,
    // a fading one lets it go. 0 at a flat phrase (phrase_lift 0.5), so steady material is unchanged.
    drive += p.w_lift * maxf(0.0f, (phrase_lift - 0.5f) * 2.0f);
    // Warm-up: the relative terms (own running averages, onset mean) have not settled yet, so for the
    // first warmup_s of signal the drive is capped, rising from warm_cap to 1.
    const float warm = clamp01(sig_t_ / maxf(p.warmup_s, 1e-3f));
    drive = minf(drive, p.warm_cap + (1.0f - p.warm_cap) * smooth01(warm));
    drive = playing ? unit(drive) : 0.0f;
    a_ += (drive - a_) * follow_alpha(dt, drive > a_ ? p.rise_s : p.fall_s);

    out_.energy = energy;
    out_.onset = playing ? onset : 0.0f;
    out_.hi_density = hi;
    out_.width = width;
    out_.drive = drive;
    out_.follow = a_;
}

void Activation::update_machine(float dt, bool playing, bool reduced_motion, const ActivationParams& p) {
    dwell_ += dt;
    if (dwell_ >= p.min_dwell_s) {
        int next = base_;
        if (base_ == kDormant) {
            if (a_ > p.awake_enter) next = kAwake;
        } else if (base_ == kAwake) {
            if (a_ > p.manifest_enter) next = kManifest;
            else if (a_ < p.awake_leave) next = kDormant;
        } else if (a_ < p.manifest_leave) {
            next = kAwake;
        }
        if (next != base_) {
            base_ = next;
            dwell_ = 0.0f;
        }
    }

    // POSSESSED: an event on top of MANIFEST, never held, followed by a cooldown.
    const float t_hold_end = p.burst_rise_s + p.burst_hold_s;
    const float t_end = t_hold_end + p.burst_fall_s;
    cooldown_ = maxf(0.0f, cooldown_ - dt);
    flash_gap_ = maxf(0.0f, flash_gap_ - dt);
    flash_t_ = maxf(0.0f, flash_t_ - dt);

    if (burst_) {
        burst_t_ += dt;
        if ((!playing || reduced_motion) && burst_t_ < t_hold_end) burst_t_ = t_hold_end;   // release now
        if (burst_t_ >= t_end) {
            burst_ = false;
            burst_t_ = 0.0f;
            cooldown_ = p.cooldown_s;
            climax_ = 0.0f;
        }
    } else {
        if (a_ > p.climax_level && sig_t_ >= p.warmup_s) climax_ += dt;
        else climax_ = maxf(0.0f, climax_ - 2.0f * dt);
        if (!reduced_motion && playing && base_ >= kAwake && cooldown_ <= 0.0f && sig_t_ >= p.warmup_s) {
            const bool in_manifest = base_ == kManifest && dwell_ >= p.possess_after_manifest_s;
            const bool surge = in_manifest && out_.onset > p.surge_onset && a_ > p.surge_level;
            const bool climax = in_manifest && climax_ >= p.climax_hold_s;
            if (surge || climax || drop_) {
                burst_ = true;
                burst_t_ = 0.0f;
                climax_ = 0.0f;
                if (flash_gap_ <= 0.0f) {
                    flash_t_ = p.flash_s;
                    flash_gap_ = p.flash_gap_s;
                }
            }
        }
    }

    float surge = 0.0f;
    if (burst_) {
        if (burst_t_ < p.burst_rise_s) surge = smooth01(burst_t_ / p.burst_rise_s);
        else if (burst_t_ < t_hold_end) surge = 1.0f;
        else surge = 1.0f - smooth01((burst_t_ - t_hold_end) / p.burst_fall_s);
    }

    const float ra = follow_alpha(dt, p.reveal_s);
    reveal_[0] += ((base_ >= kAwake ? 1.0f : 0.0f) - reveal_[0]) * ra;
    reveal_[1] += ((base_ >= kManifest ? 1.0f : 0.0f) - reveal_[1]) * ra;

    out_.state = burst_ ? kPossessed : base_;
    out_.reveal_awake = reveal_[0];
    out_.reveal_manifest = reveal_[1];
    out_.surge = surge;
    out_.flash = flash_t_ > 0.0f ? flash_t_ / p.flash_s : 0.0f;
    out_.cooldown = cooldown_;
}

}  // namespace grwave
