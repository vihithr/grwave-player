// Phase 2c final wave, workstream L: seek clears every follower, the fast kick path, and the song lifecycle
// (the whole-track overview sets the scale of the activation arc).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "context.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kN = 2048;
constexpr double kSr = 48000.0;
constexpr float kDt = 1.0f / 60.0f;

struct Rig {
    grwave_ctx* ctx = nullptr;
    double t = 0.0;          // wall clock of the audio
    float duration = 600.0f;
    Rig() { ctx = grwave_create(48000, kN); }
    ~Rig() { grwave_destroy(ctx); }
    // One frame: the window ends at `t`; `g(i)` is the mono sample at absolute index i; `pos` is the playhead.
    template <typename G>
    void frame(G g, double pos, int state = 1) {
        t += kDt;
        const long endi = static_cast<long>(t * kSr);
        float* l = grwave_input_buffer(ctx, 0);
        float* r = grwave_input_buffer(ctx, 1);
        for (int i = 0; i < kN; ++i) {
            const float v = g(endi - kN + 1 + i);
            l[i] = v;
            r[i] = v;
        }
        grwave_set_track_info(ctx, "t", static_cast<float>(pos), duration);
        grwave_frame(ctx, kDt, state);
    }
};

float sine(long i, double hz, double amp) {
    return static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kSr));
}

// 55 Hz kick with a downward sweep starting at sample `at`.
float kick(long i, long at, float amp = 0.8f) {
    if (i < at) return 0.0f;
    const double tt = static_cast<double>(i - at) / kSr;
    if (tt > 0.4) return 0.0f;
    return amp * static_cast<float>(std::sin(2.0 * kPi * (55.0 + 60.0 * std::exp(-tt / 0.02)) * tt) * std::exp(-tt / 0.07));
}

}  // namespace

GW_TEST(seek_into_silence_clears_bands_peaks_levels_and_traces) {
    Rig rig;
    for (int i = 0; i < 180; ++i) rig.frame([](long k) { return sine(k, 1000.0, 0.7) + sine(k, 80.0, 0.2); }, 40.0 + i * kDt);
    GW_CHECK(max_band(rig.ctx) > 0.2f);
    const float* pk = grwave_band_peaks(rig.ctx);
    float pmax = 0.0f;
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) pmax = std::max(pmax, pk[i]);
    GW_CHECK(pmax > 0.2f);
    // seek 100 s forward into silence: the host's window is silent from the first frame on
    rig.frame([](long) { return 0.0f; }, 150.0);
    const float* lv = grwave_levels(rig.ctx);
    pmax = 0.0f;
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) pmax = std::max(pmax, pk[i]);
    GW_CHECK_MSG(max_band(rig.ctx) == 0.0f, "bands %f", max_band(rig.ctx));
    GW_CHECK_MSG(pmax == 0.0f, "peak holds %f", pmax);
    GW_CHECK_MSG(lv[0] == 0.0f && lv[1] == 0.0f && lv[2] == 0.0f && lv[3] == 0.0f, "levels %f %f %f %f", lv[0], lv[1], lv[2], lv[3]);
    GW_CHECK(rig.ctx->feat.jumped);
    GW_CHECK(rig.ctx->feat.env_l == 0.0f && rig.ctx->feat.env_peak_l == 0.0f);
}

GW_TEST(seek_feeds_silence_while_the_hosts_window_still_holds_the_old_passage) {
    Rig rig;
    auto loud = [](long k) { return sine(k, 1000.0, 0.7) + sine(k, 80.0, 0.2); };
    for (int i = 0; i < 120; ++i) rig.frame(loud, 40.0 + i * kDt);
    // the host's analyser still returns the old loud passage for a few frames after the seek
    for (int i = 0; i < 4; ++i) rig.frame(loud, 150.0 + i * kDt);
    GW_CHECK_MSG(max_band(rig.ctx) == 0.0f, "stale window leaked into the bands: %f", max_band(rig.ctx));
    // ... and the stream resumes normally afterwards
    for (int i = 0; i < 30; ++i) rig.frame(loud, 150.0 + (4 + i) * kDt);
    GW_CHECK(max_band(rig.ctx) > 0.2f);
}

GW_TEST(playing_on_without_a_seek_never_clears_the_bands) {
    Rig rig;
    auto loud = [](long k) { return sine(k, 1000.0, 0.7); };
    float lo = 1.0f;
    for (int i = 0; i < 240; ++i) {
        rig.frame(loud, 10.0 + i * kDt);
        if (i > 30) lo = std::min(lo, max_band(rig.ctx));
    }
    GW_CHECK(lo > 0.2f);
}

