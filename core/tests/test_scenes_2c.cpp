// Phase 2c scene tests (P-C): all eight stage-window scenes in the face window. Capacity at 2560x1440 for
// every archetype and state, body containment, freeze on pause, trails cleared on a seek (jumped), and the
// beat-grid answers once the tempo is locked.
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"
#include "test.h"

using namespace grwave;
using grwave_test::allocation_count;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];

const Scene* const kAll[8] = {&kSceneTelemetry, &kSceneCandleCircle, &kSceneProcession, &kScenePolygraph,
                              &kSceneEmfSweep,  &kSceneGate,         &kSceneEvpRecorder, &kSceneSpectralRecord};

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

    // The face's stage window (layouts/face.h kWindow = 92, 45, 776 x 303 units) at w x h.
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
        c.mem = g_mem;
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
    // Busy synthetic music at 120 BPM: kick every beat, hats, wide stereo, scope sines. lock = tempo locked.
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
        levels[2] = levels[3] = 0.9f;
        for (int i = 0; i < kScopePoints; ++i) {
            const float a = 0.6f * std::sin(0.11f * i + t * 9.0f);
            for (int tr = 0; tr <= kScopeTrail; ++tr) {
                scope.points[tr][0][i] = a;
                scope.points[tr][1][i] = 0.7f * std::sin(0.13f * i + t * 7.0f);
            }
        }
        scope.valid = kScopeTrail + 1;
        ft.rms_l = ft.rms_r = 0.4f + 0.4f * kick;
        ft.crest = 0.6f;
        ft.low = unit(0.2f + 0.8f * kick);
        ft.mid = 0.5f + 0.3f * std::sin(t * 1.3f);
        ft.high = 0.5f + 0.5f * std::sin(t * 7.0f);
        ft.onset = kick;
        ft.beat = ph < 1.0f / 60.0f;
        ft.flux = std::fmod(t, 2.0f) < 0.1f ? 0.9f : 0.2f;
        ft.centroid = 0.5f + 0.3f * std::sin(t);
        ft.width = 0.5f + 0.5f * std::sin(t * 0.7f);
        ft.pan = std::sin(t * 0.5f);
        ft.corr = 0.4f;
        ft.low_hit = kick > 0.4f ? kick : 0.0f;
        ft.low_hold = 0.5f + 0.3f * kick;
        ft.env_l = 0.6f + 0.3f * kick;
        ft.env_r = 0.5f + 0.2f * kick;
        ft.env_peak_l = ft.env_peak_r = 0.9f;
        ft.clip_l = std::fmod(t, 3.0f) < 1.0f;
        ft.xy_gain = 1.4f;
        ft.playing = f.state == 1;
        ft.jumped = false;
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
        f.energy = 0.8f;
        f.time_s = t;
        f.position_s = t;
        c.look.time = t;
    }
    void frame(DrawList& dl, const Scene& sc) {
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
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

float g_bx = 0.0f, g_by = 0.0f;
int g_bop = -1;

bool inside(const DrawList& dl, Rect B, float slack) {
    bool ok = true;
    bool clipped = false;   // a clip inside the body is active: the painter discards anything outside it
    walk(dl, [&](int op, int, const float* a, int argc) {
        if (op == kOpClipReset) clipped = false;
        if (op == kOpClipRect)
            clipped = a[0] >= B.x - slack && a[1] >= B.y - slack && a[0] + a[2] <= B.right() + slack &&
                      a[1] + a[3] <= B.bottom() + slack && (a[2] < B.w - 4.0f || a[3] < B.h - 4.0f);
        if (clipped) return;
        auto pt = [&](float x, float y) {
            if (x < B.x - slack || x > B.right() + slack || y < B.y - slack || y > B.bottom() + slack) {
                if (ok) g_bx = x, g_by = y, g_bop = op;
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

bool same(const DrawList& a, const DrawList& b) {
    return a.length() == b.length() && std::memcmp(a.data(), b.data(), sizeof(float) * a.length()) == 0;
}

}  // namespace

GW_TEST(scenes_2c_capacity_at_2560x1440_every_archetype_and_state) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(2560.0f, 1440.0f, 1.0f);
    for (const Scene* sc : kAll) {
        for (int arch = 0; arch < kArchetypeCount; ++arch) {
            for (int st = 0; st < 4; ++st) {
                std::memset(g_mem, 0, sizeof(g_mem));
                sc->reset(g_mem);
                rig.set_state(arch, st);
                int max_len = 0, max_str = 0;
                long long before = 0;
                for (int i = 0; i < 60 * 12; ++i) {
                    if (i == 60) before = allocation_count();
                    rig.music(static_cast<float>(i) / 60.0f, i > 240);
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

GW_TEST(scenes_2c_draw_nothing_outside_the_window) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const float sizes[3][3] = {{1280.0f, 720.0f, 1.0f}, {1280.0f, 720.0f, 2.0f}, {1920.0f, 1080.0f, 1.0f}};
    for (const auto& sz : sizes) {
        Rig rig(sz[0], sz[1], sz[2]);
        for (const Scene* sc : kAll) {
            for (int st = 0; st < 4; ++st) {
                std::memset(g_mem, 0, sizeof(g_mem));
                sc->reset(g_mem);
                rig.set_state(st, st);
                bool ok = true;
                int bad = -1;
                for (int i = 0; i < 60 * 8 && ok; ++i) {
                    rig.music(static_cast<float>(i) / 60.0f, i > 200);
                    rig.frame(dl, *sc);
                    ok = inside(dl, rig.c.body, 2.0f);
                    if (!ok) bad = i;
                }
                GW_CHECK_MSG(ok, "%s %gx%g@%g state %d frame %d op %d at %.1f,%.1f body %.1f,%.1f..%.1f,%.1f", sc->code,
                             sz[0], sz[1], sz[2], st, bad, g_bop, g_bx, g_by, rig.c.body.x, rig.c.body.y,
                             rig.c.body.right(), rig.c.body.bottom());
            }
        }
    }
}

// Paused: the picture holds still even while the ambient clocks (time_s, look.time) keep running.
GW_TEST(scenes_2c_freeze_when_paused) {
    DrawList a(kDrawListCapacity, kStringCapacity), b(kDrawListCapacity, kStringCapacity);
    for (const Scene* sc : kAll) {
        for (int st : {0, 3}) {
            Rig rig(1280.0f, 720.0f, 1.0f);
            std::memset(g_mem, 0, sizeof(g_mem));
            sc->reset(g_mem);
            rig.set_state(2, st);
            for (int i = 0; i < 60 * 4; ++i) {
                rig.music(static_cast<float>(i) / 60.0f, i > 120);
                rig.frame(a, *sc);
            }
            rig.f.state = 2;
            rig.ft.playing = false;
            rig.ft.beat = rig.ft.downbeat = false;
            rig.frame(a, *sc);   // first paused frame (transport words may change once)
            rig.f.time_s += 0.5f;
            rig.c.look.time += 0.5f;
            rig.frame(a, *sc);
            rig.f.time_s += 0.5f;
            rig.c.look.time += 0.5f;
            rig.frame(b, *sc);
            GW_CHECK_MSG(same(a, b), "%s state %d moved while paused (%d vs %d floats)", sc->code, st, a.length(),
                         b.length());
        }
    }
}

// A seek clears the trails: the history readouts restart, the paper is blank. PROCESSION is a function of the
// track position (final wave): after a seek to 30 s, unlocked, the parade is re-placed with 30 / 1.5 = 20 marchers.
GW_TEST(scenes_2c_jumped_clears_trails) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    struct Expect { const Scene* sc; const char* text; };
    const Expect ex[3] = {{&kSceneSpectralRecord, "RECORD 0.0 S"}, {&kSceneProcession, "MARCHERS 20"},
                          {&kScenePolygraph, "ANOMALIES"}};
    for (const Expect& e : ex) {
        Rig rig(1280.0f, 720.0f, 1.0f);
        std::memset(g_mem, 0, sizeof(g_mem));
        e.sc->reset(g_mem);
        rig.set_state(1, 2);
        for (int i = 0; i < 60 * 6; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, false);
            rig.frame(dl, *e.sc);
        }
        rig.music(30.0f, false);
        rig.ft.jumped = true;
        rig.ft.beat = false;
        rig.sink.len = 0;
        rig.f.text_sink = &rig.sink;
        rig.c.dt = 0.0f;
        rig.frame(dl, *e.sc);
        rig.text[rig.sink.len] = '\0';
        GW_CHECK_MSG(std::strstr(rig.text, e.text) != nullptr, "%s after seek: %s", e.sc->code, rig.text);
        if (e.sc == &kScenePolygraph) {   // no pen trace longer than the live tip
            int longest = 0;
            walk(dl, [&](int op, int, const float* a, int) {
                if (op == kOpPolyline && static_cast<int>(a[1]) > longest) longest = static_cast<int>(a[1]);
            });
            GW_CHECK_MSG(longest < 64, "polygraph trace of %d points survived the seek", longest);
        }
    }
    // EMF: no phosphor blips survive (blips are kSlotPrimary DOTS in DORMANT)
    Rig rig(1280.0f, 720.0f, 1.0f);
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEmfSweep.reset(g_mem);
    rig.set_state(0, 0);
    for (int i = 0; i < 60 * 6; ++i) {
        rig.music(static_cast<float>(i) / 60.0f, false);
        rig.frame(dl, kSceneEmfSweep);
    }
    rig.ft.jumped = true;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneEmfSweep);
    int blips = 0;
    walk(dl, [&](int op, int slot, const float* a, int) {
        if (op == kOpDots && slot == kSlotPrimary) blips += static_cast<int>(a[1]);
    });
    GW_CHECK_MSG(blips == 0, "%d EMF blips survived the seek", blips);
}

// Tempo locked at 120 BPM: EMF sweeps one revolution per bar (0.5 rps), polygraph rules numbered bar lines,
// procession steps on the beat.
GW_TEST(scenes_2c_answer_the_locked_beat_grid) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const Scene* sc[3] = {&kSceneEmfSweep, &kScenePolygraph, &kSceneProcession};
    const char* want[3] = {"SWEEP 0.50 RPS 1/BAR", "120 BPM", "STEP ON BEAT"};
    for (int k = 0; k < 3; ++k) {
        Rig rig(1280.0f, 720.0f, 1.0f);
        std::memset(g_mem, 0, sizeof(g_mem));
        sc[k]->reset(g_mem);
        rig.set_state(0, 1);
        for (int i = 0; i < 60 * 10; ++i) {
            rig.music(static_cast<float>(i) / 60.0f, true);
            rig.sink.len = 0;
            rig.f.text_sink = &rig.sink;
            rig.frame(dl, *sc[k]);
        }
        rig.text[rig.sink.len] = '\0';
        GW_CHECK_MSG(std::strstr(rig.text, want[k]) != nullptr, "%s: %s", sc[k]->code, rig.text);
        if (sc[k] == &kScenePolygraph) GW_CHECK_MSG(std::strstr(rig.text, "004") != nullptr, "no bar number: %s", rig.text);
    }
}

// EVP RECORDER: each low hit prints a take mark that rides the tape (DORMANT: kSlotWarn lines are only the
// marks); a seek erases them. The counter is reel turns, never the play time the face already shows.
GW_TEST(evp_take_marks_ride_the_tape_and_a_seek_erases_them) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(1280.0f, 720.0f, 1.0f);
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEvpRecorder.reset(g_mem);
    rig.set_state(0, 0);
    auto marks = [&]() {
        int n = 0;
        walk(dl, [&](int op, int slot, const float*, int) {
            if (op == kOpLine && slot == kSlotWarn) ++n;
        });
        return n;
    };
    for (int i = 0; i < 60 * 3; ++i) {
        rig.music(static_cast<float>(i) / 60.0f, true);
        rig.sink.len = 0;
        rig.f.text_sink = &rig.sink;
        rig.frame(dl, kSceneEvpRecorder);
    }
    rig.text[rig.sink.len] = '\0';
    GW_CHECK_MSG(std::strstr(rig.text, "EVP // COUNTER") != nullptr, "%s", rig.text);
    GW_CHECK_MSG(std::strstr(rig.text, "TAPE TIME") == nullptr, "%s", rig.text);
    const int before = marks();
    GW_CHECK_MSG(before >= 2, "only %d take marks after 6 kicks", before);
    rig.ft.jumped = true;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneEvpRecorder);
    GW_CHECK_MSG(marks() == 0, "%d take marks survived the seek", marks());
}

// kit::Kick: one event per kick on a dense master whose low_hit never falls to zero, no re-fire while the
// hit stays high, held through a pause, cleared on a seek.
GW_TEST(scenes_2c_kick_event_fires_once_per_kick_on_a_dense_master) {
    kit::Kick kk{};
    kit::Music m;
    m.playing = true;
    m.dt = 1.0f / 60.0f;
    int fired = 0;
    for (int i = 0; i < 120; ++i) {   // 2 s at 120 BPM: hit swings 0.55 .. 1.0, never below kKickOn
        const float ph = std::fmod(static_cast<float>(i) / 60.0f, 0.5f);
        m.hit = 0.55f + 0.45f * std::exp(-ph / 0.06f);
        kk.step(m);
        fired += kk.fired;
    }
    GW_CHECK_MSG(fired == 4, "%d kicks fired for 4 beats", fired);
    m.hit = 0.9f;   // a held hit fires once, then no flicker
    fired = 0;
    for (int i = 0; i < 60; ++i) fired += (kk.step(m), kk.fired);
    GW_CHECK_MSG(fired == 1, "%d fires on a held hit", fired);
    const float held = kk.value();
    m.dt = 0.0f;   // paused
    kk.step(m);
    GW_CHECK(kk.value() == held);
    m.jumped = true;   // seek
    kk.step(m);
    GW_CHECK(kk.value() == 0.0f && !kk.fired);
}
