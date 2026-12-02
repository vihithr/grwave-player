// S-10 SHUTTER: a stereo shutter. Six large jaw pairs per channel: the left bank opens on L, the right bank
// opens on R, the two banks part from the centre as the image gets wider, and each jaw grows teeth where its
// part of the spectrum is changing (a steady tone shows clean, closed blades; a changing passage chatters).
// The L and R waveforms are seen through every opening.
// Adapted from the author's prior MIT project (see README Provenance): the SHUTTER layout's jaw pairs
// (bevelled tips between a top and a bottom housing), the zero line and the waveforms seen through the gap.
// Redesigned for GRʷAVE: the jaws no longer repeat the face's 43-band spectrum.
//
// Feature -> geometry (data never lies; H = resting housing-to-housing height, W = aperture width):
//   env_l, hit_l       LEFT bank opening: the gap between every left top / bottom jaw tip is
//                      H * (0.04 + 0.58 * unit(env_l + 0.5 * hit_l)); the gap is centred on the zero line.
//                      A left onset (hit_l > 0.08) also thickens the left jaw edges.
//   env_r, hit_r       RIGHT bank, the same mapping.
//   width              the centre gap between the two banks: 6u + (0.30 W - 6u) * unit(width); the banks
//                      compress toward the side housings (their jaws narrow), nothing slides out of view.
//                      A bracket under the aperture spans the gap over a 0 / 25 / 50 / 75 / 100 % scale.
//   corr < 0           the centre gap posts turn the warn colour (out of phase).
//   bands -> change    six band groups (bands 0-6, 7-13, 14-21, 22-28, 29-35, 36-42), the lowest at the
//                      outer edge of each bank, the highest beside the centre gap (both banks show the same
//                      groups; the bands are not split by channel). change_g = unit(3 * |mean_g - slow_g|),
//                      slow_g a 90 ms follower of mean_g; held with a 120 ms release. Tooth length past
//                      the jaw tip = 0.09 H * change_g (top jaw: three teeth; bottom jaw: two, interlocked).
//                      The jaw tip itself (the tooth roots) stays the opening.
//   scope L / R        the two waveforms behind the jaws (L primary, R secondary), frozen on pause
//   low_hit            the housings knock inward (4u at hit 1); the jaw tips stay put (the gap is data)
//   beat grid          four beat lamps and the BPM in the header when the tempo is locked
//   playing            pause freezes traces and change; a seek clears traces and change
// Readout: "L <env_l %> R <env_r %> WIDE <width %>".
// Costume (MANIFEST, chosen by the archetype's rail form, the jaw outline morphs with the reveal):
//   bones -> coffin-lid slats with square molars, papel picado -> cut paper flags, trigrams -> paper
//   talisman doors with an invented brush stroke and a seal, shide -> paper sliding doors with a lattice and
//   a shide zigzag. Glow on the teeth and data edges grows with the POSSESSED surge.
#include <cmath>
#include <cstring>

#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kN = kScopePoints;
constexpr int kJ = 6;                                   // jaw pairs per bank
constexpr int kEdge[kJ + 1] = {0, 7, 14, 22, 29, 36, 43};   // band group edges
static_assert(kEdge[kJ] == kBandCount, "SHUTTER groups must cover the bands");
constexpr float kChangeGain = 3.0f;
constexpr float kSlowTau = 0.09f;      // s, "~90 ms ago"
constexpr float kChangeRelease = 0.12f;
constexpr float kGapMin = 0.04f, kGapSpan = 0.58f;   // of H
constexpr float kHitSnap = 0.5f;
constexpr float kToothLen = 0.09f;     // of H at change 1
constexpr float kWideMax = 0.30f;      // centre gap at width 1, of W

