// Phase 2c P-B: envelope bus, per-channel meters, transport rules (pause, seek, stop), clip latch,
// tail, loudness and phrase lift, on synthetic signals through the whole core.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "context.h"
#include "dynamics/lock.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kN = 2048;
constexpr double kSr = 48000.0;

struct Rig {
    grwave_ctx* ctx = nullptr;
    double t = 0.0;
    float dt;
    explicit Rig(float dt_ = 1.0f / 60.0f) : dt(dt_) { ctx = grwave_create(48000, kN); }
    ~Rig() { grwave_destroy(ctx); }
    const grwave::Features& f() const { return ctx->feat; }
    template <typename Fl, typename Fr>
    void frame(Fl gl, Fr gr, int state = 1, double pos_shift = 0.0) {
        t += dt;
        const long endi = static_cast<long>(t * kSr);
        float* l = grwave_input_buffer(ctx, 0);
        float* r = grwave_input_buffer(ctx, 1);
        for (int i = 0; i < kN; ++i) {
            l[i] = gl(endi - kN + 1 + i);
            r[i] = gr(endi - kN + 1 + i);
        }
        grwave_set_track_info(ctx, "t", static_cast<float>(t + pos_shift), 600.0f);
        grwave_frame(ctx, dt, state);
    }
    template <typename Fl, typename Fr>
    void run(double seconds, Fl gl, Fr gr, int state = 1, double pos_shift = 0.0) {
        const double end = t + seconds;
        while (t < end - 1e-9) frame(gl, gr, state, pos_shift);
    }
};

float sine(long i, double hz, double amp) {
    return static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kSr));
}
float zero(long) { return 0.0f; }

// 55 Hz thump starting at sample `at`, decaying with tau 60 ms.
float kick(long i, long at, float amp = 0.8f) {
    if (i < at) return 0.0f;
    const double tt = static_cast<double>(i - at) / kSr;
    if (tt > 0.4) return 0.0f;
    return amp * static_cast<float>(std::sin(2.0 * kPi * 55.0 * tt) * std::exp(-tt / 0.06));
}

}  // namespace

GW_TEST(features2c_left_only_leaves_the_right_channel_at_floor) {
    Rig rig;
    auto l = [](long i) { return sine(i, 440.0, 0.5) + sine(i, 110.0, 0.2); };
    rig.run(2.0, l, zero);
    const grwave::Features& f = rig.f();
    GW_CHECK_MSG(f.env_l > 0.5f, "env_l %f", f.env_l);
    GW_CHECK_MSG(f.env_r == 0.0f, "env_r %f", f.env_r);
    GW_CHECK_MSG(f.hit_r == 0.0f, "hit_r %f", f.hit_r);
    GW_CHECK_MSG(f.env_peak_r == 0.0f && f.env_peak_l > 0.5f, "peaks %f %f", f.env_peak_l, f.env_peak_r);
    // and the other way round
    Rig rig2;
    rig2.run(2.0, zero, l);
    GW_CHECK(rig2.f().env_l == 0.0f && rig2.f().env_r > 0.5f);
}

