// Phase 2b tests for S-02 CANDLE CIRCLE and S-06 GATE: capacity, body containment, no frame-loop
// allocation, and data never lies (flame / bar length = band value).
#include <cmath>
#include <cstring>

#include "analysis/params.h"
#include "costumes/archetype.h"
#include "render/drawlist.h"
#include "scenes/scene.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];

struct Rig {
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    float levels[4] = {};
    Features feat{};
    Frame f{};
    SceneCtx c{};
    char text[2048] = {};
    TextBuf sink{text, 2047, 0};

    Rig(Rect body, float u) {
        f.bands = bands;
        f.peaks = peaks;
        f.levels = levels;
        f.feat = &feat;
        f.dpr = 1.0f;
        f.db_floor = -72.0f;
        f.level_db_floor = -60.0f;
        feat.band = bands;
        c.body = body;
        c.u = u;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = g_mem;
        c.look.hair = 1.0f;
        c.look.s = u;
    }
    void state(int st, int arch) {
        forms::Look& k = c.look;
        k.a = &archetype(arch);
        k.state = st;
        k.r1 = st >= 1 ? 1.0f : 0.0f;
        k.r2 = st >= 2 ? 1.0f : 0.0f;
        k.surge = st >= 3 ? 1.0f : 0.0f;
        k.flash = st >= 3 ? 0.4f : 0.0f;
    }
    // Loud, wide, busy synthetic music.
    void music(int frame) {
        const float t = static_cast<float>(frame) / 60.0f;
        for (int b = 0; b < kBandCount; ++b) {
            const float base = 0.85f - 0.012f * static_cast<float>(b);
            const float wob = 0.15f * std::sin(t * 3.0f + static_cast<float>(b) * 0.7f);
            bands[b] = base + wob > 0.0f ? (base + wob < 1.0f ? base + wob : 1.0f) : 0.0f;
            peaks[b] = bands[b] + 0.08f < 1.0f ? bands[b] + 0.08f : 1.0f;
        }
        levels[0] = levels[1] = levels[2] = levels[3] = 0.9f;
        feat.low = 0.5f + 0.5f * std::sin(t * 6.0f);
        feat.width = 0.5f + 0.5f * std::sin(t * 0.7f);
        feat.flux = 0.6f;
        feat.pan = std::sin(t * 0.5f);
        f.energy = 0.9f;
        f.time_s = t;
    }
};

struct Bounds {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    void add(float x, float y, float pad) {
        x0 = x - pad < x0 ? x - pad : x0;
        y0 = y - pad < y0 ? y - pad : y0;
        x1 = x + pad > x1 ? x + pad : x1;
        y1 = y + pad > y1 ? y + pad : y1;
    }
};

// Bounds of everything drawn (stroke half-widths and dot sizes included).
Bounds extent(const DrawList& dl) {
    Bounds b;
    const float* d = dl.data();
    int i = 2;
    while (i < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        const float* a = d + i + 2;
        switch (op) {
            case kOpRect: b.add(a[0], a[1], 0); b.add(a[0] + a[2], a[1] + a[3], 0); break;
            case kOpRectStroke: b.add(a[0], a[1], 0.5f * a[4]); b.add(a[0] + a[2], a[1] + a[3], 0.5f * a[4]); break;
            case kOpLine: b.add(a[0], a[1], 0.5f * a[4]); b.add(a[2], a[3], 0.5f * a[4]); break;
            case kOpPolyline:
                for (int k = 0; k < static_cast<int>(a[1]); ++k) b.add(a[2 + 2 * k], a[3 + 2 * k], 0.5f * a[0]);
                break;
            case kOpArc: b.add(a[0] - a[2], a[1] - a[2], 0.5f * a[5]); b.add(a[0] + a[2], a[1] + a[2], 0.5f * a[5]); break;
            case kOpPolygon:
                for (int k = 0; k < static_cast<int>(a[0]); ++k) b.add(a[1 + 2 * k], a[2 + 2 * k], 0);
                break;
            case kOpDots:
                for (int k = 0; k < static_cast<int>(a[1]); ++k) b.add(a[2 + 2 * k], a[3 + 2 * k], 0.5f * a[0]);
                break;
            default: break;
        }
        i += 2 + argc;
    }
    return b;
}

const Scene* const kMine[2] = {&kSceneCandleCircle, &kSceneGate};

}  // namespace

