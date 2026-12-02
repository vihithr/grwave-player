// S-06 GATE: the archetype's own structure frames the stage; the left and the right channel pour in
// through the door gaps as two streams and rise through the opening. The face already shows the
// spectrum, so nothing here repeats it: the gate shows how the two channels meet.
//
// Feature -> visual (visual-design.md §8):
//   env_l/env_r  each channel is a stream of motes entering at its door edge along the floor, then
//                turning up into the opening: density (motes / s) and speed = that channel's envelope
//   hit_l/hit_r  a channel onset (kit::Kick on the channel hit) launches a burst of large motes from
//                that door only
//   corr         where the streams rise: corr 1 (mono) = both turn up at the centre and fuse into one
//                column; corr <= 0 (wide / out of phase) = two separate columns near the doors. Thin
//                guide paths draw the current route even when few motes are in flight. MERGE readout.
//   flux         band change sheds sparks from the foot of the column(s); a jump in flux bursts
//   tail         decay since the last low hit: a veil of light in the opening, from the floor up to
//                (1 - tail) of the column height, fading as it falls (gone once the tail has died)
//   width        the gate opens: aperture 50 % (mono) .. 100 % (wide), door leaves slide back
//   low          depth breathes: spacing of the receding frames behind the opening
//   surge        POSSESSED: the opening floods with light, beams leave through the door gap
//   low_hold/hit the whole structure breathes with low_hold (scale 0.94 .. 1.0). A kick (kit::Kick on
//                low_hit) jolts it to full size, pulls the depth frames deeper, drops a hot 3 px copy
//                of the opening into the depth and bursts rays through it (ray length = the kick).
//   Pause freezes motes, sparks and sway; a seek drops motes and sparks.
// The structure comes from archetype data (field form, corner glyph, rail form, palette):
// alchemy circle, arch of flags, paifang with talisman strips, torii. DORMANT shows a neutral lab portal.
// Layout is fitted into SceneCtx::body (design box 940 x 450 units); nothing is drawn outside it.
#include <cmath>

#include "dynamics/clock.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

constexpr int kMotes = 512;    // both streams share the pool
constexpr int kSparks = 64;

constexpr float kFitW = 940.0f;
constexpr float kFitH = 450.0f;
constexpr float kA = 190.0f;        // half width of the opening at full aperture
constexpr float kH = 95.0f;         // half height of the flow area (column top at -kH)
constexpr float kApMin = 0.5f;      // aperture at width 0
constexpr float kFloor = 125.0f;    // threshold line below the horizon
constexpr float kRailH = 12.0f;     // archetype rail under the threshold
constexpr float kFlowY = 82.0f;     // floor of the streams
constexpr float kLane = 6.0f;       // half width of one stream

struct Mote {
    float d, lane, mult;   // distance along the route (d < 0 = free slot), lateral lane -1..1, speed factor
    signed char side;      // -1 left channel, +1 right channel
    unsigned char big;     // launched by a channel onset
};

struct Spark {
    float x, y, vx, vy, life;   // design units; life <= 0 = free
};

struct Mem {
    float width, low, flux, sep, flux_prev;
    float spawn[2];
    float spark_acc;
    unsigned rng;
    int next, next_spark;
    Mote motes[kMotes];
    Spark sparks[kSparks];
    ElasticClock clock;
    int prev_beat;
    kit::Kick kk;       // discrete kick event: the gate jolts, a hot frame drops into the depth, rays burst
    kit::Kick kl, kr;   // channel onsets (hit_l / hit_r): a burst from that door
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "gate state exceeds scene memory");

void clear_flow(Mem& m) {
    for (Mote& o : m.motes) o = Mote{-1.0f, 0.0f, 0.0f, 0, 0};
    for (Spark& s : m.sparks) s.life = 0.0f;
    m.spawn[0] = m.spawn[1] = m.spark_acc = 0.0f;
}

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    m->width = m->low = m->flux = m->flux_prev = 0.0f;
    m->sep = 1.0f;
    m->rng = 0x51a7eu;
    m->next = m->next_spark = 0;
    clear_flow(*m);
    m->clock.reset();
    m->prev_beat = -1;
    m->kk = kit::Kick{};
    m->kl = kit::Kick{};
    m->kr = kit::Kick{};
}

float rnd(Mem& m) {
    m.rng = m.rng * 1664525u + 1013904223u;
    return static_cast<float>(m.rng >> 8) / 16777216.0f;
}

// Route of one channel's stream (design units): along the floor from the door edge, a quarter turn of
// radius rc, then straight up the column at x = side * sep. pos() maps a distance and a lane to a point.
struct Route {
    float half, sep, rc, run, arc, col;
    float length() const { return run + arc + col; }
    // frac = 0 on the floor, 0..1 up the column (for fading)
    void pos(float d, float lane, int side, float* x, float* y, float* frac) const {
        const float o = lane * minf(kLane, maxf(1.0f, rc));
        float xl, yl;   // left-side route (x < 0), mirrored for the right
        *frac = 0.0f;
        if (d < run) {
            xl = -half + d;
            yl = kFlowY + o;
        } else if (d < run + arc) {
            const float th = 0.5f * kPi * (1.0f - (d - run) / maxf(1e-3f, arc));   // pi/2 -> 0
            const float r = rc + o;
            xl = -(sep + rc) + std::cos(th) * r;
            yl = (kFlowY - rc) + std::sin(th) * r;
        } else {
            const float t = clamp01((d - run - arc) / maxf(1e-3f, col));
            xl = -sep + o * (1.0f + 1.4f * t);   // the column fans out a little as it rises
            yl = (kFlowY - rc) - (d - run - arc);
            *frac = t;
        }
        *x = side < 0 ? xl : -xl;
        *y = yl;
    }
};

Route route_of(float half, float sep_frac) {
    Route r;
    r.half = half;
    r.sep = clamp01(sep_frac) * maxf(0.0f, half - 34.0f);
    r.rc = clampf(half - r.sep - 6.0f, 2.0f, 28.0f);
    r.run = maxf(0.0f, half - r.sep - r.rc);
    r.arc = 0.5f * kPi * r.rc;
    r.col = maxf(0.0f, (kFlowY - r.rc) + kH);
    return r;
}

