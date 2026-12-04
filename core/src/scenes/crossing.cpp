// Adapted from the author's prior MIT project (see README Provenance).
// S-09 CROSSING: you travel through a corridor of receding thresholds. The nearest threshold carries the
// live waveform, each gate behind it replays the waveform of one gate-period earlier, so the sound you just
// heard recedes down the corridor. A kick heats and widens the nearest rim.
// Ported from the prior DIVE layout: exponential gate spacing (one octave of depth per gate), the nearest
// gate reading live PCM while older gates replay their own quantised snapshot (one per gate birth), the PCM
// trace running inside the rim at 0.9 radius with a signed-square excursion that grows with distance, the
// rim stepping to a hot 2 px on the hit, corridor struts between consecutive gates, a fixed aiming ring, the vanishing point moved at most 6 units by pan, a steady travel clock.
// Upgraded for GRʷAVE: gates are the archetype's threshold (alchemy circle / flower arch / seal frame /
// torii) instead of octagons once awake, older gates replay their snapshot only (no live share: data never
// lies), the band-driven vertex marks replace the autonomous beacons, and the gate you pass through is drawn
// whole as it sweeps out past the window.
//
// Feature -> visual:
//   scope (live)            nearest gate's trace: excursion = sample (signed square), L / R in alternating sectors
//   scope (snapshots)       gate j behind the nearest replays the snapshot taken j gate births ago
//   low_hold                walking pace (0.30 .. 0.58 gates/s), eased over 1.5 s: a steady walk, never a jolt
//   kick (kit::Kick)        the nearest rim turns hot and thickens by up to 4 units (the corridor does not move)
//   depth                   exponential: 1.6x in size per gate, 8 gates, rim weight and alpha fall with
//                           distance, rails converge on the vanishing point; the nearest whole gate spans
//                           62 .. 100 % of the largest size; the one you pass through keeps growing (up to
//                           ~5.6x, its full figure and its last waveform drawn over the corridor) and fades
//                           as you pass under it
//   light bands             POSSESSED only (ramp in with the surge): twelve streaks of light run along the
//                           outside of the walls toward you (parallax); a band's brightness follows its band
//   band[b]                 eight vertex marks on the two nearest gates: cross arm = band value, hot > 0.72
//   pan                     vanishing point +-6 units
// States: DORMANT octagon gates in data slots at scattered angles; AWAKE the octagons morph smoothly into the
// archetype threshold and the corridor turns into an even spiral (it keeps turning in every state);
// MANIFEST the threshold's structure is filled (beams, flowers, stamps, nodes) and corner glyphs frame the
// window; POSSESSED the light bands stream in and the nearest rim and trace glow.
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

constexpr int kGates = 8;          // the passing gate, the nearest whole gate and 7 receding behind it
constexpr float kStep = 1.6f;      // size ratio between consecutive gates (exponential depth, as in DIVE)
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
    float r;           // radius including structure: the fit of a gate that turns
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
    c.r = 1.0f;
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
            c.r = 1.1f;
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
            c.r = 1.29f;
            break;
        case kFieldLuopan:   // seal frame
            put(-1.4f, -1.0f);
            put(1.4f, -1.0f);
            put(1.4f, 1.0f);
            put(-1.4f, 1.0f);
            c.ex = 1.4f;
            c.r = 1.73f;
            break;
        case kFieldTorii:   // the opening between the pillars, under the tie beam
            put(-0.78f, -0.52f);
            put(0.78f, -0.52f);
            put(0.78f, 1.0f);
            put(-0.78f, 1.0f);
            c.cy0 = 0.24f;
            c.ex = 1.16f;
            c.ey = 1.07f;
            c.r = 1.58f;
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

// The costume goes on gradually: w 0 is the neutral octagon, 1 the archetype's threshold, in between both
// are resampled on kMaxV points by perimeter fraction and blended (the octagon is phased so its sample 0
// sits at the same angle as the threshold's first vertex, so the morph does not twist).
void morph_contour(int form, float w, Contour& c) {
    if (w <= 0.001f) { make_contour(-1, c); return; }
    if (w >= 0.999f) { make_contour(form, c); return; }
    Contour o, a;
    make_contour(-1, o);
    make_contour(form, a);
    float ph = (std::atan2(a.xy[1], a.xy[0]) - kPi / 8.0f) / kTau;
    ph -= std::floor(ph);
    c.n = kMaxV;
    for (int i = 0; i < kMaxV; ++i) {
        const float t = static_cast<float>(i) / kMaxV;
        float ox, oy, ax, ay;
        at(o, t + ph, &ox, &oy);
        at(a, t, &ax, &ay);
        c.xy[2 * i] = ox + (ax - ox) * w;
        c.xy[2 * i + 1] = oy + (ay - oy) * w;
    }
    c.cx0 = a.cx0 * w;
    c.cy0 = a.cy0 * w;
    c.ex = 1.0f + (a.ex - 1.0f) * w;
    c.ey = 1.0f + (a.ey - 1.0f) * w;
    c.r = 1.0f + (a.r - 1.0f) * w;
    finish(c);
}