GW_TEST(kick_now_fires_in_the_frame_a_kick_enters_the_window) {
    // 10 onset phases over one frame: the first frame whose window holds the kick reports it (>= 0.5) and low_hit follows.
    for (int ph = 0; ph < 10; ++ph) {
        Rig rig;
        const double start = 1.0 + ph * 0.0016;
        const long at = static_cast<long>(start * kSr);
        auto g = [&](long k) {
            unsigned s = static_cast<unsigned>(k) * 2654435761u;
            const float bed = (static_cast<float>((s >> 8) & 0xFFFF) / 65536.0f - 0.5f) * 0.04f;
            return bed + kick(k, at);
        };
        double first = -1.0;
        float low_hit_at_first = 0.0f;
        for (int f = 0; f < 90; ++f) {
            rig.frame(g, 5.0 + f * kDt);
            if (first < 0.0 && rig.t >= start && rig.ctx->feat.kick_now >= 0.5f) {
                first = rig.t - start;
                low_hit_at_first = rig.ctx->feat.low_hit;
            }
        }
        GW_CHECK_MSG(first >= 0.0 && first <= kDt + 0.0005, "phase %d: first kick_now >= 0.5 after %.1f ms", ph, first * 1000.0);
        GW_CHECK_MSG(low_hit_at_first >= 0.5f, "phase %d: low_hit %.2f in that frame", ph, low_hit_at_first);
    }
}

GW_TEST(kick_now_stays_quiet_on_a_sustained_bass_note_and_on_silence) {
    Rig rig;
    float worst = 0.0f;
    for (int f = 0; f < 300; ++f) {
        rig.frame([](long k) { return sine(k, 55.0, 0.5) + sine(k, 82.0, 0.2); }, 5.0 + f * kDt);
        if (f > 30) worst = std::max(worst, rig.ctx->feat.kick_now);
    }
    GW_CHECK_MSG(worst < 0.2f, "sustained bass: kick_now up to %.2f", worst);
    Rig quiet;
    for (int f = 0; f < 120; ++f) {
        quiet.frame([](long) { return 0.0f; }, 5.0 + f * kDt);
        GW_CHECK(quiet.ctx->feat.kick_now == 0.0f);
    }
}

namespace {

// A 90 s synthetic song: intro (quiet), verse, chorus (loud, kicks), breakdown, final chorus (loudest), outro fade.
double song_amp(double t) {
    if (t < 20.0) return 0.05;                       // intro
    if (t < 40.0) return 0.20;                       // verse
    if (t < 55.0) return 0.45;                       // chorus
    if (t < 65.0) return 0.08;                       // breakdown
    if (t < 80.0) return 0.90;                       // final chorus: the loudest section
    return 0.90 * std::max(0.0, 1.0 - (t - 80.0) / 6.0) + 0.02;   // outro
}

float song_sample(long k) {
    const double t = static_cast<double>(k) / kSr;
    const double a = song_amp(t);
    unsigned s = static_cast<unsigned>(k) * 2654435761u + 12345u;
    const float n = (static_cast<float>((s >> 8) & 0xFFFF) / 65536.0f - 0.5f) * 2.0f;
    double v = a * (0.35 * std::sin(2.0 * kPi * 110.0 * t) + 0.25 * std::sin(2.0 * kPi * 440.0 * t) + 0.25 * n);
    if (t > 20.0 && t < 80.0) {   // kick on every beat of 120 BPM in the louder parts
        const double ph = std::fmod(t, 0.5);
        v += a * 0.7 * std::sin(2.0 * kPi * 60.0 * ph) * std::exp(-ph / 0.08);
    }
    return static_cast<float>(v);
}

void song_overview(grwave_ctx* ctx, int points, double dur) {
    float* ov = grwave_overview_buffer(ctx);
    for (int b = 0; b < points; ++b) {
        const double t0 = dur * b / points, t1 = dur * (b + 1) / points;
        double pk = 0.0;
        for (double t = t0; t < t1; t += 0.02) pk = std::max(pk, song_amp(t));
        ov[2 * b] = ov[2 * b + 1] = static_cast<float>(std::min(1.0, pk * 0.95));
    }
    grwave_set_overview(ctx, points);
}

struct ArcStats {
    int dormant_or_awake_intro = 0, frames_intro = 0;
    int poss_before_final = 0, poss_total = 0, frames = 0;
    int manifest_chorus = 0, frames_chorus = 0;
    int poss_final = 0;
    int calm_breakdown = 0, frames_breakdown = 0;
};

ArcStats run_song(bool with_overview) {
    Rig rig;
    rig.duration = 90.0f;
    if (with_overview) song_overview(rig.ctx, 512, 90.0);
    ArcStats s;
    const int total = static_cast<int>(90.0 / kDt);
    for (int f = 0; f < total; ++f) {
        const double pos = f * kDt;
        rig.frame(song_sample, pos);
        const int st = rig.ctx->activation.out().state;
        ++s.frames;
        if (st == 3) ++s.poss_total;
        if (pos < 20.0 && pos > 6.0) { ++s.frames_intro; if (st <= 1) ++s.dormant_or_awake_intro; }
        if (pos > 45.0 && pos < 55.0) { ++s.frames_chorus; if (st >= 2) ++s.manifest_chorus; }
        if (pos > 58.0 && pos < 65.0) { ++s.frames_breakdown; if (st <= 1) ++s.calm_breakdown; }
        if (pos < 65.0 && st == 3) ++s.poss_before_final;
        if (pos >= 65.0 && pos < 84.0 && st == 3) ++s.poss_final;
    }
    return s;
}

}  // namespace