struct Geo {
    float S, cx, hy;
    float X(float d) const { return cx + d * S; }
    float Y(float d) const { return hy + d * S; }
};

float ap_of(float width) { return kApMin + (1.0f - kApMin) * clamp01(width); }

// ---- opening contours (design units, relative to the horizon centre) ---------------------------

// Writes the closed contour of the opening for a field form. Returns the point count (<= 64).
int contour(int form, float* xy) {
    int n = 0;
    auto put = [&](float x, float y) {
        xy[2 * n] = x;
        xy[2 * n + 1] = y;
        ++n;
    };
    switch (form) {
        case kFieldAlchemy:
            for (int i = 0; i < 48; ++i) {
                const float a = kTau * static_cast<float>(i) / 48.0f;
                put(std::cos(a) * 214.0f, std::sin(a) * 214.0f);
            }
            break;
        case kFieldSunburst:   // posts + elliptical arch
            put(-212.0f, kFloor);
            for (int i = 0; i <= 24; ++i) {
                const float a = kPi + kPi * static_cast<float>(i) / 24.0f;
                put(std::cos(a) * 212.0f, -60.0f + std::sin(a) * 150.0f);
            }
            put(212.0f, kFloor);
            break;
        case kFieldLuopan:   // paifang: central bay under the main lintel
            put(-205.0f, -118.0f); put(205.0f, -118.0f); put(205.0f, kFloor); put(-205.0f, kFloor);
            break;
        case kFieldTorii:
            put(-205.0f, -118.0f); put(205.0f, -118.0f); put(205.0f, kFloor); put(-205.0f, kFloor);
            break;
        default:
            put(-215.0f, -125.0f); put(215.0f, -125.0f); put(215.0f, kFloor); put(-215.0f, kFloor);
            break;
    }
    return n;
}

// Half height of the opening at x (design units), for the door leaves.
float open_top(int form, float x) {
    if (form == kFieldAlchemy) return -std::sqrt(maxf(0.0f, 214.0f * 214.0f - x * x));
    return -kH - 8.0f;
}
float open_bottom(int form, float x) {
    if (form == kFieldAlchemy) return std::sqrt(maxf(0.0f, 214.0f * 214.0f - x * x));
    return kH + 8.0f;
}

Rect frame_box(int form) {   // design-unit bounds of the structure (for the corner glyphs)
    switch (form) {
        case kFieldAlchemy: return Rect{-226.0f, -214.0f, 452.0f, 428.0f};
        case kFieldSunburst: return Rect{-232.0f, -222.0f, 464.0f, 222.0f + kFloor};
        case kFieldLuopan: return Rect{-312.0f, -210.0f, 624.0f, 210.0f + kFloor};
        case kFieldTorii: return Rect{-270.0f, -194.0f, 540.0f, 194.0f + kFloor};
        default: return Rect{-232.0f, -142.0f, 464.0f, 142.0f + kFloor};
    }
}

// Top of the archetype rail, under the threshold.
float rail_y(int) { return kFloor + 6.0f; }

void stroke_contour(DrawList& dl, const Geo& g, const float* c, int n, float scale, float lw) {
    float xy[2 * 65];
    for (int i = 0; i < n; ++i) {
        xy[2 * i] = g.X(c[2 * i] * scale);
        xy[2 * i + 1] = g.Y(c[2 * i + 1] * scale);
    }
    xy[2 * n] = xy[0];
    xy[2 * n + 1] = xy[1];
    dl.polyline(lw, n + 1, xy);
}

// ---- structures ---------------------------------------------------------------------------------

struct Pen {
    DrawList& dl;
    const forms::Look& k;
    const Geo& g;
    float lw;
    void rect(float x, float y, float w, float h) const { dl.rect(g.X(x), g.Y(y), w * g.S, h * g.S); }
    void rect_stroke(float x, float y, float w, float h, float l) const {
        dl.rect_stroke(g.X(x), g.Y(y), w * g.S, h * g.S, l);
    }
    void line(float x0, float y0, float x1, float y1, float l) const { dl.line(g.X(x0), g.Y(y0), g.X(x1), g.Y(y1), l); }
    void poly(int n, const float* d) const {
        float xy[2 * 64];
        for (int i = 0; i < n; ++i) {
            xy[2 * i] = g.X(d[2 * i]);
            xy[2 * i + 1] = g.Y(d[2 * i + 1]);
        }
        dl.polygon(n, xy);
    }
    void polyline(int n, const float* d, float l) const {
        float xy[2 * 64];
        for (int i = 0; i < n; ++i) {
            xy[2 * i] = g.X(d[2 * i]);
            xy[2 * i + 1] = g.Y(d[2 * i + 1]);
        }
        dl.polyline(l, n, xy);
    }
};

// DORMANT: a neutral lab portal with graduated posts.
void neutral_gate(const Pen& p, float a) {
    if (a <= 0.01f) return;
    p.k.color(p.dl, kSlotInkDim, 0.75f * a);
    p.rect_stroke(-231.0f, -125.0f, 16.0f, 125.0f + kFloor, p.lw);
    p.rect_stroke(215.0f, -125.0f, 16.0f, 125.0f + kFloor, p.lw);
    p.rect_stroke(-247.0f, -141.0f, 494.0f, 16.0f, p.lw);
    p.k.color(p.dl, kSlotInkDim, 0.55f * a);
    const float len = (125.0f + kFloor) * p.g.S;
    shapes::tick_scale(p.dl, p.g.X(-215.0f), p.g.Y(-125.0f), len, true, 25, 5, 3.0f * p.g.S, 7.0f * p.g.S, 1, p.k.hair);
    shapes::tick_scale(p.dl, p.g.X(215.0f), p.g.Y(-125.0f), len, true, 25, 5, 3.0f * p.g.S, 7.0f * p.g.S, -1, p.k.hair);
    shapes::tick_scale(p.dl, p.g.X(-kA), p.g.Y(-141.0f), 2.0f * kA * p.g.S, false, 20, 5, 3.0f * p.g.S, 6.0f * p.g.S, 1,
                       p.k.hair);
}

