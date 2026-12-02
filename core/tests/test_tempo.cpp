// Phase 2c P-B: the tempo tracker on synthetic click trains (through the whole core, window by window).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "context.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kN = 2048;
constexpr double kSr = 48000.0;

float hash_noise(long i) {
    unsigned s = static_cast<unsigned>(i) * 2654435761u + 12345u;
    s ^= s >> 15;
    s *= 2246822519u;
    s ^= s >> 13;
    return static_cast<float>(s & 0xFFFFu) / 32768.0f - 1.0f;
}

// A beat train: kind 0 = kick (55 Hz thump + a 3 ms click), kind 1 = noise-burst click (5 ms).
// accent_every > 0: every Nth beat is full level, the others `soft`.
struct Train {
    double bpm = 128.0;
    double first_s = 0.3;
    int kind = 0;
    int accent_every = 0;
    float soft = 0.55f;
    double period() const { return 60.0 / bpm; }
    double beat_time(int k) const { return first_s + k * period(); }

    float at(long i) const {
        const double t = static_cast<double>(i) / kSr;
        if (t < first_s) return 0.0f;
        const int k = static_cast<int>(std::floor((t - first_s) / period()));
        const double tt = t - beat_time(k);
        const float a = accent_every > 0 && (k % accent_every) != 0 ? soft : 1.0f;
        if (kind == 0) {
            if (tt > 0.3) return 0.0f;
            float v = 0.8f * std::sin(static_cast<float>(2.0 * kPi * 55.0 * tt)) * std::exp(static_cast<float>(-tt / 0.06));
            if (tt < 0.003) v += 0.3f * hash_noise(i);
            return a * v;
        }
        return tt < 0.005 ? a * 0.8f * hash_noise(i) : 0.0f;
    }
};

struct Run {
    grwave_ctx* ctx = nullptr;
    double t = 0.0;
    float dt = 1.0f / 60.0f;
    Run() { ctx = grwave_create(48000, kN); }
    ~Run() { grwave_destroy(ctx); }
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
};

struct Result {
    double lock_s = -1.0;            // first time bpm > 0
    double bpm_end = 0.0;
    double max_bpm_err = 0.0;        // after lock + 2 s
    double off_med = 0.0, off_dev = 0.0;   // beat_phase wrap vs true beat, after lock + 2 bars
    int downbeats = 0;
    double down_int_err = 0.0;       // worst downbeat interval error (fraction of 4 periods)
    int bar_end = 0;
    int bib_slot = -1;               // true beat index mod 4 of the downbeats (-2 = inconsistent)
    int flips = 0;
};

Result run_train(const Train& tr, double seconds) {
    Run run;
    Result res;
    auto g = [&](long i) { return tr.at(i); };
    double prev_phase = 0.0, last_down = -1.0;
    std::vector<double> offs;
    const double want = tr.bpm;
    int prev_bpm_locked = 0;
    while (run.t < seconds) {
        run.frame(g, g);
        const grwave::Features& f = run.f();
        if (f.bpm > 0.0f && res.lock_s < 0.0) res.lock_s = run.t;
        if (res.lock_s > 0.0 && f.bpm <= 0.0f && prev_bpm_locked) ++res.flips;
        prev_bpm_locked = f.bpm > 0.0f;
        if (res.lock_s > 0.0 && run.t > res.lock_s + 2.0) {
            const double e = std::fabs(f.bpm - want);
            if (e > res.max_bpm_err) res.max_bpm_err = e;
        }
        const double two_bars = 8.0 * tr.period();
        if (f.bpm > 0.0f && prev_phase > 0.7 && f.beat_phase < 0.3 && res.lock_s > 0.0 && run.t > res.lock_s + two_bars) {
            const double k = std::round((run.t - tr.first_s) / tr.period());
            offs.push_back(run.t - tr.beat_time(static_cast<int>(k)));
        }
        prev_phase = f.beat_phase;
        if (f.downbeat) {
            ++res.downbeats;
            if (last_down > 0.0 && run.t > res.lock_s + two_bars) {
                const double err = std::fabs((run.t - last_down) - 4.0 * tr.period()) / (4.0 * tr.period());
                if (err > res.down_int_err) res.down_int_err = err;
                if (err > 0.03) std::printf("    odd downbeat at %.3f s (previous %.3f), bar %d\n", run.t, last_down, f.bar);
            }
            last_down = run.t;
            if (tr.accent_every > 0 && run.t > res.lock_s + 3.0 * 4.0 * tr.period()) {
                const int k = static_cast<int>(std::round((run.t - tr.first_s) / tr.period()));
                const int slot = ((k % 4) + 4) % 4;
                if (res.bib_slot == -1) res.bib_slot = slot;
                else if (res.bib_slot != slot) res.bib_slot = -2;
            }
        }
        res.bpm_end = f.bpm;
        res.bar_end = f.bar;
    }
    if (!offs.empty()) {
        std::sort(offs.begin(), offs.end());
        res.off_med = offs[offs.size() / 2];
        for (double o : offs) res.off_dev = std::max(res.off_dev, std::fabs(o - res.off_med));
    }
    return res;
}

}  // namespace

