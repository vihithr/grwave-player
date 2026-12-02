// Scenes S-03 PROCESSION, S-04 POLYGRAPH, S-05 EMF SWEEP: capacity, value mapping, readouts.
// The scenes are driven directly with synthetic Frames and Features (no grwave_ctx needed).
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "test.h"

using namespace grwave;
using grwave_test::allocation_count;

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
        f.sample_rate = 44100;
        f.state = 1;
        f.dpr = dpr;
        f.act = &act;
        f.stage = &stage;
        f.feat = &ft;
        ft.band = bands;
        const float u = w / 960.0f;
        c.u = u;
        // the face's stage window (layouts/face.h kWindow, 776 x 303 units at 92, 45)
        c.body = Rect{92.0f * u, 45.0f * u, 776.0f * u, 303.0f * u};
        c.clip = c.body;
        (void)h;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = g_mem;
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
    // A busy synthetic track: kick every 0.5 s, hats, a flux spike every 2 s.
    void music(float t) {
        const float ph = std::fmod(t, 0.5f);
        const bool hit = ph < 1.0f / 60.0f;
        const float kick = std::exp(-ph / 0.12f);
        for (int b = 0; b < kBandCount; ++b) {
            const float x = static_cast<float>(b) / (kBandCount - 1);
            bands[b] = unit(0.35f + 0.5f * kick * (1.0f - x) + 0.25f * std::sin(t * 3.0f + b * 0.4f) * x);
            peaks[b] = unit(bands[b] + 0.05f);
        }
        ft.rms_l = ft.rms_r = 0.4f + 0.4f * kick;
        ft.crest = 0.6f;
        ft.low = unit(0.2f + 0.8f * kick);
        ft.mid = 0.5f + 0.3f * std::sin(t * 1.3f);
        ft.high = 0.5f + 0.5f * std::sin(t * 7.0f);
        ft.onset = kick;
        ft.beat = hit;
        ft.flux = std::fmod(t, 2.0f) < 0.1f ? 0.9f : 0.2f;
        ft.centroid = 0.5f + 0.3f * std::sin(t);
        f.time_s = t;
        c.look.time = t;
    }
};

const Scene* const kScenes[3] = {&kSceneProcession, &kScenePolygraph, &kSceneEmfSweep};

// Walks the draw list; calls fn(op, slot, args, argc) with the colour slot in effect.
template <typename Fn>
void walk(const DrawList& dl, Fn fn) {
    const float* d = dl.data();
    int i = 2;
    int slot = -1;
    while (i + 1 < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        if (op == kOpSetColor) slot = static_cast<int>(d[i + 2]);
        fn(op, slot, d + i + 2, argc);
        i += 2 + argc;
    }
}

}  // namespace

GW_TEST(scenes_pce_fit_capacity_without_allocation_at_2560x1440) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(2560.0f, 1440.0f, 1.0f);
    for (const Scene* sc : kScenes) {
        for (int arch = 0; arch < kArchetypeCount; ++arch) {
            for (int st = 0; st < 4; ++st) {
                std::memset(g_mem, 0, sizeof(g_mem));
                sc->reset(g_mem);
                rig.set_state(arch, st);
                int max_len = 0, max_str = 0;
                long long before = 0;
                for (int i = 0; i < 60 * 24; ++i) {
                    if (i == 60) before = allocation_count();
                    rig.music(static_cast<float>(i) / 60.0f);
                    dl.begin();
                    sc->build(dl, rig.f, rig.c);
                    dl.end();
                    GW_CHECK(dl.overflow_count() == 0);
                    max_len = dl.length() > max_len ? dl.length() : max_len;
                    max_str = dl.strings_length() > max_str ? dl.strings_length() : max_str;
                }
                GW_CHECK_MSG(allocation_count() == before, "%s allocated", sc->code);
                // A scene leaves at least half the list to the stage, HUD and a cut crossfade.
                GW_CHECK_MSG(max_len < kDrawListCapacity / 3, "%s C-0%d state %d: %d floats", sc->code, arch + 1, st,
                             max_len);
                GW_CHECK(max_str < kStringCapacity / 2);
            }
        }
    }
}

