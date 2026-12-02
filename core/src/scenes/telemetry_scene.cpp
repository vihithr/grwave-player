// S-01 TELEMETRY: the instrument bench inside the stage window (Phase 2c). The face already carries the
// spectrum strip, the L/R wings, the title and the play time, so the bench keeps only the instruments the
// face does not have: an X/Y phase square, the two-channel scope and the L/R dials.
// The X/Y square is absorbed from the author's prior CROSS layout (45-degree Lissajous: mono = a vertical
// line, wide stereo = an open figure, auto gain xy_gain 120 ms up / 1.6 s down); here it wears the
// archetype emblem as a watermark and its corner brackets kick outward on the low hit.
// Feature -> visual: scope -> traces (amplitude = sample); L/R scope samples -> X/Y figure (x = (L-R) *
// 0.92, y = (L+R) * 0.72, times xy_gain, labelled); rms / peak -> dial angle; low_hit -> X/Y brackets
// jump out and the scope zero line steps 1 -> 3 px; low_hold -> the scope division ruler grows (held
// tension); clip_l / clip_r -> clip lamps by the dials; corr -> CORR readout.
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

struct Mem {
    ElasticClock clock;   // motion clock (lamp breath, form sway): frozen while not playing
    int prev_beat;
    float kick;           // kick pulse this frame (kit::Kick value): brackets, figure, zero lines, dials
    kit::Kick kk;         // discrete kick event from low_hit
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "telemetry state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    *m = Mem{};
    m->prev_beat = -1;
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
    Rect xy, scope, dial[2];
    bool dials;
};

Layout layout(const Rect b, float u, float px) {
    Layout L{};
    const float pad = 10.0f * u;
    const float lab = 7.0f * px + 5.0f * u;
    const float gap = 14.0f * u;
    const Rect in{b.x + pad, b.y + pad + lab, b.w - 2.0f * pad, b.h - 2.0f * pad - lab - 7.0f * px - 6.0f * u};
    const float side = minf(in.h, in.w * 0.36f);
    L.xy = Rect{in.x, in.y + 0.5f * (in.h - side), side, side};
    const float dside = minf((in.h - gap) * 0.5f, in.w * 0.17f);
    L.dials = dside > 40.0f * u;
    float right = in.right();
    if (L.dials) {
        const float dx = in.right() - dside;
        const float dy = in.y + 0.5f * (in.h - 2.0f * dside - gap);
        L.dial[0] = Rect{dx, dy, dside, dside};
        L.dial[1] = Rect{dx, dy + dside + gap, dside, dside};
        right = dx - gap;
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
    // screen + graticule (19-unit grid of the prior square, scaled to the square)
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(sq.x, sq.y, sq.w, sq.h);
    k.color(dl, kSlotGrid, 1.0f);
    for (int i = 1; i < 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        dl.line(x.snap(sq.x + sq.w * t), sq.y, x.snap(sq.x + sq.w * t), sq.bottom(), hair);
        dl.line(sq.x, x.snap(sq.y + sq.h * t), sq.right(), x.snap(sq.y + sq.h * t), hair);
    }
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

    // MANIFEST: the archetype emblem as a faint watermark behind the figure (field layer)
    if (k.r2 > 0.01f && k.a->emblem.matrix) {
        const float gs = sq.w * 0.72f;
        const float wa = minf(0.22f, 0.10f * k.r2 + 0.12f * k.surge) * k.alpha;
        glyph::matrix(dl, k.a->emblem, Rect{cx - 0.5f * gs, cy - 0.5f * gs, gs, gs}, x.f.bands, kBandCount,
                      k.surge, 0.7f, k.acc(kAccentField), wa, k.acc(kAccentField), 0.4f * wa);
    }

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
    k.color(dl, kSlotInkDim, 0.7f);
    dl.rect_stroke(sq.x, sq.y, sq.w, sq.h, hair);
    // the brackets jump out on a kick, at most 9 units: the square sits 10 units inside the window
    const float off = x.snap((2.0f + 7.0f * minf(1.0f, kick)) * u);
    const Rect br{sq.x - off, sq.y - off, sq.w + 2.0f * off, sq.h + 2.0f * off};
    const int bslot = k.r1 > 0.01f ? k.acc(kick > kit::kHitOn ? kAccentHot : kAccent) : kSlotInk;
    k.color(dl, bslot, 0.6f + 0.4f * minf(1.0f, kick * 3.0f));
    const float bw = kick > 0.15f ? maxf(hair * 2.0f, x.snap(3.0f * u * minf(1.0f, kick + 0.3f))) : hair;
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, br, cn, 10.0f * u, bw);
}

void clip_lamp(const Ctx& x, const forms::Look& k, float lx, float ly, bool on) {
    const float s = x.snap(4.0f * x.u);
    k.color(x.dl, kSlotInkDim, 0.8f);
    x.dl.rect_stroke(lx, ly, s, s, x.hair);
    if (on) {
        k.color(x.dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
        x.dl.rect(lx + x.hair, ly + x.hair, s - 2.0f * x.hair, s - 2.0f * x.hair);
    }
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
        k.color(dl, kSlotInkDim, 0.5f * enter);
        dl.rect_stroke(x.snap(fr.x), x.snap(fr.y), x.snap(fr.w), x.snap(fr.h), hair);
        if (k.r1 > 0.01f) {
            x.clip(pl);
            forms::field(dl, k, pl, f.energy);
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

    // ---- L/R dials with clip latches
    if (L.dials) {
        for (int ch = 0; ch < 2; ++ch) {
            // the dials flinch on a kick: they shrink 6 units into their cell and spring back to rest
            const float in = 6.0f * u * minf(1.0f, m.kick);
            const Rect d{L.dial[ch].x + in, L.dial[ch].y + in, L.dial[ch].w - 2.0f * in, L.dial[ch].h - 2.0f * in};
            forms::dial(dl, k, d, f.levels[ch], f.levels[2 + ch], ch, f.level_db_floor);
            clip_lamp(x, k, d.right() - 4.0f * u, d.y, ch == 0 ? ft.clip_l : ft.clip_r);
        }
        x.text(L.dial[0].right(), L.dial[0].y - lab, kSlotHudDim, 1.0f, "LEVEL", kAlignRight);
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
        r.t.append("  PUNCH ");
        r.t.append_uint(static_cast<unsigned>(unit(ft.crest) * 99.0f + 0.5f), 2);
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
