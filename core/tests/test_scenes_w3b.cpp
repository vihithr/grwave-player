// Phase 2c scene tests: S-10 SHUTTER in the face's stage window (LISSAJOUS, WEAVE, CONTACTS were cut).
// Capacity at 2560x1440 for every archetype and state, body containment, freeze on pause, clear on a seek,
// and one value-mapping test per scene (data never lies).
#include <cmath>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "show/director.h"
#include "test.h"

using namespace grwave;
using grwave_test::allocation_count;

namespace {

alignas(16) unsigned char w3b_mem[kSceneMemBytes];

const Scene* const kW3b[1] = {&kSceneShutter};

struct W3Rig {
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

    W3Rig(float w, float h, float dpr) {
        f.bands = bands;
        f.peaks = peaks;
        f.levels = levels;
        f.scope = &scope;
        f.level_db_floor = -60.0f;
        f.db_floor = -72.0f;
        f.sample_rate = 48000;
        f.scope_span_samples = 1024;
        f.state = 1;
        f.dpr = dpr;
        f.duration_s = 180.0f;
        f.act = &act;
        f.stage = &stage;
        f.feat = &ft;
        ft.band = bands;
        const float u = minf(w / 960.0f, h / 540.0f);
        c.u = u;
        c.body = Rect{92.0f * u, 45.0f * u, 776.0f * u, 303.0f * u};
        c.clip = c.body;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = w3b_mem;
        c.px = std::fmax(1.0f / dpr, std::floor(1.7f * u * dpr + 0.5f) / dpr);
        c.look.hair = 1.0f / dpr;
        c.look.s = u;
    }
    void set_state(int arch, int st) {
        c.look.a = &archetype(arch);
        c.look.state = st;
        c.look.r1 = st >= 1 ? 1.0f : 0.0f;
        c.look.r2 = st >= 2 ? 1.0f : 0.0f;
        c.look.surge = st >= 3 ? 1.0f : 0.0f;
    }
    void music(float t, bool lock) {
        const float beat = 0.5f;
        const float ph = std::fmod(t, beat);
        const float kick = std::exp(-ph / 0.12f);
        for (int b = 0; b < kBandCount; ++b) {
            const float x = static_cast<float>(b) / (kBandCount - 1);
            bands[b] = unit(0.35f + 0.5f * kick * (1.0f - x) + 0.25f * std::sin(t * 3.0f + b * 0.4f) * x);
            peaks[b] = unit(bands[b] + 0.05f);
        }
        levels[0] = levels[1] = 0.5f + 0.4f * kick;
        for (int i = 0; i < kScopePoints; ++i) {
            for (int tr = 0; tr <= kScopeTrail; ++tr) {
                scope.points[tr][0][i] = 0.6f * std::sin(0.11f * i + t * 9.0f);
                scope.points[tr][1][i] = 0.7f * std::sin(0.13f * i + t * 7.0f) * (std::fmod(t, 0.3f) < 0.02f ? -1.0f : 1.0f);
            }
        }
        scope.valid = kScopeTrail + 1;
        ft.width = 0.5f + 0.5f * std::sin(t * 0.7f);
        ft.corr = 0.4f;
        ft.low_hit = kick > 0.4f ? kick : 0.0f;
        ft.low_hold = 0.5f + 0.3f * kick;
        ft.xy_gain = 1.4f;
        ft.playing = f.state == 1;
        ft.jumped = false;
        ft.beat = ph < 1.0f / 60.0f;
        if (lock) {
            ft.bpm = 120.0f;
            ft.bpm_conf = 0.9f;
            const float bt = t / beat;
            const int n = static_cast<int>(bt);
            ft.beat_phase = bt - static_cast<float>(n);
            ft.beat_in_bar = n % 4;
            ft.bar = n / 4;
            ft.downbeat = ft.beat_in_bar == 0 && ft.beat_phase < 1.0f / 30.0f;
        } else {
            ft.bpm = ft.bpm_conf = ft.beat_phase = 0.0f;
            ft.beat_in_bar = ft.bar = 0;
            ft.downbeat = false;
        }
        f.time_s = t;
        f.position_s = t;
        c.look.time = t;
    }
    void frame(DrawList& dl, const Scene& sc) {
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
    }
    const char* texts(DrawList& dl, const Scene& sc) {
        sink.len = 0;
        f.text_sink = &sink;
        frame(dl, sc);
        f.text_sink = nullptr;
        text[sink.len] = '\0';
        return text;
    }
};

template <typename Fn>
void w3_walk(const DrawList& dl, Fn fn) {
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

float w3_bx = 0.0f, w3_by = 0.0f;
int w3_bop = -1;

bool w3_inside(const DrawList& dl, Rect B, float slack) {
    bool ok = true;
    w3_walk(dl, [&](int op, int, const float* a, int argc) {
        auto pt = [&](float x, float y) {
            if (x < B.x - slack || x > B.right() + slack || y < B.y - slack || y > B.bottom() + slack) {
                if (ok) w3_bx = x, w3_by = y, w3_bop = op;
                ok = false;
            }
        };
        if (op == kOpRect || op == kOpRectStroke) {
            pt(a[0], a[1]);
            pt(a[0] + a[2], a[1] + a[3]);
        } else if (op == kOpLine) {
            pt(a[0], a[1]);
            pt(a[2], a[3]);
        } else if (op == kOpPolyline || op == kOpDots) {
            for (int j = 2; j + 1 < argc; j += 2) pt(a[j], a[j + 1]);
        } else if (op == kOpPolygon) {
            for (int j = 1; j + 1 < argc; j += 2) pt(a[j], a[j + 1]);
        } else if (op == kOpArc) {
            pt(a[0] - a[2], a[1] - a[2]);
            pt(a[0] + a[2], a[1] + a[2]);
        }
    });
    return ok;
}

bool w3_same(const DrawList& a, const DrawList& b) {
    return a.length() == b.length() && std::memcmp(a.data(), b.data(), sizeof(float) * a.length()) == 0;
}

// Polylines with at least n points.
int long_polylines(const DrawList& dl, int n) {
    int count = 0;
    w3_walk(dl, [&](int op, int, const float* a, int) {
        if (op == kOpPolyline && static_cast<int>(a[1]) >= n) ++count;
    });
    return count;
}

void w3_fresh(const Scene& sc) {
    std::memset(w3b_mem, 0, sizeof(w3b_mem));
    sc.reset(w3b_mem);
}

}  // namespace

GW_TEST(scenes_w3b_capacity_at_2560x1440_every_archetype_and_state) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(2560.0f, 1440.0f, 1.0f);
    for (int i = 9; i < 10; ++i) GW_CHECK_MSG(!scene_is_pending(i), "%s still a placeholder", scene_at(i).code);
    for (const Scene* sc : kW3b) {
        for (int arch = 0; arch < kArchetypeCount; ++arch) {
            for (int st = 0; st < 4; ++st) {
                w3_fresh(*sc);
                rig.set_state(arch, st);
                int max_len = 0, max_str = 0;
                long long before = 0;
                for (int i = 0; i < 60 * 8; ++i) {
                    if (i == 60) before = allocation_count();
                    rig.music(static_cast<float>(i) / 60.0f, i > 200);
                    rig.frame(dl, *sc);
                    GW_CHECK(dl.overflow_count() == 0);
                    max_len = dl.length() > max_len ? dl.length() : max_len;
                    max_str = dl.strings_length() > max_str ? dl.strings_length() : max_str;
                }
                GW_CHECK_MSG(allocation_count() == before, "%s allocated", sc->code);
                GW_CHECK_MSG(max_len < kDrawListCapacity / 3, "%s C-0%d state %d: %d floats", sc->code, arch + 1, st,
                             max_len);
                GW_CHECK(max_str < kStringCapacity / 2);
            }
        }
    }
}

