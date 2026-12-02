// S-01 TELEMETRY and S-04 POLYGRAPH (workstream C redesign): the PUNCH needle is the crest with a peak hold,
// the PHASE strip is the correlation history (frozen on pause, cleared on a seek), polygraph pens write
// curved strokes instead of steps, and ENTITY CONFIRMED is a tilted stamp in a margin no trace enters.
#include <cmath>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "test.h"

using namespace grwave;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];

struct Rig {
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    float levels[4] = {};
    ScopeTraces scope{};
    ActivationOut act{};
    StageOut stage{};
    Features ft{};
    Frame f{};
    SceneCtx c{};
    char text[8192];
    TextBuf sink{text, 8191, 0};

    Rig(float w, float h, float dpr) {
        f.bands = bands;
        f.peaks = peaks;
        f.levels = levels;
        f.scope = &scope;
        f.level_db_floor = -60.0f;
        f.db_floor = -72.0f;
        f.band_lo_hz = 30.0f;
        f.band_hi_hz = 16000.0f;
        f.sample_rate = 48000;
        f.scope_span_samples = 1024;
        f.state = 1;
        f.dpr = dpr;
        f.act = &act;
        f.stage = &stage;
        f.feat = &ft;
        ft.band = bands;
        const float u = std::fmin(w / 960.0f, h / 540.0f);
        c.u = u;
        c.body = Rect{92.0f * u, 45.0f * u, 776.0f * u, 303.0f * u};
        c.clip = c.body;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = g_mem;
        c.px = std::fmax(1.0f / dpr, std::floor(1.7f * u * dpr + 0.5f) / dpr);
        c.look.hair = 1.0f / dpr;
        c.look.s = u;
        for (int b = 0; b < kBandCount; ++b) bands[b] = peaks[b] = 0.4f;
        ft.playing = true;
        ft.xy_gain = 1.0f;
    }
    void set_state(int arch, int st) {
        c.look.a = &archetype(arch);
        c.look.state = st;
        c.look.r1 = st >= 1 ? 1.0f : 0.0f;
        c.look.r2 = st >= 2 ? 1.0f : 0.0f;
        c.look.surge = st >= 3 ? 1.0f : 0.0f;
    }
    void frame(DrawList& dl, const Scene& sc) {
        sink.len = 0;
        f.text_sink = &sink;
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
        text[sink.len] = '\0';
        f.time_s += c.dt;
        c.look.time = f.time_s;
    }
};

template <typename Fn>
void walk(const DrawList& dl, Fn fn) {
    const float* d = dl.data();
    int i = 2, slot = -1;
    while (i + 1 < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        if (op == kOpSetColor) slot = static_cast<int>(d[i + 2]);
        fn(op, slot, d + i + 2, argc);
        i += 2 + argc;
    }
}

// The PUNCH needle: the kSlotPrimary line (DORMANT) that starts in the right column; returns its screen angle.
float needle_angle(const DrawList& dl, const Rect& B, float min_len) {
    float ang = -100.0f;
    walk(dl, [&](int op, int slot, const float* a, int) {
        if (op != kOpLine || slot != kSlotPrimary || a[0] < B.x + 0.7f * B.w) return;
        const float dx = a[2] - a[0], dy = a[3] - a[1];
        if (dx * dx + dy * dy > min_len * min_len) ang = std::atan2(dy, dx);
    });
    return ang;
}

}  // namespace

