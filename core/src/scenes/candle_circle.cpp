// S-02 CANDLE CIRCLE: 43 candles in a seance circle around the archetype emblem.
//
// Feature -> visual (visual-design.md §8):
//   band[b]               flame length of candle b = band * flame_max, exactly (data never lies)
//   peaks[b]              hold mark on the flame axis (cap glyph on held peaks from MANIFEST)
//   band history (mem)    wax column melts with each band's long-term level (slow integral)
//   pan                   smoke drifts toward the louder channel
//   surge (POSSESSED)     flames flare and lean inward, smoke is drawn into the emblem
// Phase 2c musical answers (geometry, never only brightness):
//   low_hold / low_hit    circle radius = base * (1 + 0.05 low_hold + 0.05 low_hit): the whole ring
//                         breathes on the sustained low end and opens on a kick (prior RING radial base
//                         radius, adapted from the author's prior MIT project, see README Provenance)
//   downbeat (locked)     every flame ducks thin for ~40 ms then flares wide and settles (flame WIDTH;
//                         the length stays the band value). Unlocked: the onset beat does the same.
//   progress              progress arc of 144 dots inside the circle, lit to the play position, hot head
//   scene clock           flame sway and wisp wobble run on an elastic clock, frozen on pause;
//                         seek drops the smoke, track change clears everything.
// States: DORMANT a graduated lab ring with needle flames; AWAKE chalk ring and faint emblem;
// MANIFEST archetype flame form, wax tint, ritual chords; POSSESSED flare + lean + lit floor.
// Layout is fitted into SceneCtx::body (design box 940 x 440 units); nothing is drawn outside it.
#include <cmath>

#include "dynamics/clock.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

constexpr int kN = kBandCount;
constexpr int kSmokeMax = 160;

// Design units, fitted to the body.
constexpr float kFitW = 940.0f;
constexpr float kFitH = 440.0f;
constexpr float kRx = 372.0f;         // circle radii (floor ellipse)
constexpr float kRy = 112.0f;
constexpr float kDrop = 34.0f;        // circle centre below the body centre
constexpr float kCandleW = 10.0f;
constexpr float kWaxH = 46.0f;        // full candle
constexpr float kWaxStub = 0.22f;     // fraction left when fully melted
constexpr float kWick = 3.0f;
constexpr float kFlameMax = 72.0f;    // flame length at band = 1
constexpr float kFlameW = 7.0f;       // flame half width (archetype forms)
constexpr float kEmblemSide = 160.0f;
constexpr float kEmblemLift = 50.0f;  // emblem centre above the circle centre

constexpr float kLit = 0.12f;         // a candle counts as lit above this band value
constexpr float kHistTau = 20.0f;     // s, long-term level per band
constexpr float kMeltRate = 1.0f / 150.0f;   // melt per second at long-term level 1
constexpr float kPanTau = 0.6f;
constexpr float kSmokeLife = 2.8f;

struct Smoke {
    float x, y;     // design units relative to the circle centre
    float vx;
    float age;      // < 0 = free slot
};

struct Mem {
    float hist[kN];
    float melt[kN];      // 0 = new candle, 1 = stub
    float spawn[kN];
    float pan;
    unsigned rng;
    int next;
    Smoke smoke[kSmokeMax];
    ElasticClock clock;   // sway clock, frozen while not playing
    int prev_beat;
    float flare_t;        // seconds since the last downbeat (large = settled)
    kit::Kick kk;         // discrete kick event (low_hit)
};

constexpr int kArcDots = 144;
constexpr float kArcR = 0.92f;   // progress arc radius (of the circle), between chalk ring and candles

// Flame width factor t seconds after a downbeat: duck to 0.5 within ~40 ms, flare to ~1.5, settle.
float flare_width(float t) {
    if (!(t >= 0.0f) || t > 3.0f) return 1.0f;
    const float fast = std::exp(-t / 0.04f);
    return 1.0f - 0.5f * fast + 0.9f * (std::exp(-t / 0.30f) - fast);
}
static_assert(sizeof(Mem) <= kSceneMemBytes, "candle circle state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    for (int b = 0; b < kN; ++b) m->hist[b] = m->melt[b] = m->spawn[b] = 0.0f;
    m->pan = 0.0f;
    m->rng = 0x2f6b1u;
    m->next = 0;
    for (Smoke& s : m->smoke) s = Smoke{0.0f, 0.0f, 0.0f, -1.0f};
    m->clock.reset();
    m->prev_beat = -1;
    m->flare_t = 10.0f;
    m->kk = kit::Kick{};
}

