// S-12 LISSAJOUS: the stereo phase figure (X/Y of left against right) across the whole stage window.
// Adapted from the author's prior MIT project (see README Provenance): the dial layout's centre X/Y
// (x = (L - R) * 0.92, y = (L + R) * 0.72, a 45 degree rotated figure, mono = a vertical line) with the
// auto gain that opens quiet stereo and the ghost of the previous trace. Upgraded for GRʷAVE: the figure
// owns the window, four ageing traces are stamped on the beat grid (one bar of history once the tempo
// is locked), a bar cursor walks the graticule ring, and the archetype styles the trace.
//
// Feature -> visual:
//   scope L / R        the figure; mono = a line on the vertical axis, wide = an open figure, anti-phase = horizontal
//   xy_gain            figure scale (120 ms up / 1.6 s down), printed as GAIN
//   corr, width        correlation bar (-1..+1) and WIDTH percentage; the figure itself is the honest picture
//   beat grid          locked: one ageing trace stamped per beat (four traces = the last bar), the bar cursor
//                      rides the ring one turn per bar; unlocked: traces stamped on an elastic clock
//   low_hit            graticule ring thickens, the centre brackets close in
//   playing            traces and cursor freeze on pause; a seek clears the traces
// States: DORMANT flat lab scope in data slots; AWAKE accent tint on the newest trace; MANIFEST the archetype
// trace style (scope form: EMF spikes, petal dots, brush weight, wisp afterglow) and corner glyphs;
// POSSESSED the emblem matrix watermark behind the figure and glow on the newest trace.
#include <cmath>
#include <cstring>

#include "dynamics/clock.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kAged = 4;        // ageing traces kept
constexpr int kN = kScopePoints;
constexpr float kAx = 0.92f, kAy = 0.72f;   // prior rotation weights

struct Mem {
    float live[2][kN];          // newest trace, copied only while playing
    int has_live;
    float aged[kAged][2][kN];   // [0] = most recently stamped
    int aged_n;
    ElasticClock stamp;         // unlocked stamping clock (stamps per second)
    int stamp_last;
    int prev_beat;
    float kick;
    float cursor;               // 0..1 around the ring (bar phase), frozen on pause
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "LISSAJOUS state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
}

void stamp(Mem& m) {
    if (!m.has_live) return;
    std::memmove(m.aged[1], m.aged[0], sizeof(m.aged[0]) * (kAged - 1));
    std::memcpy(m.aged[0], m.live, sizeof(m.live));
    if (m.aged_n < kAged) ++m.aged_n;
}

struct Fig {
    float cx, cy, s;
    Rect P;
    float rmax;   // full-scale ring: points beyond it are pulled back onto it (prior circular clip)
    void map(const float* L, const float* R, float* xy) const {
        for (int i = 0; i < kN; ++i) {
            float dx = (L[i] - R[i]) * kAx * s, dy = -(L[i] + R[i]) * kAy * s;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > rmax) dx *= rmax / d, dy *= rmax / d;
            xy[2 * i] = clampf(cx + dx, P.x, P.right());
            xy[2 * i + 1] = clampf(cy + dy, P.y, P.bottom());
        }
    }
};

