// S-01 TELEMETRY: the instrument bench inside the stage window (Phase 2c). The face already carries the
// spectrum strip, the L/R wings (level), an instantaneous COR bar, the title and the play time, so the bench
// keeps only instruments the face does not have: an X/Y phase square, the two-channel scope, a PUNCH (crest)
// gauge and a PHASE correlation meter with its last 4 s.
// The X/Y square is absorbed from the author's prior CROSS layout (45-degree Lissajous: mono = a vertical
// line, wide stereo = an open figure, auto gain xy_gain 120 ms up / 1.6 s down); its corner brackets kick
// outward on the low hit. The archetype emblem sits large behind the scope traces (field layer).
// Feature -> visual: scope -> traces (amplitude = sample); L/R scope samples -> X/Y figure (x = (L-R) *
// 0.92, y = (L+R) * 0.72, times xy_gain, labelled); crest -> PUNCH needle angle (compressed left, dynamic
// right) with a 1.6 s peak-hold tick; corr -> PHASE needle position (-1..+1) and a 4 s strip of past
// positions filled toward MONO (the fill widens as the mix opens); low_hit -> X/Y brackets jump out and
// the scope zero line steps 1 -> 3 px; low_hold -> the scope division ruler grows (held tension).
// Adapted from the author's prior MIT project (see README Provenance).
#include <cmath>

#include "costumes/archetype.h"
#include "costumes/forms.h"
#include "dynamics/clock.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kCorHist = 120;        // phase-correlation history samples
constexpr float kCorRate = 30.0f;    // samples per second: 120 samples = the last 4 s
constexpr float kCrestHold = 1.6f;   // s the PUNCH peak tick holds before it falls
constexpr float kCrestFall = 0.25f;  // per second

struct Mem {
    ElasticClock clock;   // motion clock (lamp breath, form sway): frozen while not playing
    int prev_beat;
    float kick;           // kick pulse this frame (kit::Kick value): brackets, figure, zero lines
    kit::Kick kk;         // discrete kick event from low_hit
    // PUNCH gauge peak-hold tick (crest)
    float crest_pk, crest_pk_t;
    // phase-correlation history ring (newest at head - 1)
    float cor[kCorHist];
    int cor_head, cor_count;
    float cor_acc;
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "telemetry state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    *m = Mem{};
    m->prev_beat = -1;
}

// Histories advance only while playing (dt 0 freezes them), a seek clears them.
void advance(Mem& m, const Features& ft, const kit::Music& mu) {
    if (mu.jumped) {
        m.crest_pk = m.crest_pk_t = 0.0f;
        m.cor_head = m.cor_count = 0;
        m.cor_acc = 0.0f;
    }
    const float dt = mu.dt;
    if (!(dt > 0.0f)) return;
    const float cr = unit(ft.crest);
    m.crest_pk_t += dt;
    if (cr >= m.crest_pk) {
        m.crest_pk = cr;
        m.crest_pk_t = 0.0f;
    } else if (m.crest_pk_t > kCrestHold) {
        m.crest_pk = maxf(cr, m.crest_pk - kCrestFall * dt);
    }
    m.cor_acc += dt;
    int guard = 0;
    while (m.cor_acc >= 1.0f / kCorRate && guard++ < 8) {
        m.cor_acc -= 1.0f / kCorRate;
        m.cor[m.cor_head] = clampf(ft.corr, -1.0f, 1.0f);
        m.cor_head = (m.cor_head + 1) % kCorHist;
        if (m.cor_count < kCorHist) ++m.cor_count;
    }
    if (m.cor_acc > 1.0f / kCorRate) m.cor_acc = 0.0f;
}

struct Ctx {
    DrawList& dl;
    const Frame& f;
    const SceneCtx& c;
    float u, hair, px;
    float snap(float v) const { return std::floor(v / hair + 0.5f) * hair; }
    float text(float x, float y, int slot, float a, const char* s, int align = kAlignLeft) const {
        dl.set_color(slot, a);
        return pixel_font::draw(dl, x, y, px, s, align, 1.0f, f.text_sink);
    }
    void clip(Rect r) const {
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
        dl.clip_rect(r.x, r.y, r.w, r.h);
    }
    void unclip() const {
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
    }
};

