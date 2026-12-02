// S-13 SHUTTER: a 43-band aperture. Each band is a pair of jaws that close in from the top and bottom
// housing by the band value; the L and R waveforms are seen through the gap.
// Adapted from the author's prior MIT project (see README Provenance): the SHUTTER layout's jaw pairs
// (reach = base + k * band, bevelled tips, one travel guide per jaw, tip marks above 0.72), the zero line,
// band indices every 7 and the MEAN / PEAK band readout. Upgraded for GRʷAVE: the housing snaps in on
// the low hit (the jaws ride the housing, so jaw length stays the band value), L / R trace colours,
// a bar cursor and beat lamps on the tempo grid, and the archetype re-costumes the jaws.
//
// Feature -> visual:
//   bands[b]           jaw length from its housing (both jaws), tip mark above 0.72
//   scope L / R        the two waveforms behind the jaws (L primary, R secondary), frozen on pause
//   low_hit            housing knocks inward (4 units at hit 1), jaw edges thicken
//   beat grid          locked: a cursor crosses the 43 bands once per bar and lights that jaw's guide,
//                      four beat lamps; unlocked: the cursor walks on an elastic clock
//   playing            traces and cursor freeze on pause; a seek clears the traces
// Costume (MANIFEST, chosen by the archetype's rail form, the jaw outline morphs with the reveal):
//   bones -> coffin-lid slats, papel picado -> cut paper flags, trigrams -> paper talisman doors with an
//   invented brush stroke and a seal, shide -> paper sliding doors with a lattice and a shide zigzag.
#include <cmath>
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

constexpr int kN = kScopePoints;

struct Mem {
    float live[2][kN];
    int has_live;
    int prev_beat;
    float kick;
    float cursor;          // 0..1 across the bands, frozen on pause
    ElasticClock walk;
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "SHUTTER state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
}

struct Jaw {
    float x0, w;    // column
    float root;     // housing edge
    float end;      // tip (root + dir * reach)
    float dir;      // +1 grows down (top jaw), -1 grows up (bottom jaw)
};