GW_TEST(tempo_click_trains_128_and_88_lock_and_phase) {
    std::printf("    tempo table: bpm kind  lock_s  bpm_end  max_err  phase_off_ms(med/dev)  bars/60s\n");
    for (double bpm : {128.0, 88.0}) {
        for (int kind : {0, 1}) {
            Train tr;
            tr.bpm = bpm;
            tr.kind = kind;
            const Result r = run_train(tr, 60.0);
            std::printf("    tempo table: %5.0f %s  %6.2f  %7.2f  %6.2f  %6.1f / %5.1f   %d\n", bpm, kind ? "click" : "kick ", r.lock_s,
                        r.bpm_end, r.max_bpm_err, r.off_med * 1000.0, r.off_dev * 1000.0, r.bar_end);
            // lock within two bars of the 3 s the estimator needs to see, then stay locked
            const double bar_s = 4.0 * tr.period();
            GW_CHECK_MSG(r.lock_s > 0.0 && r.lock_s < 3.0 + 2.0 * bar_s, "bpm %.0f kind %d lock at %.2f s", bpm, kind, r.lock_s);
            GW_CHECK_MSG(r.max_bpm_err <= 1.0, "bpm %.0f kind %d worst error %.2f", bpm, kind, r.max_bpm_err);
            GW_CHECK_MSG(r.flips == 0, "bpm %.0f kind %d lost the lock %d times", bpm, kind, r.flips);
            // the beat clock sits on the beats: constant offset (detection latency), little jitter
            GW_CHECK_MSG(std::fabs(r.off_med) < 0.06, "bpm %.0f kind %d phase offset %.1f ms", bpm, kind, r.off_med * 1000.0);
            GW_CHECK_MSG(r.off_dev < 0.04, "bpm %.0f kind %d phase jitter %.1f ms", bpm, kind, r.off_dev * 1000.0);
            // bar counter: one bar per 4 beats, no drift over 60 s
            const double expect = (60.0 - r.lock_s) / bar_s + 1.0;
            GW_CHECK_MSG(std::fabs(r.bar_end - expect) <= 1.01, "bpm %.0f kind %d bar %d expected %.1f", bpm, kind, r.bar_end, expect);
            GW_CHECK_MSG(r.down_int_err < 0.03, "bpm %.0f kind %d downbeat interval error %.3f", bpm, kind, r.down_int_err);
        }
    }
}

GW_TEST(tempo_downbeat_follows_the_accented_beat) {
    Train tr;
    tr.bpm = 120.0;
    tr.accent_every = 4;
    tr.first_s = 0.5 + 0.5;   // accent on beat 0, 4, 8 ...
    const Result r = run_train(tr, 40.0);
    GW_CHECK_MSG(r.bib_slot >= 0, "downbeats landed on inconsistent beats (slot %d)", r.bib_slot);
    GW_CHECK_MSG(r.bib_slot == 0, "downbeat slot %d, the accented beat is slot 0", r.bib_slot);
}