float rnd(Mem& m) {
    m.rng = m.rng * 1664525u + 1013904223u;
    return static_cast<float>(m.rng >> 8) / 16777216.0f;
}

// Band 0 sits at the front centre; odd bands walk up the left side, even bands the right side,
// so neighbouring bands mirror each other and the circle stays symmetric.
float candle_angle(int b) {
    const float step = kTau / static_cast<float>(kN);
    if (b == 0) return 0.5f * kPi;
    const int j = (b + 1) / 2;
    return (b % 2 == 1) ? 0.5f * kPi + static_cast<float>(j) * step : 0.5f * kPi - static_cast<float>(j) * step;
}

struct Geo {
    float S;        // CSS px per design unit
    float cx, cy;   // circle centre
    float hair;
    float ring = 1.0f;   // circle radius factor (low_hold / low_hit)
    float wf = 1.0f;     // flame width factor (downbeat duck / flare)
    float px(float d) const { return d * S; }
};

struct Candle {
    float bx, by;   // base (px)
    float depth;    // sin(angle): -1 back, +1 front
};

void place(const Geo& g, Candle* c) {
    for (int b = 0; b < kN; ++b) {
        const float a = candle_angle(b);
        c[b].bx = g.cx + std::cos(a) * kRx * g.S * g.ring;
        c[b].by = g.cy + std::sin(a) * kRy * g.S * g.ring;
        c[b].depth = std::sin(a);
    }
}

// Point on the flame axis: d along the axis, w across it (to the right of the axis).
struct Axis {
    float ox, oy, dx, dy;
    void at(float d, float w, float* x, float* y) const {
        *x = ox + dx * d - dy * w;
        *y = oy + dy * d + dx * w;
    }
};

// Teardrop outline: widest at 0.3 L, tip exactly at L.
int teardrop(const Axis& ax, float L, float hw, float* xy) {
    static const float kD[5] = {0.0f, 0.12f, 0.32f, 0.62f, 1.0f};
    static const float kW[5] = {0.0f, 0.72f, 1.0f, 0.62f, 0.0f};
    int n = 0;
    for (int i = 0; i < 5; ++i) {   // right side up
        ax.at(kD[i] * L, kW[i] * hw, &xy[2 * n], &xy[2 * n + 1]);
        ++n;
    }
    for (int i = 3; i >= 1; --i) {  // left side down
        ax.at(kD[i] * L, -kW[i] * hw, &xy[2 * n], &xy[2 * n + 1]);
        ++n;
    }
    return n;   // 8
}

float teardrop_w(float t) {   // half-width factor at t = d / L
    if (t < 0.12f) return 0.72f * t / 0.12f;
    if (t < 0.32f) return lerpf(0.72f, 1.0f, (t - 0.12f) / 0.2f);
    if (t < 0.62f) return lerpf(1.0f, 0.62f, (t - 0.32f) / 0.3f);
    return lerpf(0.62f, 0.0f, (t - 0.62f) / 0.38f);
}