struct Layout {
    Rect xy, scope, punch, phase;
    bool side;   // the PUNCH / PHASE column fits
};

// POSSESSED costume on the bench instruments: draw() once in the neutral slot, fading out with s, and
// once in the archetype accent, fading in with s (slots are indices, so the blend is two passes).
template <class F>
void dual(DrawList& dl, const forms::Look& k, int base, float a, int acc, float acc_a, float s, F draw) {
    if (s < 0.99f) { k.color(dl, base, a * (1.0f - s)); draw(); }
    if (s > 0.01f) { k.color(dl, acc, acc_a * s); draw(); }
}

// Panel frame: a neutral hairline at rest; in POSSESSED it becomes an accent double frame with the
// archetype corner glyphs, so every instrument visibly wears the costume with the emblem.
void panel_frame(const Ctx& x, const forms::Look& k, Rect R, float base_a, float s) {
    DrawList& dl = x.dl;
    const float hair = x.hair;
    dual(dl, k, kSlotInkDim, base_a, k.acc(kAccent), 0.95f, s, [&] {
        dl.rect_stroke(x.snap(R.x), x.snap(R.y), x.snap(R.w), x.snap(R.h), hair);
    });
    if (s > 0.01f) {
        const float o = x.snap(3.0f * x.u);
        k.color(dl, k.acc(kAccentHot), 0.55f * s);
        dl.rect_stroke(x.snap(R.x + o), x.snap(R.y + o), x.snap(R.w - 2.0f * o), x.snap(R.h - 2.0f * o), hair);
        forms::Look kc = k;
        kc.alpha = k.alpha * s;
        // corner glyphs sit on the frame, pushed outward, so they never cover a label inside the panel
        const float co = 4.0f * x.u;
        const Rect cr{R.x - co, R.y - co, R.w + 2.0f * co, R.h + 2.0f * co};
        for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, kc, cr, cn, 8.0f * x.u);
    }
}

Layout layout(const Rect b, float u, float px) {
    Layout L{};
    const float pad = 10.0f * u;
    const float lab = 7.0f * px + 5.0f * u;
    const float gap = 14.0f * u;
    const Rect in{b.x + pad, b.y + pad + lab, b.w - 2.0f * pad, b.h - 2.0f * pad - lab - 7.0f * px - 6.0f * u};
    const float side = minf(in.h, in.w * 0.34f);
    L.xy = Rect{in.x, in.y + 0.5f * (in.h - side), side, side};
    const float cw = minf(in.w * 0.21f, 170.0f * u);
    L.side = cw > 90.0f * u && in.h > 150.0f * u;
    float right = in.right();
    if (L.side) {
        const float cx = in.right() - cw;
        const float ph = minf(cw * 0.66f, (in.h - lab - 6.0f * u) * 0.45f);
        L.punch = Rect{cx, in.y, cw, ph};
        const float py = in.y + ph + lab + 6.0f * u;
        L.phase = Rect{cx, py, cw, in.bottom() - py};
        right = cx - gap;
    }
    const float sx = L.xy.right() + gap;
    L.scope = Rect{sx, in.y, maxf(0.0f, right - sx), in.h};
    return L;
}

void scope_graticule(const Ctx& x, const Rect pl, float hold) {
    DrawList& dl = x.dl;
    if (pl.w < 20.0f || pl.h < 10.0f) return;
    dl.set_color(kSlotInkDim, 0.12f);
    for (int i = 1; i < 10; ++i) {
        const float gx = x.snap(pl.x + pl.w * static_cast<float>(i) / 10.0f);
        dl.line(gx, pl.y, gx, pl.bottom(), x.hair);
    }
    // division ruler on the centre line: tick height holds with the low end (tension, not brightness)
    dl.set_color(kSlotInkDim, 0.4f);
    const float cy = x.snap(pl.cy());
    const float tick = (2.0f + 4.0f * hold) * x.u;
    for (int i = 1; i < 50; ++i) {
        const float gx = x.snap(pl.x + pl.w * static_cast<float>(i) / 50.0f);
        const float t = (i % 5 == 0 ? 1.6f : 1.0f) * tick;
        dl.line(gx, cy - t, gx, cy + t, x.hair);
    }
    dl.set_color(kSlotInkDim, 0.3f);
    dl.line(pl.x, x.snap(pl.y + pl.h * 0.25f), pl.right(), x.snap(pl.y + pl.h * 0.25f), x.hair);
    dl.line(pl.x, x.snap(pl.y + pl.h * 0.75f), pl.right(), x.snap(pl.y + pl.h * 0.75f), x.hair);
}

