// S-06 GATE: the archetype's own structure frames the stage; a mirrored spectrum flows through
// the opening.
//
// Feature -> visual (visual-design.md §8):
//   band[b]     bar of band b in the aperture, bar length = band * bar_max (exact); mirrored below
//               the horizon as a reflection of the same length. Bands are interleaved around the
//               centre (0 in the middle, odd left, even right) so the gate stays symmetric.
//   width       the gate opens: aperture 50 % (mono) .. 100 % (wide); the spectrum spreads with it
//   low         depth breathes: spacing of the receding frames behind the opening
//   flux        speed of the motes flowing out through the opening
//   surge       POSSESSED: the opening floods with light, beams leave through the door gap
//   Phase 2c:   the whole structure breathes with low_hold (scale 0.94 .. 1.0). A kick (kit::Kick on
//               low_hit) jolts it to full size, pulls the depth frames deeper, drops a hot 3 px copy
//               of the opening into the depth and bursts rays through it (ray length = the kick);
//               motes surge on the hit; pause
//               freezes motes and sway, seek drops the motes.
// The structure comes from archetype data (field form, corner glyph, rail form, palette):
// alchemy circle, arch of flags, seal frame, torii. DORMANT shows a neutral lab portal.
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

constexpr int kN = kBandCount;
constexpr int kMotes = 96;

constexpr float kFitW = 940.0f;
constexpr float kFitH = 450.0f;
constexpr float kA = 190.0f;        // half width of the spectrum at full aperture
constexpr float kH = 95.0f;         // bar length at band = 1 (and reflection depth)
constexpr float kApMin = 0.5f;      // aperture at width 0
constexpr float kFloor = 125.0f;    // threshold line below the horizon
constexpr float kRailH = 12.0f;     // archetype rail under the threshold

struct Mote {
    float ang, t, speed;   // t < 0 = free slot
};

struct Mem {
    float width, low, flux;
    float spawn;
    unsigned rng;
    int next;
    Mote motes[kMotes];
    ElasticClock clock;
    int prev_beat;
    kit::Kick kk;   // discrete kick event: the gate jolts, a hot frame drops into the depth, rays burst
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "gate state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    m->width = m->low = m->flux = 0.0f;
    m->spawn = 0.0f;
    m->rng = 0x51a7eu;
    m->next = 0;
    for (Mote& o : m->motes) o = Mote{0.0f, -1.0f, 0.0f};
    m->clock.reset();
    m->prev_beat = -1;
    m->kk = kit::Kick{};
}

float rnd(Mem& m) {
    m.rng = m.rng * 1664525u + 1013904223u;
    return static_cast<float>(m.rng >> 8) / 16777216.0f;
}

// Position p (0 = left) -> band index: odd bands left of centre, 0 in the middle, even right.
int band_at(int p) {
    const int mid = kN / 2;   // 21
    if (p < mid) return 2 * (mid - p) - 1;
    if (p == mid) return 0;
    return 2 * (p - mid);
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
        case kFieldLuopan:
            put(-224.0f, -128.0f); put(224.0f, -128.0f); put(224.0f, 128.0f); put(-224.0f, 128.0f);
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
        case kFieldLuopan: return Rect{-262.0f, -142.0f, 524.0f, 284.0f};
        case kFieldTorii: return Rect{-270.0f, -194.0f, 540.0f, 194.0f + kFloor};
        default: return Rect{-232.0f, -142.0f, 464.0f, 142.0f + kFloor};
    }
}

// Top of the archetype rail: under the threshold, or under the seal frame where it reaches lower.
float rail_y(int form) { return form == kFieldLuopan ? 148.0f : kFloor + 6.0f; }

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