GW_TEST(features2c_low_hit_rises_within_30ms_of_a_kick_and_is_frame_rate_independent) {
    for (int fps : {240, 60}) {
        Rig rig(1.0f / static_cast<float>(fps));
        const long at = static_cast<long>(1.0 * kSr);
        auto g = [&](long i) { return kick(i, at); };
        float best = 0.0f;
        double best_t = 0.0;
        bool rose_early = false;
        while (rig.t < 1.6) {
            rig.frame(g, g);
            const float v = rig.f().low_hit;
            if (rig.t < 1.0) GW_CHECK_MSG(v < 0.01f, "fps %d: low_hit %f before the kick", fps, v);
            if (v > best) { best = v; best_t = rig.t; }
            if (rig.t >= 1.0 && rig.t <= 1.03 && v > 0.5f) rose_early = true;
        }
        std::printf("    low_hit fps %d: peak %.2f at +%.1f ms\n", fps, best, (best_t - 1.0) * 1000.0);
        GW_CHECK_MSG(best > 0.6f, "fps %d: low_hit peak %f", fps, best);
        // The follower (22 ms attack) peaks when the rise over the 180 ms floor ends, a little after the
        // kick: it is above 0.5 within 30 ms and peaks within 60 ms (see the P-B report).
        GW_CHECK_MSG(best_t - 1.0 <= 0.060 + 1.0 / fps, "fps %d: peak %.1f ms after the kick", fps, (best_t - 1.0) * 1000.0);
        GW_CHECK_MSG(rose_early, "fps %d: low_hit not above 0.5 within 30 ms", fps);
        // low_hold carries the same event slowly; it has not peaked before low_hit
        GW_CHECK(rig.f().low_hit < best);
    }
}

GW_TEST(features2c_pause_decays_to_rest_and_takes_no_hits) {
    Rig rig;
    auto loud = [](long i) { return sine(i, 440.0, 0.4) + kick(i % 24000, 0, 0.5f); };
    rig.run(3.0, loud, loud);
    const grwave::Features& f = rig.f();
    const float e0 = f.env_l, h0 = f.low_hold, pk0 = f.env_peak_l;
    GW_CHECK_MSG(e0 > 0.4f && h0 > 0.2f, "setup env %f hold %f", e0, h0);
    float prev_hit = f.low_hit;
    // paused: the host feeds the loud window anyway; the core must ignore it
    const double t0 = rig.t;
    float e_at_half = 0.0f;
    while (rig.t < t0 + 1.5) {
        rig.frame(loud, loud, 2);
        GW_CHECK_MSG(rig.f().low_hit <= prev_hit + 1e-6f, "low_hit rose while paused: %f -> %f", prev_hit, rig.f().low_hit);
        prev_hit = rig.f().low_hit;
        GW_CHECK(!rig.f().playing && !rig.f().beat);
        if (rig.t >= t0 + 0.5 - 1e-6 && e_at_half == 0.0f) e_at_half = rig.f().env_l;
    }
    // tau 0.16 s: after 0.5 s a value is ~4.4 % of its start
    GW_CHECK_MSG(e_at_half < 0.08f * e0, "env_l after 0.5 s paused: %f (start %f)", e_at_half, e0);
    GW_CHECK_MSG(rig.f().env_l == 0.0f && rig.f().env_r == 0.0f && rig.f().low_hold == 0.0f && rig.f().env_peak_l == 0.0f,
                 "not at rest after 1.5 s: %f %f %f %f", rig.f().env_l, rig.f().env_r, rig.f().low_hold, rig.f().env_peak_l);
    GW_CHECK(rig.f().low_hit == 0.0f && rig.f().mid_hit == 0.0f && rig.f().high_spark == 0.0f && rig.f().hit_l == 0.0f);
    GW_CHECK(pk0 > 0.3f);
    GW_CHECK_MSG(rig.f().tail == 1.0f, "tail %f", rig.f().tail);
    // resume: the meters come back from rest
    rig.run(1.0, loud, loud);
    GW_CHECK(rig.f().playing && rig.f().env_l > 0.4f);
}