void alchemy_gate(const Pen& p, float la, float fa) {
    const Geo& g = p.g;
    const float R = 214.0f;
    p.k.color(p.dl, p.k.acc(kAccent), la);
    p.dl.arc(g.X(0), g.Y(0), R * g.S, 0.0f, kTau, p.lw * (1.0f + 1.5f * fa));
    p.dl.arc(g.X(0), g.Y(0), 204.0f * g.S, 0.0f, kTau, p.k.hair);
    for (int i = 0; i < 48; ++i) {   // graduation between the rings
        const float a = kTau * static_cast<float>(i) / 48.0f;
        const float r0 = i % 4 == 0 ? 200.0f : 205.0f;
        p.line(std::cos(a) * r0, std::sin(a) * r0, std::cos(a) * 213.0f, std::sin(a) * 213.0f, p.k.hair);
    }
    // triangle, point up, inscribed in the inner ring (behind the data)
    p.k.color(p.dl, p.k.acc(kAccent), 0.45f * la);
    float tri[8];
    for (int i = 0; i < 3; ++i) {
        const float a = -0.5f * kPi + kTau * static_cast<float>(i) / 3.0f;
        tri[2 * i] = std::cos(a) * 204.0f;
        tri[2 * i + 1] = std::sin(a) * 204.0f;
    }
    tri[6] = tri[0];
    tri[7] = tri[1];
    p.polyline(4, tri, p.k.hair);
    // four node circles at the cardinal points
    for (int i = 0; i < 4; ++i) {
        const float a = 0.5f * kPi * static_cast<float>(i);
        const float x = g.X(std::cos(a) * R), y = g.Y(std::sin(a) * R);
        p.k.color(p.dl, kSlotScreen, 1.0f);
        p.dl.rect(x - 7.0f * g.S, y - 7.0f * g.S, 14.0f * g.S, 14.0f * g.S);
        p.k.color(p.dl, p.k.acc(i % 2 ? kAccent3 : kAccent2), la);
        p.dl.arc(x, y, 7.0f * g.S, 0.0f, kTau, p.lw);
        if (fa > 0.01f) {
            p.k.color(p.dl, p.k.acc(i % 2 ? kAccent3 : kAccent2), 0.8f * fa);
            p.dl.arc(x, y, 3.0f * g.S, 0.0f, kTau, p.lw);
        }
    }
}

void arch_gate(const Pen& p, float la, float fa) {
    // posts and the arch band
    float band[2 * 52];
    int n = 0;
    for (int i = 0; i <= 24; ++i) {
        const float a = kPi + kPi * static_cast<float>(i) / 24.0f;
        band[2 * n] = std::cos(a) * 228.0f;
        band[2 * n + 1] = -60.0f + std::sin(a) * 166.0f;
        ++n;
    }
    for (int i = 24; i >= 0; --i) {
        const float a = kPi + kPi * static_cast<float>(i) / 24.0f;
        band[2 * n] = std::cos(a) * 212.0f;
        band[2 * n + 1] = -60.0f + std::sin(a) * 150.0f;
        ++n;
    }
    if (fa > 0.01f) {
        p.k.color(p.dl, p.k.acc(kAccent), 0.75f * fa);
        p.poly(n, band);
        p.rect(-228.0f, -60.0f, 16.0f, 60.0f + kFloor);
        p.rect(212.0f, -60.0f, 16.0f, 60.0f + kFloor);
    }
    p.k.color(p.dl, p.k.acc(kAccent), la);
    p.polyline(25, band, p.lw);
    p.polyline(25, band + 50, p.lw);
    p.rect_stroke(-228.0f, -60.0f, 16.0f, 60.0f + kFloor, p.lw);
    p.rect_stroke(212.0f, -60.0f, 16.0f, 60.0f + kFloor, p.lw);
    // sun rays above the arch
    p.k.color(p.dl, p.k.acc(kAccent2), 0.6f * la);
    for (int i = 1; i < 12; ++i) {
        const float a = kPi + kPi * static_cast<float>(i) / 12.0f;
        p.line(std::cos(a) * 236.0f, -60.0f + std::sin(a) * 174.0f, std::cos(a) * 262.0f, -60.0f + std::sin(a) * 198.0f,
               p.lw);
    }
    // papel picado flags hanging from a string under the arch, three festive colours in turn
    static const int kCol[3] = {kAccent, kAccent2, kAccent3};
    for (int i = 0; i < 11; ++i) {
        const float a = kPi * (1.0f + (0.2f + 0.6f * static_cast<float>(i) / 10.0f));
        const float x = std::cos(a) * 198.0f, y = -60.0f + std::sin(a) * 136.0f;
        const float w = 15.0f, h = 19.0f;
        const float f[14] = {x - 0.5f * w, y, x + 0.5f * w, y, x + 0.5f * w, y + h, x + 0.25f * w, y + 0.82f * h,
                             x, y + h, x - 0.25f * w, y + 0.82f * h, x - 0.5f * w, y + h};
        const int slot = p.k.acc(kCol[i % 3]);
        if (fa > 0.01f) {
            p.k.color(p.dl, slot, 0.9f * fa);
            p.poly(7, f);
            p.k.color(p.dl, kSlotVoid, 0.9f * fa);   // punched diamond
            const float d[8] = {x, y + 0.2f * h, x + 0.18f * w, y + 0.42f * h, x, y + 0.64f * h, x - 0.18f * w, y + 0.42f * h};
            p.poly(4, d);
        }
        float o[16];
        for (int j = 0; j < 14; ++j) o[j] = f[j];
        o[14] = f[0];
        o[15] = f[1];
        p.k.color(p.dl, slot, la);
        p.polyline(8, o, p.k.hair);
    }
}