GW_TEST(candle_gate_fit_capacity_and_body_in_every_archetype_and_state) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    // 2560x1440 POSSESSED full bleed, a 1280x720 inset, and a phone-sized letterbox.
    const Rect bodies[3] = {Rect{24.0f, 96.0f, 2512.0f, 1240.0f}, Rect{80.0f, 90.0f, 1120.0f, 540.0f},
                            Rect{6.0f, 20.0f, 378.0f, 170.0f}};
    const float us[3] = {2.6667f, 1.3333f, 0.40625f};
    for (const Scene* sc : kMine) {
        for (int v = 0; v < 3; ++v) {
            for (int arch = 0; arch < kArchetypeCount; ++arch) {
                for (int st = 0; st < 4; ++st) {
                    Rig rig(bodies[v], us[v]);
                    rig.state(st, arch);
                    std::memset(g_mem, 0, sizeof(g_mem));
                    sc->reset(g_mem);
                    int max_len = 0;
                    long long allocs = 0;
                    for (int fr = 0; fr < 240; ++fr) {
                        if (fr == 10) allocs = allocation_count();
                        rig.music(fr);
                        rig.sink.len = 0;
                        rig.f.text_sink = &rig.sink;
                        dl.begin();
                        sc->build(dl, rig.f, rig.c);
                        dl.end();
                        max_len = dl.length() > max_len ? dl.length() : max_len;
                    }
                    GW_CHECK_MSG(allocation_count() == allocs, "%s allocated in the frame loop", sc->name);
                    GW_CHECK_MSG(dl.overflow_count() == 0, "%s arch %d state %d overflow", sc->name, arch, st);
                    // The stage and HUD share the list: a scene keeps under a third of it.
                    GW_CHECK_MSG(max_len < kDrawListCapacity / 3, "%s arch %d state %d: %d floats", sc->name, arch, st,
                                 max_len);
                    const Bounds b = extent(dl);
                    const Rect& r = bodies[v];
                    GW_CHECK_MSG(b.x0 >= r.x - 0.5f && b.y0 >= r.y - 0.5f && b.x1 <= r.right() + 0.5f &&
                                     b.y1 <= r.bottom() + 0.5f,
                                 "%s arch %d state %d view %d: drawn %.1f,%.1f..%.1f,%.1f outside body %.1f,%.1f..%.1f,%.1f",
                                 sc->name, arch, st, v, b.x0, b.y0, b.x1, b.y1, r.x, r.y, r.right(), r.bottom());
                }
            }
        }
    }
}

GW_TEST(candle_gate_readouts_name_their_variables) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(Rect{80.0f, 90.0f, 1120.0f, 540.0f}, 1.3333f);
    rig.state(2, 0);
    rig.music(0);
    rig.f.text_sink = &rig.sink;
    const char* expect[2] = {"FLAMES 43", "APERTURE "};
    for (int i = 0; i < 2; ++i) {
        std::memset(g_mem, 0, sizeof(g_mem));
        kMine[i]->reset(g_mem);
        rig.sink.len = 0;
        dl.begin();
        kMine[i]->build(dl, rig.f, rig.c);
        dl.end();
        rig.text[rig.sink.len] = '\0';
        GW_CHECK_MSG(std::strstr(rig.text, expect[i]) != nullptr, "readout '%s'", rig.text);
    }
    GW_CHECK(std::strcmp(kSceneCandleCircle.code, "S-02") == 0 && std::strcmp(kSceneGate.code, "S-06") == 0);
}

// Data never lies: rendering band b at 0.25 and at 0.75 (everything else equal, dt = 0) must change
// exactly one length-carrying record, and that length must scale by exactly 3 from the same base.
// (GATE no longer draws the spectrum the face already shows: see test_scene_c_gate_evp.cpp.)
GW_TEST(candle_flame_and_gate_bar_length_equals_band_value) {
    DrawList a(kDrawListCapacity, kStringCapacity), b(kDrawListCapacity, kStringCapacity);
    for (int si = 0; si < 1; ++si) {
        for (int band : {0, 7, 30}) {
            Rig rig(Rect{80.0f, 90.0f, 1120.0f, 540.0f}, 1.3333f);
            rig.state(0, 1);
            rig.c.dt = 0.0f;
            std::memset(g_mem, 0, sizeof(g_mem));
            kMine[si]->reset(g_mem);
            rig.bands[band] = 0.25f;
            a.begin();
            kMine[si]->build(a, rig.f, rig.c);
            a.end();
            rig.bands[band] = 0.75f;
            b.begin();
            kMine[si]->build(b, rig.f, rig.c);
            b.end();
            GW_CHECK(a.length() == b.length());
            if (a.length() != b.length()) continue;
            const float* da = a.data();
            const float* db = b.data();
            int changed = 0, i = 2;
            bool ok = false;
            while (i < a.length()) {
                const int op = static_cast<int>(da[i]);
                const int argc = static_cast<int>(da[i + 1]);
                bool diff = false;
                for (int k = 0; k < argc; ++k) diff = diff || da[i + 2 + k] != db[i + 2 + k];
                if (diff && op == kOpRect) {   // gate bar (or reflection): same base, height x3
                    const float* p = da + i + 2;
                    const float* q = db + i + 2;
                    const bool up = std::fabs((p[1] + p[3]) - (q[1] + q[3])) < 0.01f;
                    const bool down = std::fabs(p[1] - q[1]) < 0.01f;
                    ok = (up || down) && std::fabs(q[3] - 3.0f * p[3]) < 0.02f && p[3] > 1.0f;
                    ++changed;
                } else if (diff && op == kOpLine) {   // candle flame needle: same origin, length x3
                    const float* p = da + i + 2;
                    const float* q = db + i + 2;
                    const float la = std::hypot(p[2] - p[0], p[3] - p[1]);
                    const float lb = std::hypot(q[2] - q[0], q[3] - q[1]);
                    ok = p[0] == q[0] && p[1] == q[1] && std::fabs(lb - 3.0f * la) < 0.02f && la > 1.0f;
                    ++changed;
                } else if (diff) {
                    ++changed;
                    ok = false;
                }
                if (diff && !ok) break;
                i += 2 + argc;
            }
            // gate: bar + its reflection; candle: the flame needle
            GW_CHECK_MSG(ok && changed == (si == 0 ? 1 : 2), "%s band %d: changed %d ok %d", kMine[si]->name, band,
                         changed, ok ? 1 : 0);
        }
    }
}