GW_TEST(telemetry_punch_needle_is_the_crest_and_its_tick_holds_the_peak) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(0, 0);
    const Rect B = rig.c.body;
    float ang[3];
    const float cr[3] = {0.0f, 0.5f, 1.0f};
    for (int k = 0; k < 3; ++k) {
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneTelemetry.reset(g_mem);
        rig.ft.crest = cr[k];
        rig.frame(dl, kSceneTelemetry);
        ang[k] = needle_angle(dl, B, 20.0f * rig.c.u);
        GW_CHECK_MSG(ang[k] > -99.0f, "no PUNCH needle at crest %.1f", cr[k]);
    }
    // 120-degree scale, compressed at the left (210 deg), dynamic at the right (330 deg = -30 deg)
    const float deg = 180.0f / 3.14159265f;
    GW_CHECK_MSG(std::fabs(ang[0] * deg - (-150.0f)) < 2.0f, "crest 0 at %.1f deg", ang[0] * deg);
    GW_CHECK_MSG(std::fabs(ang[1] * deg - (-90.0f)) < 2.0f, "crest 0.5 at %.1f deg", ang[1] * deg);
    GW_CHECK_MSG(std::fabs(ang[2] * deg - (-30.0f)) < 2.0f, "crest 1 at %.1f deg", ang[2] * deg);
    GW_CHECK_MSG(std::strstr(rig.text, "PEAK/LEVEL 99") != nullptr, "%s", rig.text);

    // peak hold: crest 0.9 for 1 s, then 0.2. The tick stays at 0.9 for 1.6 s, then falls to 0.2.
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneTelemetry.reset(g_mem);
    auto tick_at = [&](float v) {   // a kSlotInk radial in the column pointing at crest v
        const float want = (210.0f + 120.0f * v) / deg;
        bool hit = false;
        walk(dl, [&](int op, int slot, const float* a, int) {
            if (op != kOpLine || slot != kSlotInk || a[0] < B.x + 0.7f * B.w) return;
            float t = std::atan2(a[3] - a[1], a[2] - a[0]);
            if (t < 0.0f) t += 2.0f * 3.14159265f;
            if (std::fabs(t - want) < 0.02f) hit = true;
        });
        return hit;
    };
    rig.ft.crest = 0.9f;
    for (int i = 0; i < 60; ++i) rig.frame(dl, kSceneTelemetry);
    rig.ft.crest = 0.2f;
    for (int i = 0; i < 60; ++i) rig.frame(dl, kSceneTelemetry);
    GW_CHECK_MSG(tick_at(0.9f), "peak tick left 0.9 after 1 s");
    for (int i = 0; i < 60 * 6; ++i) rig.frame(dl, kSceneTelemetry);
    GW_CHECK_MSG(!tick_at(0.9f) && tick_at(0.2f), "peak tick did not fall back to the crest");
}

GW_TEST(telemetry_phase_strip_is_the_correlation_history) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(0, 0);
    const Rect B = rig.c.body;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneTelemetry.reset(g_mem);
    // the history polyline: kSlotPrimary, at most 120 points, in the right column
    struct Tr { int n; float x0, xl, xmin, xmax; };
    auto trace = [&]() {
        Tr t{0, 0, 0, 1e9f, -1e9f};
        walk(dl, [&](int op, int slot, const float* a, int) {
            if (op != kOpPolyline || slot != kSlotPrimary) return;
            const int n = static_cast<int>(a[1]);
            if (n > 120 || a[2] < B.x + 0.7f * B.w) return;
            t.n = n;
            t.x0 = a[2];
            t.xl = a[2 + 2 * (n - 1)];
            for (int j = 0; j < n; ++j) t.xmin = std::fmin(t.xmin, a[2 + 2 * j]), t.xmax = std::fmax(t.xmax, a[2 + 2 * j]);
        });
        return t;
    };
    rig.ft.corr = -1.0f;   // 2 s out of phase, then 2 s mono
    for (int i = 0; i < 120; ++i) rig.frame(dl, kSceneTelemetry);
    rig.ft.corr = 1.0f;
    for (int i = 0; i < 120; ++i) rig.frame(dl, kSceneTelemetry);
    const Tr t = trace();
    GW_CHECK_MSG(t.n >= 118, "history holds %d samples after 4 s", t.n);
    GW_CHECK_MSG(t.x0 == t.xmax && t.xl == t.xmin && t.xmax - t.xmin > 80.0f * rig.c.u,
                 "newest %.1f oldest %.1f range %.1f..%.1f", t.x0, t.xl, t.xmin, t.xmax);
    // paused: the strip holds still
    rig.f.state = 2;
    rig.ft.playing = false;
    rig.ft.corr = -1.0f;
    for (int i = 0; i < 30; ++i) rig.frame(dl, kSceneTelemetry);
    const Tr p = trace();
    GW_CHECK_MSG(p.n == t.n && p.x0 == t.x0 && p.xl == t.xl, "strip moved while paused");
    // seek: the history is gone
    rig.f.state = 1;
    rig.ft.playing = true;
    rig.ft.jumped = true;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneTelemetry);
    GW_CHECK_MSG(trace().n == 0, "%d history samples survived the seek", trace().n);
}