// C-03: a three-bay paifang (memorial archway). Jade-tiled roofs with lifted eave tips, a bracket row,
// two lintels with a blank plaque between them, four cinnabar pillars on stone bases, and talisman
// strips hanging in the side bays. All marks are an invented stroke grammar (visual-design.md §4):
// no characters, no real names.
void paifang_gate(const Pen& p, float la, float fa) {
    const float F = kFloor;
    // main roof (centre bay): eave line, lifted tips, slope up to the ridge
    const float roof[16] = {-258.0f, -184.0f, -236.0f, -170.0f, 236.0f, -170.0f, 258.0f, -184.0f,
                            240.0f, -181.0f, 204.0f, -194.0f, -204.0f, -194.0f, -240.0f, -181.0f};
    // side roof for s = +1 (mirrored for the left bay), tucked under the main roof
    const float sroof[12] = {219.0f, -110.0f, 292.0f, -110.0f, 312.0f, -122.0f, 296.0f, -120.0f, 268.0f, -130.0f,
                             219.0f, -130.0f};
    auto mirror = [](const float* src, int n, float s, float* dst) {
        for (int i = 0; i < n; ++i) {
            dst[2 * i] = s * src[2 * i];
            dst[2 * i + 1] = src[2 * i + 1];
        }
    };
    auto closed = [&](const float* src, int n, float l) {
        float o[2 * 17];
        for (int i = 0; i < 2 * n; ++i) o[i] = src[i];
        o[2 * n] = src[0];
        o[2 * n + 1] = src[1];
        p.polyline(n + 1, o, l);
    };
    // rectangles: x, y, w, h (centre parts, then the right half of the mirrored parts)
    struct R { float x, y, w, h; };
    const R ridge{-210.0f, -200.0f, 420.0f, 6.0f};
    const R upper{-219.0f, -160.0f, 438.0f, 10.0f};   // upper lintel
    const R main{-226.0f, -130.0f, 452.0f, 12.0f};    // main lintel (beam ends past the pillars)
    const R plaque{-44.0f, -156.0f, 88.0f, 34.0f};
    const R half_parts[6] = {
        {205.0f, -170.0f, 14.0f, 170.0f + F},   // inner pillar
        {282.0f, -110.0f, 12.0f, 110.0f + F},   // outer pillar
        {219.0f, -100.0f, 63.0f, 10.0f},        // side lintel
        {200.0f, 100.0f, 24.0f, F - 100.0f},    // stone bases
        {278.0f, 104.0f, 20.0f, F - 104.0f},
        {219.0f, -134.0f, 50.0f, 4.0f},         // side ridge
    };
    auto rect_s = [&](const R& r, float s, bool fill, float l) {
        const float x = s > 0.0f ? r.x : -r.x - r.w;
        if (fill) p.rect(x, r.y, r.w, r.h);
        else p.rect_stroke(x, r.y, r.w, r.h, l);
    };
    static const float kMarkW[3] = {0.72f, 0.42f, 0.58f};
    const int cin = p.k.acc(kAccent), paper = p.k.acc(kAccent2), jade = p.k.acc(kAccent3);
    if (fa > 0.01f) {
        // jade tiles
        p.k.color(p.dl, jade, 0.8f * fa);
        p.poly(8, roof);
        p.rect(ridge.x, ridge.y, ridge.w, ridge.h);
        float sr[12];
        for (float s : {-1.0f, 1.0f}) {
            mirror(sroof, 6, s, sr);
            p.poly(6, sr);
            rect_s(half_parts[5], s, true, 0.0f);
        }
        // cinnabar timber
        p.k.color(p.dl, cin, 0.85f * fa);
        p.rect(upper.x, upper.y, upper.w, upper.h);
        p.rect(main.x, main.y, main.w, main.h);
        for (float s : {-1.0f, 1.0f})
            for (int i = 0; i < 3; ++i) rect_s(half_parts[i], s, true, 0.0f);
        // plaque: talisman paper with an invented mark row and a square stamp
        p.k.color(p.dl, paper, 0.9f * fa);
        p.rect(plaque.x, plaque.y, plaque.w, plaque.h);
        p.k.color(p.dl, cin, 0.95f * fa);
        for (int i = 0; i < 4; ++i) {   // a row of diamonds (ornament, not writing)
            const float x = -30.0f + 12.0f * static_cast<float>(i), y = -139.0f;
            const float dm[8] = {x, y - 6.0f, x + 4.0f, y, x, y + 6.0f, x - 4.0f, y};
            p.poly(4, dm);
        }
        p.rect(16.0f, -146.0f, 14.0f, 14.0f);
        // talisman strips in the side bays
        for (int s = -1; s <= 1; s += 2) {
            const float x = static_cast<float>(s) * 250.0f - 8.0f;
            p.k.color(p.dl, paper, 0.7f * fa);
            p.rect(x, -90.0f, 16.0f, 112.0f);
            p.k.color(p.dl, cin, 0.95f * fa);
            int i = 0;
            for (float y = -82.0f; y < 0.0f; y += 9.0f, ++i) {
                const float w = 16.0f * kMarkW[(i + (s > 0 ? 1 : 0)) % 3];
                p.rect(x + 8.0f - 0.5f * w, y, w, 2.2f);
            }
            p.rect(x + 3.0f, 6.0f, 10.0f, 10.0f);
        }
    }
    // outlines
    p.k.color(p.dl, jade, la);
    closed(roof, 8, p.lw);
    p.rect_stroke(ridge.x, ridge.y, ridge.w, ridge.h, p.lw);
    for (int s = -1; s <= 1; s += 2) {   // ridge-end hooks
        const float x = static_cast<float>(s) * 210.0f;
        p.line(x, -200.0f, x + static_cast<float>(s) * 4.0f, -208.0f, p.lw);
        p.line(x + static_cast<float>(s) * 4.0f, -208.0f, x - static_cast<float>(s) * 4.0f, -207.0f, p.lw);
    }
    {
        float sr[12];
        for (float s : {-1.0f, 1.0f}) {
            mirror(sroof, 6, s, sr);
            closed(sr, 6, p.lw);
            rect_s(half_parts[5], s, false, p.k.hair);
        }
    }
    p.k.color(p.dl, cin, la);
    p.rect_stroke(upper.x, upper.y, upper.w, upper.h, p.lw);
    p.rect_stroke(main.x, main.y, main.w, main.h, p.lw);
    for (float s : {-1.0f, 1.0f})
        for (int i = 0; i < 5; ++i) rect_s(half_parts[i], s, false, i >= 3 ? p.k.hair : p.lw);
    // bracket row under the main eave
    p.k.color(p.dl, cin, 0.8f * la);
    for (int i = 0; i < 21; ++i) {
        const float x = -200.0f + 20.0f * static_cast<float>(i);
        p.rect_stroke(x - 4.0f, -168.0f, 8.0f, 7.0f, p.k.hair);
    }
    // plaque frame
    p.k.color(p.dl, paper, la);
    p.rect_stroke(plaque.x, plaque.y, plaque.w, plaque.h, p.lw);
    p.rect_stroke(plaque.x + 4.0f, plaque.y + 4.0f, plaque.w - 8.0f, plaque.h - 8.0f, p.k.hair);
    for (int s = -1; s <= 1; s += 2) {
        const float x = static_cast<float>(s) * 250.0f - 8.0f;
        p.k.color(p.dl, paper, la);
        p.rect_stroke(x, -90.0f, 16.0f, 112.0f, p.k.hair);
        p.k.color(p.dl, cin, la);
        p.rect_stroke(x + 3.0f, 6.0f, 10.0f, 10.0f, p.lw);
    }
}