// The X/Y phase square. tr = scope traces (-1..1), gain = xy_gain.
void xy_square(const Ctx& x, const forms::Look& k, Rect sq, const ScopeTraces* tr, float gain, float kick) {
    DrawList& dl = x.dl;
    const float u = x.u, hair = x.hair;
    const float cx = x.snap(sq.cx()), cy = x.snap(sq.cy());
    const float half = 0.5f * sq.w;
    const float s = smooth01(k.surge);
    // screen + graticule (19-unit grid of the prior square, scaled to the square); POSSESSED tints it
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(sq.x, sq.y, sq.w, sq.h);
    dual(dl, k, kSlotGrid, 1.0f, k.acc(kAccent), 0.35f, s, [&] {
        for (int i = 1; i < 8; ++i) {
            const float t = static_cast<float>(i) / 8.0f;
            dl.line(x.snap(sq.x + sq.w * t), sq.y, x.snap(sq.x + sq.w * t), sq.bottom(), hair);
            dl.line(sq.x, x.snap(sq.y + sq.h * t), sq.right(), x.snap(sq.y + sq.h * t), hair);
        }
    });
    k.color(dl, kSlotInkDim, 0.55f);
    dl.line(cx, sq.y, cx, sq.bottom(), hair);
    dl.line(sq.x, cy, sq.right(), cy, hair);
    // L and R axes of the rotated figure: L-only lands on the right diagonal, R-only on the left
    const float ax = 0.92f, ay = 0.72f, an = 1.0f / std::sqrt(ax * ax + ay * ay);
    k.color(dl, kSlotInkDim, 0.35f);
    dl.line(cx, cy, cx + ax * an * half, cy - ay * an * half, hair);
    dl.line(cx, cy, cx - ax * an * half, cy - ay * an * half, hair);
    x.text(cx + ax * an * half * 0.88f, cy - ay * an * half * 0.88f - 9.0f * x.px, kSlotHudDim, 1.0f, "L", kAlignCenter);
    x.text(cx - ax * an * half * 0.88f, cy - ay * an * half * 0.88f - 9.0f * x.px, kSlotHudDim, 1.0f, "R", kAlignCenter);

    // the figure: newest trace bright, older traces fading (phosphor), clipped to the square
    if (tr && tr->valid > 0) {
        x.clip(sq);
        float xy[2 * kScopePoints];
        const int ntr = tr->valid < kScopeTrail + 1 ? tr->valid : kScopeTrail + 1;
        // the figure punches outward on a kick (scale, clipped to the square)
        const float s = half * 0.94f * (gain > 0.05f ? gain : 1.0f) * (1.0f + 0.22f * kick);
        const float glow = 0.3f * k.r2 + 0.6f * k.surge;
        for (int t = ntr - 1; t >= 0; --t) {
            const float* L = tr->points[t][0];
            const float* R = tr->points[t][1];
            for (int i = 0; i < kScopePoints; ++i) {
                xy[2 * i] = clampf(cx + (L[i] - R[i]) * ax * s, sq.x, sq.right());
                xy[2 * i + 1] = clampf(cy - (L[i] + R[i]) * ay * s, sq.y, sq.bottom());
            }
            const float a = t == 0 ? 0.95f : 0.35f / static_cast<float>(t);
            const int slot = k.r2 > 0.5f ? (t == 0 ? k.acc(kAccentHot) : k.acc(kAccent)) : kSlotPrimary;
            if (t == 0) dl.set_glow(glow);
            k.color(dl, slot, a);
            dl.polyline(t == 0 ? maxf(hair, 1.0f * u) : hair, kScopePoints, xy);
            dl.set_glow(0.0f);
        }
        x.unclip();
    }
    // frame + corner brackets that jump outward on the low hit
    panel_frame(x, k, sq, 0.7f, s);
    // the brackets jump out on a kick, at most 9 units: the square sits 10 units inside the window
    const float off = x.snap((2.0f + 7.0f * minf(1.0f, kick)) * u);
    const Rect br{sq.x - off, sq.y - off, sq.w + 2.0f * off, sq.h + 2.0f * off};
    const int bslot = k.r1 > 0.01f ? k.acc(kick > kit::kHitOn ? kAccentHot : kAccent) : kSlotInk;
    k.color(dl, bslot, 0.6f + 0.4f * minf(1.0f, kick * 3.0f));
    const float bw = kick > 0.15f ? maxf(hair * 2.0f, x.snap(3.0f * u * minf(1.0f, kick + 0.3f))) : hair;
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, br, cn, 10.0f * u, bw);
}