GW_TEST(features2c_seek_clears_envelopes_and_tempo_small_moves_do_not) {
    Rig rig;
    auto loud = [](long i) { return sine(i, 440.0, 0.3) + kick(i % 24000, 0, 0.6f); };   // 120 BPM kicks
    rig.run(14.0, loud, loud);
    GW_CHECK_MSG(rig.f().bpm > 0.0f, "no lock before the seek (bpm %f conf %f)", rig.f().bpm, rig.f().bpm_conf);
    const int bar0 = rig.f().bar;
    GW_CHECK(bar0 > 0);
    // small moves: 50 ms back, 0.9 s forward -> nothing happens
    rig.frame(loud, loud, 1, -0.05);
    GW_CHECK(!rig.f().jumped && rig.f().bpm > 0.0f);
    rig.frame(loud, loud, 1, 0.9);
    GW_CHECK(!rig.f().jumped && rig.f().bpm > 0.0f);
    // 5 s back: cleared for exactly one frame
    rig.frame(loud, loud, 1, -5.0);
    GW_CHECK(rig.f().jumped);
    GW_CHECK_MSG(rig.f().bpm == 0.0f && rig.f().bar == 0 && rig.f().bpm_conf < 0.5f, "tempo survived the seek: %f %d", rig.f().bpm, rig.f().bar);
    GW_CHECK_MSG(rig.f().low_hold < 0.35f, "low_hold %f was not cleared", rig.f().low_hold);
    rig.frame(loud, loud, 1, -5.0);
    GW_CHECK(!rig.f().jumped);
    // after the clear the first frames do not read the loud passage as a hit (floors re-prime)
    float hit_max = 0.0f;
    for (int k = 0; k < 20; ++k) {
        rig.frame(zero, zero, 1, -5.0);
        hit_max = std::max(hit_max, rig.f().low_hit);
    }
    GW_CHECK_MSG(hit_max < 0.3f, "low_hit %f right after a seek", hit_max);
    // 1.5 s forward jump
    rig.run(3.0, loud, loud, 1, -5.0);
    rig.frame(loud, loud, 1, -3.5);
    GW_CHECK(rig.f().jumped);
    // a seek made while paused is seen when playback resumes
    rig.run(0.5, loud, loud, 2, 20.0);
    GW_CHECK(!rig.f().jumped);
    rig.frame(loud, loud, 1, 20.0);
    GW_CHECK(rig.f().jumped);
}

GW_TEST(features2c_stop_clears_everything) {
    Rig rig;
    auto loud = [](long i) { return sine(i, 440.0, 0.4) + kick(i % 24000, 0, 0.6f); };
    rig.run(12.0, loud, loud);
    GW_CHECK(rig.f().env_l > 0.3f && rig.f().bpm > 0.0f);
    rig.frame(loud, loud, 0);   // state 0 = stopped, even if the host forgot to call reset
    const grwave::Features& f = rig.f();
    GW_CHECK(f.env_l == 0.0f && f.env_r == 0.0f && f.low_hold == 0.0f && f.low_hit == 0.0f && f.bpm == 0.0f && f.bar == 0);
    GW_CHECK(f.xy_gain == 1.0f && f.phrase_lift == 0.5f && f.tail == 1.0f && !f.playing && !f.clip_l);
    // grwave_reset (track change) does the same
    rig.run(3.0, loud, loud);
    GW_CHECK(rig.f().env_l > 0.3f);
    grwave_reset(rig.ctx);
    GW_CHECK(rig.f().env_l == 0.0f && rig.f().bpm == 0.0f && rig.f().xy_gain == 1.0f);
}

GW_TEST(features2c_clip_latch_holds_one_second_per_channel) {
    Rig rig;
    rig.run(0.5, [](long i) { return sine(i, 440.0, 0.5); }, [](long i) { return sine(i, 440.0, 0.5); });
    GW_CHECK(!rig.f().clip_l && !rig.f().clip_r);
    const long at = static_cast<long>((rig.t + rig.dt) * kSr);
    auto l = [&](long i) { return i == at ? 1.0f : sine(i, 440.0, 0.5); };
    auto r = [](long i) { return sine(i, 440.0, 0.5); };
    rig.frame(l, r);
    GW_CHECK(rig.f().clip_l && !rig.f().clip_r);
    const double t_clip = rig.t;
    while (rig.t < t_clip + 0.9) rig.frame(l, r);
    GW_CHECK_MSG(rig.f().clip_l && !rig.f().clip_r, "latch released early");
    while (rig.t < t_clip + 1.15) rig.frame(l, r);
    GW_CHECK_MSG(!rig.f().clip_l, "latch still on after 1.15 s");
    // 0.99 is not a clip
    auto q = [](long i) { return sine(i, 440.0, 0.99); };
    rig.run(0.3, q, q);
    GW_CHECK(!rig.f().clip_l && !rig.f().clip_r);
}

