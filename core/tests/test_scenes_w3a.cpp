// Phase 2c wave 3 scene tests (N): HEX DUMP, DESCENT, CROSSING in the face's stage window.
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

alignas(16) unsigned char w3a_mem[kSceneMemBytes];

const Scene* const kW3a[3] = {&kSceneHexDump, &kSceneDescent, &kSceneCrossing};

struct W3aRig {
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    float levels[4] = {};
    ScopeTraces scope{};
    ActivationOut act{};
    StageOut stage{};
    Features ft{};
    Frame f{};
    SceneCtx c{};
    char text[16384];
    TextBuf sink{text, 16383, 0};

    W3aRig(float w, float h, float dpr) {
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
        c.mem = w3a_mem;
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
            bands[b] = unit(0.35f + 0.6f * kick * (1.0f - x) + 0.25f * std::sin(t * 3.0f + b * 0.4f) * x);
            peaks[b] = unit(bands[b] + 0.05f);
        }
        levels[0] = levels[1] = 0.5f + 0.4f * kick;
        for (int i = 0; i < kScopePoints; ++i) {
            for (int tr = 0; tr <= kScopeTrail; ++tr) {
                scope.points[tr][0][i] = 0.9f * std::sin(0.11f * i + t * 9.0f);
                scope.points[tr][1][i] = 0.9f * std::sin(0.13f * i + t * 7.0f);
            }
        }
        scope.valid = kScopeTrail + 1;
        ft.env_l = 0.5f + 0.45f * kick;
        ft.env_r = 0.45f + 0.4f * kick;
        ft.hit_l = ft.hit_r = kick;
        ft.width = 0.5f + 0.5f * std::sin(t * 0.7f);
        ft.corr = 0.4f;
        ft.pan = 0.3f * std::sin(t);
        ft.low_hit = kick > 0.4f ? kick : 0.0f;
        ft.low_hold = 0.5f + 0.3f * kick;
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
void w3a_walk(const DrawList& dl, Fn fn) {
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

float w3a_bx = 0.0f, w3a_by = 0.0f;
int w3a_bop = -1;

bool w3a_inside(const DrawList& dl, Rect B, float slack) {
    bool ok = true;
    w3a_walk(dl, [&](int op, int, const float* a, int argc) {
        auto pt = [&](float x, float y) {
            if (x < B.x - slack || x > B.right() + slack || y < B.y - slack || y > B.bottom() + slack) {
                if (ok) w3a_bx = x, w3a_by = y, w3a_bop = op;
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

bool w3a_same(const DrawList& a, const DrawList& b) {
    return a.length() == b.length() && std::memcmp(a.data(), b.data(), sizeof(float) * a.length()) == 0;
}

void w3a_fresh(const Scene& sc) {
    std::memset(w3a_mem, 0, sizeof(w3a_mem));
    sc.reset(w3a_mem);
}

// Horizontal half-extent around cx of all polylines drawn in the given slots.
float poly_extent(const DrawList& dl, int s0, int s1, float cx) {
    float e = 0.0f;
    w3a_walk(dl, [&](int op, int slot, const float* a, int argc) {
        if (op != kOpPolyline || (slot != s0 && slot != s1)) return;
        for (int j = 2; j + 1 < argc; j += 2) e = std::fmax(e, std::fabs(a[j] - cx));
    });
    return e;
}

// Polylines of exactly n points (CROSSING traces) and the widest one's half-width.
int traces(const DrawList& dl, int n, float cx, float* widest) {
    int count = 0;
    float w = 0.0f;
    w3a_walk(dl, [&](int op, int, const float* a, int argc) {
        if (op != kOpPolyline || static_cast<int>(a[1]) != n) return;
        ++count;
        float e = 0.0f;
        for (int j = 2; j + 1 < argc; j += 2) e = std::fmax(e, std::fabs(a[j] - cx));
        w = std::fmax(w, e);
    });
    if (widest) *widest = w;
    return count;
}

void run(W3aRig& rig, DrawList& dl, const Scene& sc, int frames, bool lock, float t0 = 0.0f) {
    for (int i = 0; i < frames; ++i) {
        rig.music(t0 + static_cast<float>(i) / 60.0f, lock);
        rig.frame(dl, sc);
    }
}

}  // namespace

GW_TEST(scenes_w3a_capacity_at_2560x1440_every_archetype_and_state) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3aRig rig(2560.0f, 1440.0f, 1.0f);
    for (int i = 8; i < 11; ++i) GW_CHECK_MSG(!scene_is_pending(i), "%s still a placeholder", scene_at(i).code);
    for (const Scene* sc : kW3a) {
        for (int arch = 0; arch < kArchetypeCount; ++arch) {
            for (int st = 0; st < 4; ++st) {
                w3a_fresh(*sc);
                rig.set_state(arch, st);
                int max_len = 0;
                long long before = 0;
                for (int i = 0; i < 60 * 8; ++i) {
                    if (i == 60) before = allocation_count();
                    rig.music(static_cast<float>(i) / 60.0f, i > 200);
                    rig.frame(dl, *sc);
                    GW_CHECK(dl.overflow_count() == 0);
                    max_len = dl.length() > max_len ? dl.length() : max_len;
                }
                GW_CHECK_MSG(allocation_count() == before, "%s allocated", sc->code);
                GW_CHECK_MSG(max_len < kDrawListCapacity / 3, "%s C-0%d state %d: %d floats", sc->code, arch + 1, st,
                             max_len);
            }
        }
    }
}

GW_TEST(scenes_w3a_draw_nothing_outside_the_window) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const float sizes[3][3] = {{1280.0f, 720.0f, 1.0f}, {1280.0f, 720.0f, 2.0f}, {2560.0f, 1440.0f, 1.0f}};
    for (const auto& sz : sizes) {
        W3aRig rig(sz[0], sz[1], sz[2]);
        for (const Scene* sc : kW3a) {
            for (int arch = 0; arch < kArchetypeCount; ++arch) {
                for (int st = 0; st < 4; ++st) {
                    w3a_fresh(*sc);
                    rig.set_state(arch, st);
                    bool ok = true;
                    int bad = -1;
                    for (int i = 0; i < 60 * 5 && ok; ++i) {
                        rig.music(static_cast<float>(i) / 60.0f, i > 100);
                        if (i % 40 == 7) rig.ft.corr = -1.0f;   // shafts fully open
                        rig.frame(dl, *sc);
                        ok = w3a_inside(dl, rig.c.body, 2.0f);
                        if (!ok) bad = i;
                    }
                    GW_CHECK_MSG(ok, "%s %gx%g@%g C-0%d state %d frame %d op %d at %.1f,%.1f body %.1f,%.1f..%.1f,%.1f",
                                 sc->code, sz[0], sz[1], sz[2], arch + 1, st, bad, w3a_bop, w3a_bx, w3a_by,
                                 rig.c.body.x, rig.c.body.y, rig.c.body.right(), rig.c.body.bottom());
                }
            }
        }
    }
}

GW_TEST(scenes_w3a_freeze_when_paused) {
    DrawList a(kDrawListCapacity, kStringCapacity), b(kDrawListCapacity, kStringCapacity);
    for (const Scene* sc : kW3a) {
        for (int st : {0, 3}) {
            for (bool lock : {false, true}) {
                W3aRig rig(1280.0f, 720.0f, 1.0f);
                w3a_fresh(*sc);
                rig.set_state(2, st);
                run(rig, a, *sc, 60 * 3, lock);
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
                GW_CHECK_MSG(w3a_same(a, b), "%s state %d lock %d moved while paused", sc->code, st, lock ? 1 : 0);
            }
        }
    }
}

GW_TEST(scenes_w3a_jumped_clears_histories) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    {   // HEX DUMP: the wall empties
        W3aRig rig(1280.0f, 720.0f, 1.0f);
        w3a_fresh(kSceneHexDump);
        rig.set_state(0, 0);
        run(rig, dl, kSceneHexDump, 60 * 3, false);
        const char* t = rig.texts(dl, kSceneHexDump);
        GW_CHECK_MSG(std::strstr(t, "HIST 0.0 S") == nullptr, "%s", t);
        rig.ft.jumped = true;
        rig.c.dt = 0.0f;
        t = rig.texts(dl, kSceneHexDump);
        GW_CHECK_MSG(std::strstr(t, "HIST 0.0 S") != nullptr, "%s", t);
    }
    {   // DESCENT: a loud past no longer widens the coils once the shaft is cleared
        W3aRig rig(1280.0f, 720.0f, 1.0f);
        w3a_fresh(kSceneDescent);
        rig.set_state(0, 0);
        for (int i = 0; i < 60 * 3; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, false);
            rig.ft.env_l = rig.ft.env_r = 1.0f;
            rig.frame(dl, kSceneDescent);
        }
        rig.ft.env_l = rig.ft.env_r = 0.0f;
        rig.levels[0] = rig.levels[1] = 0.0f;
        rig.c.dt = 0.0f;
        rig.frame(dl, kSceneDescent);
        const float cx = rig.c.body.cx();
        const float before = poly_extent(dl, kSlotPrimary, kSlotSecondary, cx);
        rig.ft.jumped = true;
        rig.frame(dl, kSceneDescent);
        const float after = poly_extent(dl, kSlotPrimary, kSlotSecondary, cx);
        GW_CHECK_MSG(after < before - 8.0f * rig.c.u, "extent %.1f -> %.1f", before, after);
    }
    {   // CROSSING: only the nearest (live) trace survives, the echoes are gone
        W3aRig rig(1280.0f, 720.0f, 1.0f);
        w3a_fresh(kSceneCrossing);
        rig.set_state(0, 0);
        run(rig, dl, kSceneCrossing, 60 * 12, false);
        const int n0 = traces(dl, kScopePoints + 1, rig.c.body.cx(), nullptr);
        GW_CHECK_MSG(n0 >= 2, "%d traces before the seek", n0);
        rig.ft.jumped = true;
        rig.c.dt = 0.0f;
        const char* t = rig.texts(dl, kSceneCrossing);
        const int n1 = traces(dl, kScopePoints + 1, rig.c.body.cx(), nullptr);
        GW_CHECK_MSG(n1 == 1, "%d traces after the seek", n1);
        GW_CHECK_MSG(std::strstr(t, "ECHO 0") != nullptr, "%s", t);
    }
}

// HEX DUMP: a channel at 0.5 prints 0x80 and nothing else; locked downbeats carry the bar number.
GW_TEST(scenes_w3a_hex_dump_prints_channel_values_and_bars) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3aRig rig(1280.0f, 720.0f, 1.0f);
    w3a_fresh(kSceneHexDump);
    rig.set_state(1, 1);
    for (int i = 0; i < 60; ++i) {
        rig.music(static_cast<float>(i) / 60.0f, false);
        for (int b = 0; b < kBandCount; ++b) rig.bands[b] = (b >= 12 && b <= 17) ? 0.5f : 0.0f;
        rig.frame(dl, kSceneHexDump);
    }
    const char* t = rig.texts(dl, kSceneHexDump);
    GW_CHECK_MSG(std::strstr(t, "\n80\n") != nullptr, "%s", t);
    GW_CHECK_MSG(std::strstr(t, "\nFF\n") == nullptr && std::strstr(t, "\n7F\n") == nullptr, "%s", t);
    w3a_fresh(kSceneHexDump);
    run(rig, dl, kSceneHexDump, 270, true);   // the bar-2 downbeat (4.0 s) is ~6 rows behind the playhead
    t = rig.texts(dl, kSceneHexDump);
    GW_CHECK_MSG(std::strstr(t, "\n002\n") != nullptr, "%s", t);
}

// DESCENT: wide stereo (corr -1) opens the two shafts further apart than mono (corr 1).
GW_TEST(scenes_w3a_descent_shafts_open_with_one_minus_corr) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    float ext[2] = {0.0f, 0.0f};
    for (int w = 0; w < 2; ++w) {
        W3aRig rig(1280.0f, 720.0f, 1.0f);
        w3a_fresh(kSceneDescent);
        rig.set_state(0, 0);
        for (int i = 0; i < 60 * 2; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, false);
            rig.ft.corr = w ? -1.0f : 1.0f;
            rig.frame(dl, kSceneDescent);
        }
        ext[w] = poly_extent(dl, kSlotPrimary, kSlotSecondary, rig.c.body.cx());
        const char* t = rig.texts(dl, kSceneDescent);
        GW_CHECK_MSG(std::strstr(t, w ? "OPEN 100%" : "OPEN 00%") != nullptr, "%s", t);
    }
    GW_CHECK_MSG(ext[1] > ext[0] + 30.0f, "mono %.1f wide %.1f", ext[0], ext[1]);
}

// CROSSING: the nearest gate reads the live waveform: a positive signal pulls its trace in, a negative one out.
GW_TEST(scenes_w3a_crossing_nearest_gate_reads_live_pcm) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    W3aRig rig(1280.0f, 720.0f, 1.0f);
    w3a_fresh(kSceneCrossing);
    rig.set_state(3, 2);
    run(rig, dl, kSceneCrossing, 60 * 3, false);
    rig.f.state = 2;
    rig.ft.playing = false;
    float w[2];
    for (int s = 0; s < 2; ++s) {
        for (int i = 0; i < kScopePoints; ++i) rig.scope.points[0][0][i] = rig.scope.points[0][1][i] = s ? -0.8f : 0.8f;
        rig.frame(dl, kSceneCrossing);
        traces(dl, kScopePoints + 1, rig.c.body.cx(), &w[s]);
    }
    GW_CHECK_MSG(w[1] > w[0] * 1.1f, "+0.8 %.1f  -0.8 %.1f", w[0], w[1]);
}
