// S-14 WEAVE: stereo woven on a diagonal. The L and R waveforms are the two edges of a cloth and each weft
// thread joins L and R at the same sample, so identical channels collapse the cloth to one edge and stereo
// differences open it.
// Adapted from the author's prior MIT project (see README Provenance): the LOOM layout (traces on a tilted
// axis, threads joining the same sample, cloth tint by the sign of L - R, thread ink by |L - R|, rails with
// ticks, zero line, SIDE / GAIN readout and the correlation bar, gain clamped 1..2). Upgraded for GRʷAVE:
// a shuttle crosses the cloth on the beat grid, the weft is slack when the low end is thin and pulls taut
// on low_hold, a low hit pulls the thread under the shuttle, and the weft wears the archetype palette.
//
// Feature -> visual:
//   scope L / R        the two cloth edges (L primary, R secondary); thread i joins L[i] and R[i]
//   L - R              cloth tint by sign (which channel is above), thread ink by |L - R|, SIDE percentage
//   xy_gain            trace scale, clamped 1..2 (prior), printed as GAIN
//   corr               correlation bar -1..+1
//   low_hold           weft tension: threads sag when slack and pull straight as the low end holds
//   low_hit (rising)   the thread under the shuttle is pulled toward it and drawn hot, then relaxes
//   beat grid          locked: the shuttle crosses the cloth once per beat (back and forth); unlocked: an
//                      elastic clock drives it; the threads it just passed are lit
//   playing            cloth, shuttle and pulls freeze on pause; a seek clears the cloth
// States: DORMANT flat lab cloth in data slots; AWAKE accent on the shuttle; MANIFEST the weft in the archetype
// palette with the cap glyph tied on every 32nd thread and corner glyphs; POSSESSED glow on the edges.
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

constexpr int kN = kScopePoints;
constexpr int kStep = 2;
constexpr int kT = kN / kStep;   // weft threads

struct Mem {
    float live[2][kN];
    int has_live;
    int prev_beat;
    float shuttle;      // 0..1 along the cloth, frozen on pause
    ElasticClock walk;
    float pull;         // pulled-thread envelope
    int pull_idx;
    int hit_on;
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "WEAVE state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
}