GW_TEST(features2c_tail_and_peak_tick) {
    Rig rig;
    const long at = static_cast<long>(1.0 * kSr);
    auto g = [&](long i) { return kick(i, at); };
    rig.run(0.9, g, g);
    GW_CHECK_MSG(rig.f().tail == 1.0f, "tail %f before any hit", rig.f().tail);
    rig.run(0.1 + 0.06, g, g);
    GW_CHECK_MSG(rig.f().tail < 0.1f, "tail %f right after the hit", rig.f().tail);
    rig.run(0.7, g, g);
    GW_CHECK_MSG(rig.f().tail > 0.3f && rig.f().tail < 0.8f, "tail %f 0.8 s after the hit", rig.f().tail);
    rig.run(1.2, g, g);
    GW_CHECK_MSG(rig.f().tail == 1.0f, "tail %f", rig.f().tail);

    // peak tick: held 0.8 s above a falling envelope, then falls at 0.55 /s
    Rig r2;
    auto burst = [&](long i) { return static_cast<double>(i) / kSr < 1.0 ? sine(i, 440.0, 0.4) : 0.0f; };
    r2.run(1.0, burst, burst);
    const float top = r2.f().env_peak_l;
    GW_CHECK(top > 0.5f && std::fabs(top - r2.f().env_l) < 0.1f);
    r2.run(0.6, burst, burst);
    GW_CHECK_MSG(r2.f().env_peak_l == top && r2.f().env_l < 0.5f * top, "peak %f (top %f) env %f", r2.f().env_peak_l, top, r2.f().env_l);
    r2.run(0.6, burst, burst);   // 1.2 s after the burst: hold (0.8 s) over, falling
    GW_CHECK_MSG(r2.f().env_peak_l < top && r2.f().env_peak_l > top - 0.55f * 0.5f, "peak %f top %f", r2.f().env_peak_l, top);
    r2.run(2.0, burst, burst);
    GW_CHECK_MSG(r2.f().env_peak_l < 0.01f, "peak %f", r2.f().env_peak_l);
}

GW_TEST(features2c_loudness_xy_gain_and_phrase_lift) {
    // 997 Hz at -6 dBFS per channel reads about -6 LU, and 6 dB lower reads 6 dB lower
    {
        Rig rig;
        auto a = [](long i) { return sine(i, 997.0, 0.5); };
        rig.run(8.0, a, a);
        const float lu1 = rig.f().lu_short;
        GW_CHECK_MSG(lu1 > -7.5f && lu1 < -5.0f, "lu_short %f for a -6 dBFS stereo sine", lu1);
        auto b = [](long i) { return sine(i, 997.0, 0.25); };
        rig.run(10.0, b, b);
        GW_CHECK_MSG(std::fabs((lu1 - rig.f().lu_short) - 6.02f) < 0.4f, "lu step %f -> %f", lu1, rig.f().lu_short);
    }
    // XY auto gain: opens on quiet material, closes after a loud spike
    {
        Rig rig;
        auto q = [](long i) { return sine(i, 300.0, 0.05); };
        auto q2 = [](long i) { return sine(i, 300.0, 0.05 * 0.5) + sine(i, 500.0, 0.02); };
        rig.run(3.0, q, q2);
        GW_CHECK_MSG(rig.f().xy_gain > 3.5f, "xy_gain on quiet material %f", rig.f().xy_gain);
        auto loud = [](long i) { return sine(i, 300.0, 0.9); };
        auto loud2 = [](long i) { return sine(i, 300.0, -0.7); };
        rig.run(8.0, loud, loud2);
        GW_CHECK_MSG(rig.f().xy_gain < 0.7f, "xy_gain on loud material %f", rig.f().xy_gain);
    }
    // phrase lift: flat -> 0.5, a rise -> up, a fade -> down
    {
        Rig rig;
        auto steady = [](long i) { return sine(i, 440.0, 0.2) + sine(i, 1230.0, 0.1); };
        rig.run(20.0, steady, steady);
        GW_CHECK_MSG(std::fabs(rig.f().phrase_lift - 0.5f) < 0.08f, "flat lift %f", rig.f().phrase_lift);
        auto quiet = [](long i) { return sine(i, 440.0, 0.02) + sine(i, 1230.0, 0.01); };
        rig.run(8.0, quiet, quiet);
        float top = 0.0f;
        for (int k = 0; k < 60 * 4; ++k) { rig.frame(steady, steady); top = std::max(top, rig.f().phrase_lift); }
        GW_CHECK_MSG(top > 0.7f, "lift peaked at %f after a loud entry", top);
        rig.run(30.0, steady, steady);
        GW_CHECK_MSG(std::fabs(rig.f().phrase_lift - 0.5f) < 0.1f, "lift after settling %f", rig.f().phrase_lift);
        float low = 1.0f;
        for (int k = 0; k < 60 * 4; ++k) { rig.frame(quiet, quiet); low = std::min(low, rig.f().phrase_lift); }
        GW_CHECK_MSG(low < 0.3f, "lift bottomed at %f in a fade", low);
    }
}