void seal_gate(const Pen& p, float la, float fa) {
    const Geo& g = p.g;
    p.k.color(p.dl, p.k.acc(kAccent), la);
    p.rect_stroke(-236.0f, -140.0f, 472.0f, 280.0f, p.lw * (1.0f + 1.6f * fa));
    p.rect_stroke(-224.0f, -128.0f, 448.0f, 256.0f, p.k.hair);
    // luopan-style graduation along the inner frame
    p.k.color(p.dl, p.k.acc(kAccent2), 0.8f * la);
    shapes::tick_scale(p.dl, g.X(-224.0f), g.Y(-128.0f), 448.0f * g.S, false, 56, 7, 3.0f * g.S, 7.0f * g.S, 1, p.k.hair);
    shapes::tick_scale(p.dl, g.X(-224.0f), g.Y(128.0f), 448.0f * g.S, false, 56, 7, 3.0f * g.S, 7.0f * g.S, -1, p.k.hair);
    shapes::tick_scale(p.dl, g.X(-224.0f), g.Y(-128.0f), 256.0f * g.S, true, 32, 4, 3.0f * g.S, 7.0f * g.S, 1, p.k.hair);
    shapes::tick_scale(p.dl, g.X(224.0f), g.Y(-128.0f), 256.0f * g.S, true, 32, 4, 3.0f * g.S, 7.0f * g.S, -1, p.k.hair);
    // two paper strips hanging outside the frame, invented marks, a square stamp near the foot
    static const float kMarkW[3] = {0.72f, 0.42f, 0.58f};
    for (int s = -1; s <= 1; s += 2) {
        const float x = static_cast<float>(s) * 250.0f - 8.0f;
        if (fa > 0.01f) {
            p.k.color(p.dl, p.k.acc(kAccent2), 0.6f * fa);
            p.rect(x, -136.0f, 16.0f, 170.0f);
            p.k.color(p.dl, p.k.acc(kAccent), 0.95f * fa);
            int i = 0;
            for (float y = -126.0f; y < 4.0f; y += 9.0f, ++i) {
                const float w = 16.0f * kMarkW[(i + (s > 0 ? 1 : 0)) % 3];
                p.rect(x + 8.0f - 0.5f * w, y, w, 2.2f);
            }
        }
        p.k.color(p.dl, p.k.acc(kAccent), la);
        p.rect_stroke(x, -136.0f, 16.0f, 170.0f, p.k.hair);
        p.rect_stroke(x + 2.0f, 12.0f, 12.0f, 12.0f, p.lw);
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
        case kFieldLuopan: seal_gate(p, la, fa); break;
        case kFieldTorii: torii_gate(p, la, fa); break;
        default: neutral_gate(p, la); break;
    }
}

// ---- state --------------------------------------------------------------------------------------