GW_TEST(scenes_w3b_draw_nothing_outside_the_window) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const float sizes[3][3] = {{1280.0f, 720.0f, 1.0f}, {1280.0f, 720.0f, 2.0f}, {2560.0f, 1440.0f, 1.0f}};
    for (const auto& sz : sizes) {
        W3Rig rig(sz[0], sz[1], sz[2]);
        for (const Scene* sc : kW3b) {
            for (int arch = 0; arch < kArchetypeCount; ++arch) {
                for (int st = 0; st < 4; ++st) {
                    w3_fresh(*sc);
                    rig.set_state(arch, st);
                    bool ok = true;
                    int bad = -1;
                    for (int i = 0; i < 60 * 4 && ok; ++i) {
                        rig.music(static_cast<float>(i) / 60.0f, i > 100);
                        if (i % 50 == 7) rig.ft.xy_gain = 4.0f;   // auto gain at its ceiling
                        rig.frame(dl, *sc);
                        ok = w3_inside(dl, rig.c.body, 2.0f);
                        if (!ok) bad = i;
                    }
                    GW_CHECK_MSG(ok, "%s %gx%g@%g C-0%d state %d frame %d op %d at %.1f,%.1f body %.1f,%.1f..%.1f,%.1f",
                                 sc->code, sz[0], sz[1], sz[2], arch + 1, st, bad, w3_bop, w3_bx, w3_by, rig.c.body.x,
                                 rig.c.body.y, rig.c.body.right(), rig.c.body.bottom());
                }
            }
        }
    }
}