GW_TEST(emf_blip_bearing_is_band_index_and_distance_is_value) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(960.0f, 540.0f, 1.0f);
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEmfSweep.reset(g_mem);
    rig.set_state(0, 0);
    const int b1 = 5, b2 = 30;
    for (int i = 0; i < 60 * 12; ++i) {   // > one revolution at the slowest sweep
        rig.bands[b1] = 0.8f;
        rig.bands[b2] = 0.4f;
        rig.ft.rms_l = rig.ft.rms_r = 0.5f;
        dl.begin();
        kSceneEmfSweep.build(dl, rig.f, rig.c);
        dl.end();
    }
    // The disc centre is at body.cx, body.y + 0.47 * body.h (emf_sweep.cpp).
    const float cx = rig.c.body.cx(), cy = rig.c.body.y + 0.47f * rig.c.body.h;
    float d1 = -1.0f, d2 = -1.0f;
    bool bearing_ok = true;
    walk(dl, [&](int op, int slot, const float* a, int argc) {
        if (op != kOpDots || slot != kSlotPrimary) return;
        const int n = static_cast<int>(a[1]);
        for (int j = 0; j < n && 2 + 2 * j + 1 < argc; ++j) {
            const float x = a[2 + 2 * j] - cx, y = a[3 + 2 * j] - cy;
            const float d = std::sqrt(x * x + y * y);
            float br = std::atan2(x, -y);
            if (br < 0.0f) br += kTau;
            const int b = static_cast<int>(br / kTau * kBandCount);
            if (b == b1) d1 = d;
            else if (b == b2) d2 = d;
            else bearing_ok = false;
        }
    });
    GW_CHECK(bearing_ok);
    GW_CHECK_MSG(d1 > 0.0f && d2 > 0.0f && std::fabs(d1 / d2 - 2.0f) < 0.01f, "d1 %f d2 %f", d1, d2);
}

GW_TEST(polygraph_pen_deflection_is_linear_in_value_over_the_lane) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(960.0f, 540.0f, 1.0f);
    rig.set_state(2, 0);
    float tip[3][4] = {};
    const float vs[3] = {0.0f, 0.5f, 1.0f};
    for (int k = 0; k < 3; ++k) {
        std::memset(g_mem, 0, sizeof(g_mem));
        kScenePolygraph.reset(g_mem);
        rig.ft.low = rig.ft.mid = rig.ft.high = rig.ft.onset = vs[k];
        rig.ft.flux = 0.0f;
        for (int i = 0; i < 6; ++i) {   // enough frames for one paper sample behind the live tip
            dl.begin();
            kScenePolygraph.build(dl, rig.f, rig.c);
            dl.end();
        }
        int lane = 0;
        walk(dl, [&](int op, int slot, const float* a, int) {   // first point of each ink trace = pen tip
            if (op == kOpPolyline && slot == kSlotInk && lane < 4) tip[k][lane++] = a[3];
        });
        GW_CHECK(lane == 4);
    }
    for (int p = 0; p < 4; ++p) {
        GW_CHECK(tip[2][p] < tip[0][p]);   // larger value = higher on the paper
        GW_CHECK(std::fabs(tip[1][p] - 0.5f * (tip[0][p] + tip[2][p])) < 0.01f);
    }
    // lanes do not overlap: full deflection of pen p+1 stays below pen p's baseline
    for (int p = 0; p < 3; ++p) GW_CHECK(tip[2][p + 1] > tip[0][p]);
}