void torii_gate(const Pen& p, float la, float fa) {
    // kasagi (top beam with lifted ends), nuki (tie beam), gakuzuka (centre strut), pillars
    const float kasa[28] = {-270.0f, -194.0f, -230.0f, -182.0f, -150.0f, -175.0f, 0.0f, -173.0f, 150.0f, -175.0f,
                            230.0f, -182.0f, 270.0f, -194.0f, 262.0f, -184.0f, 226.0f, -168.0f, 150.0f, -161.0f,
                            0.0f, -159.0f, -150.0f, -161.0f, -226.0f, -168.0f, -262.0f, -184.0f};
    const float pil_l[8] = {-217.0f, -159.0f, -205.0f, -159.0f, -203.0f, kFloor, -219.0f, kFloor};
    const float pil_r[8] = {205.0f, -159.0f, 217.0f, -159.0f, 219.0f, kFloor, 203.0f, kFloor};
    if (fa > 0.01f) {
        p.k.color(p.dl, p.k.acc(kAccent), 0.85f * fa);
        p.poly(14, kasa);
        p.poly(4, pil_l);
        p.poly(4, pil_r);
        p.rect(-238.0f, -128.0f, 476.0f, 10.0f);
        p.rect(-7.0f, -159.0f, 14.0f, 31.0f);
    }
    p.k.color(p.dl, p.k.acc(kAccent), la);
    float o[30];
    for (int i = 0; i < 28; ++i) o[i] = kasa[i];
    o[28] = kasa[0];
    o[29] = kasa[1];
    p.polyline(15, o, p.lw);
    float q[10];
    for (int s = 0; s < 2; ++s) {
        const float* pl = s ? pil_r : pil_l;
        for (int i = 0; i < 8; ++i) q[i] = pl[i];
        q[8] = pl[0];
        q[9] = pl[1];
        p.polyline(5, q, p.lw);
    }
    p.rect_stroke(-238.0f, -128.0f, 476.0f, 10.0f, p.lw);
    p.rect_stroke(-7.0f, -159.0f, 14.0f, 31.0f, p.lw);
    // shide: zigzag paper hanging from the tie beam, bone white
    p.k.color(p.dl, p.k.acc(kAccent3), la);
    for (int i = 0; i < 4; ++i) {
        const float x = (i < 2 ? -1.0f : 1.0f) * (i % 2 ? 130.0f : 60.0f);
        const float z[10] = {x, -118.0f, x + 4.0f, -113.0f, x - 3.0f, -108.0f, x + 4.0f, -103.0f, x - 2.0f, -98.0f};
        p.polyline(5, z, p.lw);
    }
}

void structure(const Pen& p, int form, float la, float fa) {
    if (la <= 0.01f) return;
    switch (form) {
        case kFieldAlchemy: alchemy_gate(p, la, fa); break;
        case kFieldSunburst: arch_gate(p, la, fa); break;
        case kFieldLuopan: paifang_gate(p, la, fa); break;
        case kFieldTorii: torii_gate(p, la, fa); break;
        default: neutral_gate(p, la); break;
    }
}

// ---- state --------------------------------------------------------------------------------------

void spawn_mote(Mem& m, int side, float d, float mult, unsigned char big) {
    Mote& o = m.motes[m.next];
    m.next = (m.next + 1) % kMotes;
    o.d = d;
    o.lane = 2.0f * rnd(m) - 1.0f;
    o.mult = mult;
    o.side = static_cast<signed char>(side);
    o.big = big;
}

void spawn_spark(Mem& m, const Route& rt, const float env[2]) {
    Spark& s = m.sparks[m.next_spark];
    m.next_spark = (m.next_spark + 1) % kSparks;
    const float wl = env[0] + 1e-3f, wr = env[1] + 1e-3f;
    const float side = rnd(m) * (wl + wr) < wl ? -1.0f : 1.0f;
    s.x = side * rt.sep + (2.0f * rnd(m) - 1.0f) * kLane;
    s.y = kFlowY - rt.rc;
    const float a = -kPi * (0.15f + 0.7f * rnd(m));   // upper half, either way
    const float v = 70.0f + 150.0f * rnd(m);
    s.vx = std::cos(a) * v;
    s.vy = std::sin(a) * v;
    s.life = 0.45f + 0.4f * rnd(m);
}