GW_TEST(scenes_w3b_freeze_when_paused) {
    DrawList a(kDrawListCapacity, kStringCapacity), b(kDrawListCapacity, kStringCapacity);
    for (const Scene* sc : kW3b) {
        for (int st : {0, 3}) {
            for (bool lock : {false, true}) {
                W3Rig rig(1280.0f, 720.0f, 1.0f);
                w3_fresh(*sc);
                rig.set_state(1, st);
                for (int i = 0; i < 60 * 3; ++i) {
                    rig.music(static_cast<float>(i) / 60.0f, lock);
                    rig.frame(a, *sc);
                }
                rig.f.state = 2;
                rig.ft.playing = false;
                rig.ft.beat = rig.ft.downbeat = false;
                rig.frame(a, *sc);
                rig.f.time_s += 0.5f;
                rig.c.look.time += 0.5f;
                rig.frame(a, *sc);
                rig.f.time_s += 0.5f;
                rig.c.look.time += 0.5f;
                rig.frame(b, *sc);
                GW_CHECK_MSG(w3_same(a, b), "%s state %d lock %d moved while paused", sc->code, st, lock ? 1 : 0);
            }
        }
    }
}

// A seek drops the SHUTTER waveforms seen through the jaws.
GW_TEST(scenes_w3b_jumped_clears_traces) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (const Scene* sc : kW3b) {
        W3Rig rig(1280.0f, 720.0f, 1.0f);
        w3_fresh(*sc);
        rig.set_state(0, 0);
        for (int i = 0; i < 60 * 3; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, false);
            rig.frame(dl, *sc);
        }
        GW_CHECK_MSG(long_polylines(dl, kScopePoints) > 0, "%s drew no trace before the seek", sc->code);
        rig.ft.jumped = true;
        rig.c.dt = 0.0f;
        (void)rig.texts(dl, *sc);
        GW_CHECK_MSG(long_polylines(dl, kScopePoints) == 0, "%s: a trace survived the seek", sc->code);
    }
}

// ---- SHUTTER: stereo jaws (header comment of scenes/shutter.cpp holds the mapping)

namespace {

struct ShutterJaws {
    float gap[2] = {1e9f, 1e9f};   // per bank: bottom tip - top tip
    float root_top = 1e9f, root_bot = -1e9f;
    float inner[2] = {-1e9f, 1e9f};   // left bank: rightmost jaw x; right bank: leftmost jaw x
    int teeth = 0;
    float teeth_x0 = 1e9f, teeth_x1 = -1e9f;
};

ShutterJaws shutter_jaws(const DrawList& dl, Rect body) {
    ShutterJaws r;
    float tip_top[2] = {-1e9f, -1e9f}, tip_bot[2] = {1e9f, 1e9f};
    const float cx = body.x + 0.5f * body.w, cy = body.y + 0.5f * body.h;
    w3_walk(dl, [&](int op, int slot, const float* a, int) {
        if (op != kOpPolygon || (slot != kSlotPrimary && slot != kSlotSecondary)) return;
        const int n = static_cast<int>(a[0]);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < n; ++i) {
            x0 = minf(x0, a[1 + 2 * i]), x1 = maxf(x1, a[1 + 2 * i]);
            y0 = minf(y0, a[2 + 2 * i]), y1 = maxf(y1, a[2 + 2 * i]);
        }
        if (n == 5 || n == 7) {
            ++r.teeth;
            r.teeth_x0 = minf(r.teeth_x0, x0), r.teeth_x1 = maxf(r.teeth_x1, x1);
            return;
        }
        if (n != 6) return;
        const int side = 0.5f * (x0 + x1) < cx ? 0 : 1;
        if (side == 0) r.inner[0] = maxf(r.inner[0], x1);
        else r.inner[1] = minf(r.inner[1], x0);
        if (0.5f * (y0 + y1) < cy) {
            tip_top[side] = maxf(tip_top[side], y1);
            r.root_top = minf(r.root_top, y0);
        } else {
            tip_bot[side] = minf(tip_bot[side], y0);
            r.root_bot = maxf(r.root_bot, y1);
        }
    });
    for (int s = 0; s < 2; ++s) r.gap[s] = tip_bot[s] - tip_top[s];
    return r;
}

void shutter_still(W3Rig& rig, float env_l, float env_r, float hit_l, float hit_r, float width) {
    rig.music(0.2f, false);
    rig.ft.low_hit = 0.0f;
    rig.ft.env_l = env_l, rig.ft.env_r = env_r;
    rig.ft.hit_l = hit_l, rig.ft.hit_r = hit_r;
    rig.ft.width = width;
    rig.ft.corr = 0.5f;
    for (int b = 0; b < kBandCount; ++b) rig.bands[b] = 0.5f;
}

}  // namespace

