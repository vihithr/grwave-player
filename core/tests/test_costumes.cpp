// Phase 2 tests: activation state machine, Contest Director, archetype data, shared forms, render helpers.
#include <cmath>
#include <cstring>

#include "context.h"
#include "costumes/archetype.h"
#include "costumes/contest.h"
#include "costumes/forms.h"
#include "dynamics/activation.h"
#include "render/drawlist.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "test.h"
#include "test_util.h"

using namespace grwave;
using namespace grwave_test;

namespace {

// Energy-only parameters: drive == energy, so A converges to the level we feed.
ActivationParams energy_only() {
    ActivationParams p;
    p.w_energy = 1.0f;
    p.w_hi = p.w_onset = p.w_width = 0.0f;
    p.energy_lo = 0.0f;
    p.energy_span = 1.0f;
    p.energy_abs_mix = 1.0f;   // energy_n == energy
    return p;
}

// Default weights and thresholds with absolute loudness / brightness maps only: the POSSESSED
// mechanics tests feed a steady loud signal, which the relative terms would (by design) read as average.
ActivationParams absolute_maps() {
    ActivationParams p;
    p.energy_abs_mix = 1.0f;
    p.hi_abs_mix = 1.0f;
    return p;
}

struct Rig {
    Activation act;
    ActivationParams p;
    float bands[kBandCount] = {};
    float levels[4] = {};
    float t = 0.0f;
    bool playing = true;
    bool reduced = false;
    int transitions = 0;
    int last_state = 0;

    void level(float e) { levels[0] = levels[1] = e; }
    void run(float seconds, float dt = 1.0f / 60.0f) {
        const int n = static_cast<int>(seconds / dt + 0.5f);
        for (int i = 0; i < n; ++i) {
            act.step(bands, levels, dt, playing, reduced, p);
            t += dt;
            if (act.out().state != last_state) {
                ++transitions;
                last_state = act.out().state;
            }
        }
    }
    int state() const { return act.out().state; }
};

// Kick drum: low bands jump every `period` seconds for 0.12 s; everything else is steady loud.
void kick_bands(float* bands, float t, float period) {
    const bool hit = std::fmod(t, period) < 0.12f;
    for (int i = 0; i < kBandCount; ++i) bands[i] = i < 8 ? (hit ? 0.9f : 0.05f) : (i >= 30 ? 0.5f : 0.45f);
}

}  // namespace

GW_TEST(activation_hysteresis_and_dwell) {
    Rig r;
    r.p = energy_only();
    r.act.reset();
    r.level(0.16f);
    r.run(10.0f);
    GW_CHECK(r.state() == kDormant);       // between leave 0.12 and enter 0.20: stays DORMANT
    r.level(0.55f);
    r.run(8.0f);
    GW_CHECK(r.state() == kManifest);
    r.level(0.42f);
    r.run(10.0f);
    GW_CHECK(r.state() == kManifest);      // between 0.36 and 0.48: holds MANIFEST
    r.level(0.30f);
    r.run(8.0f);
    GW_CHECK(r.state() == kAwake);
    r.level(0.16f);
    r.run(10.0f);
    GW_CHECK(r.state() == kAwake);         // between 0.12 and 0.20: holds AWAKE
    r.level(0.04f);
    r.run(10.0f);
    GW_CHECK(r.state() == kDormant);

    // minimum dwell: jumping straight to loud never skips a state or changes faster than 1.2 s
    Rig q;
    q.p = energy_only();
    q.act.reset();
    q.level(0.9f);
    float entered[4] = {-1, -1, -1, -1};
    for (int i = 0; i < 60 * 8; ++i) {
        q.run(1.0f / 60.0f);
        const int s = q.state();
        if (entered[s] < 0.0f) entered[s] = q.t;
    }
    GW_CHECK(entered[kAwake] > 0.0f && entered[kManifest] > 0.0f);
    GW_CHECK_MSG(entered[kManifest] - entered[kAwake] >= 1.2f - 0.02f, "dwell %f", entered[kManifest] - entered[kAwake]);
}

GW_TEST(activation_steady_noise_has_no_transitions_after_settling) {
    Rig r;
    r.act.reset();
    for (int i = 0; i < kBandCount; ++i) r.bands[i] = 0.5f;
    r.level(0.6f);
    r.run(10.0f);
    const int settled = r.state();
    r.transitions = 0;
    r.run(60.0f);
    GW_CHECK(r.transitions == 0);
    GW_CHECK(r.state() == settled);
}

