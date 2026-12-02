// Adapted from the author's prior MIT project (see README Provenance).
// S-11 CROSSING: you travel through a corridor of receding thresholds. The nearest threshold carries the
// live waveform, each gate behind it replays the waveform of one gate-period earlier, so the sound you just
// heard recedes down the corridor. A kick heats and widens the nearest rim.
// Ported from the prior DIVE layout: exponential gate spacing (one octave of depth per gate), the nearest
// gate reading live PCM while older gates replay their own quantised snapshot (one per gate birth), the PCM
// trace running inside the rim at 0.9 radius with a signed-square excursion that grows with distance, the
// rim stepping to a hot 2 px on the hit, corridor struts between consecutive gates, a fixed aiming ring,
// the vanishing point moved at most 6 units by pan, an elastic travel clock on low_hold / low_hit.
// Upgraded for GRʷAVE: gates are the archetype's threshold (alchemy circle / flower arch / seal frame /
// torii) instead of octagons once awake, travel locks to one gate per bar when the tempo grid is trusted
// (still elastic, with a phase pull so gates are born on the downbeat), older gates replay their snapshot
// only (no live share: data never lies), the band-driven vertex marks replace the autonomous beacons.
//
// Feature -> visual:
//   scope (live)            nearest gate's trace: excursion = sample (signed square), L / R in alternating sectors
//   scope (snapshots)       gate j behind the nearest replays the snapshot taken j gate births ago
//   low_hold / low_hit      travel speed (gates/s), elastic clock; locked: one gate per bar
//   kick (kit::Kick)        nearest rim hot and 1 -> 3 px, nearest gate pushed 5 % closer
//   band[b]                 eight vertex marks on the two nearest gates: cross arm = band value, hot > 0.72
//   pan                     vanishing point +-6 units
// States: DORMANT octagon gates in data slots, slowly turning; AWAKE the archetype threshold in accents
// (upright); MANIFEST the threshold's structure is filled (beams, flowers, stamps, nodes) and corner glyphs
// frame the window; POSSESSED the nearest rim and trace glow.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "dynamics/clock.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kGates = 6;          // gates in flight
constexpr int kSnaps = 8;          // waveform snapshots (one per gate birth)
constexpr int kMaxV = 28;          // contour vertices
constexpr int kMarks = 8;

struct Mem {
    ElasticClock travel;           // gates travelled
    long last_birth;
    int8_t snap[kSnaps][kScopePoints];
    int snap_head;
    int snap_count;
    int prev_beat;
    float rate;
    kit::Kick kk;
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "CROSSING state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
    m->rate = 0.26f;
}

// Threshold contour in unit coordinates (half-height 1, y down), closed implicitly.
struct Contour {
    float xy[2 * kMaxV];
    int n;
    float cx0, cy0;    // centre the trace scales toward
    float ex, ey;      // half extents including structure (fit)
    float len[kMaxV + 1];
};

void finish(Contour& c) {
    c.len[0] = 0.0f;
    for (int i = 0; i < c.n; ++i) {
        const int j = (i + 1) % c.n;
        const float dx = c.xy[2 * j] - c.xy[2 * i], dy = c.xy[2 * j + 1] - c.xy[2 * i + 1];
        c.len[i + 1] = c.len[i] + std::sqrt(dx * dx + dy * dy);
    }
}

// form < 0: the neutral octagon.
void make_contour(int form, Contour& c) {
    c.n = 0;
    c.cx0 = c.cy0 = 0.0f;
    c.ex = c.ey = 1.0f;
    auto put = [&](float x, float y) {
        c.xy[2 * c.n] = x;
        c.xy[2 * c.n + 1] = y;
        ++c.n;
    };
    switch (form) {
        case kFieldAlchemy:
            for (int i = 0; i < 24; ++i) {
                const float a = -0.5f * kPi + kTau * static_cast<float>(i) / 24.0f;
                put(std::cos(a), std::sin(a));
            }
            break;
        case kFieldSunburst:   // flower arch: posts and a round head
            put(-0.8f, 1.0f);
            put(-0.8f, -0.2f);
            for (int i = 1; i < 12; ++i) {
                const float a = kPi + kPi * static_cast<float>(i) / 12.0f;
                put(0.8f * std::cos(a), -0.2f + 0.8f * std::sin(a));
            }
            put(0.8f, -0.2f);
            put(0.8f, 1.0f);
            c.ex = 0.92f;
            break;
        case kFieldLuopan:   // seal frame
            put(-1.4f, -1.0f);
            put(1.4f, -1.0f);
            put(1.4f, 1.0f);
            put(-1.4f, 1.0f);
            c.ex = 1.4f;
            break;
        case kFieldTorii:   // the opening between the pillars, under the tie beam
            put(-0.78f, -0.52f);
            put(0.78f, -0.52f);
            put(0.78f, 1.0f);
            put(-0.78f, 1.0f);
            c.cy0 = 0.24f;
            c.ex = 1.16f;
            c.ey = 1.07f;
            break;
        default:
            for (int i = 0; i < 8; ++i) {
                const float a = kPi / 8.0f + static_cast<float>(i) * kPi / 4.0f;
                put(std::cos(a), std::sin(a));
            }
            break;
    }
    finish(c);
}