// The jaw outline as 6 points (root-left, root-right, shoulder-right, end-right, end-left, shoulder-left).
// form = -1: the plain bevelled jaw. Every form reaches exactly to j.end (data never lies).
void outline(const Jaw& j, int form, float* p) {
    const float x0 = j.x0, x1 = j.x0 + j.w, xm = j.x0 + 0.5f * j.w, L = std::fabs(j.end - j.root);
    const float bev = minf(0.32f * j.w, 0.5f * L);
    switch (form) {
        case kRailBones: {   // coffin lid: narrow head at the housing, wide shoulder, tapered foot
            const float sh = j.root + j.dir * minf(0.3f * L, L - bev);
            const float p0[12] = {x0 + 0.18f * j.w, j.root, x1 - 0.18f * j.w, j.root, x1, sh,
                                  x1 - 0.22f * j.w, j.end, x0 + 0.22f * j.w, j.end, x0, sh};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
        case kRailPapelPicado: {   // paper flag with a notched (swallow-tail) end
            const float p0[12] = {x0, j.root, x1, j.root, x1, j.end, xm + 0.08f * j.w, j.end - j.dir * bev,
                                  xm - 0.08f * j.w, j.end - j.dir * bev, x0, j.end};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
        case kRailTrigrams:
        case kRailShide: {   // a straight paper door
            const float p0[12] = {x0, j.root, x1, j.root, x1, j.end, x1, j.end, x0, j.end, x0, j.end};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
        default: {
            const float p0[12] = {x0, j.root, x1, j.root, x1, j.end - j.dir * bev, xm, j.end, xm, j.end,
                                  x0, j.end - j.dir * bev};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
    }
}

// The costume details on top of a jaw (alpha a = MANIFEST reveal).
void details(DrawList& dl, const forms::Look& k, const Jaw& j, int band, float a, float hair, float u) {
    const float L = std::fabs(j.end - j.root);
    const float xm = j.x0 + 0.5f * j.w;
    const int form = k.a->rail;
    if (form == kRailBones) {   // lid plank seam and two nails at the head
        if (L < 0.6f * j.w) return;
        const float sh = j.root + j.dir * minf(0.3f * L, L - minf(0.32f * j.w, 0.5f * L));
        k.color(dl, k.acc(kAccentInk), 0.45f * a);
        dl.line(j.x0 + 0.2f * j.w, sh, j.x0 + j.w - 0.2f * j.w, sh, hair);
        const float n = kit::snap(1.5f * u, hair);
        const float ny = j.root + j.dir * 3.0f * u;
        dl.rect(j.x0 + 0.3f * j.w - 0.5f * n, ny - 0.5f * n, n, n);
        dl.rect(j.x0 + 0.7f * j.w - 0.5f * n, ny - 0.5f * n, n, n);
    } else if (form == kRailPapelPicado) {   // a cut-out diamond in the paper
        const float s = minf(0.28f * j.w, 0.25f * L);
        if (s < 1.5f * u) return;
        const float cy = j.end - j.dir * (minf(0.32f * j.w, 0.5f * L) + 1.6f * s);
        if ((cy - j.root) * j.dir < s) return;
        const float d[8] = {xm, cy - s, xm + s, cy, xm, cy + s, xm - s, cy};
        k.color(dl, kSlotScreen, a);
        dl.polygon(4, d);
    } else if (form == kRailTrigrams) {   // invented brush stroke down the door and a seal near the tip
        if (L < 2.2f * j.w) return;
        const float y0 = j.root + j.dir * 0.12f * L, y1 = j.end - j.dir * 1.2f * j.w;
        const float s[8] = {xm - 0.15f * j.w, y0, xm + 0.1f * j.w, lerpf(y0, y1, 0.35f), xm - 0.1f * j.w,
                            lerpf(y0, y1, 0.7f), xm + 0.12f * j.w, y1};
        k.color(dl, k.acc(kAccent), 0.85f * a);
        dl.polyline(maxf(hair, kit::snap(1.2f * u, hair)), 4, s);
        const float q = kit::snap(0.5f * j.w, hair);
        const float qy = j.end - j.dir * (0.25f * j.w + q);
        dl.rect_stroke(xm - 0.5f * q, j.dir > 0.0f ? qy : qy - q, q, q, hair);
    } else if (form == kRailShide) {   // lattice crossbars and a shide zigzag hanging inside the tip
        k.color(dl, k.acc(kAccentInk), 0.30f * a);
        dl.line(xm, j.root, xm, j.end, hair);
        for (float t = 1.3f * j.w; t < L - 1.6f * j.w; t += 1.3f * j.w) {
            const float y = kit::snap(j.root + j.dir * t, hair);
            dl.line(j.x0, y, j.x0 + j.w, y, hair);
        }
        if (L > 2.0f * j.w) {
            const float z = 0.32f * j.w;
            const float y0 = j.end - j.dir * 1.5f * j.w;
            const float zz[10] = {xm, y0, xm + z, y0 + j.dir * z, xm - z, y0 + j.dir * 2.0f * z, xm + z,
                                  y0 + j.dir * 3.0f * z, xm, y0 + j.dir * 4.0f * z};
            k.color(dl, k.acc(kAccent3), 0.9f * a);
            dl.polyline(hair, 5, zz);
        }
    }
    (void)band;
}

int body_slot(const forms::Look& k, int band, int side) {
    switch (k.a->rail) {
        case kRailPapelPicado: return k.acc(band % 3 == 0 ? kAccent : (band % 3 == 1 ? kAccent2 : kAccent3));
        case kRailTrigrams: return k.acc(kAccent2);   // talisman paper
        case kRailShide: return k.acc(kAccent3);      // paper
        default: return side ? kSlotSecondary : kSlotPrimary;
    }
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    forms::Look k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float lab = 7.0f * px;

    if (mu.jumped) {
        m.has_live = 0;
        m.kick = 0.0f;
        std::memset(m.live, 0, sizeof(m.live));
    } else if (mu.playing) {
        if (f.scope && f.scope->valid > 0) {
            std::memcpy(m.live[0], f.scope->points[0][0], sizeof(m.live[0]));
            std::memcpy(m.live[1], f.scope->points[0][1], sizeof(m.live[1]));
            m.has_live = 1;
        }
        if (mu.locked) {
            m.cursor = mu.bar_phase;
        } else {
            m.walk.step(mu.dt, true, 0.25f, 0.2f, mu.hold, 0.6f, mu.hit);
            m.cursor = m.walk.t - std::floor(m.walk.t);
        }
    }
    if (mu.dt > 0.0f) m.kick = maxf(mu.hit, m.kick * std::exp(-mu.dt / 0.08f));
    k.time = m.walk.t;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    // ---- geometry
    const float pad = 10.0f * u;
    const float top = B.y + pad + lab + 6.0f * u;
    const float bot = B.bottom() - pad - lab - 9.0f * u;
    const float snap_in = 4.0f * u * minf(1.0f, m.kick);
    const float yT = top + snap_in, yB = bot - snap_in;
    const float H = bot - top;   // reach is scaled to the resting housing: a knock never changes jaw length
    const Rect A{B.x + pad, top, B.w - 2.0f * pad, H};
    const float pitch = A.w / kBandCount;
    const float jw = kit::snap(pitch * 0.80f, hair);
    const float mid = kit::snap(0.5f * (top + bot), hair);

    // screen + zero line
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(A.x, A.y, A.w, A.h);
    k.color(dl, kSlotGrid, 1.0f);
    for (float x = A.x; x < A.right(); x += 8.0f * u) dl.rect(x, mid, 2.0f * u, hair);
    // waveforms seen through the gap: R first, L on top
    if (m.has_live) {
        float xy[2 * kN];
        const float amp = 0.26f * H;
        for (int side = 1; side >= 0; --side) {
            for (int i = 0; i < kN; ++i) {
                xy[2 * i] = A.x + 4.0f * u + (A.w - 8.0f * u) * static_cast<float>(i) / (kN - 1);
                xy[2 * i + 1] = mid - clampf(m.live[side][i], -1.0f, 1.0f) * amp;
            }
            k.color(dl, side ? kSlotSecondary : kSlotPrimary, 0.95f);
            dl.polyline(hair, kN, xy);
        }
    }

    // ---- jaws
    const int cur = static_cast<int>(minf(42.0f, m.cursor * kBandCount));
    const float edge_w = kit::kick_width(m.kick, hair, u);
    const int form = k.r2 > 0.01f ? k.a->rail : -1;
    float total = 0.0f, peak = -1.0f;
    int peak_band = 0;
    for (int b = 0; b < kBandCount; ++b) {
        const float v = unit(f.bands[b]);
        total += v;
        if (v > peak) peak = v, peak_band = b;
        const float reach = H * (0.09f + 0.37f * v);   // prior 30 + 124 * band of a 336 aperture
        const float x0 = kit::snap(A.x + pitch * static_cast<float>(b) + 0.5f * (pitch - jw), hair);
        for (int side = 0; side < 2; ++side) {
            const float root = side ? yB : yT;
            const float dir = side ? -1.0f : 1.0f;
            const Jaw j{x0, jw, root, root + dir * reach, dir};
            float p[12], q[12];
            outline(j, -1, p);
            if (form >= 0) {
                outline(j, form, q);
                for (int i = 0; i < 12; ++i) p[i] = lerpf(p[i], q[i], k.r2);
            }
            const int sig = side ? kSlotSecondary : kSlotPrimary;
            k.color(dl, kSlotScreen, 1.0f);
            dl.polygon(6, p);
            k.color(dl, form >= 0 ? body_slot(k, b, side) : sig, (side ? 0.20f : 0.17f) + (form >= 0 ? 0.12f * k.r2 : 0.0f));
            dl.polygon(6, p);
            // travel guide: lit under the bar cursor
            const bool on_cur = b == cur;
            k.color(dl, on_cur ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : sig, on_cur ? 0.9f : 0.22f);
            const float g1 = j.end + dir * 9.0f * u;
            const float gx = kit::snap(x0 + 0.5f * jw, hair);
            dl.line(gx, root, gx, side ? maxf(g1, mid + 2.0f * u) : minf(g1, mid - 2.0f * u), hair);
            if (form >= 0) details(dl, k, j, b, k.r2, hair, u);
            // the data edge: the tip of the jaw
            const float e[8] = {p[10], p[11], p[8], p[9], p[6], p[7], p[4], p[5]};
            k.color(dl, k.r1 > 0.01f ? k.acc(side ? kAccent2 : kAccent) : sig, 1.0f);
            if (k.surge > 0.02f) dl.set_glow(0.5f * k.surge * v);
            dl.polyline(edge_w, 4, e);
            dl.set_glow(0.0f);
            if (v > 0.72f) {
                const float mh = maxf(hair, kit::snap(2.0f * u, hair));
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
                dl.rect(x0 + 0.25f * jw, j.end - 0.5f * mh, 0.5f * jw, mh);
            }
        }
    }
    // housing rails
    k.color(dl, m.kick > kit::kHitOn && k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.9f * enter);
    dl.line(A.x, yT, A.right(), yT, edge_w);
    dl.line(A.x, yB, A.right(), yB, edge_w);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, A, cn, 16.0f * u);

    // ---- band index row + bar cursor (band numbers: the analyser is not linear in Hz)
    {
        const float iy = bot + 3.0f * u;
        k.color(dl, kSlotInkDim, 0.8f);
        for (int b = 0; b < kBandCount; b += 7) {
            const float x = kit::snap(A.x + pitch * (static_cast<float>(b) + 0.5f), hair);
            dl.line(x, iy, x, iy + 3.0f * u, hair);
        }
        k.color(dl, kSlotHudDim, 1.0f);
        for (int b = 0; b < kBandCount; b += 7) {
            Line l;
            l.t.append_uint(static_cast<unsigned>(b), 2);
            pixel_font::draw(dl, A.x + pitch * (static_cast<float>(b) + 0.5f), iy + 5.0f * u, px, l.str(), kAlignCenter,
                             1.0f, f.text_sink);
        }
        const float cx = A.x + pitch * (static_cast<float>(cur) + 0.5f);
        const float cs = kit::snap(3.0f * u, hair);
        k.color(dl, mu.locked ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary) : kSlotInkDim, 1.0f);
        dl.rect(kit::snap(cx - 0.5f * cs, hair), iy, cs, cs);
    }

    // ---- header line: name left, beat lamps + L/R legend + MEAN / PEAK right (no title / time: face owns them)
    {
        const float ty = B.y + pad;
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.x + pad, ty, px, "43 BAND APERTURE", kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append("MEAN ");
        r.t.append_uint(static_cast<unsigned>(total * 100.0f / kBandCount + 0.5f), 2);
        r.t.append("  PEAK ");
        r.t.append_uint(static_cast<unsigned>(peak_band), 2);
        k.color(dl, kSlotHud, 1.0f);
        float x = B.right() - pad;
        x -= pixel_font::draw(dl, x, ty, px, r.str(), kAlignRight, 1.0f, f.text_sink) + 14.0f * u;
        // L / R legend swatches
        const float sw = 12.0f * u, sh = maxf(hair, kit::snap(1.0f * u, hair)), sy = ty + 0.5f * lab;
        k.color(dl, kSlotSecondary, 1.0f);
        dl.rect(x - sw, sy, sw, sh);
        k.color(dl, kSlotHudDim, 1.0f);
        x -= sw + 3.0f * u;
        x -= pixel_font::draw(dl, x, ty, px, "R", kAlignRight, 1.0f, f.text_sink) + 8.0f * u;
        k.color(dl, kSlotPrimary, 1.0f);
        dl.rect(x - sw, sy, sw, sh);
        k.color(dl, kSlotHudDim, 1.0f);
        x -= sw + 3.0f * u;
        x -= pixel_font::draw(dl, x, ty, px, "L", kAlignRight, 1.0f, f.text_sink) + 14.0f * u;
        // beat lamps (lit beat of the bar once the tempo is locked)
        const float ls = kit::snap(5.0f * u, hair);
        for (int i = 3; i >= 0; --i) {
            const bool on = mu.locked && mu.beat_in_bar == i && (mu.playing || f.state == 2);
            k.color(dl, on ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary) : kSlotGrid, 1.0f);
            x -= ls;
            dl.rect(x, ty + 0.5f * (lab - ls), ls, ls);
            x -= 3.0f * u;
        }
        if (mu.locked) {
            Line t;
            t.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
            t.t.append(" BPM");
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, x - 4.0f * u, ty, px, t.str(), kAlignRight, 1.0f, f.text_sink);
        }
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneShutter = {"S-13", "SHUTTER", "APERTURE", &reset, &build};

}  // namespace grwave
