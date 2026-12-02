// Phase 2c wave 3 scene tests (W-D): LISSAJOUS, SHUTTER, WEAVE, CONTACTS in the face's stage window.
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

const Scene* const kW3b[4] = {&kSceneLissajous, &kSceneShutter, &kSceneWeave, &kSceneContacts};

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
    for (int i = 11; i < 15; ++i) GW_CHECK_MSG(!scene_is_pending(i), "%s still a placeholder", scene_at(i).code);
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

// A seek drops the traces and the cloth (LISSAJOUS, SHUTTER, WEAVE); CONTACTS stops chattering.
GW_TEST(scenes_w3b_jumped_clears_traces) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (const Scene* sc : {&kSceneLissajous, &kSceneShutter, &kSceneWeave}) {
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
        const char* t = rig.texts(dl, *sc);
        GW_CHECK_MSG(long_polylines(dl, kScopePoints) == 0, "%s: a trace survived the seek", sc->code);
        if (sc == &kSceneLissajous) GW_CHECK_MSG(std::strstr(t, "0 TRACES") != nullptr, "%s", t);
        if (sc == &kSceneWeave) GW_CHECK_MSG(std::strstr(t, "SIDE 00%") != nullptr, "%s", t);
    }
    // CONTACTS: after a seek with no hit, every arm sits where its band puts it (no bounce left over)
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    w3_fresh(kSceneContacts);
    rig.set_state(0, 0);
    DrawList ref(kDrawListCapacity, kStringCapacity);
    for (int i = 0; i < 60 * 2 + 3; ++i) {   // ends 3 frames after a kick: the arms are still bouncing
        rig.music(static_cast<float>(i) / 60.0f, true);
        rig.frame(dl, kSceneContacts);
    }
    rig.ft.low_hit = 0.0f;
    rig.ft.jumped = true;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneContacts);
    // a fresh board on the same input (the locked grid places the planchette the same) has no bounce
    w3_fresh(kSceneContacts);
    rig.frame(ref, kSceneContacts);
    GW_CHECK_MSG(w3_same(dl, ref), "contacts still bouncing after the seek");
    // and without the seek flag the bounce would still show
    w3_fresh(kSceneContacts);
    rig.ft.jumped = false;
    rig.c.dt = 1.0f / 60.0f;
    for (int i = 0; i < 60 * 2 + 3; ++i) {
        rig.music(static_cast<float>(i) / 60.0f, true);
        rig.frame(dl, kSceneContacts);
    }
    rig.ft.low_hit = 0.0f;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneContacts);
    GW_CHECK(!w3_same(dl, ref));
}

// LISSAJOUS: mono collapses to the vertical line, anti-phase to the horizontal one, a wide mix opens.
GW_TEST(lissajous_mono_is_a_line_wide_is_open) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(0, 0);
    auto spread = [&](float* sx, float* sy) {
        *sx = *sy = 0.0f;
        w3_walk(dl, [&](int op, int, const float* a, int) {
            if (op != kOpPolyline || static_cast<int>(a[1]) != kScopePoints) return;
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            for (int i = 0; i < kScopePoints; ++i) {
                x0 = minf(x0, a[2 + 2 * i]), x1 = maxf(x1, a[2 + 2 * i]);
                y0 = minf(y0, a[3 + 2 * i]), y1 = maxf(y1, a[3 + 2 * i]);
            }
            *sx = maxf(*sx, x1 - x0);
            *sy = maxf(*sy, y1 - y0);
        });
    };
    for (int mode = 0; mode < 3; ++mode) {
        w3_fresh(kSceneLissajous);
        for (int i = 0; i < 30; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, false);
            for (int p = 0; p < kScopePoints; ++p) {
                const float l = 0.5f * std::sin(0.1f * p);
                const float r = mode == 0 ? l : (mode == 1 ? -l : 0.5f * std::cos(0.1f * p));
                for (int tr = 0; tr <= kScopeTrail; ++tr) rig.scope.points[tr][0][p] = l, rig.scope.points[tr][1][p] = r;
            }
            rig.ft.xy_gain = 1.0f;
            rig.frame(dl, kSceneLissajous);
        }
        float sx, sy;
        spread(&sx, &sy);
        if (mode == 0) GW_CHECK_MSG(sx < 1.0f && sy > 40.0f, "mono: %g x %g", sx, sy);
        if (mode == 1) GW_CHECK_MSG(sy < 1.0f && sx > 40.0f, "anti-phase: %g x %g", sx, sy);
        if (mode == 2) GW_CHECK_MSG(sx > 40.0f && sy > 40.0f, "wide: %g x %g", sx, sy);
    }
    // the locked grid stamps one ageing trace per beat: after a bar all four are there
    w3_fresh(kSceneLissajous);
    const char* t = "";
    for (int i = 0; i < 60 * 3; ++i) {
        rig.music(static_cast<float>(i) / 60.0f, true);
        t = rig.texts(dl, kSceneLissajous);
    }
    GW_CHECK_MSG(std::strstr(t, "4 TRACES / BAR 120 BPM") != nullptr, "%s", t);
    GW_CHECK_MSG(std::strstr(t, "CORR +0.40") != nullptr, "%s", t);
}