// Archetype flame, drawn from the bar form id. Every form ends exactly at the tip (d = L).
void flame_form(DrawList& dl, const forms::Look& k, const Geo& g, const Axis& ax, float L, float a) {
    const float hw = g.px(kFlameW) * (1.0f + 0.2f * k.surge) * g.wf;
    const float lw = maxf(k.hair, 0.9f * g.S);
    float xy[2 * 16];
    switch (k.a->bar) {
        case kBarRibs: {   // dim body, chevron ribs, hot top rib
            k.color(dl, k.acc(kAccent), 0.22f * a);
            dl.polygon(teardrop(ax, L, hw, xy), xy);
            const float pitch = g.px(7.0f);
            int i = 0;
            for (float d = L; d > pitch * 0.6f; d -= pitch, ++i) {
                const float w = hw * maxf(0.35f, teardrop_w((d - 0.35f * pitch) / L));
                ax.at(d - 0.45f * pitch, -w, &xy[0], &xy[1]);
                ax.at(d, 0.0f, &xy[2], &xy[3]);
                ax.at(d - 0.45f * pitch, w, &xy[4], &xy[5]);
                k.color(dl, i == 0 ? k.acc(kAccentHot) : k.acc(kAccent), (i == 0 ? 1.0f : 0.9f) * a);
                dl.polyline(lw * 1.3f, 3, xy);
            }
            break;
        }
        case kBarPetals: {   // stacked marigold petals, first petal tip on the value
            const float ph = minf(L, g.px(10.0f));
            const float step = g.px(6.0f);
            int i = 0;
            for (float tip = L; tip - ph * 0.4f > 0.0f; tip -= step, ++i) {
                const float h = minf(ph, tip);
                const float w = hw * 1.15f;
                ax.at(tip, 0.0f, &xy[0], &xy[1]);
                ax.at(tip - 0.4f * h, w, &xy[2], &xy[3]);
                ax.at(tip - h, 0.0f, &xy[4], &xy[5]);
                ax.at(tip - 0.4f * h, -w, &xy[6], &xy[7]);
                const int slot = i == 0 ? kAccentHot : (i % 2 == 1 ? kAccent : kAccent2);
                k.color(dl, k.acc(slot), (i == 0 ? 1.0f : 0.8f) * a);
                dl.polygon(4, xy);
            }
            break;
        }
        case kBarStrips: {   // a paper strip with invented marks, burning edge-first on a surge
            const float w = hw * 0.8f;
            ax.at(0.0f, -w, &xy[0], &xy[1]);
            ax.at(L, -w, &xy[2], &xy[3]);
            ax.at(L, w, &xy[4], &xy[5]);
            ax.at(0.0f, w, &xy[6], &xy[7]);
            k.color(dl, k.acc(kAccent2), (0.45f + 0.35f * k.surge) * a);
            dl.polygon(4, xy);
            static const float kMarkW[3] = {0.72f, 0.42f, 0.58f};
            k.color(dl, k.acc(kAccent), 0.95f * a);
            const float pitch = g.px(6.0f);
            int i = 0;
            for (float d = L - pitch * 0.8f; d > pitch * 0.3f; d -= pitch, ++i) {
                const float mw = w * kMarkW[i % 3];
                ax.at(d, -mw, &xy[0], &xy[1]);
                ax.at(d, mw, &xy[2], &xy[3]);
                dl.line(xy[0], xy[1], xy[2], xy[3], maxf(k.hair, 1.4f * g.S));
            }
            k.color(dl, k.acc(kAccentHot), a);
            ax.at(L, -w, &xy[0], &xy[1]);
            ax.at(L, w, &xy[2], &xy[3]);
            dl.line(xy[0], xy[1], xy[2], xy[3], maxf(k.hair, 2.0f * g.S));
            if (k.surge > 0.02f) {
                ax.at(0.0f, -w, &xy[0], &xy[1]);
                ax.at(L, -w, &xy[2], &xy[3]);
                ax.at(0.0f, w, &xy[4], &xy[5]);
                ax.at(L, w, &xy[6], &xy[7]);
                dl.line(xy[0], xy[1], xy[2], xy[3], lw);
                dl.line(xy[4], xy[5], xy[6], xy[7], lw);
            }
            break;
        }
        case kBarWisps: {   // dotted tail, hitodama head on the tip
            const float head = minf(L, g.px(14.0f));
            float dots[2 * 24];
            int n = 0;
            const float pitch = g.px(4.0f);
            for (float d = pitch; d < L - head && n < 24; d += pitch) {
                const float wob = k.reduced ? 0.0f : std::sin(k.time * 3.1f + d * 0.11f) * hw * 0.35f * k.a->sway;
                ax.at(d, wob, &dots[2 * n], &dots[2 * n + 1]);
                ++n;
            }
            if (n > 0) {
                k.color(dl, k.acc(kAccent2), 0.6f * a);
                dl.dots(maxf(k.hair, 1.6f * g.S), n, dots);
            }
            Axis hax{0.0f, 0.0f, ax.dx, ax.dy};
            ax.at(L - head, 0.0f, &hax.ox, &hax.oy);
            k.color(dl, k.acc(kAccent3), 0.95f * a);
            dl.polygon(teardrop(hax, head, hw * 1.1f, xy), xy);
            k.color(dl, k.acc(kAccentHot), a);
            float cx, cy;
            hax.at(head * 0.3f, 0.0f, &cx, &cy);
            const float c = maxf(k.hair * 2.0f, 2.0f * g.S);
            dl.rect(cx - 0.5f * c, cy - 0.5f * c, c, c);
            break;
        }
        default: {   // plain teardrop with a hot core
            k.color(dl, k.acc(kAccent), 0.9f * a);
            dl.polygon(teardrop(ax, L, hw, xy), xy);
            k.color(dl, k.acc(kAccentHot), a);
            dl.polygon(teardrop(ax, 0.45f * L, 0.45f * hw, xy), xy);
            break;
        }
    }
}