// The left bank opens on L only, the right bank on R only: gap = H * (0.04 + 0.58 * unit(env + 0.5 * hit)).
GW_TEST(shutter_left_jaws_answer_left_channel) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(0, 0);
    w3_fresh(kSceneShutter);
    shutter_still(rig, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f);
    const char* t = rig.texts(dl, kSceneShutter);
    GW_CHECK_MSG(std::strstr(t, "L 80") && std::strstr(t, "R 00") && std::strstr(t, "WIDE 0%"), "%s", t);
    ShutterJaws j = shutter_jaws(dl, rig.c.body);
    const float H = j.root_bot - j.root_top;
    GW_CHECK_MSG(H > 100.0f, "housing %g", H);
    GW_CHECK_MSG(std::fabs(j.gap[0] - H * (0.04f + 0.58f * 0.8f)) < 2.0f, "L gap %g of %g", j.gap[0], H);
    GW_CHECK_MSG(std::fabs(j.gap[1] - H * 0.04f) < 2.0f, "R gap %g of %g", j.gap[1], H);
    // an R onset snaps the right bank open by half its strength
    shutter_still(rig, 0.8f, 0.2f, 0.0f, 0.6f, 0.0f);
    rig.frame(dl, kSceneShutter);
    j = shutter_jaws(dl, rig.c.body);
    GW_CHECK_MSG(std::fabs(j.gap[1] - H * (0.04f + 0.58f * 0.5f)) < 2.0f, "R gap with hit %g", j.gap[1]);
    GW_CHECK_MSG(std::fabs(j.gap[0] - H * (0.04f + 0.58f * 0.8f)) < 2.0f, "L gap moved %g", j.gap[0]);
}

// Mono keeps the banks together; full width parts them by 0.30 W - 6u.
GW_TEST(shutter_width_parts_the_banks) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(2, 0);
    float gap[2] = {};
    for (int pass = 0; pass < 2; ++pass) {
        w3_fresh(kSceneShutter);
        shutter_still(rig, 0.5f, 0.5f, 0.0f, 0.0f, pass ? 1.0f : 0.0f);
        const char* t = rig.texts(dl, kSceneShutter);
        GW_CHECK_MSG(std::strstr(t, pass ? "WIDE 100%" : "WIDE 0%"), "%s", t);
        const ShutterJaws j = shutter_jaws(dl, rig.c.body);
        gap[pass] = j.inner[1] - j.inner[0];
    }
    const float u = rig.c.u, W = rig.c.body.w - 20.0f * u;
    const float want = 0.30f * W - 6.0f * u;
    GW_CHECK_MSG(gap[0] < 0.05f * W, "mono gap %g", gap[0]);
    GW_CHECK_MSG(std::fabs((gap[1] - gap[0]) / want - 1.0f) < 0.05f, "wide gap %g -> %g, want +%g", gap[0], gap[1], want);
}

// A steady spectrum shows no teeth; a jump in bands 0-6 grows teeth on the outermost jaws only, and they
// close again once the region holds still.
GW_TEST(shutter_teeth_show_band_group_change) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(1, 0);
    w3_fresh(kSceneShutter);
    shutter_still(rig, 0.5f, 0.5f, 0.0f, 0.0f, 0.3f);
    for (int i = 0; i < 60; ++i) rig.frame(dl, kSceneShutter);
    GW_CHECK_MSG(shutter_jaws(dl, rig.c.body).teeth == 0, "steady tone has teeth");
    for (int b = 0; b < 7; ++b) rig.bands[b] = 0.9f;
    rig.frame(dl, kSceneShutter);
    ShutterJaws j = shutter_jaws(dl, rig.c.body);
    GW_CHECK_MSG(j.teeth == 4, "teeth polygons %d", j.teeth);   // top + bottom on each bank's group-0 jaw
    const Rect B = rig.c.body;
    int outer = 0;
    w3_walk(dl, [&](int op, int slot, const float* a, int) {
        if (op != kOpPolygon || (slot != kSlotPrimary && slot != kSlotSecondary)) return;
        const int n = static_cast<int>(a[0]);
        if (n != 5 && n != 7) return;
        const float x = a[1];
        if (x < B.x + 0.15f * B.w || x > B.right() - 0.15f * B.w) ++outer;
    });
    GW_CHECK_MSG(outer == 4, "teeth off the outer jaws: %d of 4", outer);
    for (int i = 0; i < 60; ++i) rig.frame(dl, kSceneShutter);
    GW_CHECK_MSG(shutter_jaws(dl, rig.c.body).teeth == 0, "teeth stayed after the region held still");
}