// ANOMALY / ENTITY CONFIRMED stamps: the text stays inside its box, boxes never overlap each other and
// no pen trace point lies under a box. Stamp boxes are the scene's kSlotScreen polygons; the DOTS
// records drawn after a box (until the next polygon or trace) are its text.
GW_TEST(polygraph_stamps_fit_their_text_and_never_cover_traces_or_each_other) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    struct Size { float w, h, dpr; };
    const Size sizes[4] = {{960.0f, 540.0f, 1.0f}, {1280.0f, 720.0f, 1.0f}, {1280.0f, 720.0f, 2.0f},
                           {2560.0f, 1440.0f, 1.0f}};
    struct Box { float x0, y0, x1, y1; };
    // Seal glyphs and box outlines are shorter polylines; after 2 s each trace is longer than this.
    const int glyph_max_points = 64;
    int boxes_seen = 0;
    for (const Size& sz : sizes) {
        for (int st = 0; st < 4; ++st) {
            Rig rig(sz.w, sz.h, sz.dpr);
            std::memset(g_mem, 0, sizeof(g_mem));
            kScenePolygraph.reset(g_mem);
            rig.set_state(st, st);   // a different archetype per state
            for (int i = 0; i < 60 * 40; ++i) {
                const float t = static_cast<float>(i) / 60.0f;
                rig.music(t);
                rig.ft.flux = std::fmod(t, 1.0f) < 0.1f ? 0.9f : 0.2f;   // an anomaly about every second
                dl.begin();
                kScenePolygraph.build(dl, rig.f, rig.c);
                dl.end();
                if (i < 120 || i % 6 != 0) continue;
                Box box[64];
                int nb = 0, cur = -1;
                bool text_in = true, traces_clear = true;
                static float trace_xy[2 * 4 * 1040];   // four traces of up to kHist + 2 points
                int nt = 0;
                walk(dl, [&](int op, int slot, const float* a, int argc) {
                    if (op == kOpPolygon) {
                        cur = -1;
                        if (slot != kSlotScreen || nb >= 64) return;
                        Box b{1e9f, 1e9f, -1e9f, -1e9f};
                        for (int j = 1; j + 1 < argc; j += 2) {
                            b.x0 = std::fmin(b.x0, a[j]), b.x1 = std::fmax(b.x1, a[j]);
                            b.y0 = std::fmin(b.y0, a[j + 1]), b.y1 = std::fmax(b.y1, a[j + 1]);
                        }
                        box[nb] = b;
                        cur = nb++;
                    } else if (op == kOpPolyline && static_cast<int>(a[1]) > glyph_max_points) {   // a pen trace
                        cur = -1;
                        for (int j = 2; j + 1 < argc && nt < 4 * 1040; j += 2, ++nt) {
                            trace_xy[2 * nt] = a[j];
                            trace_xy[2 * nt + 1] = a[j + 1];
                        }
                    } else if (op == kOpDots && cur >= 0) {
                        const Box& b = box[cur];
                        const float h = 0.5f * a[0];
                        for (int j = 2; j + 1 < argc; j += 2)
                            if (a[j] - h < b.x0 || a[j] + h > b.x1 || a[j + 1] - h < b.y0 || a[j + 1] + h > b.y1)
                                text_in = false;
                    }
                });
                bool apart = true;
                for (int p = 0; p < nb; ++p) {
                    for (int q = p + 1; q < nb; ++q)
                        if (box[p].x0 < box[q].x1 && box[q].x0 < box[p].x1 && box[p].y0 < box[q].y1 &&
                            box[q].y0 < box[p].y1)
                            apart = false;
                    for (int j = 0; j < nt; ++j) {
                        const float x = trace_xy[2 * j], y = trace_xy[2 * j + 1];
                        if (x > box[p].x0 && x < box[p].x1 && y > box[p].y0 && y < box[p].y1) traces_clear = false;
                    }
                }
                boxes_seen += nb;
                GW_CHECK_MSG(text_in && apart && traces_clear, "%gx%g@%g state %d frame %d: text %d apart %d clear %d",
                             sz.w, sz.h, sz.dpr, st, i, text_in, apart, traces_clear);
                if (!(text_in && apart && traces_clear)) break;
            }
        }
    }
    GW_CHECK_MSG(boxes_seen > 100, "only %d stamp boxes drawn", boxes_seen);
}

GW_TEST(procession_beats_release_marchers_and_flux_sets_pace) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (int busy = 0; busy < 2; ++busy) {
        Rig rig(960.0f, 540.0f, 1.0f);
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneProcession.reset(g_mem);
        rig.set_state(1, 2);
        for (int i = 0; i < 60 * 8; ++i) {
            rig.music(static_cast<float>(i) / 60.0f);
            rig.ft.flux = busy ? 1.0f : 0.0f;
            rig.sink.len = 0;
            rig.f.text_sink = &rig.sink;
            dl.begin();
            kSceneProcession.build(dl, rig.f, rig.c);
            dl.end();
        }
        rig.text[rig.sink.len] = '\0';
        const char* m = std::strstr(rig.text, "MARCHERS ");
        GW_CHECK(m != nullptr);
        if (!m) continue;
        const int marchers = std::atoi(m + 9);
        GW_CHECK_MSG(marchers >= (busy ? 4 : 1), "busy %d marchers %d", busy, marchers);
        const char* p = std::strstr(m, "PACE ");
        GW_CHECK(p != nullptr);
        if (!p) continue;
        const float pace = static_cast<float>(std::atof(p + 5));
        if (busy) GW_CHECK_MSG(pace > 1.6f, "busy pace %f", pace);
        else GW_CHECK_MSG(pace < 0.5f, "calm pace %f", pace);
    }
}

GW_TEST(scenes_pce_draw_nothing_outside_the_body) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(1280.0f, 720.0f, 2.0f);
    const Rect B = rig.c.body;
    const float slack = 2.0f;
    for (const Scene* sc : kScenes) {
        for (int st = 0; st < 4; ++st) {
            std::memset(g_mem, 0, sizeof(g_mem));
            sc->reset(g_mem);
            rig.set_state(3, st);
            for (int i = 0; i < 60 * 10; ++i) {
                rig.music(static_cast<float>(i) / 60.0f);
                dl.begin();
                sc->build(dl, rig.f, rig.c);
                dl.end();
                bool inside = true;
                int bad_op = -1;
                walk(dl, [&](int op, int, const float* a, int argc) {
                    auto pt = [&](float x, float y) {
                        if (x < B.x - slack || x > B.right() + slack || y < B.y - slack || y > B.bottom() + slack)
                            inside = false, bad_op = bad_op < 0 ? op : bad_op;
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
                GW_CHECK_MSG(inside, "%s state %d frame %d op %d", sc->code, st, i, bad_op);
                if (!inside) break;
            }
        }
    }
}