void ellipse(DrawList& dl, float cx, float cy, float rx, float ry, float lw) {
    float xy[2 * 97];
    for (int i = 0; i <= 96; ++i) {
        const float a = kTau * static_cast<float>(i) / 96.0f;
        xy[2 * i] = cx + std::cos(a) * rx;
        xy[2 * i + 1] = cy + std::sin(a) * ry;
    }
    dl.polyline(lw, 97, xy);
}

void draw_candle(DrawList& dl, const forms::Look& k, const Geo& g, const Frame& f, const Mem& m, const Candle& cd,
                 int b, float glow) {
    const float v = unit(f.bands[b]);
    const float p = f.peaks ? unit(f.peaks[b]) : 0.0f;
    const float cw = g.px(kCandleW);
    const float wax = g.px(kWaxH) * (1.0f - (1.0f - kWaxStub) * clamp01(m.melt[b]));
    const float x0 = cd.bx - 0.5f * cw, top = cd.by - wax;
    const float lw = maxf(k.hair, 0.9f * g.S);

    // wax column: opaque body, pale tint seeping in, outline
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(x0, top, cw, wax);
    const float tint = 0.16f * k.r1 + 0.30f * k.r2;
    if (tint > 0.01f) {
        k.color(dl, k.acc(kAccentInk), tint);
        dl.rect(x0, top, cw, wax);
    }
    k.color(dl, kSlotInkDim, 0.2f + 0.7f * (1.0f - k.r2));
    dl.rect_stroke(x0, top, cw, wax, k.hair);
    if (k.r2 > 0.01f) {
        k.color(dl, k.acc(kAccentInk), 0.7f * k.r2);
        dl.rect_stroke(x0, top, cw, wax, k.hair);
    }
    // drips: the melt history, visible in every state
    const int drips = static_cast<int>(clamp01(m.melt[b]) * 5.0f + 0.5f);
    for (int i = 0; i < drips; ++i) {
        const unsigned seed = static_cast<unsigned>(b * 17 + i * 5 + 3);
        const float dx = x0 + (0.1f + 0.8f * hash01(seed)) * cw;
        const float dlen = g.px(3.0f + 9.0f * hash01(seed + 7u)) * clamp01(m.melt[b]);
        dl.rect(dx, top, maxf(k.hair, 1.4f * g.S), minf(dlen, wax));
    }
    // wick
    k.color(dl, kSlotInkDim, 0.9f);
    dl.line(cd.bx, top, cd.bx, top - g.px(kWick), k.hair);

    // flame axis: archetype sway, and on a surge every flame leans in toward the emblem
    float tilt = 0.0f;
    if (!k.reduced) tilt += std::sin(k.time * 1.9f + static_cast<float>(b) * 0.7f) * 0.10f * k.a->sway * k.r2;
    const float side = (cd.bx - g.cx) / (kRx * g.S * g.ring);   // -1..1
    tilt -= side * 0.55f * k.surge;
    const Axis ax{cd.bx, top - g.px(kWick), std::sin(tilt), -std::cos(tilt)};
    const float L = v * g.px(kFlameMax);   // data never lies: flame length = band value

    // neutral needle (DORMANT, fades out as the costume comes on); no glow
    const float na = 1.0f - k.r2;
    if (na > 0.01f && L > 0.25f) {
        float tx, ty;
        ax.at(L, 0.0f, &tx, &ty);
        k.color(dl, kSlotPrimary, 0.95f * na);
        dl.line(ax.ox, ax.oy, tx, ty, maxf(k.hair, 2.2f * g.S * g.wf));
        if (k.r1 > 0.01f) {   // AWAKE: accent seeps into the tip quarter
            float qx, qy;
            ax.at(0.75f * L, 0.0f, &qx, &qy);
            k.color(dl, k.acc(kAccent), 0.9f * k.r1 * na);
            dl.line(qx, qy, tx, ty, maxf(k.hair, 2.2f * g.S * g.wf));
        }
    }
    // peak hold tick across the axis
    if (p > 0.015f && na > 0.01f) {
        float a0x, a0y, a1x, a1y;
        ax.at(p * g.px(kFlameMax), -g.px(4.0f), &a0x, &a0y);
        ax.at(p * g.px(kFlameMax), g.px(4.0f), &a1x, &a1y);
        k.color(dl, kSlotInk, 0.8f * na);
        dl.line(a0x, a0y, a1x, a1y, lw);
    }

    if (k.r2 <= 0.01f) return;
    dl.set_glow(glow);
    if (L > g.px(1.0f)) {
        flame_form(dl, k, g, ax, L, k.r2);
        if (k.surge > 0.02f) {   // flare: hot halo around the same length
            float xy[2 * 9];   // 8 outline points plus the closing one
            const int n = teardrop(ax, L, g.px(kFlameW) * (1.15f + 0.25f * k.surge) * g.wf, xy);
            xy[2 * n] = xy[0];
            xy[2 * n + 1] = xy[1];
            k.color(dl, k.acc(kAccentHot), 0.65f * k.surge);
            dl.polyline(lw, n + 1, xy);
        }
    }
    // cap glyph on held peaks only (not on every candle)
    const float hold = p * g.px(kFlameMax);
    if (p > 0.2f && p - v > 0.06f) {
        float px_, py_;
        ax.at(hold, 0.0f, &px_, &py_);
        const float gs = g.px(13.0f);
        if (k.a->cap_form == kCapGlyph && gs >= 8.0f) {
            const glyph::Xform xf{px_ - 0.5f * gs, py_ - gs, gs, 0};
            k.color(dl, k.acc(kAccentHot), 0.9f * k.r2);
            glyph::stroke(dl, k.a->cap, xf, maxf(k.hair, gs * 0.07f));
        } else {
            k.color(dl, k.acc(kAccentHot), 0.9f * k.r2);
            dl.rect(px_ - g.px(4.0f), py_ - g.px(1.5f), g.px(8.0f), g.px(1.5f));
        }
    }
    dl.set_glow(0.0f);
}