// One trace in the archetype's scope form. age 0 = live. form only applies from MANIFEST.
void draw_trace(DrawList& dl, const forms::Look& k, const Fig& g, const float* L, const float* R, int age, float hair,
                float u) {
    float xy[2 * kN];
    g.map(L, R, xy);
    const float fade = age == 0 ? 0.95f : 0.55f / static_cast<float>(age);
    const bool styled = k.r2 > 0.01f;
    const int form = styled ? k.a->scope : kScopeLine;
    const float lw0 = age == 0 ? maxf(hair, kit::snap(1.0f * u, hair)) : hair;
    int slot = kSlotPrimary;
    if (age == 0 && k.r1 > 0.01f) slot = k.acc(kAccent);
    if (age > 0 && k.r1 > 0.01f) slot = k.acc(kAccentGlow);
    switch (form) {
        case kScopeDotted: {   // petal dots: alternating marigold / magenta petals along the figure
            float a[kN], b[kN];
            int na = 0, nb = 0;
            const int step = age == 0 ? 3 : 6;
            for (int i = 0, j = 0; i < kN; i += step, ++j) {
                float* dst = (j & 1) ? b : a;
                int& n = (j & 1) ? nb : na;
                dst[n++] = xy[2 * i];
                dst[n++] = xy[2 * i + 1];
            }
            const float sz = maxf(hair, kit::snap((age == 0 ? 2.4f : 1.4f) * u, hair));
            k.color(dl, k.acc(kAccent), fade);
            if (na >= 2) dl.dots(sz, na / 2, a);
            k.color(dl, k.acc(kAccent2), fade);
            if (nb >= 2) dl.dots(sz, nb / 2, b);
            if (age == 0) {   // a faint stem keeps the figure continuous
                k.color(dl, k.acc(kAccent3), 0.30f);
                dl.polyline(hair, kN, xy);
            }
            return;
        }
        case kScopeBrush: {    // brush weight: slow strokes heavy, fast strokes thin (cinnabar ink)
            if (age > 0) break;
            constexpr int kChunk = 16;
            k.color(dl, k.acc(kAccent), fade);
            for (int c0 = 0; c0 < kN - 1; c0 += kChunk) {
                const int n = (c0 + kChunk + 1 <= kN) ? kChunk + 1 : kN - c0;
                float len = 0.0f;
                for (int i = c0 + 1; i < c0 + n; ++i)
                    len += std::fabs(xy[2 * i] - xy[2 * i - 2]) + std::fabs(xy[2 * i + 1] - xy[2 * i - 1]);
                const float speed = len / (static_cast<float>(n) * 14.0f * u);
                const float w = lerpf(3.2f * u, 0.8f * u, clamp01(speed));
                dl.polyline(maxf(hair, w), n, xy + 2 * c0);
            }
            return;
        }
        case kScopeWisp: {     // wisp afterglow: older traces linger in hitodama blue, newest bone white
            if (age > 0) {
                dl.set_glow(0.25f * k.r2 + 0.45f * k.surge);
                k.color(dl, k.acc(kAccent2), 0.45f / std::sqrt(static_cast<float>(age)));
                dl.polyline(maxf(hair, kit::snap(1.0f * u, hair)), kN, xy);
                dl.set_glow(0.0f);
                return;
            }
            k.color(dl, k.acc(kAccent3), fade);
            dl.polyline(lw0, kN, xy);
            // the wisp head: the newest sample with a short tail
            const float hs = kit::snap(3.0f * u, hair);
            k.color(dl, k.acc(kAccent2), 0.9f);
            dl.rect(xy[2 * (kN - 1)] - 0.5f * hs, xy[2 * (kN - 1) + 1] - 0.5f * hs, hs, hs);
            return;
        }
        default: break;
    }
    k.color(dl, slot, fade);
    dl.polyline(lw0, kN, xy);
    if (form == kScopeSpikes && age == 0) {   // EMF anomaly spikes where the figure jumps (transients)
        k.color(dl, k.acc(kAccentHot), 0.9f);
        for (int i = 4; i < kN; i += 4) {
            const float d = std::fabs(L[i] - L[i - 4]) + std::fabs(R[i] - R[i - 4]);
            if (d < 0.35f) continue;
            const float x = xy[2 * i], y = xy[2 * i + 1];
            float dx = x - g.cx, dy = y - g.cy;
            const float r = std::sqrt(dx * dx + dy * dy);
            if (r < 1.0f) dx = 0.0f, dy = -1.0f;
            else dx /= r, dy /= r;
            const float len = minf(14.0f * u, d * 22.0f * u);
            dl.line(x, y, clampf(x + dx * len, g.P.x, g.P.right()), clampf(y + dy * len, g.P.y, g.P.bottom()), hair);
        }
    }
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    forms::Look k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float lab = 7.0f * px;

    // ---- state: copy the live trace while playing, stamp ageing traces on the beat / elastic clock
    if (mu.jumped) {
        m.has_live = 0;
        m.aged_n = 0;
        m.kick = 0.0f;
        std::memset(m.live, 0, sizeof(m.live));
        std::memset(m.aged, 0, sizeof(m.aged));
    } else if (mu.playing) {
        if (f.scope && f.scope->valid > 0) {
            std::memcpy(m.live[0], f.scope->points[0][0], sizeof(m.live[0]));
            std::memcpy(m.live[1], f.scope->points[0][1], sizeof(m.live[1]));
            m.has_live = 1;
        }
        if (mu.locked) {
            if (mu.beat) stamp(m);
            m.cursor = mu.bar_phase;
        } else {
            m.stamp.step(mu.dt, true, 3.0f, 1.5f, mu.hold, 3.0f, mu.hit);
            const int n = static_cast<int>(m.stamp.t);
            if (n != m.stamp_last) stamp(m);
            m.stamp_last = n;
            m.cursor = m.stamp.t * 0.25f - std::floor(m.stamp.t * 0.25f);
        }
    }
    if (mu.dt > 0.0f) m.kick = maxf(mu.hit, m.kick * std::exp(-mu.dt / 0.10f));
    k.time = m.stamp.t;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    // ---- geometry: the plot is the whole window minus a readout row
    const float pad = 8.0f * u;
    const Rect P{B.x + pad, B.y + pad, B.w - 2.0f * pad, B.h - 2.0f * pad - lab - 6.0f * u};
    const float gain = ft.xy_gain > 0.05f ? ft.xy_gain : 1.0f;
    const float R = 0.5f * P.h * 0.94f;
    Fig g{kit::snap(P.cx(), hair), kit::snap(P.cy(), hair), R / 1.25f * gain, P, R};

    // graticule across the full window
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(P.x, P.y, P.w, P.h);
    k.color(dl, kSlotGrid, 1.0f);
    const float step = R / 4.0f;
    for (float x = g.cx + step; x < P.right(); x += step) dl.line(kit::snap(x, hair), P.y, kit::snap(x, hair), P.bottom(), hair);
    for (float x = g.cx - step; x > P.x; x -= step) dl.line(kit::snap(x, hair), P.y, kit::snap(x, hair), P.bottom(), hair);
    for (float y = g.cy + step; y < P.bottom(); y += step) dl.line(P.x, kit::snap(y, hair), P.right(), kit::snap(y, hair), hair);
    for (float y = g.cy - step; y > P.y; y -= step) dl.line(P.x, kit::snap(y, hair), P.right(), kit::snap(y, hair), hair);
    k.color(dl, kSlotInkDim, 0.6f);
    dl.line(g.cx, P.y, g.cx, P.bottom(), hair);
    dl.line(P.x, g.cy, P.right(), g.cy, hair);
    // the L and R axes of the rotated figure, labelled: L-only lands top right, R-only top left
    {
        const float an = 1.0f / std::sqrt(kAx * kAx + kAy * kAy);
        k.color(dl, kSlotInkDim, 0.35f);
        dl.line(g.cx, g.cy, g.cx + kAx * an * R, g.cy - kAy * an * R, hair);
        dl.line(g.cx, g.cy, g.cx - kAx * an * R, g.cy - kAy * an * R, hair);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, g.cx + kAx * an * R + 3.0f * u, g.cy - kAy * an * R - lab, px, "L", kAlignLeft, 1.0f, f.text_sink);
        pixel_font::draw(dl, g.cx - kAx * an * R - 3.0f * u, g.cy - kAy * an * R - lab, px, "R", kAlignRight, 1.0f, f.text_sink);
        pixel_font::draw(dl, g.cx + 4.0f * u, g.cy - 0.80f * R, px, "MONO", kAlignLeft, 1.0f, f.text_sink);
        pixel_font::draw(dl, P.right() - 4.0f * u, g.cy + 3.0f * u, px, "ANTI", kAlignRight, 1.0f, f.text_sink);
    }
    // ring at full scale: thickens on the low hit; 16 ticks, the 4 beat ticks longer
    {
        const float lw = kit::kick_width(m.kick, hair, u);
        k.color(dl, m.kick > kit::kHitOn && k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.8f * enter);
        dl.arc(g.cx, g.cy, R, 0.0f, kTau, lw);
        k.color(dl, kSlotInkDim, 0.7f);
        for (int i = 0; i < 16; ++i) {
            const float a = -0.5f * kPi + static_cast<float>(i) * kTau / 16.0f;
            const float t = (i % 4 == 0) ? 7.0f * u : 3.0f * u;
            dl.line(g.cx + std::cos(a) * R, g.cy + std::sin(a) * R, g.cx + std::cos(a) * (R + t),
                    g.cy + std::sin(a) * (R + t), hair);
        }
        // bar cursor: one turn per bar (locked); a slow elastic walk otherwise
        const float a = -0.5f * kPi + m.cursor * kTau;
        const float cs = kit::snap(4.0f * u, hair);
        k.color(dl, mu.locked ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary) : kSlotInkDim, mu.locked ? 1.0f : 0.6f);
        dl.rect(g.cx + std::cos(a) * R - 0.5f * cs, g.cy + std::sin(a) * R - 0.5f * cs, cs, cs);
        // centre brackets close in on the hit
        const float br = (10.0f - 4.0f * minf(1.0f, m.kick)) * u;
        k.color(dl, kSlotInkDim, 0.9f);
        const Rect cb{g.cx - br, g.cy - br, 2.0f * br, 2.0f * br};
        for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, cb, cn, 3.0f * u, hair);
    }
    // POSSESSED: emblem watermark behind the figure
    if (k.surge > 0.02f && k.a->emblem.matrix) {
        const float gs = 1.6f * R;
        const float wa = minf(0.22f, 0.10f * k.r2 + 0.12f * k.surge) * k.alpha;
        glyph::matrix(dl, k.a->emblem, Rect{g.cx - 0.5f * gs, g.cy - 0.5f * gs, gs, gs}, f.bands, kBandCount, k.surge,
                      0.7f, k.acc(kAccentField), wa, k.acc(kAccentField), 0.4f * wa);
    }
    // traces: oldest first, live last
    for (int a = m.aged_n; a >= 1; --a) draw_trace(dl, k, g, m.aged[a - 1][0], m.aged[a - 1][1], a, hair, u);
    if (m.has_live) {
        dl.set_glow(0.15f * k.r2 + 0.6f * k.surge);
        draw_trace(dl, k, g, m.live[0], m.live[1], 0, hair, u);
        dl.set_glow(0.0f);
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, P, cn, 16.0f * u);

    // ---- readout row: correlation bar + numbers (no title, no time: the face owns those)
    {
        const float ry = B.bottom() - pad - lab;
        k.color(dl, kSlotHudDim, 1.0f);
        float x = B.x + pad;
        x += pixel_font::draw(dl, x, ry, px, "CORR -1", kAlignLeft, 1.0f, f.text_sink) + 4.0f * u;
        const float bw = 90.0f * u, bh = kit::snap(4.0f * u, hair), by = ry + 0.5f * (lab - bh);
        k.color(dl, kSlotGrid, 1.0f);
        dl.rect(x, by, bw, bh);
        const float corr = clampf(ft.corr, -1.0f, 1.0f);
        const float mid = x + 0.5f * bw, cxp = x + 0.5f * bw * (1.0f + corr);
        k.color(dl, corr < 0.0f ? kSlotWarn : (k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary), 1.0f);
        dl.rect(minf(mid, cxp), by, maxf(hair, std::fabs(cxp - mid)), bh);
        k.color(dl, kSlotInk, 1.0f);
        dl.rect(kit::snap(mid, hair), by - 2.0f * hair, hair, bh + 4.0f * hair);
        k.color(dl, kSlotHudDim, 1.0f);
        x += bw + 4.0f * u;
        x += pixel_font::draw(dl, x, ry, px, "+1", kAlignLeft, 1.0f, f.text_sink) + 18.0f * u;
        Line l;
        l.t.append("CORR ");
        l.t.append(corr < 0.0f ? "-" : "+");
        l.t.append_fixed2(std::fabs(corr));
        l.t.append("  WIDTH ");
        l.t.append_uint(static_cast<unsigned>(unit(ft.width) * 100.0f + 0.5f), 2);
        l.t.append("%  GAIN ");
        l.t.append_fixed1(gain);
        l.t.append("X");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append_uint(static_cast<unsigned>(m.aged_n), 1);
        r.t.append(" TRACES ");
        if (mu.locked) {
            r.t.append("/ BAR ");
            r.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
            r.t.append(" BPM");
        } else {
            r.t.append("FREE");
        }
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - pad, ry, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneLissajous = {"S-12", "LISSAJOUS", "PHASE", &reset, &build};

}  // namespace grwave