GW_TEST(stable_lock_dwells_switches_on_margin_and_smooths) {
    grwave::StableLock k;
    const float dt = 1.0f / 60.0f;
    GW_CHECK(k.update(3, 0.9f, 0.9f, dt, 0.5f) == 3);
    // a near-equal challenger never wins; a clear one wins only after the dwell
    for (int i = 0; i < 20; ++i) GW_CHECK(k.update(5, 1.0f, 0.9f, dt, 0.5f) == 3);
    for (int i = 0; i < 10; ++i) GW_CHECK(k.update(5, 2.0f, 0.9f, dt, 0.5f) == 3);   // still inside 0.6 s
    int guard = 0;
    while (k.update(5, 2.0f, 0.9f, dt, 0.5f) == 3 && guard++ < 60) {}
    GW_CHECK(guard > 0 && k.target == 5);
    // below the threshold the lock is released once the dwell has expired
    for (int i = 0; i < 60; ++i) k.update(5, 0.1f, 0.1f, dt, 0.5f);
    GW_CHECK(k.target == -1);
    // smoothing: first sample is taken as is, then it follows with tau ~65 ms regardless of frame rate
    grwave::StableLock a, b;
    a.smooth(0.0f, 0.0f, 0.016f);
    b.smooth(0.0f, 0.0f, 0.016f);
    for (int i = 0; i < 60; ++i) a.smooth(1.0f, 0.0f, 1.0f / 60.0f);
    for (int i = 0; i < 240; ++i) b.smooth(1.0f, 0.0f, 1.0f / 240.0f);
    GW_CHECK(std::fabs(a.sx - b.sx) < 0.001f && a.sx > 0.99f);
}

GW_TEST(features2c_lu_short_is_cleared_on_reset_and_ignores_a_stale_window) {
    Rig rig;
    auto loud = [](long i) { return sine(i, 997.0, 0.5); };
    rig.run(5.0, loud, loud);
    GW_CHECK_MSG(rig.f().lu_short > -8.0f, "setup lu %f", rig.f().lu_short);
    grwave_reset(rig.ctx);
    GW_CHECK_MSG(rig.f().lu_short == -70.0f, "lu_short %f right after reset", rig.f().lu_short);
    // the new track is very quiet (-57 dBFS), but the host's first windows still hold the old loud audio
    const long sw = static_cast<long>((rig.t + 0.05) * kSr);
    auto mix = [&](long i) { return i < sw ? sine(i, 997.0, 0.5) : sine(i, 997.0, 0.0014); };
    rig.run(3.5, mix, mix);
    GW_CHECK_MSG(rig.f().lu_short < -54.0f && rig.f().lu_short > -61.0f, "lu_short %f for a -57 dBFS signal after a reset", rig.f().lu_short);
    // same after a seek
    rig.run(1.0, loud, loud);
    rig.frame(loud, loud, 1, 100.0);
    GW_CHECK(rig.f().jumped && rig.f().lu_short == -70.0f);
}

