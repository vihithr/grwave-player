// Ballistics, release, frame-rate independence and reset (design §8).
#include <cmath>

#include "context.h"
#include "dynamics/ballistics.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kSr = 48000;

// Plays a sine for on_s, then silence (state) until end_s, at the given frame rate.
void simulate(grwave_ctx* ctx, double fps, double on_s, double end_s, int silent_state) {
    const int on_frames = static_cast<int>(std::lround(on_s * fps));
    const int total = static_cast<int>(std::lround(end_s * fps));
    const float dt = static_cast<float>(1.0 / fps);
    for (int i = 0; i < total; ++i) {
        if (i < on_frames) {
            fill_sine(ctx, 2048, 1000.0, kSr, 1.0);
            grwave_frame(ctx, dt, 1);
        } else {
            fill_silence(ctx, 2048);
            grwave_frame(ctx, dt, silent_state);
        }
    }
}

bool close(float a, float b) {
    const float m = std::fabs(a) > std::fabs(b) ? std::fabs(a) : std::fabs(b);
    return std::fabs(a - b) <= 0.02f * m + 1e-3f;
}

}  // namespace

GW_TEST(band_releases_below_005_within_1s_after_sine_stops) {
    const int silent_states[] = {1, 2, 0};  // silence while playing, paused, stopped-without-reset
    for (int st : silent_states) {
        grwave_ctx* ctx = grwave_create(kSr, 2048);
        simulate(ctx, 60.0, 0.5, 0.5, st);
        GW_CHECK(max_band(ctx) > 0.8f);
        const float dt = 1.0f / 60.0f;
        float t = 0.0f;
        while (max_band(ctx) >= 0.05f && t < 2.0f) {
            fill_silence(ctx, 2048);
            grwave_frame(ctx, dt, st);
            t += dt;
        }
        GW_CHECK_MSG(t <= 1.0f, "state=%d fell below 0.05 after %.3f s", st, t);
        grwave_destroy(ctx);
    }
}

GW_TEST(paused_meters_come_to_rest) {
    grwave_ctx* ctx = grwave_create(kSr, 2048);
    simulate(ctx, 60.0, 0.5, 0.5, 2);
    // Host keeps the last window in the buffer while paused; core must ignore it.
    fill_sine(ctx, 2048, 1000.0, kSr, 1.0);
    for (int i = 0; i < 60 * 3; ++i) grwave_frame(ctx, 1.0f / 60.0f, 2);
    GW_CHECK(max_band(ctx) < 1e-3f);
    const float* lv = grwave_levels(ctx);
    GW_CHECK(lv[0] < 1e-3f && lv[1] < 1e-3f && lv[2] < 1e-3f && lv[3] < 1e-3f);
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) GW_CHECK(grwave_band_peaks(ctx)[i] < 1e-3f);
    grwave_destroy(ctx);
}

GW_TEST(frame_rate_independent_60_vs_144) {
    const double ends[] = {0.3, 0.75, 1.2, 1.6};
    for (double end : ends) {
        grwave_ctx* a = grwave_create(kSr, 2048);
        grwave_ctx* b = grwave_create(kSr, 2048);
        simulate(a, 60.0, 0.25, end, 1);
        simulate(b, 144.0, 0.25, end, 1);
        for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) {
            GW_CHECK_MSG(close(grwave_bands(a)[i], grwave_bands(b)[i]), "end=%.2f band %d: %.4f vs %.4f", end, i,
                         grwave_bands(a)[i], grwave_bands(b)[i]);
            GW_CHECK_MSG(close(grwave_band_peaks(a)[i], grwave_band_peaks(b)[i]), "end=%.2f peak %d: %.4f vs %.4f",
                         end, i, grwave_band_peaks(a)[i], grwave_band_peaks(b)[i]);
        }
        for (int i = 0; i < 4; ++i)
            GW_CHECK_MSG(close(grwave_levels(a)[i], grwave_levels(b)[i]), "end=%.2f level %d: %.4f vs %.4f", end, i,
                         grwave_levels(a)[i], grwave_levels(b)[i]);
        grwave_destroy(a);
        grwave_destroy(b);
    }
}

GW_TEST(peak_holds_then_falls_with_gravity) {
    grwave::GravityPeak p;
    p.step(1.0f, 0.01f, 0.45f, 2.2f);
    GW_CHECK(p.value == 1.0f);
    p.step(0.0f, 0.44f, 0.45f, 2.2f);
    GW_CHECK(p.value == 1.0f);           // still holding
    p.step(0.0f, 0.11f, 0.45f, 2.2f);    // 0.01 s hold left, 0.1 s of fall
    const float expect = 1.0f - 0.5f * 2.2f * 0.1f * 0.1f;
    GW_CHECK(std::fabs(p.value - expect) < 1e-5f);
    // Same fall split into many small steps lands in the same place.
    grwave::GravityPeak q;
    q.step(1.0f, 0.01f, 0.45f, 2.2f);
    for (int i = 0; i < 55; ++i) q.step(0.0f, 0.01f, 0.45f, 2.2f);
    GW_CHECK(std::fabs(q.value - expect) < 1e-4f);
}

GW_TEST(reset_clears_peaks_and_state) {
    grwave_ctx* ctx = grwave_create(kSr, 2048);
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    simulate(ctx, 60.0, 0.5, 0.5, 1);
    GW_CHECK(grwave_band_peaks(ctx)[argmax_band(ctx)] > 0.8f);
    GW_CHECK(grwave_levels(ctx)[2] > 0.5f);
    grwave_reset(ctx);
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) {
        GW_CHECK(grwave_bands(ctx)[i] == 0.0f);
        GW_CHECK(grwave_band_peaks(ctx)[i] == 0.0f);
    }
    for (int i = 0; i < 4; ++i) GW_CHECK(grwave_levels(ctx)[i] == 0.0f);
    GW_CHECK(ctx->scope.traces().valid == 0);
    for (int g = 0; g < grwave::kGhostSlots; ++g) GW_CHECK(!ctx->afterimage.ghosts()[g].live);
    // A stopped frame right after reset stays at rest.
    grwave_frame(ctx, 1.0f / 60.0f, 0);
    GW_CHECK(max_band(ctx) == 0.0f);
    grwave_destroy(ctx);
}

GW_TEST(frame_does_not_allocate) {
    grwave_ctx* ctx = grwave_create(kSr, 2048);
    grwave_set_viewport(ctx, 1920.0f, 1080.0f, 2.0f);
    grwave_set_track_info(ctx, "Allocation Watch", 12.0f, 60.0f);
    fill_noise(ctx, 2048, 7u, 0.8f);
    grwave_frame(ctx, 1.0f / 60.0f, 1);  // warm-up
    const long long before = allocation_count();
    for (int i = 0; i < 120; ++i) {
        fill_noise(ctx, 2048, 7u + i, 0.8f);
        grwave_frame(ctx, 1.0f / 60.0f, i % 3 == 0 ? 2 : 1);
        if (i == 60) grwave_reset(ctx);
    }
    GW_CHECK(allocation_count() == before);
    grwave_destroy(ctx);
}