GW_TEST(activation_possessed_is_event_only_with_cooldown_and_bounded_share) {
    Rig r;
    r.p = absolute_maps();
    r.act.reset();
    r.level(0.9f);
    float start[16];
    int bursts = 0;
    float possessed_time = 0.0f;
    float burst_start = 0.0f;
    bool in = false;
    const float dt = 1.0f / 60.0f;
    const float total = 120.0f;
    for (int i = 0; i < static_cast<int>(total / dt); ++i) {
        kick_bands(r.bands, r.t, 0.5f);
        r.run(dt, dt);
        const bool p = r.state() == kPossessed;
        if (p) possessed_time += dt;
        if (p && !in) {
            if (bursts < 16) start[bursts] = r.t;
            ++bursts;
            burst_start = r.t;
        }
        if (!p && in) GW_CHECK_MSG(r.t - burst_start <= 4.0f, "burst length %f", r.t - burst_start);
        in = p;
    }
    GW_CHECK_MSG(bursts >= 3, "bursts %d", bursts);
    const ActivationParams ap;   // start-to-start gap = the burst itself (rise + hold + fall) + the cooldown (6 s)
    const float min_gap = ap.burst_rise_s + ap.burst_hold_s + ap.burst_fall_s + ap.cooldown_s - 0.1f;
    for (int i = 1; i < bursts && i < 16; ++i) GW_CHECK_MSG(start[i] - start[i - 1] >= min_gap, "gap %f (min %f)", start[i] - start[i - 1], min_gap);
    GW_CHECK_MSG(possessed_time / total < 0.25f, "share %f", possessed_time / total);
}

GW_TEST(activation_reduced_motion_never_possessed_and_never_flashes) {
    Rig r;
    r.p = absolute_maps();
    r.reduced = true;
    r.act.reset();
    r.level(0.9f);
    int max_state = 0;
    float max_flash = 0.0f, max_surge = 0.0f;
    for (int i = 0; i < 60 * 40; ++i) {
        kick_bands(r.bands, r.t, 0.5f);
        r.run(1.0f / 60.0f);
        max_state = r.state() > max_state ? r.state() : max_state;
        max_flash = r.act.out().flash > max_flash ? r.act.out().flash : max_flash;
        max_surge = r.act.out().surge > max_surge ? r.act.out().surge : max_surge;
    }
    GW_CHECK(max_state == kManifest);
    GW_CHECK(max_flash == 0.0f && max_surge == 0.0f);
}

GW_TEST(activation_flashes_at_most_three_per_second) {
    Rig r;
    r.p = absolute_maps();
    r.act.reset();
    r.level(0.9f);
    int rises = 0;
    bool was = false;
    float last = -10.0f, min_gap = 10.0f;
    for (int i = 0; i < 60 * 90; ++i) {
        kick_bands(r.bands, r.t, 0.35f);
        r.run(1.0f / 60.0f);
        const bool on = r.act.out().flash > 0.0f;
        if (on && !was) {
            ++rises;
            if (r.t - last < min_gap) min_gap = r.t - last;
            last = r.t;
        }
        was = on;
    }
    GW_CHECK(rises >= 1);
    GW_CHECK(rises == 1 || min_gap >= 0.34f);
}

GW_TEST(activation_pause_releases_to_dormant_within_5s_without_flash) {
    Rig r;
    r.p = energy_only();
    r.act.reset();
    r.level(0.85f);
    r.run(8.0f);
    GW_CHECK(r.state() >= kManifest);
    r.playing = false;
    r.level(0.0f);
    float reach = -1.0f;
    int prev = r.state();
    for (int i = 0; i < 60 * 8; ++i) {
        r.run(1.0f / 60.0f);
        GW_CHECK(r.act.out().flash == 0.0f);
        GW_CHECK(r.state() <= prev);   // only steps down
        prev = r.state();
        if (r.state() == kDormant && reach < 0.0f) reach = static_cast<float>(i) / 60.0f;
    }
    GW_CHECK_MSG(reach >= 0.0f && reach <= 5.0f, "released after %f s", reach);
}