GW_TEST(tempo_silence_noise_and_pause_do_not_lock_or_drift) {
    // steady noise: no tempo, bpm stays 0 and confidence stays under the gate
    {
        Run run;
        float cmax = 0.0f;
        bool locked = false;
        for (int k = 0; k < 60 * 12; ++k) {
            auto g = [&](long i) { return 0.3f * hash_noise(i * 7 + 3); };
            auto g2 = [&](long i) { return 0.3f * hash_noise(i * 5 + 1); };
            run.frame(g, g2);
            cmax = std::max(cmax, run.f().bpm_conf);
            if (run.f().bpm > 0.0f) locked = true;
        }
        GW_CHECK_MSG(!locked, "steady noise locked at %.1f BPM", run.f().bpm);
        GW_CHECK_MSG(cmax < 0.5f, "noise conf %.2f", cmax);
    }
    // pause holds the grid: bpm, bar and phase stay where they were, nothing advances
    {
        Run run;
        Train tr;
        auto g = [&](long i) { return tr.at(i); };
        while (run.t < 14.0) run.frame(g, g);
        GW_CHECK(run.f().bpm > 0.0f);
        const float bpm0 = run.f().bpm, ph0 = run.f().beat_phase;
        const int bar0 = run.f().bar;
        const double tp = run.t;   // the playhead stands still while paused
        for (int k = 0; k < 60 * 3; ++k) {
            run.frame(g, g, 2, tp - (run.t + run.dt));
            GW_CHECK(!run.f().downbeat);
        }
        GW_CHECK(run.f().bpm == bpm0 && run.f().beat_phase == ph0 && run.f().bar == bar0);
        // resume in the same position: the lock is kept (no re-lock delay)
        run.frame(g, g, 1, tp - (run.t + run.dt));
        GW_CHECK(!run.f().jumped && run.f().bpm > 0.0f);
    }
    // silence after a lock: the gate lets go within ~6 s
    {
        Run run;
        Train tr;
        auto g = [&](long i) { return tr.at(i); };
        while (run.t < 12.0) run.frame(g, g);
        GW_CHECK(run.f().bpm > 0.0f);
        const double t0 = run.t;
        auto z = [](long) { return 0.0f; };
        double released = -1.0;
        while (run.t < t0 + 12.0) {
            run.frame(z, z);
            if (run.f().bpm <= 0.0f && released < 0.0) released = run.t - t0;
        }
        GW_CHECK_MSG(released > 0.0 && released < 8.5, "released after %.2f s", released);
        GW_CHECK(run.f().bar == 0 && run.f().bpm_conf < 0.5f);
    }
}

GW_TEST(tempo_coasts_through_a_breakdown_and_stays_in_phase) {
    // 128 BPM kicks, then 6 s of a pad (no hits, sound goes on), then the same grid again.
    Train tr;
    tr.bpm = 128.0;
    auto g = [&](long i) {
        const double t = static_cast<double>(i) / kSr;
        const float pad = 0.3f * std::sin(static_cast<float>(2.0 * kPi * 220.0 * t));
        return t >= 14.0 && t < 20.0 ? pad : tr.at(i) + 0.05f * pad;
    };
    Run run;
    int lost = 0;
    bool was_locked = false;
    int bar_before = 0;
    std::vector<double> offs;
    double prev_phase = 0.0;
    while (run.t < 32.0) {
        run.frame(g, g);
        const grwave::Features& f = run.f();
        if (run.t > 13.9 && run.t < 14.0) bar_before = f.bar;
        if (run.t > 12.0 && was_locked && f.bpm <= 0.0f) ++lost;
        if (f.bpm > 0.0f) was_locked = true;
        if (run.t > 24.0 && f.bpm > 0.0f && prev_phase > 0.7 && f.beat_phase < 0.3) {
            const double k = std::round((run.t - tr.first_s) / tr.period());
            offs.push_back(run.t - tr.beat_time(static_cast<int>(k)));
        }
        prev_phase = f.beat_phase;
    }
    GW_CHECK_MSG(lost == 0, "lock dropped %d frames during the breakdown", lost);
    GW_CHECK(run.f().bpm > 127.0f && run.f().bpm < 129.0f);
    // the bar counter kept counting through the breakdown: 18 s at 128 BPM = 9.6 bars on top of the earlier ones
    GW_CHECK_MSG(run.f().bar - bar_before >= 9, "bar %d -> %d", bar_before, run.f().bar);
    GW_CHECK(!offs.empty());
    if (!offs.empty()) {
        std::sort(offs.begin(), offs.end());
        const double med = offs[offs.size() / 2];
        GW_CHECK_MSG(std::fabs(med) < 0.04, "beat clock %.1f ms off the beats after the breakdown", med * 1000.0);
    }
    // a breakdown longer than 8 bars (15 s) does let go
    Run run2;
    auto g2 = [&](long i) {
        const double t = static_cast<double>(i) / kSr;
        const float pad = 0.3f * std::sin(static_cast<float>(2.0 * kPi * 220.0 * t));
        return t >= 14.0 ? pad : tr.at(i) + 0.05f * pad;
    };
    while (run2.t < 40.0) run2.frame(g2, g2);
    GW_CHECK_MSG(run2.f().bpm == 0.0f, "still locked after 26 s without a beat");
}