// A step in a pen value (MID 0.2 -> 0.8) is written as a curved stroke: several ink points in between, a
// bounded overshoot, and the stylus (first point) on the live value.
GW_TEST(polygraph_pens_write_curves_not_steps) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (float dpr : {1.0f, 2.0f}) {
        Rig rig(1280.0f, 720.0f, dpr);
        rig.set_state(0, 0);
        std::memset(g_mem, 0, sizeof(g_mem));
        kScenePolygraph.reset(g_mem);
        rig.ft.low = rig.ft.high = rig.ft.onset = 0.3f;
        rig.ft.mid = 0.2f;
        for (int i = 0; i < 120; ++i) rig.frame(dl, kScenePolygraph);
        rig.ft.mid = 0.8f;
        for (int i = 0; i < 60; ++i) rig.frame(dl, kScenePolygraph);
        int lane = 0, between = 0, n = 0;
        float y_tip = 0.0f, y_old = 0.0f, y_top = 1e9f;
        walk(dl, [&](int op, int slot, const float* a, int) {
            if (op != kOpPolyline || slot != kSlotInk) return;
            if (lane++ != 1) return;   // pen 2 (MID)
            n = static_cast<int>(a[1]);
            y_tip = a[3];
            y_old = a[2 + 2 * (n - 1) + 1];
            for (int j = 0; j < n; ++j) y_top = std::fmin(y_top, a[2 + 2 * j + 1]);
            const float lo = y_old + 0.1f * (y_tip - y_old), hi = y_old + 0.9f * (y_tip - y_old);
            for (int j = 0; j < n; ++j) {
                const float y = a[2 + 2 * j + 1];
                if (y < lo && y > hi) ++between;   // y grows downward: tip above the old level
            }
        });
        GW_CHECK_MSG(n > 200, "MID trace has %d points", n);
        GW_CHECK_MSG(between >= 4, "dpr %g: only %d ink points inside the step", dpr, between);
        const float swing = y_old - y_tip;
        GW_CHECK_MSG(swing > 0.0f && y_tip - y_top < 0.2f * swing, "overshoot %.1f of %.1f", y_tip - y_top, swing);
    }
}

GW_TEST(polygraph_entity_stamp_is_tilted_in_the_margin_and_clear_of_traces) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (int arch = 0; arch < kArchetypeCount; ++arch) {
        for (int st : {2, 3}) {
            Rig rig(1280.0f, 720.0f, 1.0f);
            rig.set_state(arch, st);
            std::memset(g_mem, 0, sizeof(g_mem));
            kScenePolygraph.reset(g_mem);
            for (int i = 0; i < 60 * 25; ++i) {
                const float t = static_cast<float>(i) / 60.0f;
                rig.ft.low = 0.5f + 0.5f * std::sin(t * 5.0f);
                rig.ft.mid = 0.5f + 0.4f * std::sin(t * 2.0f);
                rig.ft.high = 0.5f + 0.5f * std::sin(t * 9.0f);
                rig.ft.onset = std::exp(-std::fmod(t, 0.5f) / 0.1f);
                rig.ft.flux = std::fmod(t, 1.0f) < 0.1f ? 0.9f : 0.2f;
                rig.frame(dl, kScenePolygraph);
            }
            bool found = false, tilted = false;
            float bx1 = -1e9f, tmin = 1e9f;
            walk(dl, [&](int op, int slot, const float* a, int) {
                if (op == kOpPolygon && slot == kSlotScreen && static_cast<int>(a[0]) == 4) {
                    found = true;
                    tilted = std::fabs(a[2] - a[4]) > 1.0f;   // top edge is not horizontal
                    for (int j = 0; j < 4; ++j) bx1 = std::fmax(bx1, a[1 + 2 * j]);
                } else if (op == kOpPolyline && static_cast<int>(a[1]) > 64) {
                    for (int j = 0; j < static_cast<int>(a[1]); ++j) tmin = std::fmin(tmin, a[2 + 2 * j]);
                }
            });
            const bool words = std::strstr(rig.text, "ENTITY") && std::strstr(rig.text, "CONFIRMED");
            if (st == 3) {
                GW_CHECK_MSG(found && tilted && words, "C-0%d: stamp %d tilted %d words %d", arch + 1, found, tilted, words);
                GW_CHECK_MSG(bx1 < tmin, "C-0%d: stamp right edge %.1f, traces reach %.1f", arch + 1, bx1, tmin);
            } else {
                GW_CHECK_MSG(!found && !words, "C-0%d MANIFEST shows the stamp", arch + 1);
            }
        }
    }
}
