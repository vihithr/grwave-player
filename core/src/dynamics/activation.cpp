#include "dynamics/activation.h"

#include <algorithm>
#include <cmath>

#include "analysis/songmap.h"
#include "render/geom.h"

namespace grwave {

namespace {

// Non-finite input is silence (unit() alone would clamp +inf to 1).
float sane(float v) { return std::isfinite(v) ? unit(v) : 0.0f; }

float follow_alpha(float dt, float tau) { return tau > 1e-4f ? 1.0f - std::exp(-dt / tau) : 1.0f; }

const SongMapParams kDefaultSongMapParams{};

// The plan's state bands for the live drive (design 7.2): DORMANT 0-0.2, AWAKE 0.2-0.48, MANIFEST 0.48-0.7, POSSESSED 0.7-1.
const float kBandLo[4] = {0.0f, 0.2f, 0.48f, 0.7f};
const float kBandHi[4] = {0.2f, 0.48f, 0.7f, 1.0f};

}  // namespace

void Activation::reset() {
    out_ = ActivationOut{};
    prof_top_t_ = 0.0f;
    prof_hold_ = false;
    prof_hold_t_ = 0.0f;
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
    holding_ = false;
    hold_t_ = below_t_ = 0.0f;
    played_t_ = poss_t_ = 0.0f;
    cur_dur_ = 0.0f;
    cooldown_ = 0.0f;
    flash_t_ = 0.0f;
    flash_gap_ = 0.0f;
    reveal_[0] = reveal_[1] = 0.0f;
    plan_on_ = false;
    prev_pos_ = -1.0f;
    pm_bar_ = -1;
    pm_state_ = kDormant;
    surge_lin_ = snap_t_ = plan_lvl_ = anticip_s_ = 0.0f;
    surge_base_ = surge_pre_ = rel_s0_ = rel_x_ = rel_t_ = 0.0f;
    rising_ = releasing_ = false;
}

void Activation::step(const float* bands, const float* levels, float dt, bool playing, bool reduced_motion,
                      const ActivationParams& p, float phrase_lift, float position_s, float duration_s,
                      const SongMapParams* sm) {
    if (!(dt >= 0.0f)) dt = 0.0f;   // also catches NaN
    if (dt > kMaxDt) dt = kMaxDt;
    cur_dur_ = std::isfinite(duration_s) && duration_s > 0.0f ? duration_s : 0.0f;
    read_profile(p, position_s, duration_s);
    prof_hold_t_ = prof_hold_ ? p.profile_top_hold_s : maxf(0.0f, prof_hold_t_ - dt);
    prof_top_t_ = prof_top_ ? p.profile_top_hold_s : maxf(0.0f, prof_top_t_ - dt);   // the loudest section is held for a moment
    update_signals(bands, levels, dt, playing, p, std::isfinite(phrase_lift) ? clampf(phrase_lift, 0.0f, 1.0f) : 0.5f);
    const SongMap* m = songmap_;
    const bool use_plan = m && m->valid && m->n_bars > 0 && std::isfinite(position_s) && position_s >= 0.0f &&
                          std::isfinite(duration_s) && duration_s > 0.0f &&
                          std::fabs(duration_s - m->duration_s) <= maxf(0.5f, 0.01f * m->duration_s);
    if (use_plan) {
        update_plan(*m, sm ? *sm : kDefaultSongMapParams, dt, playing, reduced_motion, p, position_s, !plan_on_);
        plan_on_ = true;
        prev_pos_ = position_s;
    } else {
        if (plan_on_) { clear_plan_outputs(); plan_on_ = false; }   // the live machine carries on from the last plan state
        update_machine(dt, playing, reduced_motion, p);
    }
}

// ---- Song map: the plan drives the state ------------------------------------------------------------------------

void Activation::clear_plan_outputs() {
    out_.section = -1;
    out_.section_t = 0.0f;
    out_.bars_to_climax = -1;
    out_.anticip = 0.0f;
    out_.map_conf = 0.0f;
    out_.bpm_map = 0.0f;
    out_.climax_index = 0;
    out_.climax_count = 0;
    out_.hold_bars_left = -1;
    pm_bar_ = -1;
}

// The state comes from the plan only (bar_state of the bar under the playhead, so it changes at bar edges); the live
// signals still shape drive and onset. shortcut: the plan level maps bar_i linearly (z 0 = band middle, +-2 = band
// edges); re-tune with real maps.
void Activation::update_plan(const SongMap& m, const SongMapParams& sm, float dt, bool playing, bool reduced_motion,
                             const ActivationParams& p, float position_s, bool takeover) {
    const int bar = m.bar_at(position_s);
    const int prev_state = pm_state_;
    const float beat = (m.locked && std::isfinite(m.bpm) && m.bpm > 20.0f) ? 60.0f / m.bpm : 0.5f;
    float barlen = m.bar_t[bar + 1] - m.bar_t[bar];
    if (!(barlen > 0.05f)) barlen = 4.0f * beat;
    const float since_edge = position_s - m.bar_t[bar];
    const int plan_state = m.bar_state[bar] > kPossessed ? kPossessed : static_cast<int>(m.bar_state[bar]);

    const float delta = position_s - prev_pos_;
    // A main-thread stall (background tab) can make delta up to ~1 s: that is not a seek, the bar edge below advances it.
    const bool seek = !takeover && (delta > 1.0f || delta < -0.1f);
    bool edge = false;
    if (takeover) {
        pm_bar_ = bar;
        pm_state_ = burst_ ? kPossessed : base_;   // the old machine keeps its state until the next bar edge
        surge_base_ = out_.surge;   // carried over; the rise or release below starts from it
        surge_pre_ = 0.0f;
        rising_ = releasing_ = false;
    } else if (seek) {
        pm_bar_ = bar;
        pm_state_ = plan_state;
        snap_t_ = 0.2f;
        surge_pre_ = 0.0f;   // a seek never carries the old build-up's pre-rise
    } else if (bar != pm_bar_) {
        pm_bar_ = bar;
        pm_state_ = plan_state;
        edge = true;
    }
    snap_t_ = maxf(0.0f, snap_t_ - dt);
    const bool snap = snap_t_ > 0.0f;

    // Reveal: eases towards the state of the NEXT bar once its edge is reveal_lead_beats away.
    int tgt = pm_state_;
    if (bar + 1 < m.n_bars && m.bar_t[bar + 1] - position_s <= sm.reveal_lead_beats * beat)
        tgt = m.bar_state[bar + 1] > kPossessed ? kPossessed : static_cast<int>(m.bar_state[bar + 1]);
    if (reduced_motion && tgt > kManifest) tgt = kManifest;
    if (!playing) tgt = kDormant;
    const float rise_tau = snap ? 0.05f : sm.rise_beats * beat;
    const float fall_tau = snap ? 0.05f : sm.fall_beats * beat;
    for (int k = 0; k < 2; ++k) {
        const float want = tgt >= kAwake + k ? 1.0f : 0.0f;
        reveal_[k] += (want - reveal_[k]) * follow_alpha(dt, want > reveal_[k] ? rise_tau : fall_tau);
    }

    // Live modulation inside the state: drive = plan_mix * plan_level + (1 - plan_mix) * live. Updated before the
    // surge so the pre-rise below reads this frame's anticipation.
    const float bi = std::isfinite(m.bar_i[bar]) ? m.bar_i[bar] : 0.0f;
    const float u = clamp01(0.5f + 0.25f * bi);
    const float lvl = kBandLo[pm_state_] + (kBandHi[pm_state_] - kBandLo[pm_state_]) * u;
    const float an = std::isfinite(m.bar_anticip[bar]) ? clamp01(m.bar_anticip[bar]) : 0.0f;
    if (takeover || seek) {
        plan_lvl_ = lvl;
        anticip_s_ = an;
    } else {
        plan_lvl_ += (lvl - plan_lvl_) * follow_alpha(dt, 0.25f);
        anticip_s_ += (an - anticip_s_) * follow_alpha(dt, 0.25f);
    }

    // Surge: rises over rise_beats on the entry downbeat; before a planned entry it pre-rises with the anticipation
    // (no flash), or, where no BUILD was marked, with the progress towards the entry at 60 % of the cap; after the
    // region it is released with an ease-out curve over surge_fall_bars (surge_fall_quiet_bars when the bar after
    // the region is quiet). The output is max(base, pre). Silent bars never pre-rise.
    const bool poss = playing && !reduced_motion && pm_state_ == kPossessed;
    float pre_target = 0.0f;
    if (playing && !reduced_motion && pm_state_ != kPossessed && !m.silent_bar[bar]) {
        for (int k = 1; k <= 8 && bar + k < m.n_bars; ++k) {
            if (m.bar_state[bar + k] < kPossessed) continue;
            const float win = sm.surge_pre_bars * barlen;
            const float dist = m.bar_t[bar + k] - position_s;
            if (dist <= win && win > 0.0f) {
                const float fallback = 0.6f * sm.surge_pre_max * clamp01(1.0f - dist / win);
                pre_target = minf(sm.surge_pre_max, maxf(anticip_s_, fallback));
            }
            break;
        }
    }
    if (reduced_motion) {
        surge_lin_ = surge_base_ = surge_pre_ = 0.0f;
        rising_ = releasing_ = false;
    } else {
        surge_pre_ += (pre_target - surge_pre_) * follow_alpha(dt, snap ? 0.05f : sm.surge_pre_tau_beats * beat);
        if (poss) {
            if (!rising_) {   // start from what is visible now (carried value or build-up): no step on the downbeat
                const float s = clamp01(maxf(surge_base_, surge_pre_));
                surge_lin_ = 0.5f - std::sin(std::asin(1.0f - 2.0f * s) / 3.0f);   // inverse of smooth01
                rising_ = true;
                releasing_ = false;
            }
            surge_lin_ = minf(1.0f, surge_lin_ + dt / (snap ? 0.15f : maxf(sm.rise_beats * beat, 1e-3f)));
            surge_base_ = smooth01(surge_lin_);
        } else {
            if (!releasing_) {   // latch the release length when it starts
                releasing_ = true;
                rising_ = false;
                rel_s0_ = surge_base_;
                rel_x_ = 0.0f;
                const int si = m.section_at(position_s);
                const int lab = si >= 0 ? m.sections[si].label : -1;
                const float drop = bar > 0 && std::isfinite(m.bar_i[bar]) && std::isfinite(m.bar_i[bar - 1]) ? m.bar_i[bar - 1] - m.bar_i[bar] : 0.0f;
                const bool quiet = lab == kSecBreak || lab == kSecOutro || drop >= sm.quiet_drop;
                rel_t_ = maxf((quiet ? sm.surge_fall_quiet_bars : sm.surge_fall_bars) * barlen, 1e-3f);
            }
            rel_x_ = minf(1.0f, rel_x_ + dt / (snap ? 0.15f : rel_t_));
            surge_base_ = rel_s0_ * std::pow(1.0f - rel_x_, sm.surge_release_pow);
        }
    }

    // Flash: only on the climax downbeat entering POSSESSED, or a seek that lands within 1/4 beat after it.
    flash_gap_ = maxf(0.0f, flash_gap_ - dt);
    flash_t_ = maxf(0.0f, flash_t_ - dt);
    const bool entered = edge && pm_state_ == kPossessed && prev_state != kPossessed;
    const bool landed = seek && pm_state_ == kPossessed && since_edge <= 0.25f * beat &&
                        (bar == 0 || m.bar_state[bar - 1] != kPossessed);
    if (playing && !reduced_motion && (entered || landed) && flash_gap_ <= 0.0f) {
        flash_t_ = p.flash_s;
        flash_gap_ = p.flash_gap_s;
    }

    // State out. A pause lets the state fall with the reveals (as the live machine does); reduced motion caps at MANIFEST.
    int eff = pm_state_;
    if (reduced_motion && eff > kManifest) eff = kManifest;
    if (!playing) {
        if (eff > kManifest) eff = kManifest;
        if (reveal_[1] < 0.5f && eff > kAwake) eff = kAwake;
        if (reveal_[0] < 0.5f) eff = kDormant;
    }
    // Keep the live machine in step so a fall back to it (map dropped, duration mismatch) does not jump.
    base_ = eff;
    burst_ = holding_ = false;
    dwell_ = 0.0f;
    climax_ = cooldown_ = 0.0f;

    const float mix = clamp01(sm.plan_mix);
    out_.drive = playing ? unit(mix * plan_lvl_ + (1.0f - mix) * out_.drive) : 0.0f;

    out_.state = eff;
    out_.reveal_awake = reveal_[0];
    out_.reveal_manifest = reveal_[1];
    out_.surge = maxf(surge_base_, surge_pre_);
    out_.flash = flash_t_ > 0.0f ? flash_t_ / p.flash_s : 0.0f;
    out_.cooldown = 0.0f;
    out_.profile = prof_level_;
    out_.profile_conf = prof_conf_;
    out_.profile_top = prof_top_t_ > 0.0f ? 1.0f : 0.0f;
    out_.profile_range_db = prof_range_db_;

    const int si = m.section_at(position_s);
    out_.section = si >= 0 ? m.sections[si].label : -1;
    out_.section_t = 0.0f;
    if (si >= 0) {
        const float len = m.sections[si].t1 - m.sections[si].t0;
        out_.section_t = len > 1e-3f ? clamp01((position_s - m.sections[si].t0) / len) : 0.0f;
    }
    const int nbc = m.next_climax_bar(bar);
    out_.bars_to_climax = nbc >= 0 && nbc <= 32 ? nbc : -1;
    out_.anticip = anticip_s_;
    out_.map_conf = m.locked ? 1.0f : 0.5f;
    out_.bpm_map = std::isfinite(m.bpm) && m.bpm > 0.0f ? m.bpm : 0.0f;
    int ci = 0;
    if (m.n_regions > 0) {   // the planned POSSESSED regions, so the counter matches the state
        for (int i = 0; i < m.n_regions; ++i)
            if (m.regions[i].bar0 <= bar) ++ci;
    } else {
        for (int i = 0; i < m.n_sections; ++i)
            if (m.sections[i].label == kSecClimax && m.sections[i].bar0 <= bar) ++ci;
    }
    out_.climax_index = ci;
    out_.climax_count = m.climax_count;
    out_.hold_bars_left = -1;
    if (eff == kPossessed) {
        for (int i = 0; i < m.n_regions; ++i)
            if (bar >= m.regions[i].bar0 && bar < m.regions[i].bar1) { out_.hold_bars_left = m.regions[i].bar1 - bar; break; }
        if (out_.hold_bars_left < 0) {
            int n = 0;
            while (bar + n < m.n_bars && m.bar_state[bar + n] == kPossessed) ++n;
            out_.hold_bars_left = n;
        }
    }
}

// ---- Song lifecycle profile -------------------------------------------------------------------------------------

void Activation::set_profile(const float* pairs, int points, float duration_s) {
    prof_built_ = false;
    prof_n_ = 0;
    prof_dur_ = std::isfinite(duration_s) && duration_s > 0.0f ? duration_s : 0.0f;
    if (!pairs || points <= 0) return;
    prof_n_ = points > kProfileMax ? kProfileMax : points;
    for (int i = 0; i < prof_n_; ++i) {
        const float pk = maxf(sane(pairs[2 * i]), sane(pairs[2 * i + 1]));
        prof_raw_[i] = pk > 1e-3f ? 20.0f * std::log10(pk) : -60.0f;   // peak dB, floored at -60
    }
}

// Smooth causally, then take the track's own percentiles of the audible part. Needs the track length (bucket width).
void Activation::build_profile(const ActivationParams& p) {
    prof_built_ = true;
    prof_range_db_ = 0.0f;
    const int n = prof_n_;
    const float bucket = prof_dur_ / static_cast<float>(n);
    int w = static_cast<int>(p.profile_window_s / maxf(bucket, 1e-3f) + 0.5f);
    w = w < 1 ? 1 : (w > n ? n : w);
    double acc = 0.0;
    for (int i = 0; i < n; ++i) {
        acc += prof_raw_[i];
        if (i >= w) acc -= prof_raw_[i - w];
        prof_sm_[i] = static_cast<float>(acc / (i + 1 < w ? i + 1 : w));
    }
    float srt[kProfileMax];
    int m = 0;
    for (int i = 0; i < n; ++i) if (prof_sm_[i] > -50.0f) srt[m++] = prof_sm_[i];
    if (m < 8) { prof_n_ = 0; return; }   // essentially silent: no scale
    std::sort(srt, srt + m);
    auto q = [&](float f) { return srt[static_cast<int>(clampf(f, 0.0f, 1.0f) * static_cast<float>(m - 1) + 0.5f)]; };
    prof_db_[0] = q(0.02f);
    prof_db_[1] = q(p.profile_lo_pct);
    prof_db_[2] = q(p.profile_mid_pct);
    prof_db_[3] = q(p.profile_top_pct);
    prof_hold_db_ = q(p.possess_hold_pct);
    prof_db_[4] = q(1.0f);
    for (int i = 1; i < 5; ++i) prof_db_[i] = maxf(prof_db_[i], prof_db_[i - 1] + 0.3f);   // strictly increasing
    prof_range_db_ = q(0.95f) - q(0.10f);
}

void Activation::read_profile(const ActivationParams& p, float position_s, float duration_s) {
    prof_level_ = 0.0f;
    prof_conf_ = 0.0f;
    prof_top_ = false;
    prof_hold_ = false;
    if (prof_n_ <= 0 || !(position_s >= 0.0f) || !std::isfinite(position_s) || !(duration_s > 0.0f) || !std::isfinite(duration_s))
        return;
    if (prof_dur_ <= 0.0f) { prof_dur_ = duration_s; prof_built_ = false; }
    if (std::fabs(duration_s - prof_dur_) > maxf(0.5f, 0.01f * prof_dur_)) return;   // another track's overview
    if (!prof_built_) build_profile(p);
    if (prof_n_ <= 0) return;
    prof_conf_ = smooth01((prof_range_db_ - p.profile_range_lo_db) / maxf(p.profile_range_span_db, 1e-3f));
    if (prof_conf_ <= 0.0f) return;
    // Only buckets that are fully behind the playhead (the newest is up to one bucket old): nothing ahead is read.
    const float bucket = prof_dur_ / static_cast<float>(prof_n_);
    const float f = clampf(position_s / bucket - 2.0f, 0.0f, static_cast<float>(prof_n_ - 1));
    const int i0 = static_cast<int>(f);
    const int i1 = i0 + 1 < prof_n_ ? i0 + 1 : i0;
    const float level_db = prof_sm_[i0] + (prof_sm_[i1] - prof_sm_[i0]) * (f - static_cast<float>(i0));
    static const float kA[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.95f};
    const float a[5] = {0.0f, p.profile_lo_a, p.profile_mid_a, p.profile_top_a, kA[4]};
    float lv = 0.0f;
    if (level_db >= prof_db_[4]) lv = a[4];
    else if (level_db > prof_db_[0]) {
        int k = 0;
        while (k < 3 && level_db > prof_db_[k + 1]) ++k;
        lv = a[k] + (a[k + 1] - a[k]) * (level_db - prof_db_[k]) / (prof_db_[k + 1] - prof_db_[k]);
    }
    prof_level_ = lv;
    prof_top_ = level_db >= prof_db_[3];
    prof_hold_ = level_db >= minf(prof_hold_db_, prof_db_[3]);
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
    // Song lifecycle: the track's own loudness scale (overview percentiles read at the playhead) takes profile_mix of
    // the drive, so quiet passages fall to DORMANT / AWAKE and the loud sections rise to MANIFEST on every track.
    // Only while something is audible (a muted player stays dormant), and not on flat dynamics (conf = 0).
    if (playing && prof_conf_ > 0.0f) {
        const float audible = clamp01((energy - 0.03f) / 0.07f);
        drive += (prof_level_ - drive) * p.profile_mix * prof_conf_ * audible;
    }
    // Warm-up: the relative terms (own running averages, onset mean) have not settled yet, so for the
    // first warmup_s of signal the drive is capped, rising from warm_cap to 1.
    const float warm = clamp01(sig_t_ / maxf(p.warmup_s, 1e-3f));
    drive = minf(drive, p.warm_cap + (1.0f - p.warm_cap) * smooth01(warm));
    drive = playing ? unit(drive) : 0.0f;
    // With a track profile the level is known, so a fall (the end of a chorus, the fade-out) follows faster.
    const float fall_s = p.fall_s * (1.0f - (1.0f - p.profile_fall_scale) * prof_conf_);
    a_ += (drive - a_) * follow_alpha(dt, drive > a_ ? p.rise_s : fall_s);

    out_.energy = energy;
    out_.onset = playing ? onset : 0.0f;
    out_.hi_density = hi;
    out_.width = width;
    out_.drive = drive;
    out_.follow = a_;
}

void Activation::update_machine(float dt, bool playing, bool reduced_motion, const ActivationParams& p) {
    dwell_ += dt;
    if (playing) played_t_ += dt;
    // While POSSESSED the base state is frozen at MANIFEST (the burst falls back to it and it then dwells a full min_dwell_s).
    if (!burst_ && (dwell_ >= p.min_dwell_s || !playing)) {   // a pause / stop releases at once (no dwell)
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

    // POSSESSED: an event on top of MANIFEST followed by a cooldown. Without a track profile it is a short burst; with one\n    // it is held while the playhead stays in the loud section (see the holding_ branch below).
    const float t_hold_end = p.burst_rise_s + p.burst_hold_s;
    const float t_end = t_hold_end + p.burst_fall_s;
    cooldown_ = maxf(0.0f, cooldown_ - dt);
    flash_gap_ = maxf(0.0f, flash_gap_ - dt);
    flash_t_ = maxf(0.0f, flash_t_ - dt);

    if (burst_) {
        burst_t_ += dt;
        poss_t_ += dt;
        if (holding_) {
            // Sustained climax: pinned at full surge until the playhead leaves the loudest section, A stays under the
            // leave threshold for longer than the grace, the hold times out, the possessed share of the track would be
            // exceeded, or playback / motion stops.
            burst_t_ = p.burst_rise_s < burst_t_ ? p.burst_rise_s : burst_t_;
            hold_t_ += dt;
            below_t_ = a_ < p.climax_level - p.possess_leave_margin ? below_t_ + dt : 0.0f;
            // A hold has no time limit and is not cut by the share budget (owner decision 2026-12-04); the budget only
            // gates a new entry.
            if (!playing || reduced_motion || prof_hold_t_ <= 0.0f || below_t_ > p.possess_grace_s ||
                hold_t_ >= p.possess_max_hold_s) {
                holding_ = false;
                burst_t_ = t_hold_end;   // straight to the fall
            }
        } else if ((!playing || reduced_motion) && burst_t_ < t_hold_end) {
            burst_t_ = t_hold_end;   // release now
        }
        if (!holding_ && burst_t_ >= t_end) {
            burst_ = false;
            burst_t_ = 0.0f;
            cooldown_ = p.cooldown_s;
            climax_ = 0.0f;
            base_ = kManifest;   // the fall lands on MANIFEST and stays for at least min_dwell_s
            dwell_ = 0.0f;
        }
    } else {
        // The track's loudest section (profile above its top percentile) counts as a climax once the drive is up too.
        const bool top = prof_top_t_ > 0.0f && prof_conf_ > 0.3f && a_ > p.climax_level - 0.12f;
        if ((a_ > p.climax_level || top) && sig_t_ >= p.warmup_s) climax_ += dt;
        else climax_ = maxf(0.0f, climax_ - 2.0f * dt);
        if (!reduced_motion && playing && base_ >= kAwake && cooldown_ <= 0.0f && sig_t_ >= p.warmup_s) {
            const bool in_manifest = base_ == kManifest && dwell_ >= p.possess_after_manifest_s;
            const bool surge = in_manifest && out_.onset > p.surge_onset && a_ > p.surge_level;
            const bool climax = in_manifest && climax_ >= p.climax_hold_s;
            // With a track profile, POSSESSED belongs to the track's loudest section: the same event routes apply,
            // but only while the playhead is there. Without one (live input, flat dynamics) they are unchanged.
            const bool section_ok = prof_conf_ <= 0.5f || prof_top_t_ > 0.0f;
            // Share budget: a POSSESSED that already ate its share of the played time (or of the track) does not re-enter.
            const bool share_ok = (sig_t_ < p.possess_share_after_s || poss_t_ <= p.possess_share_max * played_t_) &&
                                  !(cur_dur_ > 0.0f && poss_t_ >= p.possess_share_max * cur_dur_);
            if (section_ok && share_ok && (surge || climax || drop_)) {
                burst_ = true;
                burst_t_ = 0.0f;
                climax_ = 0.0f;
                base_ = kManifest;
                holding_ = prof_conf_ > 0.5f;   // a known loud section is held; live / flat input keeps the short burst
                hold_t_ = below_t_ = 0.0f;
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
    out_.profile = prof_level_;
    out_.profile_conf = prof_conf_;
    out_.profile_top = prof_top_t_ > 0.0f ? 1.0f : 0.0f;
    out_.profile_range_db = prof_range_db_;
}

}  // namespace grwave