// SHUTTER: jaw length follows the band (base 0.09 + 0.37 * value of the aperture); MEAN / PEAK readout.
GW_TEST(shutter_jaw_length_is_the_band_value) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(0, 0);
    auto jaw_heights = [&](float* lo, float* hi) {
        *lo = 1e9f, *hi = 0.0f;
        int prev_slot = -1;
        w3_walk(dl, [&](int op, int slot, const float* a, int) {
            if (op != kOpPolygon || static_cast<int>(a[0]) != 6 || slot == kSlotScreen) return;
            (void)prev_slot;
            float y0 = 1e9f, y1 = -1e9f;
            for (int i = 0; i < 6; ++i) y0 = minf(y0, a[2 + 2 * i]), y1 = maxf(y1, a[2 + 2 * i]);
            *lo = minf(*lo, y1 - y0);
            *hi = maxf(*hi, y1 - y0);
        });
    };
    float h[2] = {};
    for (int pass = 0; pass < 2; ++pass) {
        w3_fresh(kSceneShutter);
        rig.music(0.2f, false);
        rig.ft.low_hit = 0.0f;
        for (int b = 0; b < kBandCount; ++b) rig.bands[b] = pass ? 1.0f : 0.0f;
        rig.frame(dl, kSceneShutter);
        float lo, hi;
        jaw_heights(&lo, &hi);
        GW_CHECK_MSG(hi - lo < 0.5f, "uniform bands, jaws differ: %g..%g", lo, hi);
        h[pass] = hi;
    }
    GW_CHECK_MSG(std::fabs(h[1] / h[0] - 0.46f / 0.09f) < 0.05f, "jaw ratio %g", h[1] / h[0]);
    for (int b = 0; b < kBandCount; ++b) rig.bands[b] = b == 20 ? 1.0f : 0.5f;
    const char* t = rig.texts(dl, kSceneShutter);
    GW_CHECK_MSG(std::strstr(t, "PEAK 20") != nullptr && std::strstr(t, "MEAN 51") != nullptr, "%s", t);
}

// WEAVE: identical channels give no side signal; opposite channels open the cloth fully.
GW_TEST(weave_side_follows_the_stereo_difference) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(2, 2);
    const char* want[2] = {"SIDE 00%", "SIDE 35%"};
    for (int mode = 0; mode < 2; ++mode) {
        w3_fresh(kSceneWeave);
        rig.music(0.1f, false);
        for (int p = 0; p < kScopePoints; ++p) {
            const float l = 0.5f * std::sin(0.2f * p);
            rig.scope.points[0][0][p] = l;
            rig.scope.points[0][1][p] = mode ? -l : l;
        }
        const char* t = rig.texts(dl, kSceneWeave);
        GW_CHECK_MSG(std::strstr(t, want[mode]) != nullptr, "mode %d: %s", mode, t);
        GW_CHECK_MSG(std::strstr(t, "CORR +0.40") != nullptr, "%s", t);
    }
}

// CONTACTS: a contact closes at 60 % of its band, not before.
GW_TEST(contacts_close_at_sixty_percent) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3Rig rig(1280.0f, 720.0f, 1.0f);
    rig.set_state(3, 1);
    w3_fresh(kSceneContacts);
    rig.music(0.1f, false);
    for (int b = 0; b < kBandCount; ++b) rig.bands[b] = b < 10 ? 0.6f : 0.59f;
    rig.bands[33] = 0.95f;
    const char* t = rig.texts(dl, kSceneContacts);
    GW_CHECK_MSG(std::strstr(t, "CLOSED 11  OPEN 32  PEAK BAND 33") != nullptr, "%s", t);
    // MANIFEST and POSSESSED: the cap glyph is stamped beside each closed contact
    for (int st : {2, 3}) {
        rig.set_state(2, st);
        rig.frame(dl, kSceneContacts);
        const int slot = archetype(2).accent_slot_base + kAccent2;
        int marks = 0;
        w3_walk(dl, [&](int op, int s, const float*, int) {
            if (op == kOpPolyline && s == slot) ++marks;
        });
        GW_CHECK_MSG(marks >= 11, "state %d: %d glyph strokes", st, marks);
    }
}
