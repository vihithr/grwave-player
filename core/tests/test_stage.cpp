// Phase 2b S-A: features on synthetic signals, Show Director timing, scene registry, stage capacity.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "context.h"
#include "layouts/face.h"
#include "layouts/stage.h"
#include "show/director.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kN = 2048;
constexpr double kSr = 48000.0;

// Fills both channels with f(i) (left) and g(i) (right) for the frame starting at sample s0.
template <typename FL, typename FR>
void fill(grwave_ctx* ctx, FL fl, FR fr) {
    float* l = grwave_input_buffer(ctx, 0);
    float* r = grwave_input_buffer(ctx, 1);
    for (int i = 0; i < kN; ++i) {
        l[i] = fl(i);
        r[i] = fr(i);
    }
}

const grwave::Features& feat(grwave_ctx* ctx) { return ctx->feat; }

float sine(double hz, int i, double amp, double phase = 0.0) {
    return static_cast<float>(amp * std::sin(phase + 2.0 * kPi * hz * i / kSr));
}

}  // namespace

GW_TEST(features_on_synthetic_signals) {
    using grwave::Features;
    // ---- silence
    grwave_ctx* ctx = grwave_create(48000, kN);
    for (int i = 0; i < 60; ++i) {
        fill_silence(ctx, kN);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    {
        const Features& f = feat(ctx);
        GW_CHECK(f.band == grwave_bands(ctx));
        GW_CHECK(f.low < 0.01f && f.mid < 0.01f && f.high < 0.01f && f.flux < 0.01f && f.onset < 0.01f);
        GW_CHECK(f.width < 0.01f && std::fabs(f.pan) < 0.01f && f.corr > 0.99f);
        GW_CHECK_MSG(f.quiet_s > 0.9f, "quiet_s %f", f.quiet_s);
    }
    // ---- low sine, mono: low dominates, dark, mono, centred, no punch
    for (int k = 0; k < 90; ++k) {
        fill(ctx, [&](int i) { return sine(60.0, i + k * 800, 0.7); }, [&](int i) { return sine(60.0, i + k * 800, 0.7); });
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    {
        const Features& f = feat(ctx);
        GW_CHECK_MSG(f.low > 0.4f && f.low > 2.0f * f.mid && f.low > 2.0f * f.high, "low %f mid %f high %f", f.low, f.mid, f.high);
        GW_CHECK_MSG(f.centroid < 0.3f, "centroid %f", f.centroid);
        GW_CHECK_MSG(f.corr > 0.98f && f.width < 0.02f && std::fabs(f.pan) < 0.02f, "corr %f width %f pan %f", f.corr, f.width, f.pan);
        GW_CHECK_MSG(f.crest < 0.1f, "crest of a sine %f", f.crest);
        GW_CHECK(f.quiet_s == 0.0f);
    }
    // ---- bright sine on the left only: high dominates, panned hard left
    for (int k = 0; k < 90; ++k) {
        fill(ctx, [&](int i) { return sine(9000.0, i + k * 800, 0.7); }, [](int) { return 0.0f; });
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    {
        const Features& f = feat(ctx);
        GW_CHECK_MSG(f.high > 10.0f * f.low && f.high > 0.05f, "high %f low %f", f.high, f.low);
        GW_CHECK_MSG(f.centroid > 0.7f, "centroid %f", f.centroid);
        GW_CHECK_MSG(f.pan < -0.95f, "pan %f", f.pan);
        GW_CHECK_MSG(f.width > 0.95f, "width %f", f.width);   // side == mid for a one-sided signal
    }
    // ---- polarity flipped on the right: correlation -1
    for (int k = 0; k < 60; ++k) {
        fill(ctx, [&](int i) { return sine(440.0, i + k * 800, 0.5); }, [&](int i) { return -sine(440.0, i + k * 800, 0.5); });
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    GW_CHECK_MSG(feat(ctx).corr < -0.95f, "corr %f", feat(ctx).corr);
    // ---- sparse clicks: very punchy
    for (int k = 0; k < 60; ++k) {
        auto click = [](int i) { return (i % 512) == 0 ? 0.9f : 0.0f; };
        fill(ctx, click, click);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    GW_CHECK_MSG(feat(ctx).crest > 0.8f, "crest of clicks %f", feat(ctx).crest);
    grwave_destroy(ctx);
}

GW_TEST(features_onset_beats_and_flux) {
    // Kick-like 55 Hz bursts every 0.5 s over silence: one beat per burst, frame-rate independent.
    for (int fps : {60, 144}) {
        grwave_ctx* ctx = grwave_create(48000, kN);
        const float dt = 1.0f / static_cast<float>(fps);
        int beats = 0, beats_steady = 0;
        float flux_max = 0.0f;
        const int frames = fps * 8;
        for (int k = 0; k < frames; ++k) {
            const float t = static_cast<float>(k) * dt;
            const bool on = std::fmod(t, 0.5f) < 0.1f;
            fill(ctx, [&](int i) { return on ? sine(55.0, i, 0.8) : 0.0f; }, [&](int i) { return on ? sine(55.0, i, 0.8) : 0.0f; });
            grwave_frame(ctx, dt, 1);
            if (t > 1.0f && feat(ctx).beat) ++beats;
            if (t > 1.0f) flux_max = feat(ctx).flux > flux_max ? feat(ctx).flux : flux_max;
        }
        GW_CHECK_MSG(beats >= 12 && beats <= 15, "fps %d: %d beats for 14 bursts", fps, beats);
        GW_CHECK_MSG(flux_max > 0.4f, "fps %d: flux peak %f", fps, flux_max);
        // steady noise: after settling no beats and flux stays low
        float flux_sum = 0.0f;
        int flux_n = 0;
        for (int k = 0; k < fps * 6; ++k) {
            fill_noise(ctx, kN, 77u + static_cast<unsigned>(k), 0.5f);
            grwave_frame(ctx, dt, 1);
            if (k > fps * 2) {
                if (feat(ctx).beat) ++beats_steady;
                flux_sum += feat(ctx).flux;
                ++flux_n;
            }
        }
        GW_CHECK_MSG(beats_steady == 0, "fps %d: %d beats on steady noise", fps, beats_steady);
        GW_CHECK_MSG(flux_sum / flux_n < 0.2f, "fps %d: steady flux %f", fps, flux_sum / flux_n);
        // NaN input never leaks into features
        fill(ctx, [](int) { return std::nanf(""); }, [](int) { return 0.0f; });
        grwave_frame(ctx, dt, 1);
        const grwave::Features& f = feat(ctx);
        GW_CHECK(std::isfinite(f.crest) && std::isfinite(f.corr) && std::isfinite(f.width) && std::isfinite(f.pan) &&
                 std::isfinite(f.flux) && std::isfinite(f.centroid));
        grwave_destroy(ctx);
    }
}

namespace {

struct DirRig {
    grwave::ShowDirector d;
    grwave::Features f{};
    grwave::ActivationOut a{};
    grwave::StageOut st{};
    grwave::ShowParams p{};
    float t = 0.0f;
    bool step(float dt = 1.0f / 60.0f, int state = 1) {
        t += dt;
        const bool cut = d.step(dt, state, f, a, st, 6, false, p);
        f.beat = false;
        return cut;
    }
    void run_until(float t_end) {
        while (t < t_end) step();
    }
};

}  // namespace

GW_TEST(director_boot_cut_timing_and_signal_lost) {
    using namespace grwave;
    DirRig r;
    // idle until the first play, then a ~2.4 s boot, then live
    r.step(0.5f, 0);
    GW_CHECK(r.d.out().phase == kPhaseIdle);
    r.t = 0.0f;
    r.step();
    GW_CHECK(r.d.out().phase == kPhaseBoot && !r.d.out().relock);
    r.run_until(2.3f);
    GW_CHECK(r.d.out().phase == kPhaseBoot);
    r.run_until(2.5f);
    GW_CHECK(r.d.out().phase == kPhaseLive);
    GW_CHECK(r.d.out().cut_t < 1.0f);   // the scene enters after the boot

    // Show mode on: strong beats every second never cut before 24 s of scene time
    r.d.set_show(true);
    const float t0 = r.t;
    int cuts = 0;
    float cut_at = -1.0f;
    while (r.t < t0 + 40.0f) {
        const float rel = r.t - t0;
        const bool beat_frame = std::fmod(rel, 1.0f) < 1.0f / 60.0f;
        r.f.beat = beat_frame;
        r.a.onset = beat_frame && rel > 25.5f ? 3.0f : 0.5f;   // a phrase boundary only after 25.5 s
        const float e = r.d.out().scene_elapsed_s;
        if (r.step()) {
            ++cuts;
            if (cut_at < 0.0f) cut_at = e + 1.0f / 60.0f;
        }
    }
    GW_CHECK_MSG(cuts >= 1, "cuts %d", cuts);
    GW_CHECK_MSG(cut_at >= 24.0f && cut_at <= 26.6f, "first cut at %f (boundary at 26 s)", cut_at);
    GW_CHECK(r.d.out().scene == 1 && r.d.out().prev == 0);
    GW_CHECK(r.d.out().boundary_cuts >= 1);

    // No boundary at all: the cut comes on time at min + grace
    {
        DirRig q;
        q.d.set_show(true);
        q.step();
        q.run_until(3.0f);
        const float s0 = q.t;
        float c = -1.0f;
        while (q.t < s0 + 40.0f && c < 0.0f) {
            const float e = q.d.out().scene_elapsed_s;
            if (q.step()) c = e + 1.0f / 60.0f;   // scene time at the cut
        }
        GW_CHECK_MSG(c >= q.p.min_scene_s + q.p.grace_s - 0.05f && c <= q.p.min_scene_s + q.p.grace_s + 0.1f, "on-time cut at %f", c);
    }
    // A boundary during an archetype switch waits; quiet counts as a boundary
    {
        DirRig q;
        q.d.set_show(true);
        q.step();
        q.run_until(3.0f);
        const float s0 = q.t;
        q.st.mode = 1;
        q.st.turn_elapsed_s = 1.0f;   // contest just switched: busy
        q.f.quiet_s = 1.0f;
        while (q.t < s0 + 25.0f) GW_CHECK(!q.step());
        q.st.turn_elapsed_s = 10.0f;
        GW_CHECK(q.step());
    }
    // Paused frames do not advance the scene clock; manual pick cuts at once and restarts the turn
    {
        DirRig q;
        q.d.set_show(true);
        q.step();
        q.run_until(3.0f);
        const float e = q.d.out().scene_elapsed_s;
        for (int i = 0; i < 600; ++i) q.step(1.0f / 60.0f, 2);
        GW_CHECK(std::fabs(q.d.out().scene_elapsed_s - e) < 1e-4f);
        GW_CHECK(q.d.set_scene(4, 6));
        GW_CHECK(q.d.out().scene == 4 && q.d.out().scene_elapsed_s == 0.0f && q.d.out().cut_t == 0.0f);
        GW_CHECK(!q.d.set_scene(4, 6));
        GW_CHECK(q.d.set_scene(99, 6) && q.d.out().scene == 0);   // out of range -> 0
    }
    // Manual mode never cuts by itself
    {
        DirRig q;
        q.step();
        q.f.quiet_s = 5.0f;
        int c = 0;
        for (int i = 0; i < 60 * 70; ++i) c += q.step() ? 1 : 0;
        GW_CHECK(c == 0);
    }
    // SIGNAL LOST at the natural end; the next track re-locks briefly instead of a full boot
    {
        DirRig q;
        q.step();
        q.run_until(5.0f);
        GW_CHECK(q.d.is_natural_end(199.5f, 200.0f));
        GW_CHECK(!q.d.is_natural_end(120.0f, 200.0f));
        q.d.reset_track(true);
        GW_CHECK(q.d.out().phase == kPhaseLost);
        q.step(1.0f / 60.0f, 0);
        GW_CHECK(q.d.out().phase == kPhaseLost);
        for (int i = 0; i < 30; ++i) q.step(1.0f / 60.0f, 1);   // next track starts right away
        GW_CHECK(q.d.out().phase == kPhaseLost);                 // still shown for lost_min_s
        for (int i = 0; i < 60; ++i) q.step(1.0f / 60.0f, 1);
        GW_CHECK(q.d.out().phase == kPhaseBoot && q.d.out().relock);
        for (int i = 0; i < 60; ++i) q.step(1.0f / 60.0f, 1);
        GW_CHECK(q.d.out().phase == kPhaseLive);
        // a reset long after pausing is not a natural end
        for (int i = 0; i < 60; ++i) q.step(1.0f / 60.0f, 2);
        GW_CHECK(!q.d.is_natural_end(199.5f, 200.0f));
    }
    // Lost with nothing next returns to idle; framing follows the activation reveal
    {
        DirRig q;
        q.step();
        q.d.reset_track(true);
        for (int i = 0; i < 60 * 4; ++i) q.step(1.0f / 60.0f, 0);
        GW_CHECK(q.d.out().phase == kPhaseIdle);
        q.a.reveal_awake = 1.0f;
        q.a.reveal_manifest = 1.0f;
        q.a.surge = 1.0f;
        q.step(1.0f / 60.0f, 0);
        GW_CHECK(q.d.out().open > 0.99f && q.d.out().bleed > 0.99f);
        q.d.step(0.0f, 0, q.f, q.a, q.st, 6, true, q.p);   // reduced motion: never full bleed
        GW_CHECK(q.d.out().bleed == 0.0f);
    }
}

GW_TEST(scene_registry_and_abi) {
    using namespace grwave;
    // Phase 2c grows the registry past the six Phase 2b scenes (S-07 ...); codes follow the index.
    const int n = scene_count();
    GW_CHECK(n >= 6);
    GW_CHECK(grwave_scene_count(nullptr) == n);
    for (int i = 0; i < n; ++i) {
        const Scene& s = scene_at(i);
        GW_CHECK(s.code && s.name && s.readout && s.build && s.reset);
        char code[8];
        std::snprintf(code, sizeof(code), "S-%02d", i + 1);
        GW_CHECK_MSG(std::strcmp(s.code, code) == 0, "scene %d code %s", i, s.code);
        GW_CHECK(grwave_scene_name(nullptr, i) == s.name);
        GW_CHECK(grwave_scene_code(nullptr, i) == s.code);
        if (i < 6) GW_CHECK_MSG(!scene_is_pending(i), "scene %s still a placeholder", s.code);
    }
    GW_CHECK(grwave_scene_name(nullptr, -1) == nullptr && grwave_scene_name(nullptr, n) == nullptr);
    GW_CHECK(&scene_at(99) == &scene_at(0));

    grwave_ctx* ctx = grwave_create(48000, kN);
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    grwave_set_scene(ctx, 3);
    GW_CHECK(grwave_show_state(ctx)[0] == 3.0f && grwave_show_state(ctx)[2] == 0.0f);
    grwave_set_param(ctx, 9, 1.0f);
    GW_CHECK(grwave_show_state(ctx)[3] == 1.0f);
    // scene memory is 16-byte aligned and zeroed on reset
    GW_CHECK((reinterpret_cast<std::uintptr_t>(ctx->scene_mem()) & 15u) == 0);
    grwave_reset(ctx);
    GW_CHECK(grwave_show_state(ctx)[0] == 3.0f);   // reset keeps the scene pick
    grwave_destroy(ctx);
}

GW_TEST(every_scene_fits_capacity_in_possessed_wipe_at_2560x1440_and_390x844) {
    struct Vp { float w, h, dpr; };
    const Vp vps[] = {{2560.0f, 1440.0f, 1.0f}, {390.0f, 844.0f, 3.0f}};
    for (const Vp& vp : vps) {
        for (int sc = 0; sc < grwave::scene_count(); ++sc) {
            grwave_ctx* ctx = grwave_create(44100, kN);
            grwave_set_viewport(ctx, vp.w, vp.h, vp.dpr);
            grwave_set_param(ctx, 7, 1.0f);
            grwave_set_param(ctx, 8, 3.0f);
            grwave_set_track_info(ctx, "Capacity", 10.0f, 200.0f);
            grwave_set_scene(ctx, sc);
            int max_len = 0, possessed = 0;
            long long allocs_before = 0;
            for (int i = 0; i < 60 * 24; ++i) {
                if (i == 60 * 8) allocs_before = allocation_count();
                float* l = grwave_input_buffer(ctx, 0);
                float* r = grwave_input_buffer(ctx, 1);
                const bool kick = std::fmod(static_cast<float>(i) / 60.0f, 0.5f) < 0.12f;
                // quiet lead-in, then the full signal: POSSESSED waits for the activation warm-up (10 s of signal)
                const float amp = i < 60 * 11 ? 0.25f : 1.0f;
                unsigned s = 1234u + static_cast<unsigned>(i);
                for (int n = 0; n < kN; ++n) {
                    s = s * 1664525u + 1013904223u;
                    const float noise = (static_cast<float>(s >> 8) / 16777216.0f - 0.5f) * (kick ? 0.5f : 0.9f) * amp;
                    const float low = kick ? 0.9f * amp * std::sin(2.0f * 3.14159265f * 55.0f * static_cast<float>(n) / 44100.0f) : 0.0f;
                    l[n] = noise + low;
                    r[n] = 0.8f * noise + low;
                }
                grwave_frame(ctx, 1.0f / 60.0f, 1);
                if (grwave_activation(ctx)[0] == 3.0f) ++possessed;
                const int len = grwave_drawlist_length(ctx);
                max_len = len > max_len ? len : max_len;
                GW_CHECK_MSG(ctx->drawlist.overflow_count() == 0, "scene %d overflow at frame %d", sc, i);
            }
            GW_CHECK_MSG(allocation_count() == allocs_before, "scene %d allocated %lld", sc, allocation_count() - allocs_before);
            GW_CHECK_MSG(possessed > 30, "scene %d possessed frames %d", sc, possessed);
            GW_CHECK_MSG(max_len < grwave::kDrawListCapacity * 3 / 4, "scene %d %.0fx%.0f max %d of %d floats", sc, vp.w, vp.h,
                         max_len, grwave::kDrawListCapacity);
            grwave_destroy(ctx);
        }
    }
}

GW_TEST(activation_relative_terms_orchestral_and_brickwalled) {
    using namespace grwave;
    const ActivationParams p;   // shipped defaults
    // A dull, dynamic recording: 20 s quiet / 20 s loud sections, little top end.
    {
        Activation a;
        a.reset();
        float bands[kBandCount], levels[4] = {};
        float loud_manifest = 0.0f, quiet_manifest = 0.0f, loud_t = 0.0f;
        for (int i = 0; i < 60 * 160; ++i) {
            const float t = static_cast<float>(i) / 60.0f;
            const bool loud = std::fmod(t, 40.0f) >= 20.0f;
            const float e = loud ? 0.68f : 0.48f;
            levels[0] = levels[1] = e;
            for (int b = 0; b < kBandCount; ++b) bands[b] = b < 30 ? e * 0.8f : (loud ? 0.11f : 0.06f);
            a.step(bands, levels, 1.0f / 60.0f, true, false, p);
            if (t < 40.0f) continue;
            if (loud) {
                loud_t += 1.0f / 60.0f;
                if (a.out().state >= kManifest) loud_manifest += 1.0f / 60.0f;
            } else if (a.out().state >= kManifest) {
                quiet_manifest += 1.0f / 60.0f;
            }
        }
        GW_CHECK_MSG(loud_manifest > 0.3f * loud_t, "loud sections in MANIFEST %.1f of %.1f s", loud_manifest, loud_t);
        GW_CHECK_MSG(quiet_manifest < 0.3f * loud_t, "quiet sections in MANIFEST %.1f s", quiet_manifest);
    }
    // A brickwalled bright master: constant loudness and brightness never parks in MANIFEST.
    {
        Activation a;
        a.reset();
        float bands[kBandCount], levels[4] = {0.78f, 0.78f, 0.9f, 0.9f};
        for (float& b : bands) b = 0.55f;
        int high = 0, n = 0;
        for (int i = 0; i < 60 * 120; ++i) {
            a.step(bands, levels, 1.0f / 60.0f, true, false, p);
            if (i > 60 * 20) {
                ++n;
                if (a.out().state >= kManifest) ++high;
            }
        }
        GW_CHECK_MSG(high < n / 2, "flat master in MANIFEST+ %d of %d frames", high, n);
    }
}

// S-A2: the body never sits under the header / footer strips, HUD type is >= 2 device px at 1280 x 720,
// and SIGNAL LOST names the track that ended even after the host sent the next track's info.
GW_TEST(stage_safe_area_hud_type_and_signal_lost_track) {
    using namespace grwave;
    struct Vp { float w, h, dpr; };
    const Vp vps[] = {{1280.0f, 720.0f, 1.0f}, {1196.0f, 673.0f, 1.0f}, {1920.0f, 1080.0f, 1.0f}, {390.0f, 844.0f, 3.0f},
                      {1280.0f, 720.0f, 1.5f}};
    for (const Vp& vp : vps) {
        const stage::Geo g = stage::fit(Rect{0.0f, 0.0f, vp.w, vp.h}, vp.dpr);
        GW_CHECK(g.valid);
        if (vp.w >= 1196.0f) GW_CHECK_MSG(g.px * g.dpr >= 2.0f - 1e-4f, "%.0fx%.0f font px %f", vp.w, vp.h, g.px * g.dpr);
        const float dev = g.px * g.dpr;
        GW_CHECK_MSG(std::fabs(dev - std::floor(dev + 0.5f)) < 1e-4f, "font px not on the device grid %f", dev);
        // Phase 2c: the body is the face's stage window in every state: under the tab, above the
        // spectrum strip, between the wings, on whole device pixels.
        const Rect b = stage::body(g);
        // (portrait: the L/R bar sits between the window and the strip, the window spans the width)
        const stage::FaceRects& L = g.lay;
        GW_CHECK(L.portrait == (vp.w == 390.0f));
        GW_CHECK_MSG(b.y >= g.sy(L.tab.bottom()) - 1e-3f && b.bottom() <= g.sy(L.portrait ? L.wing_l.y : L.strip.y) + 1e-3f &&
                         b.x >= g.sx(L.portrait ? L.tab.x : L.wing_l.right()) - 1e-3f &&
                         b.right() <= g.sx(L.portrait ? L.tab.right() : L.wing_r.x) + 1e-3f,
                     "%.0fx%.0f body %f,%f %fx%f", vp.w, vp.h, b.x, b.y, b.w, b.h);
        // the whole face stays inside the viewport
        GW_CHECK(g.st.x >= -1e-3f && g.st.y >= -1e-3f && g.st.right() <= vp.w + 1e-3f && g.st.bottom() <= vp.h + 1e-3f);
        if (L.portrait) GW_CHECK_MSG(7.0f * g.px >= 8.0f, "portrait type %f css px", 7.0f * g.px);
        const float bx = b.x * g.dpr, by = b.y * g.dpr;
        GW_CHECK(std::fabs(bx - std::floor(bx + 0.5f)) < 1e-3f && std::fabs(by - std::floor(by + 0.5f)) < 1e-3f);
        // a face text line fits the tab
        GW_CHECK_MSG(7.0f * g.px <= L.tab.h * g.u + 1e-3f, "%.0fx%.0f text %f tab %f", vp.w, vp.h, 7.0f * g.px, L.tab.h * g.u);
    }

    grwave_ctx* ctx = grwave_create(48000, kN);
    static char sink_buf[8192];
    TextBuf sink{sink_buf, 8191, 0};
    ctx->text_sink = &sink;
    auto has = [&](const char* s) {
        sink_buf[sink.len] = '\0';
        return std::strstr(sink_buf, s) != nullptr;
    };
    auto strings_have = [&](const char* s) {
        const char* d = grwave_strings_data(ctx);
        const int n = grwave_strings_length(ctx), m = static_cast<int>(std::strlen(s));
        for (int i = 0; i + m <= n; ++i)
            if (std::memcmp(d + i, s, m) == 0) return true;
        return false;
    };
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    for (int i = 0; i < 300; ++i) {
        grwave_set_track_info(ctx, "Ended Track", 199.0f + static_cast<float>(i) / 300.0f, 200.0f);
        fill(ctx, [&](int n) { return sine(220.0, n, 0.4); }, [&](int n) { return sine(220.0, n, 0.4); });
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    grwave_reset(ctx);                                     // natural end
    grwave_set_track_info(ctx, "Next Track", 0.0f, 0.0f);  // the host loads the next one at once
    grwave_reset(ctx);                                     // playIndex resets again
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 0);
    GW_CHECK(grwave_show_state(ctx)[5] == static_cast<float>(kPhaseLost));
    GW_CHECK_MSG(has("SIGNAL LOST"), "sink %d: %.300s", sink.len, sink_buf);
    GW_CHECK(has("03:20 / 03:20"));
    GW_CHECK(strings_have("Ended Track") && !strings_have("Next Track"));
    // the next track plays: after the re-lock the HUD carries its own title and time
    grwave_set_track_info(ctx, "Next Track", 0.5f, 90.0f);
    for (int i = 0; i < 60 * 4; ++i) grwave_frame(ctx, 1.0f / 60.0f, 1);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 1);
    GW_CHECK(grwave_show_state(ctx)[5] == static_cast<float>(kPhaseLive));
    GW_CHECK(strings_have("Next Track") && !strings_have("Ended Track"));
    GW_CHECK(has("/ 01:30"));
    ctx->text_sink = nullptr;
    grwave_destroy(ctx);
}