void step(Mem& m, const Features& ft, const forms::Look& k, float energy, float dt, float hit) {
    if (!(dt > 0.0f)) return;
    const float slow = k.reduced ? 4.0f : 1.0f;
    m.width += (clamp01(ft.width) - m.width) * (1.0f - std::exp(-dt / (0.35f * slow)));
    m.low += (clamp01(ft.low) - m.low) * (1.0f - std::exp(-dt / (0.25f * slow)));
    m.flux += (clamp01(ft.flux) - m.flux) * (1.0f - std::exp(-dt / 0.3f));
    // motes: spawned at the vanishing point, flowing out through the opening
    const float rate = k.r1 * (4.0f + 30.0f * clamp01(energy)) * (k.reduced ? 0.3f : 1.0f);
    m.spawn += dt * rate;
    while (m.spawn >= 1.0f) {
        m.spawn -= 1.0f;
        Mote& o = m.motes[m.next];
        m.next = (m.next + 1) % kMotes;
        o.ang = rnd(m) * kTau;
        o.t = 0.02f;
        o.speed = 0.6f + 0.6f * rnd(m);
    }
    const float v = (0.25f + 1.2f * m.flux + 0.8f * k.surge + 1.6f * hit) * (k.reduced ? 0.3f : 1.0f);
    for (Mote& o : m.motes) {
        if (o.t < 0.0f) continue;
        o.t += dt * v * o.speed;
        if (o.t > 1.0f) o.t = -1.0f;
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
    if (mu.jumped)
        for (Mote& o : m.motes) o.t = -1.0f;   // seek: drop the trail of motes
    k.time = m.clock.t;
    m.clock.step(mu.dt, mu.playing, 1.0f, 0.6f, mu.hold, 1.5f, mu.hit);
    step(m, ft, k, f.energy, mu.dt, mu.hit);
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
        k.color(dl, slot, 0.25f + 0.6f * kick);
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

    // ---- motes flowing out (behind the doors, the structure and the data)
    if (k.r1 > 0.01f) {
        float xy[2 * kMotes];
        for (int pass = 0; pass < 2; ++pass) {
            int n = 0;
            for (const Mote& o : m.motes) {
                if (o.t < 0.0f || ((o.t < 0.5f) != (pass == 0))) continue;
                const float r = o.t * o.t * 300.0f;
                const float x = g.X(std::cos(o.ang) * r), y = g.Y(std::sin(o.ang) * r * 0.62f);
                if (x < body.x || x > body.right() || y < body.y || y > body.bottom()) continue;
                xy[2 * n] = x;
                xy[2 * n + 1] = y;
                ++n;
            }
            if (n == 0) continue;
            k.color(dl, k.acc(kAccent2), (pass == 0 ? 0.35f : 0.7f) * k.r1);
            dl.dots(maxf(k.hair, (pass == 0 ? 1.4f : 2.4f) * g.S), n, xy);
        }
    }

    // ---- door leaves outside the aperture (the gate opens with stereo width)
    const float x_door = half + 6.0f;
    float x_out = 214.0f;   // inner edge of the structure, per form
    switch (form) {
        case kFieldAlchemy: x_out = 203.0f; break;
        case kFieldSunburst: x_out = 211.0f; break;
        case kFieldLuopan: x_out = 223.0f; break;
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
    forms::rail(dl, k, Rect{g.X(-260.0f), g.Y(rail_y(form)), 520.0f * g.S, kRailH * g.S}, f.bands, kN, false);
    dl.set_glow(0.0f);

    // ---- data: interleaved bands across the aperture, length = value
    float bp[kN], pp[kN];
    for (int p = 0; p < kN; ++p) {
        const int b = band_at(p);
        bp[p] = unit(f.bands[b]);
        pp[p] = f.peaks ? unit(f.peaks[b]) : 0.0f;
    }
    const Rect plot{g.X(-half), g.Y(-kH), 2.0f * half * g.S, kH * g.S};
    const forms::BarGrid grid = forms::bar_grid(plot, kN);
    const float hz = plot.bottom();
    // reflection below the horizon: same length, dim, flat
    for (int pass = 0; pass < 2; ++pass) {
        const float a = pass == 0 ? 0.26f * (1.0f - k.r1) : 0.26f * k.r1;
        if (a <= 0.01f) continue;
        k.color(dl, pass == 0 ? kSlotPrimary : k.acc(kAccent), a);
        for (int p = 0; p < kN; ++p) {
            if (bp[p] < 0.004f) continue;
            dl.rect(grid.x(p, plot), hz, grid.bar_w, bp[p] * plot.h);
        }
    }
    // neutral flat bars (DORMANT, AWAKE tint); archetype bar form from MANIFEST via the shared form
    const float na = 1.0f - k.r2;
    if (na > 0.01f) {
        k.color(dl, kSlotPrimary, 0.95f * na);
        for (int p = 0; p < kN; ++p) {
            if (bp[p] < 0.004f) continue;
            dl.rect(grid.x(p, plot), hz - bp[p] * plot.h, grid.bar_w, bp[p] * plot.h);
        }
        if (k.r1 > 0.01f) {
            k.color(dl, k.acc(kAccent), 0.9f * k.r1 * na);
            const float th = 3.0f * g.S;
            for (int p = 0; p < kN; ++p) {
                if (bp[p] < 0.004f) continue;
                dl.rect(grid.x(p, plot), hz - bp[p] * plot.h, grid.bar_w, minf(th, bp[p] * plot.h));
            }
        }
        k.color(dl, kSlotInk, 0.85f * na);
        const float ch = maxf(k.hair, 1.5f * g.S);
        for (int p = 0; p < kN; ++p) {
            if (pp[p] < 0.015f) continue;
            dl.rect(grid.x(p, plot), hz - pp[p] * plot.h - ch, grid.bar_w, ch);
        }
    }
    if (k.r2 > 0.01f) {
        forms::Look kk = k;
        kk.r1 = 1.0f;
        kk.r2 = 1.0f;
        kk.alpha = k.alpha * k.r2;
        forms::spectrum(dl, kk, plot, bp, pp, kN);
        dl.set_glow(0.0f);
    }
    // horizon across the opening
    k.color(dl, kSlotInkDim, 0.8f);
    dl.line(g.X(-half - 4.0f), hz, g.X(half + 4.0f), hz, k.hair);

    // ---- readouts
    const float tp = c.px > 0.0f ? c.px : maxf(k.hair, std::floor(clampf(1.25f * g.S, 1.0f, 4.0f) / k.hair + 0.5f) * k.hair);
    const float ty = body.bottom() - 9.0f * tp;
    Line l;
    l.t.append("APERTURE ");
    l.t.append_uint(static_cast<unsigned>(ap * 100.0f + 0.5f), 2);
    l.t.append("%  DEPTH ");
    l.t.append_fixed2(m.low);
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, body.x + 6.0f * tp, ty, tp, l.str(), kAlignLeft, 1.0f, f.text_sink);
    Line r;
    r.t.append("FLOW ");
    r.t.append_fixed2(m.flux);
    pixel_font::draw(dl, body.right() - 6.0f * tp, ty, tp, r.str(), kAlignRight, 1.0f, f.text_sink);
}

}  // namespace

extern const Scene kSceneGate = {"S-06", "GATE", "APERTURE", &reset, &build};

}  // namespace grwave