void step(Mem& m, const Features& ft, const forms::Look& k, const Route& rt, const float env[2], float dt,
          float flux_raw, bool burst_l, bool burst_r) {
    if (!(dt > 0.0f)) return;
    const float slow = k.reduced ? 4.0f : 1.0f;
    const float calm = k.reduced ? 0.3f : 1.0f;
    m.width += (clamp01(ft.width) - m.width) * (1.0f - std::exp(-dt / (0.35f * slow)));
    m.low += (clamp01(ft.low) - m.low) * (1.0f - std::exp(-dt / (0.25f * slow)));
    m.flux += (clamp01(flux_raw) - m.flux) * (1.0f - std::exp(-dt / 0.3f));
    m.sep += (clamp01(1.0f - ft.corr) - m.sep) * (1.0f - std::exp(-dt / (0.3f * slow)));
    // the two streams: density and speed = that channel's envelope
    for (int s = 0; s < 2; ++s) {
        const int side = s ? 1 : -1;
        m.spawn[s] += dt * (2.0f + 110.0f * env[s]) * calm;
        int guard = 0;
        while (m.spawn[s] >= 1.0f && guard++ < 16) {
            m.spawn[s] -= 1.0f;
            spawn_mote(m, side, rnd(m) * 4.0f, 0.8f + 0.4f * rnd(m), 0);
        }
        if (m.spawn[s] >= 1.0f) m.spawn[s] = 0.0f;
        if (s ? burst_r : burst_l)   // a channel onset launches a burst from its door
            for (int i = 0; i < 12; ++i) spawn_mote(m, side, rnd(m) * 26.0f, 1.5f + 0.5f * rnd(m), 1);
    }
    const float len = rt.length();
    for (Mote& o : m.motes) {
        if (o.d < 0.0f) continue;
        const float e = env[o.side > 0 ? 1 : 0];
        o.d += dt * (90.0f + 120.0f * e) * o.mult * calm;   // density in flight ~ rate / speed rises with env
        if (o.d > len) o.d = -1.0f;
    }
    // band change sheds sparks from the foot of the column(s); a jump in flux bursts
    if (!k.reduced) {
        m.spark_acc += dt * 46.0f * clamp01((m.flux - 0.15f) / 0.85f);
        int n = 0;
        while (m.spark_acc >= 1.0f && n++ < 8) {
            m.spark_acc -= 1.0f;
            spawn_spark(m, rt, env);
        }
        if (m.spark_acc >= 1.0f) m.spark_acc = 0.0f;
        if (flux_raw - m.flux_prev > 0.25f)
            for (int i = 0; i < 10; ++i) spawn_spark(m, rt, env);
    }
    m.flux_prev = flux_raw;
    for (Spark& s : m.sparks) {
        if (s.life <= 0.0f) continue;
        s.life -= dt;
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        s.vy += 260.0f * dt;
    }
}

struct Line {
    char buf[64];
    TextBuf t{buf, 63, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect body = c.body;
    if (!(body.w > 60.0f && body.h > 40.0f) || !f.bands) return;
    forms::Look k = c.look;
    if (!k.a) k.a = &archetype(0);
    static const Features kNoFeat{};
    const Features& ft = f.feat ? *f.feat : kNoFeat;
    Mem& m = *static_cast<Mem*>(c.mem);
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    if (mu.jumped) clear_flow(m);   // seek: the streams and sparks start over
    k.time = m.clock.t;
    m.clock.step(mu.dt, mu.playing, 1.0f, 0.6f, mu.hold, 1.5f, mu.hit);
    const float env[2] = {unit(ft.env_l > 0.0f ? ft.env_l : (f.levels ? f.levels[0] : 0.0f)),
                          unit(ft.env_r > 0.0f ? ft.env_r : (f.levels ? f.levels[1] : 0.0f))};
    kit::Music ml = mu, mr = mu;
    ml.hit = unit(ft.hit_l);
    mr.hit = unit(ft.hit_r);
    m.kl.step(ml);
    m.kr.step(mr);
    {
        const Route rt0 = route_of(kA * ap_of(m.width), m.sep);
        step(m, ft, k, rt0, env, mu.dt, ft.flux, m.kl.fired != 0, m.kr.fired != 0);
    }
    const float kick = m.kk.step(mu) * (k.reduced ? 0.4f : 1.0f);
    const float kt = m.kk.amp > 0.0f ? clamp01(1.0f - kick / maxf(1e-3f, m.kk.amp * (k.reduced ? 0.4f : 1.0f))) : 1.0f;

    const int form = k.a->field;
    Geo g;
    // the gate breathes with the held low end; a kick jolts it to full size and lets it settle
    // (fits the body at 1.0)
    const float breath = k.reduced ? 1.0f : minf(1.0f, 0.94f + 0.04f * mu.hold + 0.04f * maxf(0.0f, kit::shock(m.kk)));
    g.S = minf(body.w / kFitW, body.h / kFitH) * breath;
    g.cx = body.cx();
    {   // centre the structure (rays, corner glyphs and rail included) vertically in the body
        const Rect fb = frame_box(form);
        const float top = minf(fb.y, form == kFieldSunburst ? -258.0f : fb.y);
        const float bottom = maxf(fb.bottom(), rail_y(form) + kRailH);
        g.hy = body.cy() - 0.5f * (top + bottom) * g.S;
    }
    const float lw = maxf(k.hair, 0.9f * g.S);
    const Pen pen{dl, k, g, lw};
    const float glow = 0.3f * k.r2 + 0.6f * k.surge;
    const float ap = ap_of(m.width);
    const float half = kA * ap;

    float cont[2 * 64];
    const int cn = contour(form, cont);

    // ---- depth: receding copies of the opening; spacing breathes with the low end
    const float layers = 2.0f + k.r1 + 2.0f * k.r2 + 2.0f * k.surge;
    // a kick pulls the receding copies deeper (the tunnel lurches), then they spring back
    const float q = 0.80f - 0.16f * m.low - 0.12f * kick;
    float sc = 1.0f;
    for (int i = 1; i <= 7 && static_cast<float>(i) < layers + 1.0f; ++i) {
        sc *= q;
        const float a = clamp01(layers - static_cast<float>(i) + 1.0f) * (1.0f - static_cast<float>(i) / 9.0f);
        if (1.0f - k.r1 > 0.01f) {
            k.color(dl, kSlotInkDim, 0.45f * a * (1.0f - k.r1));
            float nc[8];
            stroke_contour(dl, g, nc, contour(-1, nc), sc, k.hair);
        }
        if (k.r1 > 0.01f) {
            k.color(dl, k.acc(k.surge > 0.02f ? kAccentHot : kAccent), (0.3f + 0.3f * k.surge) * a * k.r1);
            stroke_contour(dl, g, cont, cn, sc, k.hair);
        }
    }

    // ---- POSSESSED: the opening floods with light
    if (k.surge > 0.02f) {
        dl.set_glow(0.8f * k.surge);
        float xy[2 * 64];
        for (int i = 0; i < cn; ++i) {
            xy[2 * i] = g.X(cont[2 * i]);
            xy[2 * i + 1] = g.Y(cont[2 * i + 1]);
        }
        k.color(dl, k.acc(kAccentGlow), 0.12f * k.surge);
        dl.polygon(cn, xy);
        dl.set_glow(0.0f);
    }
    if (k.flash > 0.01f && !k.reduced) {
        k.color(dl, kSlotFlash, 0.14f * k.flash);
        dl.rect(g.X(-half), g.Y(-kH), 2.0f * half * g.S, 2.0f * kH * g.S);
    }
    // ---- kick: a hot copy of the opening drops from the frame into the depth, 3 px thinning to 1
    if (kick > 0.04f) {
        const int slot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
        k.color(dl, slot, 0.9f * kick);
        const float w = maxf(k.hair, kit::snap(3.0f * g.S * kick, k.hair));
        if (k.r1 > 0.01f) {
            stroke_contour(dl, g, cont, cn, 1.0f - 0.6f * kt, w);
        } else {
            float nc[8];
            stroke_contour(dl, g, nc, contour(-1, nc), 1.0f - 0.6f * kt, w);
        }
    }
    // ---- kick: a light burst through the opening, ray length = the kick (geometry, not a wash)
    if (kick > 0.04f && !k.reduced) {
        const float len = 40.0f + 160.0f * kick;
        const int slot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
        dl.set_glow(0.4f * k.r2 + 0.6f * k.surge);
        k.color(dl, slot, 0.15f + 0.45f * kick);
        for (int i = 0; i < 24; ++i) {
            const float a = kTau * (static_cast<float>(i) + 0.5f) / 24.0f;
            const float r0 = 18.0f, r1 = minf(len, (i % 2 ? 0.7f : 1.0f) * len);
            const float sy = std::sin(a), cxa = std::cos(a);
            const float lim = std::fabs(sy) > 1e-3f ? (kH + 6.0f) / std::fabs(sy) : 1e9f;   // stay in the opening
            const float re = minf(r1, minf(lim, (half + 4.0f) / maxf(1e-3f, std::fabs(cxa))));
            if (re <= r0) continue;
            pen.line(cxa * r0, sy * r0, cxa * re, sy * re, maxf(k.hair, (i % 2 ? 1.0f : 2.0f) * g.S));
        }
        dl.set_glow(0.0f);
    }

    // ---- tail: a veil of light from the floor up to (1 - tail) of the column, fading as it falls
    const Route rt = route_of(half, m.sep);
    const float tail = clamp01(ft.tail);
    if (tail < 0.995f) {
        const float top = kFlowY - (kFlowY + kH) * (1.0f - tail);
        const int vs = k.r1 > 0.01f ? k.acc(kAccentGlow) : kSlotInkDim;
        dl.set_glow(0.5f * glow);
        k.color(dl, vs, (0.05f + 0.07f * k.r1 + 0.06f * k.surge) * (1.0f - tail));
        pen.rect(-half, top, 2.0f * half, kFlowY + kLane - top);
        dl.set_glow(0.0f);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.25f + 0.55f * (1.0f - tail));
        dl.line(g.X(-half), kit::snap(g.Y(top), k.hair), g.X(half), kit::snap(g.Y(top), k.hair), k.hair);
    }