void step(Mem& m, const Frame& f, const forms::Look& k, const Geo& g, const Candle* cd, float dt, float pan) {
    if (!(dt > 0.0f)) return;
    const float ah = 1.0f - std::exp(-dt / kHistTau);
    const float ap = 1.0f - std::exp(-dt / kPanTau);
    m.pan += (pan - m.pan) * ap;
    const float rate = k.reduced ? 0.4f : 1.4f;   // smoke puffs per second at band 1
    for (int b = 0; b < kN; ++b) {
        const float v = unit(f.bands[b]);
        m.hist[b] += (v - m.hist[b]) * ah;
        m.melt[b] = minf(1.0f, m.melt[b] + dt * kMeltRate * m.hist[b]);
        if (v < kLit) continue;
        m.spawn[b] += dt * rate * v;
        if (m.spawn[b] < 1.0f) continue;
        m.spawn[b] -= 1.0f;
        const float wax = kWaxH * (1.0f - (1.0f - kWaxStub) * m.melt[b]);
        Smoke& s = m.smoke[m.next];
        m.next = (m.next + 1) % kSmokeMax;
        s.x = (cd[b].bx - g.cx) / g.S + (rnd(m) - 0.5f) * 4.0f;
        s.y = (cd[b].by - g.cy) / g.S - wax - kWick - v * kFlameMax;
        s.vx = 0.0f;
        s.age = 0.0f;
    }
    const float rise = k.reduced ? 6.0f : 18.0f;   // design units / s
    const float drift = m.pan * 28.0f;
    const float av = 1.0f - std::exp(-dt / 1.2f);
    const float ex = 0.0f, ey = -kEmblemLift;
    for (Smoke& s : m.smoke) {
        if (s.age < 0.0f) continue;
        s.age += dt;
        if (s.age >= kSmokeLife) {
            s.age = -1.0f;
            continue;
        }
        s.vx += (drift - s.vx) * av;
        float vx = s.vx, vy = -rise;
        if (k.surge > 0.02f) {   // POSSESSED: drawn into the emblem
            vx += (ex - s.x) * 0.9f * k.surge;
            vy += (ey - s.y) * 0.9f * k.surge;
        }
        s.x += vx * dt;
        s.y += vy * dt;
    }
}