// PUNCH gauge: a needle on a 120-degree scale, needle = crest (0 = squashed / compressed, 1 = dynamic),
// tick = the crest peak held 1.6 s. The squash zone (crest < 0.15) is marked on the scale.
void punch_gauge(const Ctx& x, const forms::Look& k, Rect R, float crest, float pk) {
    DrawList& dl = x.dl;
    const float u = x.u, hair = x.hair, px = x.px;
    const float s = smooth01(k.surge);
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(R.x, R.y, R.w, R.h);
    panel_frame(x, k, R, 0.5f, s);
    const float ry = R.bottom() - 7.0f * px - 4.0f * u;
    const float cx = x.snap(R.cx()), cy = x.snap(ry - 5.0f * u);
    const float r = maxf(10.0f * u, minf((0.5f * R.w - 8.0f * u) / 0.866f, cy - R.y - 10.0f * u));
    const float a0 = 7.0f * kPi / 6.0f, sweep = 2.0f * kPi / 3.0f;
    auto ang = [&](float v) { return a0 + sweep * unit(v); };
    auto radial = [&](float a, float r0, float r1, float lw) {
        const float c = std::cos(a), s = std::sin(a);
        dl.line(cx + c * r0, cy + s * r0, cx + c * r1, cy + s * r1, lw);
    };
    // scale: arc, ticks every 0.05 (long every 0.25), squash zone; POSSESSED inks it in the accent
    dual(dl, k, kSlotInkDim, 0.75f, k.acc(kAccent), 0.95f, s, [&] {
        dl.arc(cx, cy, r, a0, a0 + sweep, s > 0.5f ? maxf(hair, x.snap(1.5f * u)) : hair);
        for (int i = 0; i <= 20; ++i) radial(ang(static_cast<float>(i) / 20.0f), r, r + (i % 5 == 0 ? 6.0f : 3.0f) * u, hair);
    });
    k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 0.55f);
    dl.arc(cx, cy, r - 2.5f * u, a0, ang(0.15f), maxf(hair, x.snap(3.0f * u)));
    // end labels at the pivot's height: the needle never sweeps below 30 degrees above horizontal
    const float ly = cy - 7.0f * px - 1.0f * u;
    x.text(R.x + 5.0f * u, ly, kSlotHudDim, 1.0f, "COMP");
    x.text(R.right() - 5.0f * u, ly, kSlotHudDim, 1.0f, "DYN", kAlignRight);
    // peak-hold tick across the scale
    if (pk > 0.005f) {
        k.color(dl, kSlotInk, 0.9f);
        radial(ang(pk), r - 9.0f * u, r + 4.0f * u, maxf(2.0f * hair, x.snap(1.5f * u)));
    }
    // needle with a counterweight tail, hub
    const int nslot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary;
    dl.set_glow(0.2f * k.r2 + 0.6f * k.surge);
    k.color(dl, nslot, 0.95f);
    radial(ang(crest), 0.0f, r - 3.0f * u, maxf(hair, x.snap(1.5f * u)));
    dl.set_glow(0.0f);
    radial(ang(crest) + kPi, 0.0f, 8.0f * u, maxf(hair, x.snap(3.0f * u)));
    k.color(dl, kSlotInkDim, 0.9f);
    dl.arc(cx, cy, 4.0f * u, 0.0f, kTau, hair);
    k.color(dl, kSlotInk, 1.0f);
    dl.rect(cx - 1.5f * u, cy - 1.5f * u, 3.0f * u, 3.0f * u);
    Line t;
    t.t.append("PEAK/LEVEL ");
    t.t.append_uint(static_cast<unsigned>(unit(crest) * 99.0f + 0.5f), 2);
    x.text(cx, ry, kSlotHud, 1.0f, t.str(), kAlignCenter);
}