struct Gate {
    float s;      // half-height in px
    float q;      // size relative to the nearest gate at its largest (depth cue: 1 near .. ~0.2 far)
    float lw;     // rim width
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

// Segment x0,y0 -> x1,y1 clipped to R (Liang-Barsky); nothing when it misses R.
void clipped_line(DrawList& dl, const Rect& R, float x0, float y0, float x1, float y1, float lw) {
    const float dx = x1 - x0, dy = y1 - y0;
    float t0 = 0.0f, t1 = 1.0f;
    const float p[4] = {-dx, dx, -dy, dy};
    const float q[4] = {x0 - R.x, R.right() - x0, y0 - R.y, R.bottom() - y0};
    for (int i = 0; i < 4; ++i) {
        if (std::fabs(p[i]) < 1e-6f) {
            if (q[i] < 0.0f) return;
            continue;
        }
        const float r = q[i] / p[i];
        if (p[i] < 0.0f) t0 = maxf(t0, r);
        else t1 = minf(t1, r);
        if (t0 > t1) return;
    }
    dl.line(x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, lw);
}

// q: gate size relative to the nearest (depth); rw: the gate's rim width. Near gates carry the full figure.
void structure(DrawList& dl, const forms::Look& k, const View& v, int form, float la, float fa, float q, float rw,
               float hair, float u) {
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
    const float sw = maxf(hair, kit::snap(0.6f * rw, hair));   // structure lines follow the rim's depth weight
    const bool full = q > 0.55f;                                // the nearest tier carries the whole figure
    switch (form) {
        case kFieldAlchemy: {   // inscribed triangle, nodes at the cardinal points; near: hexagram + inner circle
            k.color(dl, k.acc(kAccent), (full ? 0.8f : 0.5f) * la);
            for (int tri = 0; tri < (full ? 2 : 1); ++tri) {
                float t[8];
                for (int i = 0; i < 3; ++i) {
                    const float a = (tri ? 0.5f : -0.5f) * kPi + kTau * static_cast<float>(i) / 3.0f;
                    v.p(0.92f * std::cos(a), 0.92f * std::sin(a), &t[2 * i], &t[2 * i + 1]);
                }
                t[6] = t[0];
                t[7] = t[1];
                dl.polyline(sw, 4, t);
            }
            if (full) {   // the inner circle touches the triangles' sides
                float c[2 * 25];
                for (int i = 0; i <= 24; ++i) {
                    const float a = kTau * static_cast<float>(i) / 24.0f;
                    v.p(0.46f * std::cos(a), 0.46f * std::sin(a), &c[2 * i], &c[2 * i + 1]);
                }
                dl.polyline(sw, 25, c);
            }
            if (fa > 0.01f && full) {
                for (int i = 0; i < 4; ++i) {
                    const float a = 0.5f * kPi * static_cast<float>(i);
                    k.color(dl, k.acc(i % 2 ? kAccent3 : kAccent2), fa);
                    const float r = minf(0.07f, 7.0f * u / maxf(v.s, 1.0f));   // capped: no giant blocks up close
                    rect_poly(std::cos(a) - r, std::sin(a) - r, std::cos(a) + r, std::sin(a) + r, true, lw);
                }
            }
            break;
        }
        case kFieldSunburst: {   // marigold flowers along the arch head, festive colours in turn
            if (full) {   // the inner arch line: posts and head, so the arch reads before the flowers open
                float d[2 * 15];
                int nd = 0;
                v.p(-0.68f, 1.0f, &d[0], &d[1]);
                nd = 1;
                for (int i = 0; i <= 12; ++i) {
                    const float a = kPi + kPi * static_cast<float>(i) / 12.0f;
                    v.p(0.68f * std::cos(a), -0.2f + 0.68f * std::sin(a), &d[2 * nd], &d[2 * nd + 1]);
                    ++nd;
                }
                v.p(0.68f, 1.0f, &d[2 * nd], &d[2 * nd + 1]);
                ++nd;
                k.color(dl, k.acc(kAccent2), 0.6f * la);
                dl.polyline(sw, nd, d);
            }
            if (fa <= 0.01f || q < 0.3f) break;
            static const int kCol[3] = {kAccent, kAccent2, kAccent3};
            const float ds = minf(maxf(hair * 2.0f, 0.09f * v.s), 12.0f * u);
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
            rect_poly(-1.28f, -0.88f, 1.28f, 0.88f, false, sw);
            if (fa > 0.01f) {
                k.color(dl, k.acc(kAccent), fa);
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2) {
                        const float x = 1.34f * sx, y = 0.94f * sy, e = minf(0.06f, 6.0f * u / maxf(v.s, 1.0f));
                        rect_poly(x - e, y - e, x + e, y + e, true, lw);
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
                dl.polyline(sw, 8, o);
                rect_poly(-0.98f, -0.64f, 0.98f, -0.52f, false, sw);
                rect_poly(-0.9f, -0.86f, -0.78f, 1.0f, false, sw);
                rect_poly(0.78f, -0.86f, 0.9f, 1.0f, false, sw);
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

    // ---- travel: a steady walk. The pace follows the held low end slowly (1.5 s), never the single hit, so
    // the corridor glides instead of twitching on every kick; a hold or a pause stops it.
    if (mu.dt > 0.0f) {
        const float target = 0.30f + 0.28f * mu.hold;
        m.rate += (target - m.rate) * (1.0f - std::exp(-mu.dt / 1.5f));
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
    const float w = smooth01(clamp01((k.r1 - 0.1f) / 0.8f));   // costume morph, eased over AWAKE's reveal
    const bool acc = w > 0.5f;
    const int form = static_cast<int>(k.a->field);
    Contour con;
    morph_contour(form, w, con);
    const float vx = T.cx() + clampf(ft.pan, -1.0f, 1.0f) * 6.0f * u, vy = T.cy();
    // Exponential corridor (one step of kStep in size per gate, as in the prior DIVE): a gate of index i has
    // half-height smax * kStep^(frac - i). g[1] is the nearest whole gate (smax / kStep .. smax, it carries the
    // live trace), g[2..] recede to the vanishing point, g[0] is the gate you are passing through: it keeps
    // growing, faster as it closes in, sweeps out past the window edges and fades as you pass under it.
    // a costumed gate turns all the time, so it is fitted by its radius (blended in with the morph)
    const float fy = con.ey + (con.r - con.ey) * w, fx = con.ex + (con.r - con.ex) * w;
    const float smax = minf((0.5f * T.h - 2.0f * u) / fy, (0.5f * T.w - 8.0f * u) / fx);
    const float frac = static_cast<float>(m.travel.t - std::floor(m.travel.t));
    const float rot = static_cast<float>(std::fmod(m.travel.t * 0.24, 6.283185307179586));   // a slow, even turn
    // the costumed tunnel spins steadily on the travel clock (it stops with the walk on pause)
    const float spin = static_cast<float>(std::fmod(m.travel.t * 0.55, 6.283185307179586));

    Gate g[kGates + 1];
    for (int i = 0; i <= kGates; ++i) {
        Gate& G = g[i];
        G.age = base + i;   // invariant while the gate travels: i drops by one when base steps
        G.s = smax * std::pow(kStep, frac - static_cast<float>(i));
        G.q = minf(1.0f, G.s / smax);
        // the corridor keeps turning in every state: the octagons at scattered angles; the costumed gates as
        // a spinning vortex (the whole tunnel turns, and deeper gates are twisted further, so each gate also
        // turns as it comes toward you). Blended with the morph so nothing jumps.
        const float d = maxf(0.0f, static_cast<float>(i) - frac);   // depth in gates, continuous in flight
        const float vortex = spin + 0.22f * std::pow(d, 1.3f);
        G.rot = (1.0f - w) * (rot + static_cast<float>(G.age % 17) * 0.38f) + w * vortex;
        // depth cue: born out of the far dark, full on the near gates
        float a = clamp01(0.15f + 0.85f * std::pow(G.q, 0.8f));
        if (i == kGates) a *= frac;
        if (i == 0) {
            G.s = smax * std::pow(kStep, frac) * (1.0f + 2.2f * frac * frac);   // up to ~5.6x: off screen
            G.q = 1.0f;
            a = 1.0f - smooth01(clamp01((frac - 0.35f) / 0.65f));
        }
        G.a = clamp01(a);
        // line weight falls with distance: 2.4 units on the nearest gate, a hairline far away; the passing
        // gate thickens as it closes in (up to 7 units)
        G.lw = i == 0 ? maxf(hair, kit::snap(minf(7.0f * u, 2.4f * u * std::pow(G.s / smax, 0.6f)), hair))
                      : maxf(hair, kit::snap(2.4f * u * std::pow(G.q, 1.6f), hair));
        G.on = G.a > 0.02f && G.s >= 3.0f * hair;
    }
    const int near = 1;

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

    // ---- light bands: streaks of light running along the outside of the walls toward you, on the same
    // exponential law at a slightly faster pace (parallax), each tapering from a faint tail to a bright head
    // and sweeping out past the window edges. A band's brightness follows its spectrum band.
    // They are POSSESSED's costume, like the procession's emblem: absent before, they ramp in with the surge.
    if (const float pz = smooth01(clamp01(2.0f * k.surge)); pz > 0.01f) {
        constexpr int kBands = 12;
        const float reach = 0.5f * (con.ex + con.ey);
        const float wmax = maxf(hair, kit::snap(3.4f * u, hair));
        dl.set_glow(0.45f + 0.35f * k.r2 + 0.2f * k.surge);
        for (int i = 0; i < kBands; ++i) {
            const unsigned h = static_cast<unsigned>(i) * 2654435761u;
            const float uo = static_cast<float>(std::fmod(m.travel.t * 0.16 + static_cast<double>(hash01(h + 5u)), 1.0));
            const float theta = kTau * (static_cast<float>(i) + 0.6f * hash01(h + 3u)) / kBands + 0.4f * rot;
            const float rr = reach * (1.12f + 0.4f * hash01(h + 7u));
            const float bv = f.bands ? unit(f.bands[(i * 7 + 3) % kBandCount]) : 0.0f;
            const float oa = clamp01(5.0f * uo) * clamp01(4.0f * (1.0f - uo)) * (0.5f + 0.5f * bv) * pz;
            if (oa < 0.02f) continue;
            const float cs = std::cos(theta), sn = std::sin(theta);
            const int slot = acc ? k.acc(i % 2 ? kAccentGlow : kAccent2) : (i % 2 ? kSlotPrimary : kSlotSecondary);
            static const float kSeg[4] = {0.0f, 0.07f, 0.14f, 0.22f};   // head .. tail, in flight fraction
            static const float kFade[3] = {1.0f, 0.5f, 0.2f};
            for (int s = 0; s < 3; ++s) {
                const float r0 = smax * 0.035f * std::pow(40.0f, uo - kSeg[s]) * rr;
                const float r1 = smax * 0.035f * std::pow(40.0f, uo - kSeg[s + 1]) * rr;
                const float lw = maxf(hair, kit::snap(wmax * std::pow(uo, 1.3f) * (1.0f - 0.25f * s), hair));
                k.color(dl, slot, oa * kFade[s]);
                clipped_line(dl, T, vx + cs * r1, vy + sn * r1, vx + cs * r0, vy + sn * r0, lw);
            }
        }
        dl.set_glow(0.0f);
    }

    // ---- corridor rails: eight rails between consecutive gates, from the nearest gate out to the window
    // edge, and from the farthest gate on to the vanishing point
    for (int i = near; i <= kGates; ++i) {
        if (!g[i].on) continue;
        const View a = view(g[i]);
        const bool last = i == kGates || !g[i + 1].on;
        for (int j = 0; j < kMarks; ++j) {
            float ux, uy, x0, y0, x1, y1;
            at(con, (static_cast<float>(j) + 0.5f) / kMarks, &ux, &uy);
            a.p(ux, uy, &x0, &y0);
            if (last) {   // fades into the dark
                k.color(dl, stage_slot(g[i].age), 0.12f * g[i].a);
                dl.line(x0, y0, vx, vy, hair);
            } else {
                view(g[i + 1]).p(ux, uy, &x1, &y1);
                k.color(dl, stage_slot(g[i].age), 0.1f + 0.4f * g[i].a);
                dl.line(x0, y0, x1, y1, hair);
            }
            if (i != near) continue;
            const float dx = x0 - vx, dy = y0 - vy;   // out along the ray to the window boundary
            float t = 1e9f;
            if (dx > 1e-3f) t = minf(t, (T.right() - vx) / dx);
            if (dx < -1e-3f) t = minf(t, (T.x - vx) / dx);
            if (dy > 1e-3f) t = minf(t, (T.bottom() - vy) / dy);
            if (dy < -1e-3f) t = minf(t, (T.y - vy) / dy);
            if (!(t < 1e8f) || t <= 1.0f) continue;
            k.color(dl, stage_slot(g[i].age), 0.5f);
            dl.line(x0, y0, vx + dx * t, vy + dy * t, hair);
        }
    }

    // ---- gates far to near: structure, rim, trace, marks
    for (int i = kGates; i >= near; --i) {
        const Gate& G = g[i];
        if (!G.on) continue;
        const View v = view(G);
        const bool is_near = i == near;
        const int slot = stage_slot(G.age);
        // the far gates are bare rims: the figure is read on the near ones, depth on the receding rims
        // three lit tiers with depth (near: the whole figure at full light; middle: outline and fills, dimmer;
        // far: outline only, faint), each fading in as it comes out of the dark so no tier pops
        if (w > 0.01f && G.q > 0.2f) {
            const float tier = smooth01(clamp01((G.q - 0.2f) / 0.1f)) * (0.3f + 0.7f * smooth01(clamp01((G.q - 0.2f) / 0.7f)));
            const float fill = G.q > 0.3f ? smooth01(clamp01((G.q - 0.3f) / 0.1f)) * std::pow(G.q, 0.8f) : 0.0f;
            structure(dl, k, v, form, w * G.a * tier, w * k.r2 * G.a * fill, G.q, G.lw, hair, u);
        }
        // rim
        {
            float rim[2 * (kMaxV + 1)];
            for (int j = 0; j < con.n; ++j) v.p(con.xy[2 * j], con.xy[2 * j + 1], &rim[2 * j], &rim[2 * j + 1]);
            rim[2 * con.n] = rim[0];
            rim[2 * con.n + 1] = rim[1];
            const bool hot = is_near && kick > 0.08f;
            if (is_near && k.surge > 0.02f) dl.set_glow(0.55f * k.surge);
            k.color(dl, hot ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : slot, hot ? 1.0f : G.a);
            dl.polyline(hot ? G.lw + kit::snap(5.0f * u * kick, hair) : G.lw, con.n + 1, rim);
            // the kick's echo: a copy of the rim runs down the corridor away from you and fades with the kick
            if (is_near && kick > 0.05f && !f.reduced_motion) {
                const float e = 0.88f - 0.4f * (1.0f - kick);
                float er[2 * (kMaxV + 1)];
                for (int j = 0; j <= con.n; ++j) {
                    er[2 * j] = vx + (rim[2 * j] - vx) * e;
                    er[2 * j + 1] = vy + (rim[2 * j + 1] - vy) * e;
                }
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.8f * kick);
                dl.polyline(maxf(hair, kit::snap(2.0f * u * kick, hair)), con.n + 1, er);
            }
            dl.set_glow(0.0f);
        }
        // trace: live on the nearest gate, the snapshot of (i - near) births ago behind it
        const int8_t* snap = nullptr;
        if (!is_near) {
            const int back = i - near;
            if (back < 1 || back > m.snap_count - 1) continue;
            snap = m.snap[(m.snap_head - back + kSnaps * 4) % kSnaps];
        } else if (!live_ok) {
            continue;
        }
        if (G.s < 10.0f * u) continue;
        const float amp = is_near ? 0.2f : 0.135f * (1.0f + 1.6f * (1.0f - G.q));
        const float r0 = is_near ? 0.86f : 0.9f;
        float tr[2 * (kScopePoints + 1)];
        for (int s = 0; s < kScopePoints; ++s) {
            float ux, uy;
            at(con, static_cast<float>(s) / kScopePoints, &ux, &uy);
            const int ch = (s / 32) & 1;
            const float smp = snap ? static_cast<float>(snap[s]) / 127.0f : clampf(f.scope->points[0][ch][s], -1.0f, 1.0f);
            const float r = r0 - amp * smp * std::fabs(smp);
            v.p(con.cx0 + (ux - con.cx0) * r, con.cy0 + (uy - con.cy0) * r, &tr[2 * s], &tr[2 * s + 1]);
        }
        tr[2 * kScopePoints] = tr[0];
        tr[2 * kScopePoints + 1] = tr[1];
        if (is_near && k.surge > 0.02f) dl.set_glow(0.45f * k.surge);
        k.color(dl, is_near ? (acc ? k.acc(kAccent3) : kSlotInk) : slot, is_near ? 1.0f : 0.85f * G.a);
        dl.polyline(is_near ? maxf(hair, kit::snap(1.5f * u, hair)) : hair, kScopePoints + 1, tr);
        dl.set_glow(0.0f);
    }
    // band marks on the three nearest gates (cross arm = band value), smaller and dimmer with depth
    for (int i = near; i <= near + 2; ++i) {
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
                const float arm = (2.0f + 8.0f * bv) * u * (i == near ? 1.0f : i == near + 1 ? 0.75f : 0.5f);
                const float aw = i == near ? maxf(hair, kit::snap(1.0f * u, hair)) : hair;
                dl.line(x - arm, y, x + arm, y, aw);
                dl.line(x, y - arm, x, y + arm, aw);
            }
        }
    }
    // ---- the gate you are passing through, nearest of all: its whole figure (rim, beams, flowers, stamps)
    // and the waveform it carried when it was the live gate rush out past the window edges, clipped to the
    // screen. It is drawn over the corridor, so you read it as passing in front of everything else.
    if (g[0].on) {
        const Gate& G = g[0];
        const View v = view(G);
        const int slot = stage_slot(G.age);
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
        dl.clip_rect(T.x, T.y, T.w, T.h);
        if (k.surge > 0.02f) dl.set_glow(0.5f * k.surge);
        if (w > 0.01f) structure(dl, k, v, form, w * G.a, w * k.r2 * G.a, 1.0f, G.lw, hair, u);
        float rim[2 * (kMaxV + 1)];
        for (int j = 0; j < con.n; ++j) v.p(con.xy[2 * j], con.xy[2 * j + 1], &rim[2 * j], &rim[2 * j + 1]);
        rim[2 * con.n] = rim[0];
        rim[2 * con.n + 1] = rim[1];
        k.color(dl, slot, G.a);
        dl.polyline(G.lw, con.n + 1, rim);
        if (m.snap_count > 0) {
            const int8_t* snap = m.snap[m.snap_head];
            float tr[2 * (kScopePoints + 1)];
            for (int s = 0; s < kScopePoints; ++s) {
                float ux, uy;
                at(con, static_cast<float>(s) / kScopePoints, &ux, &uy);
                const float smp = static_cast<float>(snap[s]) / 127.0f;
                const float r = 0.86f - 0.2f * smp * std::fabs(smp);
                v.p(con.cx0 + (ux - con.cx0) * r, con.cy0 + (uy - con.cy0) * r, &tr[2 * s], &tr[2 * s + 1]);
            }
            tr[2 * kScopePoints] = tr[0];
            tr[2 * kScopePoints + 1] = tr[1];
            k.color(dl, acc ? k.acc(kAccent3) : kSlotInk, 0.8f * G.a);
            dl.polyline(maxf(hair, kit::snap(0.6f * G.lw, hair)), kScopePoints + 1, tr);
        }
        dl.set_glow(0.0f);
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
    }
    k.color(dl, kSlotInkDim, 0.8f);
    dl.rect_stroke(T.x, T.y, T.w, T.h, hair);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, T, cn, 14.0f * u);
    {
        const char* title = "THRESHOLD // 8-GATE";
        Line sl;
        sl.t.append("ECHO ");
        sl.t.append_uint(static_cast<unsigned>(m.snap_count > 0 ? m.snap_count - 1 : 0), 1);
        // the readouts sit on the screen colour so the largest gates pass behind them
        const float bh = 7.0f * px + 4.0f * u, by = T.y + 6.0f * u - 2.0f * u;
        const float tw = pixel_font::width(title, px), ew = pixel_font::width(sl.str(), px);
        k.color(dl, kSlotScreen, 0.85f);
        dl.rect(T.x + 18.0f * u, by, tw + 4.0f * u, bh);
        dl.rect(T.right() - 22.0f * u - ew, by, ew + 4.0f * u, bh);
        const int ms = acc ? k.acc(kAccent) : kSlotHud;
        k.color(dl, ms, 1.0f);
        pixel_font::draw(dl, T.x + 20.0f * u, T.y + 6.0f * u, px, title, kAlignLeft, 1.0f, f.text_sink);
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
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + pad, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - pad, ry, px, mu.playing ? "CROSSING" : "HELD", kAlignRight, 1.0f, f.text_sink);
    }
}

}  // namespace

extern const Scene kSceneCrossing = {"S-09", "CROSSING", "THRESHOLD", &reset, &build};

}  // namespace grwave