void draw_smoke(DrawList& dl, const forms::Look& k, const Geo& g, const Mem& m, Rect body) {
    static const float kAlpha[3] = {0.5f, 0.3f, 0.14f};
    static const float kSize[3] = {1.6f, 2.2f, 2.8f};
    const float base = 0.35f + 0.65f * k.r1;
    float xy[2 * kSmokeMax];
    for (int bucket = 0; bucket < 3; ++bucket) {
        int n = 0;
        for (const Smoke& s : m.smoke) {
            if (s.age < 0.0f) continue;
            const int bk = static_cast<int>(3.0f * s.age / kSmokeLife);
            if (bk != bucket) continue;
            const float x = g.cx + s.x * g.S, y = g.cy + s.y * g.S;
            if (x < body.x || x > body.right() || y < body.y || y > body.bottom()) continue;
            xy[2 * n] = x;
            xy[2 * n + 1] = y;
            ++n;
        }
        if (n == 0) continue;
        k.color(dl, kSlotInkDim, kAlpha[bucket] * base);
        dl.dots(maxf(k.hair, kSize[bucket] * g.S), n, xy);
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
    m.clock.step(mu.dt, mu.playing, 1.0f, 0.5f, mu.hold, 1.0f, mu.hit);
    k.time = m.clock.t;   // sway (and shared forms) on the scene clock: frozen on pause
    if (mu.jumped) {      // seek: drop the smoke trail, keep the clock and the wax
        for (Smoke& s : m.smoke) s.age = -1.0f;
        for (float& sp : m.spawn) sp = 0.0f;
        m.flare_t = 10.0f;
    }
    if (mu.dt > 0.0f) m.flare_t += mu.dt;
    if (mu.locked ? mu.downbeat : mu.beat) m.flare_t = 0.0f;

    Geo g;
    g.S = minf(body.w / kFitW, body.h / kFitH);
    g.cx = body.cx();
    g.cy = body.cy() + kDrop * g.S;
    g.hair = k.hair;
    const float kick = m.kk.step(mu) * (k.reduced ? 0.4f : 1.0f);
    // a kick throws the whole circle open (overshoot and settle) and sends a wave across the floor
    g.ring = 1.0f + 0.05f * mu.hold + 0.13f * kit::shock(m.kk) * (k.reduced ? 0.4f : 1.0f);
    g.wf = k.reduced ? 1.0f : flare_width(m.flare_t);
    Candle cd[kN];
    place(g, cd);
    step(m, f, k, g, cd, mu.dt, clampf(ft.pan, -1.0f, 1.0f));

    const float glow = 0.3f * k.r2 + 0.55f * k.surge;   // none in DORMANT / AWAKE
    const float lw = maxf(k.hair, 0.9f * g.S);
    const float rx = kRx * g.S * g.ring, ry = kRy * g.S * g.ring;
    const float rx0 = kRx * g.S, ry0 = kRy * g.S;   // fixed scale the breathing ring reads against

    // ---- kick wave: a ring leaving the circle across the floor, thick at the kick, thinning as it goes
    if (kick > 0.04f) {
        const float wt = 1.0f - kick / maxf(m.kk.amp, 1e-3f);
        const float ws = 1.0f + 0.22f * wt;
        float wxy[2 * 49];
        for (int i = 0; i <= 48; ++i) {
            const float a = kTau * static_cast<float>(i) / 48.0f;
            wxy[2 * i] = g.cx + std::cos(a) * rx0 * ws;
            wxy[2 * i + 1] = g.cy + std::sin(a) * ry0 * ws;
        }
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.85f * kick);
        dl.polyline(maxf(k.hair, kit::snap(3.0f * g.S * kick, k.hair)), 49, wxy);
    }

    // ---- floor: graduated lab ring (DORMANT) -> chalk ring -> ritual chords -> lit floor
    if (k.surge > 0.02f) {
        float xy[2 * 48];
        for (int i = 0; i < 48; ++i) {
            const float a = kTau * static_cast<float>(i) / 48.0f;
            xy[2 * i] = g.cx + std::cos(a) * rx * 0.98f;
            xy[2 * i + 1] = g.cy + std::sin(a) * ry * 0.98f;
        }
        k.color(dl, k.acc(kAccentGlow), 0.07f * k.surge);
        dl.polygon(48, xy);
    }
    if (k.flash > 0.01f && !k.reduced) {
        k.color(dl, kSlotFlash, 0.08f * k.flash);
        dl.rect(body.x, body.y, body.w, body.h);
    }
    const float lab = 1.0f - 0.7f * k.r1;
    k.color(dl, kSlotInkDim, 0.5f * lab);
    ellipse(dl, g.cx, g.cy, rx, ry, k.hair);
    // graduation on the fixed base radius: a tick at every candle and between (the ring breathes past it)
    k.color(dl, kSlotInkDim, 0.5f * lab + 0.2f * k.r1);
    for (int i = 0; i < 2 * kN; ++i) {
        const float a = 0.5f * kPi + kTau * static_cast<float>(i) / static_cast<float>(2 * kN);
        const float r0 = (i % 2 == 0) ? 1.05f : 1.03f, r1 = (i % 2 == 0) ? 1.12f : 1.07f;
        dl.line(g.cx + std::cos(a) * rx0 * r0, g.cy + std::sin(a) * ry0 * r0, g.cx + std::cos(a) * rx0 * r1,
                g.cy + std::sin(a) * ry0 * r1, k.hair);
    }
    // progress arc (prior RING): 144 dots clockwise from the back, lit to the play position, hot head
    {
        const float pr = f.duration_s > 0.0f ? clamp01(f.position_s / f.duration_s) : 0.0f;
        const int lit = static_cast<int>(pr * kArcDots);
        float on[2 * kArcDots], off[2 * kArcDots];
        int non = 0, noff = 0;
        for (int d = 0; d < kArcDots; ++d) {
            const float a = -0.5f * kPi + kTau * (static_cast<float>(d) + 0.5f) / kArcDots;
            float* dst = d < lit ? &on[2 * non++] : &off[2 * noff++];
            dst[0] = g.cx + std::cos(a) * rx0 * kArcR;
            dst[1] = g.cy + std::sin(a) * ry0 * kArcR;
        }
        const float ds = maxf(k.hair, kit::snap(1.6f * g.S, k.hair));
        if (noff > 0) {
            k.color(dl, kSlotGrid, 1.0f);
            dl.dots(ds, noff, off);
        }
        if (non > 0) {
            k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary, 0.85f);
            dl.dots(ds, non, on);
            k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
            dl.dots(ds * 2.0f, 1, &on[2 * (non - 1)]);
        }
    }
    if (k.r1 > 0.01f) {
        k.color(dl, k.acc(kAccent), 0.35f * k.r1);
        ellipse(dl, g.cx, g.cy, rx * 0.84f, ry * 0.84f, lw);
    }
    if (k.r2 > 0.01f) {
        k.color(dl, k.acc(kAccent), 0.28f * k.r2);
        ellipse(dl, g.cx, g.cy, rx0 * 1.14f, ry0 * 1.14f, lw);
        // ritual chords: every candle joined to the one 14 places further round
        k.color(dl, k.acc(kAccent), 0.12f * k.r2 + 0.18f * k.surge);
        for (int b = 0; b < kN; ++b) {
            const float a0 = candle_angle(0) + kTau * static_cast<float>(b) / kN;
            const float a1 = a0 + kTau * 14.0f / kN;
            dl.line(g.cx + std::cos(a0) * rx * 0.84f, g.cy + std::sin(a0) * ry * 0.84f, g.cx + std::cos(a1) * rx * 0.84f,
                    g.cy + std::sin(a1) * ry * 0.84f, k.hair);
        }
    }

    // ---- draw order: back candles, emblem, front candles
    int order[kN];
    for (int i = 0; i < kN; ++i) order[i] = i;
    for (int i = 1; i < kN; ++i) {
        const int v = order[i];
        int j = i - 1;
        while (j >= 0 && cd[order[j]].depth > cd[v].depth) {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = v;
    }
    int i = 0;
    for (; i < kN && cd[order[i]].depth < 0.0f; ++i) draw_candle(dl, k, g, f, m, cd[order[i]], order[i], glow);

    const float ecx = g.cx, ecy = g.cy - kEmblemLift * g.S;
    if (k.r1 < 0.99f) {   // DORMANT: a neutral reticle where the entity will appear
        const float R = g.px(26.0f), a = 0.6f * (1.0f - k.r1);
        k.color(dl, kSlotInkDim, a);
        dl.arc(ecx, ecy, R, 0.0f, kTau, k.hair);
        dl.line(ecx - 1.6f * R, ecy, ecx - 0.4f * R, ecy, k.hair);
        dl.line(ecx + 0.4f * R, ecy, ecx + 1.6f * R, ecy, k.hair);
        dl.line(ecx, ecy - 1.6f * R, ecx, ecy - 0.4f * R, k.hair);
        dl.line(ecx, ecy + 0.4f * R, ecx, ecy + 1.6f * R, k.hair);
    }
    const float es = g.px(kEmblemSide);
    const float eye_hit = f.feat ? unit(f.feat->low_hit) : 0.0f;
    const float eye = 0.9f * k.alpha * smooth01(k.surge) * (0.55f + 0.45f * eye_hit);   // POSSESSED: eyes glow
    forms::emblem(dl, k, Rect{ecx - 0.5f * es, ecy - 0.5f * es, es, es}, f.bands, kN, eye);
    dl.set_glow(0.0f);

    draw_smoke(dl, k, g, m, body);
    for (; i < kN; ++i) draw_candle(dl, k, g, f, m, cd[order[i]], order[i], glow);

    // ---- readouts: the scene's own variables
    int lit = 0;
    float wax = 0.0f;
    for (int b = 0; b < kN; ++b) {
        if (unit(f.bands[b]) >= kLit) ++lit;
        wax += 1.0f - (1.0f - kWaxStub) * clamp01(m.melt[b]);
    }
    wax /= static_cast<float>(kN);
    const float tp = c.px > 0.0f ? c.px : maxf(k.hair, std::floor(clampf(1.25f * g.S, 1.0f, 4.0f) / k.hair + 0.5f) * k.hair);
    const float ty = body.bottom() - 9.0f * tp;
    Line l;
    l.t.append("FLAMES ");
    l.t.append_uint(kN, 2);
    l.t.append("  LIT ");
    l.t.append_uint(static_cast<unsigned>(lit), 2);
    l.t.append("  DRIFT ");
    const int drift = static_cast<int>(std::fabs(m.pan) * 100.0f + 0.5f);
    l.t.append(drift < 1 ? "C-" : (m.pan < 0.0f ? "L-" : "R-"));
    l.t.append_uint(static_cast<unsigned>(drift > 99 ? 99 : drift), 2);
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, body.x + 6.0f * tp, ty, tp, l.str(), kAlignLeft, 1.0f, f.text_sink);
    Line r;
    r.t.append("WAX ");
    r.t.append_uint(static_cast<unsigned>(wax * 100.0f + 0.5f), 2);
    r.t.append("%");
    pixel_font::draw(dl, body.right() - 6.0f * tp, ty, tp, r.str(), kAlignRight, 1.0f, f.text_sink);
}

}  // namespace

extern const Scene kSceneCandleCircle = {"S-02", "CANDLE CIRCLE", "FLAME", &reset, &build};

}  // namespace grwave