// PHASE meter: a linear correlation scale -1 (out of phase) .. +1 (mono) with a needle, and under it the
// last 4 s of correlation running down the strip (newest at the top), filled toward MONO: the fill
// widens when the mix opens and shrinks to the +1 edge when it closes.
void phase_meter(const Ctx& x, const forms::Look& k, Rect R, const Mem& m, float corr) {
    DrawList& dl = x.dl;
    const float u = x.u, hair = x.hair, px = x.px;
    const float s = smooth01(k.surge);
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(R.x, R.y, R.w, R.h);
    panel_frame(x, k, R, 0.5f, s);
    const float xl = R.x + 6.0f * u, xr = R.right() - 6.0f * u;
    auto X = [&](float c) { return xl + 0.5f * (clampf(c, -1.0f, 1.0f) + 1.0f) * (xr - xl); };
    const float ty = R.y + 3.0f * u;
    x.text(xl, ty, kSlotHudDim, 1.0f, "-1");
    x.text(X(0.0f), ty, kSlotHudDim, 1.0f, "0", kAlignCenter);
    x.text(xr, ty, kSlotHudDim, 1.0f, "+1", kAlignRight);
    const float sy = x.snap(ty + 7.0f * px + 3.0f * u);
    dual(dl, k, kSlotInkDim, 0.75f, k.acc(kAccent), 0.95f, s, [&] {
        dl.line(xl, sy, xr, sy, hair);
        for (int i = 0; i <= 8; ++i) {
            const float gx = x.snap(X(-1.0f + 0.25f * static_cast<float>(i)));
            dl.line(gx, sy, gx, sy + (i % 4 == 0 ? 6.0f : 3.0f) * u, hair);
        }
    });
    const Rect H{xl, sy + 12.0f * u, xr - xl, R.bottom() - 7.0f * px - 7.0f * u - (sy + 12.0f * u)};
    if (H.h > 8.0f * u) {
        // out-of-phase half, centre and quarter rules, one tick per second down the left edge
        k.color(dl, kSlotWarn, 0.08f);
        dl.rect(H.x, H.y, X(0.0f) - H.x, H.h);
        k.color(dl, kSlotGrid, 1.0f);
        for (float c : {-0.5f, 0.5f}) dl.line(x.snap(X(c)), H.y, x.snap(X(c)), H.bottom(), hair);
        k.color(dl, kSlotInkDim, 0.45f);
        dl.line(x.snap(X(0.0f)), sy, x.snap(X(0.0f)), H.bottom(), hair);
        dl.rect_stroke(x.snap(H.x), x.snap(H.y), x.snap(H.w), x.snap(H.h), hair);
        const float span_s = static_cast<float>(kCorHist - 1) / kCorRate;
        for (int s = 1; s <= 3; ++s) {
            const float gy = x.snap(H.y + H.h * static_cast<float>(s) / span_s);
            dl.line(H.x, gy, H.x + 4.0f * u, gy, hair);
        }
        if (m.cor_count > 1) {
            float xy[2 * (kCorHist + 2)];
            int n = 0;
            for (int i = 0; i < m.cor_count; ++i) {
                const int idx = (m.cor_head - 1 - i + kCorHist) % kCorHist;
                xy[2 * n] = X(m.cor[idx]);
                xy[2 * n + 1] = H.y + H.h * static_cast<float>(i) / static_cast<float>(kCorHist - 1);
                ++n;
            }
            const float yl = xy[2 * n - 1];
            const int slot = k.r2 > 0.5f ? (s > 0.5f ? k.acc(kAccentHot) : k.acc(kAccent)) : kSlotPrimary;
            k.color(dl, slot, 0.16f + 0.08f * k.r2 + 0.16f * s);
            xy[2 * n] = X(1.0f), xy[2 * n + 1] = yl;
            xy[2 * n + 2] = X(1.0f), xy[2 * n + 3] = H.y;
            dl.polygon(n + 2, xy);
            k.color(dl, slot, 0.9f);
            dl.polyline(maxf(hair, x.snap(1.0f * u)), n, xy);
        }
        x.text(H.x + 6.0f * u, H.bottom() + 3.0f * u, kSlotHudDim, 1.0f, "OUT");
        x.text(H.right(), H.bottom() + 3.0f * u, kSlotHudDim, 1.0f, "MONO", kAlignRight);
    }
    // needle: a bar across the scale and a pointer into the strip
    const float nx = x.snap(X(corr));
    const int nslot = k.r1 > 0.01f ? k.acc(kAccentHot) : (corr < 0.0f ? kSlotWarn : kSlotPrimary);
    dl.set_glow(0.2f * k.r2 + 0.6f * k.surge);
    k.color(dl, nslot, 0.95f);
    const float nw = maxf(hair, x.snap(2.0f * u));
    dl.rect(nx - 0.5f * nw, sy - 4.0f * u, nw, 10.0f * u);
    const float tri[6] = {nx - 3.5f * u, sy + 6.0f * u, nx + 3.5f * u, sy + 6.0f * u, nx, sy + 11.0f * u};
    dl.polygon(3, tri);
    dl.set_glow(0.0f);
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect b = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    const float hair = c.look.hair > 0.0f ? c.look.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : std::floor(1.3f * u / hair + 0.5f) * hair;
    if (px < hair) px = hair;
    if (!(b.w > 60.0f * u && b.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    m.clock.step(mu.dt, mu.playing, 1.0f, 0.6f, mu.hold, 1.2f, mu.hit);
    m.kick = (c.look.reduced ? 0.5f : 1.0f) * m.kk.step(mu);
    advance(m, ft, mu);
    forms::Look k = c.look;
    k.time = m.clock.t;   // shared forms sway on the scene clock: frozen on pause
    const Ctx x{dl, f, c, u, hair, px};
    const Layout L = layout(b, u, px);
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);
    const float lab = 7.0f * px + 5.0f * u;

    // ---- X/Y phase square
    if (L.xy.w > 20.0f) {
        xy_square(x, k, L.xy, f.scope, ft.xy_gain, m.kick * enter);
        Line t;
        t.t.append("X/Y  GAIN X");
        t.t.append_fixed1(ft.xy_gain > 0.05f ? ft.xy_gain : 1.0f);
        x.text(L.xy.x, L.xy.y - lab, kSlotHudDim, 1.0f, t.str());
        Line w;
        w.t.append("CORR ");
        if (ft.corr < 0.0f) w.t.append("-");
        w.t.append_fixed2(std::fabs(ft.corr));
        x.text(L.xy.right(), L.xy.y - lab, kSlotHud, 1.0f, w.str(), kAlignRight);
    }

    // ---- scope (screen frame)
    if (L.scope.w > 40.0f * u) {
        const Rect fr = L.scope;
        const Rect pl{fr.x + 6.0f * u, fr.y + 4.0f * u, fr.w - 12.0f * u, fr.h - 8.0f * u};
        const float sv = smooth01(k.surge);
        if (sv > 0.01f) panel_frame(x, k, fr, 0.5f * enter, sv);
        else {
            k.color(dl, kSlotInkDim, 0.5f * enter);
            dl.rect_stroke(x.snap(fr.x), x.snap(fr.y), x.snap(fr.w), x.snap(fr.h), hair);
        }
        if (k.r1 > 0.01f) {
            x.clip(pl);
            forms::field(dl, k, pl, f.energy);
            // field layer: the archetype emblem behind the two scope traces, from AWAKE outline to the
            // POSSESSED spectrum-lit dot matrix, eyes flaring on the low hit. It fits the plot's short side
            // (phone portrait included). In POSSESSED it stands out strongly (up to 0.8, owner decision
            // 2026-12-04); the traces stay on top at full contrast.
            const float ea = 0.13f * k.r1 + 0.04f * k.r2 + 0.63f * k.surge;
            const float es = minf(pl.w, pl.h) * 1.05f;
            forms::Look fl = k;
            fl.alpha = k.alpha * ea * enter;
            const float eye = 0.6f * k.alpha * enter * smooth01(k.surge) * (0.55f + 0.45f * mu.hit);
            const Rect ebox{pl.cx() - 0.5f * es, pl.cy() - 0.5f * es, es, es};
            forms::Look ka = k;
            ka.alpha = k.alpha * enter;
            forms::aura(dl, ka, ebox, f.bands, kBandCount, mu.hit);   // POSSESSED: the costume radiates
            forms::emblem(dl, fl, ebox, f.bands, kBandCount, eye);
            dl.set_glow(0.0f);
            x.unclip();
        }
        scope_graticule(x, pl, mu.hold);
        // zero lines of both channels step 1 -> 3 px on the low hit
        const float zw = kit::kick_width(m.kick > 0.15f ? 1.0f : 0.0f, hair, u);
        k.color(dl, kSlotInkDim, 0.6f);
        if (m.kick > 0.15f && k.r1 > 0.01f) k.color(dl, k.acc(kAccentHot), 0.8f);
        dl.rect(pl.x, x.snap(pl.y + pl.h * 0.25f) - 0.5f * zw, pl.w, zw);
        dl.rect(pl.x, x.snap(pl.y + pl.h * 0.75f) - 0.5f * zw, pl.w, zw);
        if (f.scope) forms::scope(dl, k, pl, *f.scope);
        x.text(fr.x, fr.y - lab, kSlotHudDim, 1.0f, "SCOPE CH1 L / CH2 R");
        Line sl;
        if (f.sample_rate > 0) {
            sl.t.append_fixed1(1000.0f * static_cast<float>(f.scope_span_samples) / static_cast<float>(f.sample_rate) / 10.0f);
            sl.t.append(" MS/DIV");
        }
        x.text(fr.right(), fr.y - lab, kSlotHud, 1.0f, sl.str(), kAlignRight);
        x.text(pl.x + 3.0f * u, pl.y + 3.0f * u, kSlotPrimary, 1.0f, "CH1");
        x.text(pl.x + 3.0f * u, pl.y + pl.h * 0.5f + 3.0f * u, kSlotSecondary, 1.0f, "CH2");
    }

    // ---- PUNCH (crest) gauge and PHASE (correlation) meter with its 4 s history
    if (L.side) {
        punch_gauge(x, k, L.punch, unit(ft.crest), m.crest_pk);
        x.text(L.punch.x, L.punch.y - lab, kSlotHudDim, 1.0f, "PUNCH");
        x.text(L.punch.right(), L.punch.y - lab, kSlotHudDim, 1.0f, "CREST", kAlignRight);
        phase_meter(x, k, L.phase, m, ft.corr);
        x.text(L.phase.x, L.phase.y - lab, kSlotHudDim, 1.0f, "PHASE");
        x.text(L.phase.right(), L.phase.y - lab, kSlotHudDim, 1.0f, "4 S", kAlignRight);
    }

    // ---- readout row
    {
        const float ry = b.bottom() - 7.0f * px - 6.0f * u;
        Line l;
        l.t.append("BENCH  WIDTH ");
        l.t.append_uint(static_cast<unsigned>(unit(ft.width) * 99.0f + 0.5f), 2);
        l.t.append("  KICK ");
        l.t.append_uint(static_cast<unsigned>(mu.hit * 99.0f + 0.5f), 2);
        l.t.append("  HOLD ");
        l.t.append_uint(static_cast<unsigned>(mu.hold * 99.0f + 0.5f), 2);
        x.text(b.x + 10.0f * u, ry, kSlotHud, 1.0f, l.str());
        Line r;
        r.t.append("BRIGHT ");
        r.t.append_uint(static_cast<unsigned>(unit(ft.centroid) * 99.0f + 0.5f), 2);
        x.text(b.right() - 10.0f * u, ry, kSlotHudDim, 1.0f, r.str(), kAlignRight);
    }

    // ---- archetype corners on the window edge
    const float cs = 18.0f * u;
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, b, cn, cs);
    dl.set_glow(0.0f);
}

}  // namespace

const Scene kSceneTelemetry = {"S-01", "TELEMETRY", "BENCH", &reset, &build};

}  // namespace grwave