    // ---- the two channel streams: guide route (hair), motes, bursts; sparks at the column foot
    {
        const int slot_of[2] = {k.r1 > 0.01f ? k.acc(kAccent2) : kSlotPrimary,
                                k.r1 > 0.01f ? k.acc(kAccent3) : kSlotSecondary};
        const float len = rt.length();
        for (int s = 0; s < 2; ++s) {
            const int side = s ? 1 : -1;
            float gp[2 * 24];
            for (int i = 0; i < 24; ++i) {
                float x, y, fr;
                rt.pos(len * static_cast<float>(i) / 23.0f, 0.0f, side, &x, &y, &fr);
                gp[2 * i] = g.X(x);
                gp[2 * i + 1] = g.Y(y);
            }
            // the stream body: route ribbon, width = that channel's envelope (0 .. 2 lanes)
            k.color(dl, slot_of[s], 0.16f + 0.14f * k.r1);
            dl.polyline(maxf(k.hair, kit::snap(2.0f * kLane * env[s] * g.S, k.hair)), 24, gp);
            k.color(dl, slot_of[s], 0.35f + 0.25f * k.r1);
            dl.polyline(k.hair, 24, gp);
        }
        float xy[3][2 * kMotes];
        for (int s = 0; s < 2; ++s) {
            const int side = s ? 1 : -1;
            int n[3] = {0, 0, 0};   // 0 floor + lower column, 1 upper column (fading), 2 bursts
            for (const Mote& o : m.motes) {
                if (o.d < 0.0f || o.side != side) continue;
                float x, y, fr;
                rt.pos(o.d, o.lane, side, &x, &y, &fr);
                const float px = g.X(x), py = g.Y(y);
                if (px < body.x || px > body.right() || py < body.y || py > body.bottom()) continue;
                const int b = o.big ? 2 : (fr > 0.6f ? 1 : 0);
                xy[b][2 * n[b]] = px;
                xy[b][2 * n[b] + 1] = py;
                ++n[b];
            }
            if (k.surge > 0.02f) dl.set_glow(0.5f * k.surge);
            static const float kAl[3] = {0.95f, 0.45f, 1.0f};
            static const float kSz[3] = {3.0f, 2.2f, 5.0f};
            for (int b = 0; b < 3; ++b) {
                if (n[b] == 0) continue;
                k.color(dl, b == 2 && k.r1 > 0.01f ? k.acc(kAccentHot) : slot_of[s], kAl[b]);
                dl.dots(maxf(k.hair, kit::snap(kSz[b] * g.S, k.hair)), n[b], xy[b]);
            }
            dl.set_glow(0.0f);
        }
        // sparks: short streaks along their flight
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.85f);
        const float sw = maxf(k.hair, kit::snap(1.0f * g.S, k.hair));
        for (const Spark& sp : m.sparks) {
            if (sp.life <= 0.0f) continue;
            const float x0 = g.X(sp.x), y0 = g.Y(sp.y);
            const float x1 = g.X(sp.x - 0.035f * sp.vx), y1 = g.Y(sp.y - 0.035f * sp.vy);
            if (minf(x0, x1) < body.x || maxf(x0, x1) > body.right() || minf(y0, y1) < body.y ||
                maxf(y0, y1) > body.bottom())
                continue;
            dl.line(x0, y0, x1, y1, sw);
        }
    }

    // ---- door leaves outside the aperture (the gate opens with stereo width)
    const float x_door = half + 6.0f;
    float x_out = 214.0f;   // inner edge of the structure, per form
    switch (form) {
        case kFieldAlchemy: x_out = 203.0f; break;
        case kFieldSunburst: x_out = 211.0f; break;
        case kFieldLuopan: x_out = 204.0f; break;
        case kFieldTorii: x_out = 202.0f; break;
        default: break;
    }
    if (x_door < x_out - 1.0f) {
        for (int s = -1; s <= 1; s += 2) {
            float leaf[2 * 14];
            int n = 0;
            for (int i = 0; i <= 6; ++i) {
                const float x = lerpf(x_door, x_out, static_cast<float>(i) / 6.0f);
                leaf[2 * n] = g.X(static_cast<float>(s) * x);
                leaf[2 * n + 1] = g.Y(maxf(open_top(form, x), -kH - 8.0f));
                ++n;
            }
            for (int i = 6; i >= 0; --i) {
                const float x = lerpf(x_door, x_out, static_cast<float>(i) / 6.0f);
                leaf[2 * n] = g.X(static_cast<float>(s) * x);
                leaf[2 * n + 1] = g.Y(minf(open_bottom(form, x), kH + 8.0f));
                ++n;
            }
            k.color(dl, kSlotScreen, 0.92f);
            dl.polygon(n, leaf);
            const float ex = g.X(static_cast<float>(s) * x_door);
            k.color(dl, kSlotInkDim, 0.8f * (1.0f - k.r1));
            dl.line(ex, g.Y(-kH - 8.0f), ex, g.Y(kH + 8.0f), lw);
            for (int h = -1; h <= 1; ++h) {   // hinge marks on the leaf edge
                const float y = g.Y(static_cast<float>(h) * 0.7f * kH);
                dl.line(ex, y, ex + static_cast<float>(s) * 6.0f * g.S, y, lw);
            }
            if (k.r1 > 0.01f) {
                k.color(dl, k.acc(kAccent), 0.85f * k.r1);
                dl.line(ex, g.Y(-kH - 8.0f), ex, g.Y(kH + 8.0f), lw);
            }
        }
    }
    // POSSESSED: beams leave through the door gap, over the closed leaves
    if (k.surge > 0.02f) {
        dl.set_glow(0.8f * k.surge);
        k.color(dl, k.acc(kAccentGlow), 0.05f * k.surge);
        for (int s = -1; s <= 1; s += 2) {
            const float xa = g.X(static_cast<float>(s) * half);
            const float xe = s < 0 ? body.x : body.right();
            const float beam[8] = {xa, g.Y(-0.6f * kH), xe, maxf(body.y, g.Y(-1.7f * kH)), xe,
                                   minf(body.bottom(), g.Y(1.7f * kH)), xa, g.Y(0.6f * kH)};
            dl.polygon(4, beam);
        }
        dl.set_glow(0.0f);
    }

    // ---- structure: neutral portal fades as the archetype's own gate is drawn in
    structure(pen, -1, 1.0f - k.r1, 0.0f);
    if (k.r1 > 0.01f) {
        dl.set_glow(glow);
        structure(pen, form, clamp01(0.6f * k.r1 + 0.4f * k.r2), k.r2);
        if (k.surge > 0.02f) {
            k.color(dl, k.acc(kAccentHot), 0.85f * k.surge);
            stroke_contour(dl, g, cont, cn, 1.0f, lw * 1.5f);
        }
        dl.set_glow(0.0f);
    }
    const Rect fb = frame_box(form);
    const Rect cbox{g.X(fb.x), g.Y(fb.y), fb.w * g.S, fb.h * g.S};
    for (int cnr : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, cbox, cnr, 28.0f * g.S);
    dl.set_glow(0.0f);

    // threshold line and the archetype rail along it
    k.color(dl, kSlotInkDim, 0.7f);
    pen.line(-300.0f, kFloor, 300.0f, kFloor, k.hair);
    forms::rail(dl, k, Rect{g.X(-260.0f), g.Y(rail_y(form)), 520.0f * g.S, kRailH * g.S}, f.bands, kBandCount, false);
    dl.set_glow(0.0f);

    // ---- readouts
    const float tp = c.px > 0.0f ? c.px : maxf(k.hair, std::floor(clampf(1.25f * g.S, 1.0f, 4.0f) / k.hair + 0.5f) * k.hair);
    const float ty = body.bottom() - 9.0f * tp;
    Line l;
    l.t.append("APERTURE ");
    l.t.append_uint(static_cast<unsigned>(ap * 100.0f + 0.5f), 2);
    l.t.append("%  MERGE ");
    l.t.append_uint(static_cast<unsigned>((1.0f - clamp01(m.sep)) * 100.0f + 0.5f), 2);
    l.t.append("%");
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, body.x + 6.0f * tp, ty, tp, l.str(), kAlignLeft, 1.0f, f.text_sink);
    Line r;
    r.t.append("TAIL ");
    r.t.append_fixed2(tail);
    r.t.append("  DEPTH ");
    r.t.append_fixed2(m.low);
    pixel_font::draw(dl, body.right() - 6.0f * tp, ty, tp, r.str(), kAlignRight, 1.0f, f.text_sink);
}

}  // namespace

extern const Scene kSceneGate = {"S-06", "GATE", "APERTURE", &reset, &build};

}  // namespace grwave