struct Axis {
    float cx, cy, ca, sa;
    void at(float uu, float v, float* x, float* y) const {
        *x = cx + uu * ca - v * sa;
        *y = cy + uu * sa + v * ca;
    }
};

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

    // ---- state
    if (mu.jumped) {
        m.has_live = 0;
        m.pull = 0.0f;
        m.hit_on = 0;
        std::memset(m.live, 0, sizeof(m.live));
    } else if (mu.playing) {
        if (f.scope && f.scope->valid > 0) {
            std::memcpy(m.live[0], f.scope->points[0][0], sizeof(m.live[0]));
            std::memcpy(m.live[1], f.scope->points[0][1], sizeof(m.live[1]));
            m.has_live = 1;
        }
        if (mu.locked) {   // one crossing per beat, alternating direction
            m.shuttle = (mu.beat_in_bar & 1) ? 1.0f - mu.beat_phase : mu.beat_phase;
        } else {
            m.walk.step(mu.dt, true, 0.6f, 0.6f, mu.hold, 1.2f, mu.hit);
            const float t = m.walk.t - 2.0f * std::floor(0.5f * m.walk.t);   // 0..2 ping-pong
            m.shuttle = t < 1.0f ? t : 2.0f - t;
        }
        const int on = mu.hit > kit::kHitOn ? 1 : 0;
        if (on && !m.hit_on) {
            m.pull = 1.0f;
            m.pull_idx = static_cast<int>(minf(kT - 1.0f, m.shuttle * kT));
        }
        m.hit_on = on;
        m.pull *= std::exp(-mu.dt / 0.35f);
    }
    k.time = m.walk.t;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    // ---- geometry: the cloth on a 6 degree rising axis, fitted to the window
    const float pad = 10.0f * u;
    const Rect P{B.x + pad, B.y + pad + lab + 6.0f * u, B.w - 2.0f * pad, B.h - 2.0f * pad - 2.0f * lab - 14.0f * u};
    const float ang = 6.0f * kPi / 180.0f;
    const Axis ax{P.cx(), P.cy(), std::cos(ang), -std::sin(ang)};
    const float Lh = 0.45f * P.w;
    const float R = maxf(20.0f * u, (0.5f * P.h - Lh * std::sin(ang)) / std::cos(ang) - 3.0f * u);
    const float gain = clampf(ft.xy_gain > 0.05f ? ft.xy_gain : 1.0f, 1.0f, 2.0f);
    const float amp = 0.91f * R;   // prior 1.65 * 64 of a 116 rail

    // rails with ticks, zero line
    k.color(dl, kSlotInkDim, 0.45f * enter);
    for (float side : {-1.0f, 1.0f}) {
        float x0, y0, x1, y1;
        ax.at(-Lh, side * R, &x0, &y0);
        ax.at(Lh, side * R, &x1, &y1);
        dl.line(x0, y0, x1, y1, hair);
        for (int i = 0; i <= 6; ++i) {
            const float uu = -Lh + static_cast<float>(i) * (2.0f * Lh / 6.0f);
            ax.at(uu, side * R, &x0, &y0);
            ax.at(uu, side * (R - 6.0f * u), &x1, &y1);
            dl.line(x0, y0, x1, y1, hair);
        }
    }
    {
        float x0, y0, x1, y1;
        ax.at(-Lh - 8.0f * u, 0.0f, &x0, &y0);
        ax.at(Lh + 8.0f * u, 0.0f, &x1, &y1);
        k.color(dl, kSlotGrid, 1.0f);
        dl.line(x0, y0, x1, y1, hair);
    }

    // ---- cloth
    float side_sum = 0.0f;
    if (m.has_live) {
        float lp[2 * kT], rp[2 * kT], d[kT];
        for (int t = 0; t < kT; ++t) {
            const int i = t * kStep;
            const float l = m.live[0][i], r = m.live[1][i];
            const float uu = -Lh + static_cast<float>(t) * (2.0f * Lh / (kT - 1));
            ax.at(uu, -clampf(l * gain, -1.0f, 1.0f) * amp, &lp[2 * t], &lp[2 * t + 1]);
            ax.at(uu, -clampf(r * gain, -1.0f, 1.0f) * amp, &rp[2 * t], &rp[2 * t + 1]);
            d[t] = l - r;
        }
        for (int i = 0; i < kN; ++i) {
            const float dd = m.live[0][i] - m.live[1][i];
            side_sum += dd * dd;
        }
        const bool palette = k.r2 > 0.5f;
        const int pos_slot = palette ? k.acc(kAccent) : kSlotPrimary;
        const int neg_slot = palette ? k.acc(kAccent2) : kSlotSecondary;
        // muted cloth between the edges: two colour runs (sign of L - R)
        for (int pass = 0; pass < 2; ++pass) {
            k.color(dl, pass ? neg_slot : pos_slot, 0.16f);
            for (int t = 0; t + 1 < kT; ++t) {
                if ((d[t] >= 0.0f) == (pass == 1)) continue;
                const float q[8] = {lp[2 * t], lp[2 * t + 1], lp[2 * t + 2], lp[2 * t + 3],
                                    rp[2 * t + 2], rp[2 * t + 3], rp[2 * t], rp[2 * t + 1]};
                dl.polygon(4, q);
            }
        }
        // weft threads: sag when slack (low_hold low), pull taut as it holds; the shuttle's wake is lit
        const float sag = (1.0f - mu.hold) * 5.0f * u;
        const int sh = static_cast<int>(m.shuttle * (kT - 1) + 0.5f);
        for (int t = 0; t < kT; ++t) {
            const float spread = clamp01(std::fabs(d[t]) / 0.75f);
            const bool wake = std::abs(t - sh) <= 2;
            const bool pulled = m.pull > 0.02f && t == m.pull_idx;
            float mx = 0.5f * (lp[2 * t] + rp[2 * t]);
            float my = 0.5f * (lp[2 * t + 1] + rp[2 * t + 1]) + sag * minf(1.0f, spread * 4.0f);
            if (pulled) {   // pulled toward the shuttle along the axis
                const float dir = static_cast<float>(sh - t) >= 0.0f ? 1.0f : -1.0f;
                mx += dir * ax.ca * 14.0f * u * m.pull;
                my += dir * ax.sa * 14.0f * u * m.pull;
            }
            mx = clampf(mx, P.x, P.right());
            my = clampf(my, P.y, P.bottom());
            const float th[6] = {lp[2 * t], lp[2 * t + 1], mx, my, rp[2 * t], rp[2 * t + 1]};
            if (pulled) {
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, m.pull);
                dl.polyline(maxf(hair, kit::snap(2.0f * u, hair)), 3, th);
                continue;
            }
            k.color(dl, wake ? kSlotInk : (d[t] >= 0.0f ? pos_slot : neg_slot),
                    wake ? 0.85f : 0.28f + 0.40f * spread);
            dl.polyline(hair, 3, th);
            if (palette && t % 32 == 16 && spread > 0.15f) {   // a knot tied with the cap glyph
                const float gs = 8.0f * u;
                k.color(dl, k.acc(kAccent3), 0.9f * k.r2);
                glyph::stroke(dl, k.a->cap, glyph::Xform{mx - 0.5f * gs, my - 0.5f * gs, gs, 0}, hair);
            }
        }
        // L / R marks every 16 threads
        const float s = kit::snap(3.0f * u, hair);
        for (int pass = 0; pass < 2; ++pass) {
            k.color(dl, pass ? kSlotSecondary : kSlotPrimary, 1.0f);
            const float* e = pass ? rp : lp;
            for (int t = 0; t < kT; t += 16) dl.rect(e[2 * t] - 0.5f * s, e[2 * t + 1] - 0.5f * s, s, s);
        }
        // the two edges, full resolution
        float xy[2 * kN];
        dl.set_glow(0.15f * k.r2 + 0.55f * k.surge);
        for (int side = 1; side >= 0; --side) {
            for (int i = 0; i < kN; ++i) {
                const float uu = -Lh + static_cast<float>(i) * (2.0f * Lh / (kN - 1));
                ax.at(uu, -clampf(m.live[side][i] * gain, -1.0f, 1.0f) * amp, &xy[2 * i], &xy[2 * i + 1]);
            }
            k.color(dl, side ? kSlotSecondary : kSlotPrimary, 1.0f);
            dl.polyline(maxf(hair, kit::snap(1.0f * u, hair)), kN, xy);
        }
        dl.set_glow(0.0f);
    }
    // the shuttle: a lozenge riding the zero line
    {
        const float uu = -Lh + 2.0f * Lh * m.shuttle;
        float q[8];
        ax.at(uu - 9.0f * u, 0.0f, &q[0], &q[1]);
        ax.at(uu, -3.0f * u, &q[2], &q[3]);
        ax.at(uu + 9.0f * u, 0.0f, &q[4], &q[5]);
        ax.at(uu, 3.0f * u, &q[6], &q[7]);
        k.color(dl, mu.locked ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : kSlotInkDim, 1.0f);
        dl.polygon(4, q);
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, P, cn, 16.0f * u);

    // ---- header and readout rows (no title / time: the face owns them)
    {
        const float ty = B.y + pad;
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.x + pad, ty, px, "STEREO WEAVE", kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append("128 THREADS  TENSION ");
        r.t.append_uint(static_cast<unsigned>(mu.hold * 100.0f + 0.5f), 2);
        r.t.append("%");
        if (mu.locked) {
            r.t.append("  1 PASS/BEAT ");
            r.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
            r.t.append(" BPM");
        }
        pixel_font::draw(dl, B.right() - pad, ty, px, r.str(), kAlignRight, 1.0f, f.text_sink);

        const float ry = B.bottom() - pad - lab;
        float x = B.x + pad;
        const float sw = 14.0f * u, sh = maxf(hair, kit::snap(1.0f * u, hair)), sy = ry + 0.5f * lab;
        for (int ch = 0; ch < 2; ++ch) {
            k.color(dl, kSlotHudDim, 1.0f);
            x += pixel_font::draw(dl, x, ry, px, ch ? "R" : "L", kAlignLeft, 1.0f, f.text_sink) + 3.0f * u;
            k.color(dl, ch ? kSlotSecondary : kSlotPrimary, 1.0f);
            dl.rect(x, sy, sw, sh);
            x += sw + 10.0f * u;
        }
        Line l;
        l.t.append("SIDE ");
        const float side = m.has_live ? minf(1.0f, 0.5f * std::sqrt(side_sum / kN)) : 0.0f;
        l.t.append_uint(static_cast<unsigned>(side * 100.0f + 0.5f), 2);
        l.t.append("%  GAIN ");
        l.t.append_fixed1(gain);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x + 6.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        // correlation bar on the right
        const float corr = clampf(ft.corr, -1.0f, 1.0f);
        Line cl;
        cl.t.append("CORR ");
        cl.t.append(corr < 0.0f ? "-" : "+");
        cl.t.append_fixed2(std::fabs(corr));
        k.color(dl, kSlotHud, 1.0f);
        float rx = B.right() - pad;
        rx -= pixel_font::draw(dl, rx, ry, px, cl.str(), kAlignRight, 1.0f, f.text_sink) + 8.0f * u;
        k.color(dl, kSlotHudDim, 1.0f);
        rx -= pixel_font::draw(dl, rx, ry, px, "+1", kAlignRight, 1.0f, f.text_sink) + 4.0f * u;
        const float bw = 120.0f * u, bh = kit::snap(4.0f * u, hair), by = ry + 0.5f * (lab - bh);
        const float bx = rx - bw;
        k.color(dl, kSlotGrid, 1.0f);
        dl.rect(bx, by, bw, bh);
        const float mid = bx + 0.5f * bw, cp = bx + 0.5f * bw * (1.0f + corr);
        k.color(dl, corr < 0.0f ? kSlotWarn : (k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary), 1.0f);
        dl.rect(minf(mid, cp), by, maxf(hair, std::fabs(cp - mid)), bh);
        k.color(dl, kSlotInk, 1.0f);
        dl.rect(kit::snap(mid, hair), by - 2.0f * hair, hair, bh + 4.0f * hair);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, bx - 4.0f * u, ry, px, "-1", kAlignRight, 1.0f, f.text_sink);
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneWeave = {"S-14", "WEAVE", "WIDTH", &reset, &build};

}  // namespace grwave