struct Mem {
    float live[2][kN];
    int has_live;
    int has_slow;
    int prev_beat;
    float kick;
    float t;               // scene clock, frozen on pause
    float slow[kJ];
    float change[kJ];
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
    const float bev = minf(0.16f * j.w, 0.5f * L);
    switch (form) {
        case kRailBones: {   // coffin lid: narrow head at the housing, wide shoulder, tapered foot
            const float sh = j.root + j.dir * minf(0.3f * L, L - bev);
            const float p0[12] = {x0 + 0.14f * j.w, j.root, x1 - 0.14f * j.w, j.root, x1, sh,
                                  x1 - 0.10f * j.w, j.end, x0 + 0.10f * j.w, j.end, x0, sh};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
        case kRailPapelPicado: {   // paper flag with a notched (swallow-tail) end
            const float p0[12] = {x0, j.root, x1, j.root, x1, j.end, xm + 0.06f * j.w, j.end - j.dir * bev,
                                  xm - 0.06f * j.w, j.end - j.dir * bev, x0, j.end};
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
            const float p0[12] = {x0, j.root, x1, j.root, x1, j.end - j.dir * bev, x1 - bev, j.end,
                                  x0 + bev, j.end, x0, j.end - j.dir * bev};
            std::memcpy(p, p0, sizeof(p0));
            return;
        }
    }
}

// The costume details on top of a jaw (alpha a = MANIFEST reveal).
void details(DrawList& dl, const forms::Look& k, const Jaw& j, int group, float a, float hair, float u) {
    const float L = std::fabs(j.end - j.root);
    const float xm = j.x0 + 0.5f * j.w;
    const int form = k.a->rail;
    if (form == kRailBones) {   // lid plank seams and nails at the head
        if (L < 0.4f * j.w) return;
        const float sh = j.root + j.dir * minf(0.3f * L, L - minf(0.16f * j.w, 0.5f * L));
        k.color(dl, k.acc(kAccentInk), 0.45f * a);
        dl.line(j.x0 + 0.12f * j.w, sh, j.x0 + 0.88f * j.w, sh, hair);
        dl.line(xm, sh, xm, j.end - j.dir * 2.0f * u, hair);
        const float n = kit::snap(1.8f * u, hair);
        const float ny = j.root + j.dir * 4.0f * u;
        for (float fx : {0.28f, 0.5f, 0.72f}) dl.rect(j.x0 + fx * j.w - 0.5f * n, ny - 0.5f * n, n, n);
    } else if (form == kRailPapelPicado) {   // a cut-out flower: four petals around a hole
        const float s = minf(0.16f * j.w, 0.2f * L);
        if (s < 1.5f * u) return;
        const float cy = j.root + j.dir * minf(0.5f * L, 1.6f * s + 0.25f * L);
        k.color(dl, kSlotScreen, a);
        for (int i = 0; i < 4; ++i) {
            const float dx = (i == 0 ? 1.0f : i == 2 ? -1.0f : 0.0f) * 0.9f * s;
            const float dy = (i == 1 ? 1.0f : i == 3 ? -1.0f : 0.0f) * 0.9f * s;
            const float h = 0.42f * s;
            const float d[8] = {xm + dx, cy + dy - h, xm + dx + h, cy + dy, xm + dx, cy + dy + h, xm + dx - h, cy + dy};
            dl.polygon(4, d);
        }
        const float c = kit::snap(0.5f * s, hair);
        dl.rect(xm - 0.5f * c, cy - 0.5f * c, c, c);
    } else if (form == kRailTrigrams) {   // invented brush stroke down the door and a seal near the tip
        if (L < 0.55f * j.w) return;
        const float y0 = j.root + j.dir * 0.12f * L, y1 = j.end - j.dir * 0.42f * j.w;
        const float s[8] = {xm - 0.10f * j.w, y0, xm + 0.08f * j.w, lerpf(y0, y1, 0.35f), xm - 0.07f * j.w,
                            lerpf(y0, y1, 0.7f), xm + 0.09f * j.w, y1};
        k.color(dl, k.acc(kAccent), 0.85f * a);
        dl.polyline(maxf(hair, kit::snap(1.6f * u, hair)), 4, s);
        const float q = kit::snap(0.26f * j.w, hair);
        const float qy = j.end - j.dir * (0.12f * j.w + q);
        dl.rect_stroke(xm - 0.5f * q, j.dir > 0.0f ? qy : qy - q, q, q, hair);
    } else if (form == kRailShide) {   // lattice crossbars and a shide zigzag hanging inside the tip
        k.color(dl, k.acc(kAccentInk), 0.30f * a);
        for (float fx : {0.33f, 0.67f}) {
            const float x = kit::snap(j.x0 + fx * j.w, hair);
            dl.line(x, j.root, x, j.end, hair);
        }
        for (float t = 0.45f * j.w; t < L - 0.6f * j.w; t += 0.45f * j.w) {
            const float y = kit::snap(j.root + j.dir * t, hair);
            dl.line(j.x0, y, j.x0 + j.w, y, hair);
        }
        if (L > 0.6f * j.w) {
            const float z = 0.12f * j.w;
            const float y0 = j.end - j.dir * 0.6f * j.w;
            const float zz[10] = {xm, y0, xm + z, y0 + j.dir * z, xm - z, y0 + j.dir * 2.0f * z, xm + z,
                                  y0 + j.dir * 3.0f * z, xm, y0 + j.dir * 4.0f * z};
            k.color(dl, k.acc(kAccent3), 0.9f * a);
            dl.polyline(hair, 5, zz);
        }
    }
    (void)group;
}

int body_slot(const forms::Look& k, int group, int side) {
    switch (k.a->rail) {
        case kRailPapelPicado: return k.acc(group % 3 == 0 ? kAccent : (group % 3 == 1 ? kAccent2 : kAccent3));
        case kRailTrigrams: return k.acc(kAccent2);   // talisman paper
        case kRailShide: return k.acc(kAccent3);      // paper
        default: return side ? kSlotSecondary : kSlotPrimary;
    }
}

// Teeth past a jaw tip: n triangles across [xa, xb] reaching d beyond j.end (square molars for bones).
void teeth(DrawList& dl, const Jaw& j, float xa, float xb, int n, float d, bool square, float hair) {
    if (d < hair || n < 1) return;
    const float tw = (xb - xa) / static_cast<float>(n);
    if (square) {
        for (int i = 0; i < n; ++i) {
            const float x = kit::snap(xa + tw * (static_cast<float>(i) + 0.14f), hair);
            const float w = kit::snap(0.72f * tw, hair);
            dl.rect(x, j.dir > 0.0f ? j.end : j.end - d, w, d);
        }
        return;
    }
    float p[2 * (2 * 3 + 1)];
    int c = 0;
    for (int i = 0; i < n && i < 3; ++i) {
        const float x = xa + tw * static_cast<float>(i);
        p[c++] = x, p[c++] = j.end;
        p[c++] = x + 0.5f * tw, p[c++] = j.end + j.dir * d;
    }
    p[c++] = xa + tw * static_cast<float>(n < 3 ? n : 3), p[c++] = j.end;
    dl.polygon(c / 2, p);
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    forms::Look k = c.look;
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float lab = 7.0f * px;

    float mean[kJ];
    for (int g = 0; g < kJ; ++g) {
        float s = 0.0f;
        for (int b = kEdge[g]; b < kEdge[g + 1]; ++b) s += unit(f.bands[b]);
        mean[g] = s / static_cast<float>(kEdge[g + 1] - kEdge[g]);
    }
    if (mu.jumped) {
        m.has_live = 0;
        m.has_slow = 0;
        m.kick = 0.0f;
        std::memset(m.live, 0, sizeof(m.live));
        std::memset(m.change, 0, sizeof(m.change));
    } else if (mu.playing) {
        if (f.scope && f.scope->valid > 0) {
            std::memcpy(m.live[0], f.scope->points[0][0], sizeof(m.live[0]));
            std::memcpy(m.live[1], f.scope->points[0][1], sizeof(m.live[1]));
            m.has_live = 1;
        }
    }
    if (mu.dt > 0.0f && !mu.jumped) {
        m.t += mu.dt;
        if (!m.has_slow) {
            for (int g = 0; g < kJ; ++g) m.slow[g] = mean[g];
            m.has_slow = 1;
        }
        const float a = 1.0f - std::exp(-mu.dt / kSlowTau);
        const float rel = std::exp(-mu.dt / kChangeRelease);
        for (int g = 0; g < kJ; ++g) {
            const float raw = unit(kChangeGain * std::fabs(mean[g] - m.slow[g]));
            m.change[g] = maxf(raw, m.change[g] * rel);
            if (m.change[g] < 0.004f) m.change[g] = 0.0f;
            m.slow[g] += (mean[g] - m.slow[g]) * a;
        }
    }
    if (mu.dt > 0.0f) m.kick = maxf(mu.hit, m.kick * std::exp(-mu.dt / 0.08f));
    k.time = m.t;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    const float env[2] = {unit(ft.env_l), unit(ft.env_r)};
    const float hit[2] = {unit(ft.hit_l), unit(ft.hit_r)};
    const float wide = unit(ft.width);

    // ---- geometry
    const float pad = 10.0f * u;
    const float top = B.y + pad + lab + 6.0f * u;
    const float bot = B.bottom() - pad - lab - 9.0f * u;
    const float snap_in = 4.0f * u * minf(1.0f, m.kick);
    const float yT = top + snap_in, yB = bot - snap_in;
    const float H = bot - top;   // the opening is scaled to the resting housing: a knock never changes it
    const Rect A{B.x + pad, top, B.w - 2.0f * pad, H};
    const float mid = kit::snap(0.5f * (top + bot), hair);
    const float cx = A.x + 0.5f * A.w;
    const float gmin = 6.0f * u, gmax = kWideMax * A.w;
    auto gap_at = [&](float w) { return gmin + (gmax - gmin) * w; };
    const float gw = gap_at(wide);
    const float inset = 4.0f * u;
    const float gl = kit::snap(cx - 0.5f * gw, hair), gr = kit::snap(cx + 0.5f * gw, hair);
    const float span = (gl - (A.x + inset));
    const float pitch = span / kJ;
    const float jw = kit::snap(pitch * 0.86f, hair);
    const float tooth_max = kToothLen * H;

    // screen + zero line
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(A.x, A.y, A.w, A.h);
    k.color(dl, kSlotGrid, 1.0f);
    for (float x = A.x; x < A.right(); x += 8.0f * u) dl.rect(x, mid, 2.0f * u, hair);
    // waveforms seen through the openings: R first, L on top
    if (m.has_live) {
        float xy[2 * kN];
        const float amp = 0.30f * H;
        for (int side = 1; side >= 0; --side) {
            for (int i = 0; i < kN; ++i) {
                xy[2 * i] = A.x + 4.0f * u + (A.w - 8.0f * u) * static_cast<float>(i) / (kN - 1);
                xy[2 * i + 1] = mid - clampf(m.live[side][i], -1.0f, 1.0f) * amp;
            }
            k.color(dl, side ? kSlotSecondary : kSlotPrimary, 0.95f);
            dl.polyline(hair, kN, xy);
        }
    }

    // ---- jaws: side 0 = L bank (left), 1 = R bank (right); slot i = group i from the outer edge inward
    const int form = k.r2 > 0.01f ? k.a->rail : -1;
    const bool square = form == kRailBones;
    for (int side = 0; side < 2; ++side) {
        const float open = unit(env[side] + kHitSnap * hit[side]);
        const float g = H * (kGapMin + kGapSpan * open);
        const float tipT = kit::snap(mid - 0.5f * g, hair), tipB = kit::snap(mid + 0.5f * g, hair);
        const float edge_w = kit::kick_width(hit[side], hair, u);
        const int sig = side ? kSlotSecondary : kSlotPrimary;
        for (int i = 0; i < kJ; ++i) {
            const float x0 = side == 0 ? kit::snap(A.x + inset + pitch * static_cast<float>(i) + 0.5f * (pitch - jw), hair)
                                       : kit::snap(A.right() - inset - pitch * static_cast<float>(i + 1) + 0.5f * (pitch - jw), hair);
            const float ch = m.change[i];
            const float d = kit::snap(tooth_max * ch, hair);
            for (int jj = 0; jj < 2; ++jj) {
                const float root = jj ? yB : yT;
                const float dir = jj ? -1.0f : 1.0f;
                const Jaw j{x0, jw, root, jj ? tipB : tipT, dir};
                float p[12], q[12];
                outline(j, -1, p);
                if (form >= 0) {
                    outline(j, form, q);
                    for (int n = 0; n < 12; ++n) p[n] = lerpf(p[n], q[n], k.r2);
                }
                k.color(dl, kSlotScreen, 1.0f);
                dl.polygon(6, p);
                k.color(dl, form >= 0 ? body_slot(k, i, side) : sig,
                        (jj ? 0.24f : 0.20f) + (form >= 0 ? 0.14f * k.r2 : 0.0f));
                dl.polygon(6, p);
                // travel guide down the jaw's centre
                k.color(dl, sig, 0.25f);
                const float gx = kit::snap(x0 + 0.5f * jw, hair);
                dl.line(gx, root, gx, j.end - dir * 3.0f * u, hair);
                if (form >= 0) details(dl, k, j, i, k.r2, hair, u);
                // teeth: change in this jaw's band group (top: 3 across the tip, bottom: 2 interlocked)
                const float tx0 = p[8] < p[6] ? p[8] : p[6], tx1 = p[8] < p[6] ? p[6] : p[8];
                const float tl = maxf(tx0, x0 + 0.08f * jw), tr = minf(tx1, x0 + 0.92f * jw);
                const float tw = (tr - tl) / 3.0f;
                k.color(dl, k.r1 > 0.01f ? k.acc(ch > 0.6f ? kAccentHot : (side ? kAccent2 : kAccent)) : sig,
                        0.55f + 0.45f * ch);
                if (k.surge > 0.02f) dl.set_glow(0.7f * k.surge * ch);
                if (jj == 0) teeth(dl, j, tl, tr, 3, d, square, hair);
                else teeth(dl, j, tl + 0.5f * tw, tr - 0.5f * tw, 2, d, square, hair);
                // the data edge: the jaw tip (the tooth roots)
                const float e[8] = {p[10], p[11], p[8], p[9], p[6], p[7], p[4], p[5]};
                k.color(dl, k.r1 > 0.01f ? k.acc(side ? kAccent2 : kAccent) : sig, 1.0f);
                if (k.surge > 0.02f) dl.set_glow(0.35f * k.surge * (0.4f + open));
                dl.polyline(edge_w, 4, e);
                dl.set_glow(0.0f);
            }
        }
    }

    // ---- centre gap posts (width) and housing rails
    const float post_w = maxf(hair, kit::snap(2.0f * u, hair));
    const bool anti = ft.corr < 0.0f;
    k.color(dl, anti ? kSlotWarn : (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk), 0.9f * enter);
    if (k.surge > 0.02f) dl.set_glow(0.4f * k.surge);
    dl.rect(gl - post_w, yT, post_w, yB - yT);
    dl.rect(gr, yT, post_w, yB - yT);
    dl.set_glow(0.0f);
    {
        const float edge_w = kit::kick_width(m.kick, hair, u);
        k.color(dl, m.kick > kit::kHitOn && k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.9f * enter);
        dl.line(A.x, yT, A.right(), yT, edge_w);
        dl.line(A.x, yB, A.right(), yB, edge_w);
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, A, cn, 16.0f * u);
    // POSSESSED: glowing rivets on the housing rails above / below every jaw
    if (k.surge > 0.02f && k.r1 > 0.01f) {
        const float rv = kit::snap(3.0f * u, hair);
        k.color(dl, k.acc(kAccentHot), k.surge);
        dl.set_glow(0.6f * k.surge);
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < kJ; ++i) {
                const float x = side == 0 ? A.x + inset + pitch * (static_cast<float>(i) + 0.5f)
                                          : A.right() - inset - pitch * (static_cast<float>(i) + 0.5f);
                dl.rect(kit::snap(x - 0.5f * rv, hair), yT - 0.5f * rv, rv, rv);
                dl.rect(kit::snap(x - 0.5f * rv, hair), yB - 0.5f * rv, rv, rv);
            }
        }
        dl.set_glow(0.0f);
    }

    // ---- under the aperture: LO / HI per bank, the WIDE scale with the gap bracket
    {
        const float iy = bot + 3.0f * u;
        const float ty = iy + 5.0f * u;
        k.color(dl, kSlotInkDim, 0.8f);
        for (int q = 0; q <= 4; ++q) {
            const float h = 0.5f * gap_at(0.25f * static_cast<float>(q));
            const float tk = (q == 0 || q == 4) ? 4.0f * u : 2.5f * u;
            dl.line(kit::snap(cx - h, hair), iy, kit::snap(cx - h, hair), iy + tk, hair);
            dl.line(kit::snap(cx + h, hair), iy, kit::snap(cx + h, hair), iy + tk, hair);
        }
        const float bw = maxf(hair, kit::snap(2.0f * u, hair));
        k.color(dl, anti ? kSlotWarn : (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk), 1.0f);
        dl.rect(gl - post_w, iy, gr + post_w - (gl - post_w), bw);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, A.x + inset, ty, px, "L  LO", kAlignLeft, 1.0f, f.text_sink);
        pixel_font::draw(dl, A.right() - inset, ty, px, "LO  R", kAlignRight, 1.0f, f.text_sink);
        pixel_font::draw(dl, gl - 4.0f * u, ty, px, "HI", kAlignRight, 1.0f, f.text_sink);
        pixel_font::draw(dl, gr + 4.0f * u, ty, px, "HI", kAlignLeft, 1.0f, f.text_sink);
    }

    // ---- header line: name left, beat lamps + L / R / WIDE readout right (no title / time: face owns them)
    {
        const float ty = B.y + pad;
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.x + pad, ty, px, "STEREO SHUTTER", kAlignLeft, 1.0f, f.text_sink);
        float x = B.right() - pad;
        Line r;
        r.t.append("WIDE ");
        r.t.append_uint(static_cast<unsigned>(wide * 100.0f + 0.5f), 1);
        r.t.append("%");
        k.color(dl, anti ? kSlotWarn : kSlotHud, 1.0f);
        x -= pixel_font::draw(dl, x, ty, px, r.str(), kAlignRight, 1.0f, f.text_sink) + 10.0f * u;
        for (int side = 1; side >= 0; --side) {
            Line l;
            l.t.append(side ? "R " : "L ");
            l.t.append_uint(static_cast<unsigned>(env[side] * 100.0f + 0.5f), 2);
            k.color(dl, side ? kSlotSecondary : kSlotPrimary, 1.0f);
            x -= pixel_font::draw(dl, x, ty, px, l.str(), kAlignRight, 1.0f, f.text_sink) + 8.0f * u;
        }
        x -= 6.0f * u;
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

extern const Scene kSceneShutter = {"S-10", "SHUTTER", "STEREO", &reset, &build};

}  // namespace grwave