GW_TEST(lifecycle_with_an_overview_runs_the_whole_arc_on_the_track_own_scale) {
    const ArcStats s = run_song(true);
    std::printf("    arc: intro calm %d/%d, chorus manifest+ %d/%d, breakdown calm %d/%d, possessed before final %d, in final %d, total %.1f%%\n",
                s.dormant_or_awake_intro, s.frames_intro, s.manifest_chorus, s.frames_chorus, s.calm_breakdown, s.frames_breakdown,
                s.poss_before_final, s.poss_final, 100.0 * s.poss_total / s.frames);
    GW_CHECK(s.dormant_or_awake_intro > s.frames_intro * 9 / 10);   // quietest passage: DORMANT / AWAKE
    GW_CHECK(s.calm_breakdown > s.frames_breakdown * 7 / 10);       // the breakdown lets the costume go
    GW_CHECK(s.manifest_chorus > s.frames_chorus * 6 / 10);         // chorus: MANIFEST
    GW_CHECK(s.poss_before_final == 0);                             // the burst belongs to the loudest section
    GW_CHECK(s.poss_final > 0);                                     // ... and it happens there
    GW_CHECK(s.poss_total * 4 < s.frames);                          // POSSESSED stays an event (< 25 %)
}

GW_TEST(lifecycle_without_an_overview_is_unchanged_and_reports_no_profile) {
    const ArcStats s = run_song(false);
    GW_CHECK(s.poss_total * 4 < s.frames);
    Rig rig;
    rig.duration = 90.0f;
    for (int f = 0; f < 600; ++f) rig.frame(song_sample, 30.0 + f * kDt);
    GW_CHECK(rig.ctx->activation.out().profile_conf == 0.0f);
}

GW_TEST(lifecycle_ignores_an_overview_of_another_track_length) {
    Rig rig;
    rig.duration = 90.0f;
    song_overview(rig.ctx, 512, 90.0);
    for (int f = 0; f < 300; ++f) rig.frame(song_sample, 50.0 + f * kDt);
    GW_CHECK(rig.ctx->activation.out().profile_conf > 0.9f);
    rig.duration = 200.0f;   // the next track is loaded, its overview has not arrived yet
    for (int f = 0; f < 5; ++f) rig.frame(song_sample, 1.0 + f * kDt);
    GW_CHECK(rig.ctx->activation.out().profile_conf == 0.0f);
}

GW_TEST(lifecycle_ignores_flat_dynamics) {
    Rig rig;
    rig.duration = 90.0f;
    float* ov = grwave_overview_buffer(rig.ctx);
    for (int b = 0; b < 512; ++b) ov[2 * b] = ov[2 * b + 1] = 0.9f - 0.02f * static_cast<float>(b % 3);   // about 0.4 dB of spread
    grwave_set_overview(rig.ctx, 512);
    for (int f = 0; f < 300; ++f) rig.frame(song_sample, 50.0 + f * kDt);
    GW_CHECK(rig.ctx->activation.out().profile_conf == 0.0f);
}

GW_TEST(lifecycle_profile_never_reads_ahead_of_the_playhead) {
    // A quiet track with a very loud final bucket: the profile at the start must not know about it.
    Rig rig;
    rig.duration = 90.0f;
    float* ov = grwave_overview_buffer(rig.ctx);
    for (int b = 0; b < 512; ++b) ov[2 * b] = ov[2 * b + 1] = b > 500 ? 0.9f : (b > 250 ? 0.1f : 0.03f);
    grwave_set_overview(rig.ctx, 512);
    for (int f = 0; f < 60; ++f) rig.frame(song_sample, 0.5 + f * kDt);
    const float early = rig.ctx->activation.out().profile;
    GW_CHECK_MSG(early < 0.2f, "profile at 0.5 s = %.2f", early);
}