GW_TEST(activation_reset_snaps_to_dormant_and_clears_cooldown) {
    Rig r;
    r.p = absolute_maps();
    r.act.reset();
    r.level(0.9f);
    bool possessed = false;
    for (int i = 0; i < 60 * 40 && !possessed; ++i) {
        kick_bands(r.bands, r.t, 0.5f);
        r.run(1.0f / 60.0f);
        possessed = r.state() == kPossessed;
    }
    GW_CHECK(possessed);
    r.act.reset();
    const ActivationOut& o = r.act.out();
    GW_CHECK(o.state == kDormant && o.reveal_awake == 0.0f && o.reveal_manifest == 0.0f && o.surge == 0.0f);
    GW_CHECK(o.cooldown == 0.0f && o.follow == 0.0f && o.flash == 0.0f);

    // through the C ABI: grwave_reset and a stopped frame both snap in the same call
    grwave_ctx* ctx = grwave_create(44100, 2048);
    grwave_set_viewport(ctx, 640.0f, 360.0f, 1.0f);
    for (int i = 0; i < 60 * 10; ++i) {
        fill_noise(ctx, 2048, 7u + i, 0.9f);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    GW_CHECK(grwave_activation(ctx)[0] >= 1.0f);
    grwave_reset(ctx);
    GW_CHECK(grwave_activation(ctx)[0] == 0.0f && grwave_activation(ctx)[1] == 0.0f && grwave_activation(ctx)[2] == 0.0f);
    for (int i = 0; i < 60 * 10; ++i) {
        fill_noise(ctx, 2048, 9u + i, 0.9f);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    GW_CHECK(grwave_activation(ctx)[0] >= 1.0f);
    grwave_frame(ctx, 1.0f / 60.0f, 0);   // stop
    GW_CHECK(grwave_activation(ctx)[0] == 0.0f);
    grwave_destroy(ctx);
}

GW_TEST(activation_is_frame_rate_independent_and_nan_safe) {
    // Same continuous signal sampled at 60 and 144 Hz: first-entry times agree within ~1 frame.
    float t_awake[2], t_manifest[2];
    const float rates[2] = {60.0f, 144.0f};
    for (int k = 0; k < 2; ++k) {
        Rig r;
        r.p = energy_only();
        r.act.reset();
        t_awake[k] = t_manifest[k] = -1.0f;
        const float dt = 1.0f / rates[k];
        for (int i = 0; i < static_cast<int>(30.0f / dt); ++i) {
            const float t = static_cast<float>(i) * dt;
            r.level(clampf(t * 0.04f, 0.0f, 0.9f));
            r.act.step(r.bands, r.levels, dt, true, false, r.p);
            r.t += dt;
            if (r.state() >= kAwake && t_awake[k] < 0.0f) t_awake[k] = r.t;
            if (r.state() >= kManifest && t_manifest[k] < 0.0f) t_manifest[k] = r.t;
        }
    }
    GW_CHECK(t_awake[0] > 0.0f && t_manifest[0] > 0.0f);
    GW_CHECK_MSG(std::fabs(t_awake[0] - t_awake[1]) <= 1.5f / 60.0f, "awake %f vs %f", t_awake[0], t_awake[1]);
    GW_CHECK_MSG(std::fabs(t_manifest[0] - t_manifest[1]) <= 1.5f / 60.0f, "manifest %f vs %f", t_manifest[0], t_manifest[1]);

    // NaN / missing analysis = silence
    Activation a;
    a.reset();
    ActivationParams p;
    float bad_b[kBandCount];
    for (float& v : bad_b) v = std::nanf("");
    float bad_l[4] = {std::nanf(""), INFINITY, std::nanf(""), 0};
    for (int i = 0; i < 600; ++i) a.step(bad_b, bad_l, 1.0f / 60.0f, true, false, p);
    GW_CHECK(a.out().state == kDormant);
    GW_CHECK(std::isfinite(a.out().drive) && std::isfinite(a.out().onset) && std::isfinite(a.out().follow));
    for (int i = 0; i < 600; ++i) a.step(nullptr, nullptr, 1.0f / 60.0f, true, false, p);
    GW_CHECK(a.out().state == kDormant);
}

GW_TEST(contest_director_rotates_on_phrase_boundary_or_after_grace) {
    ContestParams cp;
    ContestDirector d;
    d.set_mode(true);
    d.set_period(10.0f);
    d.pick(0);
    const float dt = 1.0f / 60.0f;
    // no boundary: switches at period + grace
    float t = 0.0f;
    int first_switch = -1;
    while (t < 20.0f) {
        d.step(dt, 0.0f, 0.5f, true, false, cp);
        t += dt;
        if (d.out().archetype == 1 && first_switch < 0) first_switch = static_cast<int>(t * 1000.0f);
    }
    GW_CHECK_MSG(first_switch >= 13900 && first_switch <= 14100, "switch at %d ms", first_switch);
    // a low-band onset after the period lands the switch right on it
    ContestDirector e;
    e.set_mode(true);
    e.set_period(10.0f);
    t = 0.0f;
    float at = -1.0f;
    while (t < 20.0f) {
        const float onset = (t > 11.0f && t < 11.05f) ? 3.0f : 0.0f;
        e.step(dt, onset, 0.5f, true, false, cp);
        t += dt;
        if (e.out().archetype == 1 && at < 0.0f) at = t;
    }
    GW_CHECK_MSG(at > 10.9f && at < 11.2f, "onset switch at %f", at);
    // a quiet gap also counts as a boundary
    ContestDirector q;
    q.set_mode(true);
    q.set_period(5.0f);
    t = 0.0f;
    at = -1.0f;
    while (t < 12.0f) {
        const float energy = t > 6.0f ? 0.01f : 0.5f;
        q.step(dt, 0.0f, energy, true, false, cp);
        t += dt;
        if (q.out().archetype == 1 && at < 0.0f) at = t;
    }
    GW_CHECK_MSG(at > 6.4f && at < 6.8f, "quiet switch at %f", at);
    // full rotation visits every archetype in order, wipes finish within 0.4 s
    ContestDirector r;
    r.set_mode(true);
    r.set_period(3.0f);
    int seen_mask = 1;
    int last = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        r.step(dt, 3.0f, 0.5f, true, false, cp);
        if (r.out().archetype != last) {
            GW_CHECK(r.out().archetype == (last + 1) % kArchetypeCount);
            GW_CHECK(r.out().transition_t < 0.2f && r.out().prev == last);
            last = r.out().archetype;
            seen_mask |= 1 << last;
            for (int k = 0; k < 30; ++k) r.step(dt, 0.0f, 0.5f, true, false, cp);
            GW_CHECK(r.out().transition_t >= 1.0f);
        }
    }
    GW_CHECK(seen_mask == 15);
    // manual mode never rotates; paused audio does not advance the turn clock
    ContestDirector m;
    for (int i = 0; i < 60 * 120; ++i) m.step(dt, 3.0f, 0.5f, true, false, cp);
    GW_CHECK(m.out().archetype == 0);
    ContestDirector pz;
    pz.set_mode(true);
    pz.set_period(3.0f);
    for (int i = 0; i < 60 * 60; ++i) pz.step(dt, 3.0f, 0.5f, false, false, cp);
    GW_CHECK(pz.out().archetype == 0 && pz.out().turn_elapsed_s == 0.0f);
    // reset keeps the pick, a manual pick starts a wipe
    pz.pick(2);
    GW_CHECK(pz.out().archetype == 2 && pz.out().prev == 0 && pz.out().transition_t == 0.0f);
    pz.reset();
    GW_CHECK(pz.out().archetype == 2 && pz.out().transition_t == 1.0f);
}

GW_TEST(contest_mode_does_not_change_activation) {
    float act_a[600][3], act_b[600][3];
    for (int run = 0; run < 2; ++run) {
        grwave_ctx* ctx = grwave_create(44100, 2048);
        grwave_set_viewport(ctx, 640.0f, 360.0f, 1.0f);
        if (run == 1) {
            grwave_set_param(ctx, 8, 2.0f);
            grwave_set_param(ctx, 7, 1.0f);
        }
        int switches = 0;
        float last_arch = 0.0f;
        for (int i = 0; i < 600; ++i) {
            fill_noise(ctx, 2048, 11u + i, (i / 30) % 2 ? 0.8f : 0.2f);
            grwave_frame(ctx, 1.0f / 60.0f, 1);
            const float* a = grwave_activation(ctx);
            float* dst = run == 0 ? act_a[i] : act_b[i];
            dst[0] = a[0];
            dst[1] = a[1];
            dst[2] = a[3];
            if (grwave_stage(ctx)[0] != last_arch) {
                ++switches;
                last_arch = grwave_stage(ctx)[0];
            }
        }
        if (run == 1) GW_CHECK(switches >= 2);
        grwave_destroy(ctx);
    }
    GW_CHECK(std::memcmp(act_a, act_b, sizeof(act_a)) == 0);
}

GW_TEST(archetype_data_is_well_formed) {
    for (int id = 0; id < kArchetypeCount; ++id) {
        const Archetype& a = archetype(id);
        GW_CHECK(a.code && a.name && a.tradition && a.note);
        GW_CHECK(a.accent_slot_base == kAccentSlotFirst + kAccentSlotsPerArchetype * id);
        GW_CHECK(a.accent_slot_base + kAccentSlotsPerArchetype <= kPaletteSlotCount);
        const Glyph* gs[3] = {&a.emblem, &a.cap, &a.corner};
        for (const Glyph* g : gs) {
            GW_CHECK(g->strokes != nullptr);
            GW_CHECK(glyph::length(*g) > 20.0f);
            const int8_t* s = g->strokes;
            while (*s) {
                const int n = *s++;
                GW_CHECK(n >= 2 && n <= glyph::kMaxPolylinePoints);
                for (int i = 0; i < 2 * n; ++i) GW_CHECK(s[i] >= 0 && s[i] <= 32);
                if (g->mirror_x)
                    for (int i = 0; i < n; ++i) GW_CHECK(s[2 * i] <= 16);
                s += 2 * n;
            }
        }
        GW_CHECK(a.emblem.matrix != nullptr);
        int lit = 0;
        for (int r = 0; r < kGlyphMatrixRows; ++r)
            for (int c = 0; c < kGlyphMatrixCols; ++c) lit += glyph::cell(a.emblem, c, r) ? 1 : 0;
        GW_CHECK_MSG(lit > 150 && lit < 520, "matrix %d lit %d", id, lit);
    }
    GW_CHECK(&archetype(-5) == &archetype(0) && &archetype(99) == &archetype(0));
}

// ---- draw list geometry probe -------------------------------------------------------------------

namespace {

struct Bounds {
    float min_y = 1e9f, max_y = -1e9f;
    int records = 0;
};

void touch(Bounds& b, float y) {
    b.min_y = y < b.min_y ? y : b.min_y;
    b.max_y = y > b.max_y ? y : b.max_y;
}

// Min / max y over all geometry except full-height backdrop rects at plot.y.
Bounds probe(const DrawList& dl, Rect plot) {
    Bounds b;
    const float* d = dl.data();
    int i = 2;
    while (i < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        const float* a = d + i + 2;
        ++b.records;
        switch (op) {
            case kOpRect:
                if (!(a[1] == plot.y && a[3] == plot.h)) { touch(b, a[1]); touch(b, a[1] + a[3]); }
                break;
            case kOpLine: touch(b, a[1]); touch(b, a[3]); break;
            case kOpPolyline: for (int k = 0; k < static_cast<int>(a[1]); ++k) touch(b, a[3 + 2 * k]); break;
            case kOpPolygon: for (int k = 0; k < static_cast<int>(a[0]); ++k) touch(b, a[2 + 2 * k]); break;
            case kOpDots: for (int k = 0; k < static_cast<int>(a[1]); ++k) touch(b, a[3 + 2 * k]); break;
            default: break;
        }
        i += 2 + argc;
    }
    return b;
}

}  // namespace

GW_TEST(bar_top_equals_band_value_in_every_form_and_state) {
    const Rect plot{100.0f, 50.0f, 700.0f, 260.0f};
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (int id = 0; id < kArchetypeCount; ++id) {
        for (float r2 : {0.0f, 1.0f}) {
            for (float v : {0.12f, 0.5f, 0.93f}) {
                for (float& x : bands) x = 0.0f;
                bands[20] = v;
                forms::Look k;
                k.a = &archetype(id);
                k.r1 = r2;
                k.r2 = r2;
                k.hair = 1.0f;
                k.s = 1.0f;
                k.time = 3.3f;
                dl.begin();
                forms::spectrum(dl, k, plot, bands, peaks, kBandCount);
                dl.end();
                GW_CHECK(dl.overflow_count() == 0);
                const Bounds b = probe(dl, plot);
                const float y_top = plot.bottom() - v * plot.h;
                GW_CHECK_MSG(b.min_y >= y_top - 0.01f && b.min_y <= y_top + 4.0f,
                             "arch %d r2 %.0f v %.2f: min y %.2f expected %.2f", id, r2, v, b.min_y, y_top);
                GW_CHECK(b.max_y <= plot.bottom() + 0.01f);
            }
        }
    }
}

GW_TEST(cap_sits_on_the_peak_value) {
    const Rect plot{100.0f, 50.0f, 700.0f, 260.0f};
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (int id = 0; id < kArchetypeCount; ++id) {
        for (float r2 : {0.0f, 1.0f}) {
            peaks[10] = 0.6f;
            forms::Look k;
            k.a = &archetype(id);
            k.r1 = r2;
            k.r2 = r2;
            k.hair = 1.0f;
            k.s = 1.0f;
            dl.begin();
            forms::spectrum(dl, k, plot, bands, peaks, kBandCount);
            dl.end();
            const Bounds b = probe(dl, plot);
            const float y_cap = plot.bottom() - 0.6f * plot.h;
            GW_CHECK_MSG(b.max_y <= y_cap + 0.01f && b.max_y >= y_cap - 3.6f, "arch %d r2 %.0f: cap base %.2f expected %.2f", id, r2, b.max_y, y_cap);
        }
    }
}

GW_TEST(draw_list_fits_capacity_in_possessed_wipe_at_2560x1440) {
    grwave_ctx* ctx = grwave_create(44100, 2048);
    grwave_set_viewport(ctx, 2560.0f, 1440.0f, 1.0f);
    grwave_set_param(ctx, 7, 1.0f);
    grwave_set_param(ctx, 8, 3.0f);
    grwave_set_track_info(ctx, "Capacity", 10.0f, 200.0f);
    int max_len = 0, possessed_frames = 0, wipe_frames = 0;
    long long allocs_before = 0;
    for (int i = 0; i < 60 * 40; ++i) {
        if (i == 60 * 10) allocs_before = allocation_count();
        float* l = grwave_input_buffer(ctx, 0);
        float* r = grwave_input_buffer(ctx, 1);
        const bool kick = std::fmod(static_cast<float>(i) / 60.0f, 0.5f) < 0.12f;
                // quiet lead-in, then the full signal: POSSESSED waits for the activation warm-up (10 s of signal)
                const float amp = i < 60 * 11 ? 0.25f : 1.0f;
        unsigned s = 1234u + static_cast<unsigned>(i);
        for (int n = 0; n < 2048; ++n) {
            s = s * 1664525u + 1013904223u;
            const float noise = (static_cast<float>(s >> 8) / 16777216.0f - 0.5f) * (kick ? 0.5f : 0.9f) * amp;
            const float low = kick ? 0.9f * amp * std::sin(2.0f * 3.14159265f * 55.0f * static_cast<float>(n) / 44100.0f) : 0.0f;
            l[n] = noise + low;
            r[n] = 0.8f * noise + low;
        }
        grwave_frame(ctx, 1.0f / 60.0f, 1);
        if (grwave_activation(ctx)[0] == 3.0f) ++possessed_frames;
        if (grwave_stage(ctx)[2] < 1.0f) ++wipe_frames;
        const int len = grwave_drawlist_length(ctx);
        max_len = len > max_len ? len : max_len;
        GW_CHECK(ctx->drawlist.overflow_count() == 0);
    }
    GW_CHECK_MSG(allocation_count() == allocs_before, "frame loop allocated %lld", allocation_count() - allocs_before);
    GW_CHECK_MSG(possessed_frames > 30, "possessed frames %d", possessed_frames);
    GW_CHECK(wipe_frames > 10);
    GW_CHECK_MSG(max_len < kDrawListCapacity * 3 / 4, "max draw list %d of %d floats", max_len, kDrawListCapacity);
    grwave_destroy(ctx);
}

GW_TEST(glyph_trace_scan_and_matrix_modes) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const Glyph& g = archetype(1).emblem;
    const glyph::Xform xf{0.0f, 0.0f, 320.0f, 0};
    auto count = [&](auto fn) {
        dl.begin();
        fn();
        dl.end();
        return dl.length();
    };
    GW_CHECK(count([&] { glyph::trace(dl, g, xf, 0.0f, 1.0f); }) == 2);
    const int half = count([&] { glyph::trace(dl, g, xf, 0.5f, 1.0f); });
    const int full = count([&] { glyph::trace(dl, g, xf, 1.0f, 1.0f); });
    GW_CHECK(half > 2 && full > half);
    // scan: nothing below the scanline (y grows downward, grid 32 -> 320 px)
    dl.begin();
    glyph::scan(dl, g, xf, 16.0f, 1.0f);
    dl.end();
    Bounds b = probe(dl, Rect{-1, -1, 0, 0});
    GW_CHECK(b.min_y >= -0.01f && b.max_y <= 160.01f);
    // rotation keeps strokes inside the square
    const glyph::Xform rot{0.0f, 0.0f, 320.0f, 1};
    dl.begin();
    glyph::stroke(dl, archetype(0).corner, rot, 1.0f);
    dl.end();
    b = probe(dl, Rect{-1, -1, 0, 0});
    GW_CHECK(b.min_y >= -0.01f && b.max_y <= 320.01f);
    // matrix: more fill -> more lit cells; fill 0 -> none
    float bands[kBandCount];
    for (float& v : bands) v = 1.0f;
    const Rect box{0, 0, 240.0f, 240.0f};
    dl.begin();
    const int lit0 = glyph::matrix(dl, g, box, bands, kBandCount, 0.0f, 0.8f, 3, 1.0f, 4, 0.2f);
    const int lit_half = glyph::matrix(dl, g, box, bands, kBandCount, 0.5f, 0.8f, 3, 1.0f, 4, 0.2f);
    const int lit_full = glyph::matrix(dl, g, box, bands, kBandCount, 1.0f, 0.8f, 3, 1.0f, 4, 0.2f);
    dl.end();
    GW_CHECK(lit0 == 0 && lit_half > 50 && lit_full > lit_half);
    GW_CHECK(dl.overflow_count() == 0);
}