// Point at perimeter fraction t (0..1).
void at(const Contour& c, float t, float* x, float* y) {
    const float L = c.len[c.n] * (t - std::floor(t));
    int i = 0;
    while (i < c.n - 1 && c.len[i + 1] < L) ++i;
    const int j = (i + 1) % c.n;
    const float seg = c.len[i + 1] - c.len[i];
    const float s = seg > 0.0f ? (L - c.len[i]) / seg : 0.0f;
    *x = c.xy[2 * i] + (c.xy[2 * j] - c.xy[2 * i]) * s;
    *y = c.xy[2 * i + 1] + (c.xy[2 * j + 1] - c.xy[2 * i + 1]) * s;
}

struct Gate {
    float s;      // half-height in px
    float u;      // 0 far .. 1 leaving
    float a;      // alpha
    float rot;    // radians (octagon only)
    long age;     // birth index
    bool on;
};

struct View {
    float vx, vy;
    const Contour* c;
    float s, cs, sn;
    void p(float x, float y, float* ox, float* oy) const {
        *ox = vx + (x * cs - y * sn) * s;
        *oy = vy + (x * sn + y * cs) * s;
    }
};

void structure(DrawList& dl, const forms::Look& k, const View& v, int form, float la, float fa, float hair, float u) {
    auto rect_poly = [&](float x0, float y0, float x1, float y1, bool fill, float lw) {
        float q[10];
        v.p(x0, y0, &q[0], &q[1]);
        v.p(x1, y0, &q[2], &q[3]);
        v.p(x1, y1, &q[4], &q[5]);
        v.p(x0, y1, &q[6], &q[7]);
        q[8] = q[0];
        q[9] = q[1];
        if (fill) dl.polygon(4, q);
        else dl.polyline(lw, 5, q);
    };
    const float lw = maxf(hair, kit::snap(1.0f * u, hair));
    switch (form) {
        case kFieldAlchemy: {   // inscribed triangle, nodes at the cardinal points
            k.color(dl, k.acc(kAccent), 0.5f * la);
            float t[8];
            for (int i = 0; i < 3; ++i) {
                const float a = -0.5f * kPi + kTau * static_cast<float>(i) / 3.0f;
                v.p(0.92f * std::cos(a), 0.92f * std::sin(a), &t[2 * i], &t[2 * i + 1]);
            }
            t[6] = t[0];
            t[7] = t[1];
            dl.polyline(hair, 4, t);
            if (fa > 0.01f) {
                for (int i = 0; i < 4; ++i) {
                    const float a = 0.5f * kPi * static_cast<float>(i);
                    k.color(dl, k.acc(i % 2 ? kAccent3 : kAccent2), fa);
                    const float r = 0.07f;
                    rect_poly(std::cos(a) - r, std::sin(a) - r, std::cos(a) + r, std::sin(a) + r, true, lw);
                }
            }
            break;
        }
        case kFieldSunburst: {   // marigold flowers along the arch head, festive colours in turn
            if (fa <= 0.01f) break;
            static const int kCol[3] = {kAccent, kAccent2, kAccent3};
            const float ds = maxf(hair * 2.0f, 0.09f * v.s);
            for (int cc = 0; cc < 3; ++cc) {
                float d[2 * 12];
                int nd = 0;
                for (int i = cc; i <= 10; i += 3) {
                    const float a = kPi + kPi * static_cast<float>(i + 0.5f) / 11.0f;
                    v.p(0.86f * std::cos(a), -0.2f + 0.86f * std::sin(a), &d[2 * nd], &d[2 * nd + 1]);
                    ++nd;
                }
                k.color(dl, k.acc(kCol[cc]), fa);
                if (nd > 0) dl.dots(ds, nd, d);
            }
            break;
        }
        case kFieldLuopan: {   // inner frame and seal stamps in the corners
            k.color(dl, k.acc(kAccent2), 0.6f * la);
            rect_poly(-1.28f, -0.88f, 1.28f, 0.88f, false, hair);
            if (fa > 0.01f) {
                k.color(dl, k.acc(kAccent), fa);
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2) {
                        const float x = 1.34f * sx, y = 0.94f * sy;
                        rect_poly(x - 0.06f, y - 0.06f, x + 0.06f, y + 0.06f, true, lw);
                    }
            }
            break;
        }
        case kFieldTorii: {   // kasagi with lifted ends, nuki, pillars
            float kasa[14];
            const float pts[14] = {-1.16f, -1.07f, -0.6f, -0.98f, 0.6f, -0.98f, 1.16f, -1.07f,
                                   1.08f, -0.9f, 0.0f, -0.86f, -1.08f, -0.9f};
            for (int i = 0; i < 7; ++i) v.p(pts[2 * i], pts[2 * i + 1], &kasa[2 * i], &kasa[2 * i + 1]);
            k.color(dl, k.acc(kAccent), fa > 0.01f ? 0.9f * fa : la);
            if (fa > 0.01f) {
                dl.polygon(7, kasa);
                rect_poly(-0.98f, -0.64f, 0.98f, -0.52f, true, lw);
                rect_poly(-0.9f, -0.86f, -0.78f, 1.0f, true, lw);
                rect_poly(0.78f, -0.86f, 0.9f, 1.0f, true, lw);
            } else {
                float o[16];
                for (int i = 0; i < 14; ++i) o[i] = kasa[i];
                o[14] = kasa[0];
                o[15] = kasa[1];
                dl.polyline(lw, 8, o);
                rect_poly(-0.98f, -0.64f, 0.98f, -0.52f, false, lw);
                rect_poly(-0.9f, -0.86f, -0.78f, 1.0f, false, lw);
                rect_poly(0.78f, -0.86f, 0.9f, 1.0f, false, lw);
            }
            break;
        }
        default: break;
    }
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 120.0f * u && B.h > 80.0f * u) || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    const forms::Look& k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float kick = m.kk.step(mu);
    const bool live_ok = f.scope && f.scope->valid > 0;
    if (mu.jumped) m.snap_count = 0;

    // ---- travel: elastic on low_hold / low_hit; locked = one gate per bar with a pull onto the downbeat
    if (mu.dt > 0.0f) {
        if (mu.locked) {
            const float per_bar = mu.bpm / 240.0f;
            float err = mu.bar_phase - static_cast<float>(m.travel.t - std::floor(m.travel.t));
            if (err > 0.5f) err -= 1.0f;
            if (err < -0.5f) err += 1.0f;
            m.rate = maxf(0.05f, per_bar * (0.8f + 0.3f * mu.hold + 0.5f * mu.hit) + 0.8f * per_bar * err);
        } else {
            m.rate = 0.26f + 0.24f * mu.hold + 0.55f * mu.hit;
        }
        m.travel.step(mu.dt, true, m.rate);
    }
    const long base = static_cast<long>(std::floor(m.travel.t));
    if (base != m.last_birth) {   // a gate is born: snapshot the waveform it will carry back
        m.last_birth = base;
        if (mu.dt > 0.0f && live_ok) {
            m.snap_head = (m.snap_head + 1) % kSnaps;
            for (int i = 0; i < kScopePoints; ++i) {
                const int ch = (i / 32) & 1;
                const float v = clampf(f.scope->points[0][ch][i], -1.0f, 1.0f);
                m.snap[m.snap_head][i] = static_cast<int8_t>(v * 127.0f);
            }
            if (m.snap_count < kSnaps) ++m.snap_count;
        }
    }

    const float lab = 7.0f * px;
    const float pad = 8.0f * u;
    const float foot = lab + 6.0f * u;
    const Rect T{B.x + pad, B.y + pad, B.w - 2.0f * pad, B.h - 2.0f * pad - foot};
    const bool acc = k.r1 > 0.5f;
    const int form = acc ? static_cast<int>(k.a->field) : -1;
    Contour con;
    make_contour(form, con);
    const float vx = T.cx() + clampf(ft.pan, -1.0f, 1.0f) * 6.0f * u, vy = T.cy();
    const float smax = minf((0.5f * T.h - 4.0f * u) / con.ey, (0.5f * T.w - 8.0f * u) / con.ex);
    const float smin = 7.0f * u;
    const float frac = static_cast<float>(m.travel.t - std::floor(m.travel.t));
    const float rot = static_cast<float>(std::fmod(m.travel.t * 0.75, 6.283185307179586));

    Gate g[kGates];
    int near = -1;
    for (int i = 0; i < kGates; ++i) {
        Gate& G = g[i];
        G.u = (static_cast<float>(i) + frac) / kGates;
        G.age = base - i;
        G.s = smin * std::pow(smax / smin, G.u);
        G.rot = form < 0 ? static_cast<float>(G.age % 17) * 0.38f + rot : 0.0f;
        float a = 0.25f + 0.7f * std::pow(G.u, 0.8f);
        if (G.u < 0.08f) a *= G.u / 0.08f;
        if (G.u > 0.95f) a *= (1.0f - G.u) / 0.05f;
        G.a = clamp01(a);
        G.on = G.a > 0.02f && G.s >= 3.0f * hair;
        if (G.on && G.a > 0.3f) near = i;
    }
    if (near >= 0) g[near].s = minf(smax, g[near].s * (1.0f + 0.05f * kick));

    static const int kBaseLadder[5] = {kSlotPrimary, kSlotSecondary, kSlotInkDim, kSlotPrimary, kSlotSecondary};
    auto stage_slot = [&](long age) {
        const int i = static_cast<int>(((age % 5) + 5) % 5);
        if (!acc) return kBaseLadder[i];
        static const int kAcc[5] = {kAccent, kAccent2, kAccent3, kAccentField, kAccent};
        return k.acc(kAcc[i]);
    };
    auto view = [&](const Gate& G) {
        return View{vx, vy, &con, G.s, std::cos(G.rot), std::sin(G.rot)};
    };

    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(T.x, T.y, T.w, T.h);
    // fixed graticule and aiming ring (never move)
    k.color(dl, kSlotGrid, 0.9f);
    dl.line(T.x, kit::snap(T.cy(), hair), T.right(), kit::snap(T.cy(), hair), hair);
    dl.line(kit::snap(T.cx(), hair), T.y, kit::snap(T.cx(), hair), T.bottom(), hair);
    for (float x = T.cx() + 20.0f * u; x < T.right() - 2.0f * u; x += 20.0f * u) {
        dl.line(x, T.cy() - 2.0f * u, x, T.cy() + 2.0f * u, hair);
        dl.line(2.0f * T.cx() - x, T.cy() - 2.0f * u, 2.0f * T.cx() - x, T.cy() + 2.0f * u, hair);
    }
    k.color(dl, kSlotInkDim, 0.55f);
    dl.arc(T.cx(), T.cy(), 42.0f * u, 0.0f, kTau, hair);

    // ---- corridor struts: eight rails between consecutive gates, the nearest one out to the window edge
    for (int i = 0; i < kGates; ++i) {
        if (!g[i].on) continue;
        const View a = view(g[i]);
        const bool last = i == kGates - 1 || !g[i + 1].on;
        k.color(dl, stage_slot(g[i].age), 0.15f + 0.35f * g[i].a);
        for (int j = 0; j < kMarks; ++j) {
            float ux, uy, x0, y0, x1, y1;
            at(con, (static_cast<float>(j) + 0.5f) / kMarks, &ux, &uy);
            a.p(ux, uy, &x0, &y0);
            if (!last) {
                view(g[i + 1]).p(ux, uy, &x1, &y1);
            } else {   // out along the ray to the window boundary
                const float dx = x0 - vx, dy = y0 - vy;
                float t = 1e9f;
                if (dx > 1e-3f) t = minf(t, (T.right() - vx) / dx);
                if (dx < -1e-3f) t = minf(t, (T.x - vx) / dx);
                if (dy > 1e-3f) t = minf(t, (T.bottom() - vy) / dy);
                if (dy < -1e-3f) t = minf(t, (T.y - vy) / dy);
                if (!(t < 1e8f) || t <= 1.0f) continue;
                x1 = vx + dx * t;
                y1 = vy + dy * t;
            }
            dl.line(x0, y0, x1, y1, hair);
        }
    }

    // ---- gates far to near: structure, rim, trace, marks
    for (int i = 0; i < kGates; ++i) {
        const Gate& G = g[i];
        if (!G.on) continue;
        const View v = view(G);
        const bool is_near = i == near;
        const int slot = stage_slot(G.age);
        if (acc) structure(dl, k, v, form, G.a, k.r2 * G.a, hair, u);
        // rim
        {
            float rim[2 * (kMaxV + 1)];
            for (int j = 0; j < con.n; ++j) v.p(con.xy[2 * j], con.xy[2 * j + 1], &rim[2 * j], &rim[2 * j + 1]);
            rim[2 * con.n] = rim[0];
            rim[2 * con.n + 1] = rim[1];
            const bool hot = is_near && kick > 0.08f;
            if (is_near && k.surge > 0.02f) dl.set_glow(0.55f * k.surge);
            k.color(dl, hot ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : slot, hot ? 1.0f : G.a);
            dl.polyline(hot ? kit::kick_width(kick, hair, u) : hair, con.n + 1, rim);
            dl.set_glow(0.0f);
        }
        // trace: live on the nearest gate, the snapshot of (near - i) births ago behind it
        const int8_t* snap = nullptr;
        if (!is_near) {
            const int back = near - i;
            if (back < 1 || back > m.snap_count - 1) continue;
            snap = m.snap[(m.snap_head - back + kSnaps * 4) % kSnaps];
        } else if (!live_ok) {
            continue;
        }
        if (G.s < 10.0f * u) continue;
        const float far = 1.0f - G.u;
        const float amp = 0.135f * (1.0f + 1.6f * far);
        float tr[2 * (kScopePoints + 1)];
        for (int s = 0; s < kScopePoints; ++s) {
            float ux, uy;
            at(con, static_cast<float>(s) / kScopePoints, &ux, &uy);
            const int ch = (s / 32) & 1;
            const float smp = snap ? static_cast<float>(snap[s]) / 127.0f : clampf(f.scope->points[0][ch][s], -1.0f, 1.0f);
            const float r = 0.9f - amp * smp * std::fabs(smp);
            v.p(con.cx0 + (ux - con.cx0) * r, con.cy0 + (uy - con.cy0) * r, &tr[2 * s], &tr[2 * s + 1]);
        }
        tr[2 * kScopePoints] = tr[0];
        tr[2 * kScopePoints + 1] = tr[1];
        if (is_near && k.surge > 0.02f) dl.set_glow(0.45f * k.surge);
        k.color(dl, is_near ? (acc ? k.acc(kAccent3) : kSlotInk) : slot, is_near ? 0.95f : 0.85f * G.a);
        dl.polyline(hair, kScopePoints + 1, tr);
        dl.set_glow(0.0f);
    }
    // band marks on the two nearest gates (cross arm = band value)
    for (int i = near; i >= 0 && i >= near - 1; --i) {
        if (!g[i].on || !f.bands) continue;
        const View v = view(g[i]);
        for (int pass = 0; pass < 2; ++pass) {
            k.color(dl, pass ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn) : kSlotInkDim, pass ? 1.0f : 0.8f * g[i].a);
            for (int j = 0; j < kMarks; ++j) {
                const float bv = unit(f.bands[(j * 5 + 2) % kBandCount]);
                if ((bv > 0.72f) != (pass == 1)) continue;
                float ux, uy, x, y;
                at(con, (static_cast<float>(j) + 0.5f) / kMarks, &ux, &uy);
                v.p(ux, uy, &x, &y);
                const float arm = (2.0f + 8.0f * bv) * u;
                dl.line(x - arm, y, x + arm, y, hair);
                dl.line(x, y - arm, x, y + arm, hair);
            }
        }
    }
    k.color(dl, kSlotInkDim, 0.8f);
    dl.rect_stroke(T.x, T.y, T.w, T.h, hair);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, T, cn, 14.0f * u);
    {
        const int ms = acc ? k.acc(kAccent) : kSlotHud;
        k.color(dl, ms, 1.0f);
        pixel_font::draw(dl, T.x + 20.0f * u, T.y + 6.0f * u, px, "THRESHOLD // 6-GATE", kAlignLeft, 1.0f, f.text_sink);
        Line sl;
        sl.t.append("ECHO ");
        sl.t.append_uint(static_cast<unsigned>(m.snap_count > 0 ? m.snap_count - 1 : 0), 1);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, T.right() - 20.0f * u, T.y + 6.0f * u, px, sl.str(), kAlignRight, 1.0f, f.text_sink);
    }
    // ---- readout row
    {
        const float ry = B.bottom() - pad - lab;
        Line l;
        l.t.append("GATE ");
        l.t.append_uint(static_cast<unsigned>(base < 0 ? 0 : base % 10000), 4);
        l.t.append("  RATE ");
        l.t.append_fixed2(m.rate);
        l.t.append("/S");
        if (mu.locked) l.t.append("  1 GATE/BAR");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + pad, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - pad, ry, px, mu.playing ? "CROSSING" : "HELD", kAlignRight, 1.0f, f.text_sink);
    }
}

}  // namespace

extern const Scene kSceneCrossing = {"S-11", "CROSSING", "THRESHOLD", &reset, &build};

}  // namespace grwave