GW_TEST(activation_warm_up_blocks_possessed_and_caps_the_drive) {
    using namespace grwave;
    ActivationParams p;
    p.energy_abs_mix = 1.0f;
    p.hi_abs_mix = 1.0f;
    Activation act;
    act.reset();
    float bands[kBandCount];
    float levels[4] = {0.9f, 0.9f, 0.95f, 0.95f};
    const float dt = 1.0f / 60.0f;
    float t = 0.0f, first_p = -1.0f;
    for (int i = 0; i < 60 * 60; ++i, t += dt) {
        const bool hit = std::fmod(t, 0.5f) < 0.12f;
        for (int b = 0; b < kBandCount; ++b) bands[b] = b < 8 ? (hit ? 0.9f : 0.05f) : (b >= 30 ? 0.5f : 0.45f);
        act.step(bands, levels, dt, true, false, p);
        if (act.out().state == kPossessed && first_p < 0.0f) first_p = t;
    }
    GW_CHECK_MSG(first_p >= 9.9f, "POSSESSED at %f s, inside the warm-up", first_p);
    GW_CHECK_MSG(first_p > 0.0f && first_p < 30.0f, "POSSESSED never came after the warm-up (%f)", first_p);
    // silence does not count as signal: the gate waits for audible material
    Activation quiet;
    quiet.reset();
    float lv0[4] = {0, 0, 0, 0};
    for (int i = 0; i < 60 * 20; ++i) quiet.step(bands, lv0, dt, true, false, p);
    float tt = 0.0f;
    int early_p = 0;
    for (int i = 0; i < 60 * 9; ++i, tt += dt) {
        const bool hit = std::fmod(tt, 0.5f) < 0.12f;
        for (int b = 0; b < kBandCount; ++b) bands[b] = b < 8 ? (hit ? 0.9f : 0.05f) : (b >= 30 ? 0.5f : 0.45f);
        quiet.step(bands, levels, dt, true, false, p);
        if (quiet.out().state == kPossessed) ++early_p;
    }
    GW_CHECK_MSG(early_p == 0, "POSSESSED inside 9 s of signal after a silent lead-in");
}

GW_TEST(activation_drop_after_a_breakdown_can_possess_a_brickwalled_master) {
    using namespace grwave;
    ActivationParams p;
    Activation act;
    act.reset();
    float bands[kBandCount];
    float levels[4] = {0.85f, 0.85f, 0.95f, 0.95f};   // loudness never moves: a brickwalled master
    const float dt = 1.0f / 60.0f;
    float t = 0.0f, first_p = -1.0f;
    const float t_break = 20.0f, t_back = 26.0f;
    for (int i = 0; i < 60 * 40; ++i, t += dt) {
        const bool breakdown = t >= t_break && t < t_back;
        const bool hit = std::fmod(t, 0.5f) < 0.12f;
        for (int b = 0; b < kBandCount; ++b) {
            if (b < 8) bands[b] = breakdown ? 0.08f : (hit ? 0.9f : 0.55f);
            else bands[b] = b >= 30 ? 0.5f : 0.45f;
        }
        act.step(bands, levels, dt, true, false, p);
        if (act.out().state == kPossessed && first_p < 0.0f) first_p = t;
    }
    GW_CHECK_MSG(first_p >= t_back - 0.1f && first_p < t_back + 4.0f, "first POSSESSED at %f s (the drop is at %f s)", first_p, t_back);
}