GW_TEST(pixel_font_and_shapes_basics) {
    DrawList dl(4096, 64);
    char buf[64];
    TextBuf sink{buf, 63, 0};
    dl.begin();
    const float w = pixel_font::draw(dl, 10.0f, 10.0f, 2.0f, "GR`AVE 09 {}}}", kAlignLeft, 1.0f, &sink);
    dl.end();
    buf[sink.len] = '\0';
    GW_CHECK(std::strcmp(buf, "GR`AVE 09 {}}}\n") == 0);
    GW_CHECK(std::fabs(w - pixel_font::width("GR`AVE 09 {}}}", 2.0f)) < 0.001f);
    GW_CHECK(dl.record_count() >= 1 && dl.overflow_count() == 0);
    // UTF-8: U+02B7 is one glyph (the superscript w), identical to the '`' substitute.
    GW_CHECK(std::fabs(pixel_font::width("GR\xCA\xB7" "AVE", 2.0f) - pixel_font::width("GR`AVE", 2.0f)) < 0.001f);
    {
        DrawList a(4096, 64), b(4096, 64);
        a.begin();
        pixel_font::draw(a, 0, 0, 2.0f, "GR\xCA\xB7" "AVE");
        a.end();
        b.begin();
        pixel_font::draw(b, 0, 0, 2.0f, "GR`AVE");
        b.end();
        GW_CHECK(a.length() == b.length() && std::memcmp(a.data(), b.data(), sizeof(float) * a.length()) == 0);
    }
    for (const char* s : {"ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789", "-.:/[]#+%_<>=,'!?()*|{}`@ "})
        for (const char* c = s; *c; ++c) GW_CHECK_MSG(*c == ' ' || pixel_font::glyph_rows(*c) != nullptr, "missing glyph %c", *c);
    float xy[16];
    GW_CHECK(shapes::chamfer_points(Rect{0, 0, 100, 50}, 8.0f, shapes::kAll, xy) == 8);
    GW_CHECK(shapes::chamfer_points(Rect{0, 0, 100, 50}, 8.0f, shapes::kTL | shapes::kBR, xy) == 6);
}
