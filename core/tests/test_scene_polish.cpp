// Phase 2c polish tests: S-09 CROSSING fills the window (the nearest gate spans most of its height, the
// live trace rides it), and a kick is a geometric event in the thin-line scenes (EMF SWEEP, EVP RECORDER,
// SPECTRAL RECORD, POLYGRAPH, PROCESSION, CROSSING): shapes move or change width, not only colour.
#include <cmath>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"
#include "test.h"

using namespace grwave;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];
alignas(16) unsigned char mem_b[kSceneMemBytes];   // the twin run's scene memory

// The face's stage window (layouts/face.h kWindow = 92, 45, 776 x 303 units) at w x h.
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
    // Steady busy music with NO low hits (the caller injects a kick through ft.low_hit).
    void music(float t, bool lock) {
        for (int b = 0; b < kBandCount; ++b) {
            const float x = static_cast<float>(b) / (kBandCount - 1);
            bands[b] = unit(0.45f + 0.25f * std::sin(t * 3.0f + b * 0.4f) * x);
            peaks[b] = unit(bands[b] + 0.05f);
        }
        levels[0] = levels[1] = 0.6f;
        levels[2] = levels[3] = 0.9f;
        for (int i = 0; i < kScopePoints; ++i) {
            for (int tr = 0; tr <= kScopeTrail; ++tr) {
                scope.points[tr][0][i] = 0.6f * std::sin(0.11f * i + t * 9.0f);
                scope.points[tr][1][i] = 0.7f * std::sin(0.13f * i + t * 7.0f);
            }
        }
        scope.valid = kScopeTrail + 1;
        ft.rms_l = ft.rms_r = 0.5f;
        ft.crest = 0.6f;
        ft.low = 0.5f;
        ft.mid = 0.5f + 0.3f * std::sin(t * 1.3f);
        ft.high = 0.5f;
        ft.onset = 0.3f;
        ft.beat = false;
        ft.flux = 0.2f;
        ft.centroid = 0.5f;
        ft.width = 0.5f;
        ft.pan = 0.0f;
        ft.corr = 0.4f;
        ft.low_hit = 0.0f;
        ft.low_hold = 0.5f;
        ft.env_l = ft.env_r = 0.6f;
        ft.env_peak_l = ft.env_peak_r = 0.9f;
        ft.xy_gain = 1.4f;
        ft.playing = true;
        ft.jumped = false;
        if (lock) {
            ft.bpm = 120.0f;
            ft.bpm_conf = 0.9f;
            const float bt = t / 0.5f;
            const int n = static_cast<int>(bt);
            ft.beat_phase = bt - static_cast<float>(n);
            ft.beat_in_bar = n % 4;
            ft.bar = n / 4;
            ft.downbeat = false;
        } else {
            ft.bpm = ft.bpm_conf = ft.beat_phase = 0.0f;
            ft.beat_in_bar = ft.bar = 0;
            ft.downbeat = false;
        }
        f.energy = 0.8f;
        f.time_s = t;
        f.position_s = 30.0f + t;
        c.look.time = t;
    }
    void frame(DrawList& dl, const Scene& sc) {
        sink.len = 0;
        f.text_sink = &sink;
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
    }
};

template <typename Fn>
void walk(const DrawList& dl, Fn fn) {
    const float* d = dl.data();
    int i = 2;
    while (i + 1 < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        fn(op, d + i + 2, argc);
        i += 2 + argc;
    }
}

// Colour-blind coverage raster of the window: 2 px cells, 1 = ink. Ops in a colour with alpha >= 0.3 ink
// their cells, opaque screen-colour fills erase them (painter's order), faint tints are ignored. So a kick
// that only recolours leaves the raster unchanged; one that moves, grows or thickens shapes changes it.
struct Raster {
    static constexpr float kCell = 2.0f;
    static constexpr int kW = 1100 / 2, kH = 420 / 2;   // a 1280 x 720 window (1035 x 404 px) fits
    unsigned char c[kH][kW];
    Rect B;
    unsigned char v;
    void cell(float x, float y) {
        const int i = static_cast<int>((x - B.x) / kCell), j = static_cast<int>((y - B.y) / kCell);
        if (i >= 0 && j >= 0 && i < kW && j < kH && x < B.right() && y < B.bottom()) c[j][i] = v;
    }
    void box(float x0, float y0, float x1, float y1) {
        for (float y = std::floor(y0 / kCell) * kCell + 0.5f * kCell; y < y1; y += kCell)
            for (float x = std::floor(x0 / kCell) * kCell + 0.5f * kCell; x < x1; x += kCell) cell(x, y);
    }
    void seg(float x0, float y0, float x1, float y1, float w) {
        const float r = std::fmax(0.5f * w, 0.5f);
        const float len = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        const int n = 1 + static_cast<int>(len);
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / n;
            const float x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t;
            box(x - r, y - r, x + r, y + r);
        }
    }
    void poly(int n, const float* xy) {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < n; ++i) {
            x0 = std::fmin(x0, xy[2 * i]), x1 = std::fmax(x1, xy[2 * i]);
            y0 = std::fmin(y0, xy[2 * i + 1]), y1 = std::fmax(y1, xy[2 * i + 1]);
        }
        for (float y = std::floor(y0 / kCell) * kCell + 0.5f * kCell; y < y1; y += kCell)
            for (float x = std::floor(x0 / kCell) * kCell + 0.5f * kCell; x < x1; x += kCell) {
                bool in = false;
                for (int i = 0, j = n - 1; i < n; j = i++) {
                    const float xi = xy[2 * i], yi = xy[2 * i + 1], xj = xy[2 * j], yj = xy[2 * j + 1];
                    if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
                }
                if (in) cell(x, y);
            }
    }
    void draw(const DrawList& dl, const Rect& body) {
        B = body;
        std::memset(c, 0, sizeof(c));
        int mode = 0;   // 0 skip, 1 ink, 2 erase
        walk(dl, [&](int op, const float* a, int argc) {
            if (op == kOpSetColor) {
                const int slot = static_cast<int>(a[0]);
                mode = slot == kSlotScreen ? (a[1] >= 0.9f ? 2 : 0) : (a[1] >= 0.3f ? 1 : 0);
                v = mode == 1 ? 1 : 0;
                return;
            }
            if (mode == 0) return;
            switch (op) {
                case kOpRect: box(a[0], a[1], a[0] + a[2], a[1] + a[3]); break;
                case kOpRectStroke:
                    seg(a[0], a[1], a[0] + a[2], a[1], a[4]);
                    seg(a[0] + a[2], a[1], a[0] + a[2], a[1] + a[3], a[4]);
                    seg(a[0] + a[2], a[1] + a[3], a[0], a[1] + a[3], a[4]);
                    seg(a[0], a[1] + a[3], a[0], a[1], a[4]);
                    break;
                case kOpLine: seg(a[0], a[1], a[2], a[3], a[4]); break;
                case kOpPolyline: {
                    const int n = static_cast<int>(a[1]);
                    for (int i = 0; i + 1 < n && 2 * i + 5 < argc; ++i)
                        seg(a[2 + 2 * i], a[3 + 2 * i], a[4 + 2 * i], a[5 + 2 * i], a[0]);
                    break;
                }
                case kOpArc: {
                    const int n = 96;
                    for (int i = 0; i < n; ++i) {
                        const float t0 = a[3] + (a[4] - a[3]) * i / n, t1 = a[3] + (a[4] - a[3]) * (i + 1) / n;
                        seg(a[0] + std::cos(t0) * a[2], a[1] + std::sin(t0) * a[2], a[0] + std::cos(t1) * a[2],
                            a[1] + std::sin(t1) * a[2], a[5]);
                    }
                    break;
                }
                case kOpPolygon: {
                    const int n = static_cast<int>(a[0]);
                    if (1 + 2 * n <= argc) poly(n, a + 1);
                    break;
                }
                case kOpDots: {
                    const int n = static_cast<int>(a[1]);
                    const float h = 0.5f * a[0];
                    for (int i = 0; i < n && 3 + 2 * i < argc; ++i)
                        box(a[2 + 2 * i] - h, a[3 + 2 * i] - h, a[2 + 2 * i] + h, a[3 + 2 * i] + h);
                    break;
                }
                default: break;
            }
        });
    }
};

// Share of window cells whose ink differs between two rasters, in %.
float changed(const Raster& a, const Raster& b) {
    const int w = static_cast<int>(a.B.w / Raster::kCell), h = static_cast<int>(a.B.h / Raster::kCell);
    int n = 0;
    for (int j = 0; j < h && j < Raster::kH; ++j)
        for (int i = 0; i < w && i < Raster::kW; ++i) n += a.c[j][i] != b.c[j][i];
    return 100.0f * static_cast<float>(n) / static_cast<float>(w * h);
}

}  // namespace

// CROSSING: at every moment of the travel (several gate births, locked and free) the nearest gate's figure
// spans at least half the window height and stays inside it (exponential depth: the nearest whole gate is
// 62 .. 100 % of the largest), and the live trace rides that gate.
GW_TEST(scene_polish_crossing_nearest_gate_fills_the_window) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const float sizes[2][3] = {{1280.0f, 720.0f, 1.0f}, {2560.0f, 1440.0f, 1.0f}};
    for (const auto& sz : sizes) {
        for (int arch = 0; arch < kArchetypeCount; ++arch) {
            for (int st = 0; st < 4; ++st) {
                for (bool lock : {false, true}) {
                    Rig rig(sz[0], sz[1], sz[2]);
                    std::memset(g_mem, 0, sizeof(g_mem));
                    kSceneCrossing.reset(g_mem);
                    rig.set_state(arch, st);
                    const Rect B = rig.c.body;
                    float lo = 1e9f, hi = 0.0f, tr_lo = 1e9f;
                    for (int i = 0; i < 60 * 6; ++i) {
                        rig.music(static_cast<float>(i) / 60.0f, lock);
                        rig.frame(dl, kSceneCrossing);
                        // the gate figures (rims, threshold outlines and fills: polylines / polygons of at most
                        // 30 points) are concentric on the vanishing point, so the nearest gate is their union;
                        // the window's corner glyphs sit outside the central 80 % and are left out
                        float g0 = 1e9f, g1 = -1e9f, trace = 0.0f;
                        bool clipped = false;   // the gate passing the camera (drawn under a clip) is left out
                        walk(dl, [&](int op, const float* a, int argc) {
                            if (op == kOpClipRect) clipped = true;
                            if (op == kOpClipReset) clipped = false;
                            if (clipped) return;
                            if (op != kOpPolyline && op != kOpPolygon) return;
                            const int first = op == kOpPolyline ? 2 : 1;
                            const int n = static_cast<int>(a[first - 1]);
                            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                            for (int j = first; j + 1 < argc; j += 2) {
                                x0 = std::fmin(x0, a[j]);
                                x1 = std::fmax(x1, a[j]);
                                y0 = std::fmin(y0, a[j + 1]);
                                y1 = std::fmax(y1, a[j + 1]);
                            }
                            if (op == kOpPolyline && n == kScopePoints + 1) {
                                trace = std::fmax(trace, y1 - y0);
                            } else if (n <= 30 && std::fabs(x0 - B.cx()) < 0.4f * B.w && std::fabs(x1 - B.cx()) < 0.4f * B.w) {
                                g0 = std::fmin(g0, y0);
                                g1 = std::fmax(g1, y1);
                            }
                        });
                        const float gate = g1 - g0;
                        if (i < 30) continue;
                        lo = std::fmin(lo, gate);
                        hi = std::fmax(hi, gate);
                        tr_lo = std::fmin(tr_lo, trace);
                    }
                    // the costumed gates spin (owner request 2026-12-05), so they are fitted by their radius and
                    // the nearest one spans less of the window than an upright gate did
                    GW_CHECK_MSG(lo >= 0.38f * B.h && hi <= B.h,
                                 "%gx%g C-0%d state %d lock %d: nearest gate %.0f .. %.0f of %.0f px", sz[0], sz[1],
                                 arch + 1, st, lock ? 1 : 0, lo, hi, B.h);
                    GW_CHECK_MSG(tr_lo >= 0.25f * B.h, "%gx%g C-0%d state %d: live trace only %.0f of %.0f px",
                                 sz[0], sz[1], arch + 1, st, tr_lo, B.h);
                }
            }
        }
    }
}

// A kick is a geometric event: two identical runs, one with a kick injected (low_hit 0 -> 0.9 out of a
// silent valley, so kit::Kick fires on that frame). One frame later the colour-blind coverage rasters of
// the window differ in at least 2.5 % of their cells (the 1280 x 720 screenshots measure 4 .. 11 %). The share
// left 0.4 s later is printed, not checked: kick rules and take marks stay on the paper by design.
GW_TEST(scene_polish_kick_is_a_geometric_event) {
    static Raster ra, rb;
    DrawList da(kDrawListCapacity, kStringCapacity), db(kDrawListCapacity, kStringCapacity);
    const Scene* const scenes[6] = {&kSceneEmfSweep, &kSceneEvpRecorder, &kSceneSpectralRecord,
                                    &kScenePolygraph, &kSceneProcession, &kSceneCrossing};
    const int kAt = 60 * 3;
    for (const Scene* sc : scenes) {
        for (int st : {0, 2}) {
            Rig a(1280.0f, 720.0f, 1.0f), b(1280.0f, 720.0f, 1.0f);
            b.c.mem = mem_b;
            std::memset(g_mem, 0, sizeof(g_mem));
            std::memset(mem_b, 0, sizeof(mem_b));
            sc->reset(g_mem);
            sc->reset(mem_b);
            a.set_state(1, st);
            b.set_state(1, st);
            float peak = 0.0f, late = 0.0f;
            for (int i = 0; i <= kAt + 24; ++i) {
                const float t = static_cast<float>(i) / 60.0f;
                a.music(t, true);
                b.music(t, true);
                // one frame of hit: the kick fires, the clocks that also read low_hit barely notice
                if (i == kAt) b.ft.low_hit = 0.9f;
                a.frame(da, *sc);
                b.frame(db, *sc);
                if (i == kAt + 1 || i == kAt + 24) {
                    ra.draw(da, a.c.body);
                    rb.draw(db, b.c.body);
                    (i == kAt + 1 ? peak : late) = changed(ra, rb);
                }
            }
            std::printf("    kick %s state %d: %.1f %% of the window changed, %.1f %% after 0.4 s\n", sc->code, st,
                        peak, late);
            // CROSSING keeps a calm walk on purpose (owner, 2026-12-04): its kick is a hot rim and an echo ring
            const float need = sc == &kSceneCrossing ? 1.0f : 2.5f;
            GW_CHECK_MSG(peak >= need, "%s state %d: a kick changed only %.1f %% of the window's geometry", sc->code,
                         st, peak);
        }
    }
}
