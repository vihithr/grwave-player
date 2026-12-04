// Field, corner, emblem and scope mount points.
#include <cmath>

#include "costumes/forms.h"
#include "render/glyph.h"
#include "render/shapes.h"

namespace grwave {
namespace forms {

// ---- corner -------------------------------------------------------------------------------------

void corner(DrawList& dl, const Look& k, Rect box, int which, float size) {
    if (!(size > 6.0f)) return;
    int rot = 0;
    float x = box.x, y = box.y;
    switch (which) {
        case shapes::kTR: rot = 1; x = box.right() - size; break;
        case shapes::kBR: rot = 2; x = box.right() - size; y = box.bottom() - size; break;
        case shapes::kBL: rot = 3; y = box.bottom() - size; break;
        default: break;
    }
    // neutral bracket with ticks (DORMANT look; stays underneath as the data-side structure)
    const Rect cell{x, y, size, size};
    dl.set_color(kSlotInkDim, (0.9f - 0.5f * k.r2) * k.alpha);
    shapes::bracket(dl, cell, which, size * 0.82f, maxf(k.hair, 1.0f));
    dl.set_color(kSlotInkDim, 0.6f * (1.0f - k.r2) * k.alpha);
    const float tx = (which == shapes::kTR || which == shapes::kBR) ? -1.0f : 1.0f;
    const float ty = (which == shapes::kBL || which == shapes::kBR) ? -1.0f : 1.0f;
    const float cx = (tx > 0 ? cell.x : cell.right());
    const float cy = (ty > 0 ? cell.y : cell.bottom());
    for (int i = 1; i <= 4; ++i) {
        const float d = size * 0.18f * static_cast<float>(i);
        dl.line(cx + tx * d, cy, cx + tx * d, cy + ty * size * 0.12f, k.hair);
        dl.line(cx, cy + ty * d, cx + tx * size * 0.12f, cy + ty * d, k.hair);
    }
    if (k.r1 <= 0.01f) return;
    const glyph::Xform xf{x, y, size, rot};
    const float lw = maxf(k.hair * 1.2f, size * 0.05f);
    dl.set_glow(0.35f + 0.5f * k.r2 + 0.3f * k.surge);
    k.color(dl, k.acc(kAccent), clamp01(0.55f * k.r1 + 0.45f * k.r2));
    glyph::trace(dl, k.a->corner, xf, smooth01(k.r1), lw);
    if (k.surge > 0.02f) {
        k.color(dl, k.acc(kAccentHot), 0.9f * k.surge);
        glyph::stroke(dl, k.a->corner, xf, lw);
    }
    dl.set_glow(0.0f);
}

// ---- field --------------------------------------------------------------------------------------

namespace {

void circle(DrawList& dl, float cx, float cy, float r, float lw) { dl.arc(cx, cy, r, 0.0f, kTau, lw); }

void spokes(DrawList& dl, float cx, float cy, float r0, float r1, int n, float rot, float lw) {
    for (int i = 0; i < n; ++i) {
        const float a = rot + kTau * static_cast<float>(i) / static_cast<float>(n);
        dl.line(cx + std::cos(a) * r0, cy + std::sin(a) * r0, cx + std::cos(a) * r1, cy + std::sin(a) * r1, lw);
    }
}

}  // namespace

void field(DrawList& dl, const Look& k, Rect area, float energy) {
    (void)energy;
    float a = 0.06f * k.r1 + 0.08f * k.r2 + 0.08f * k.surge;
    if (!k.reduced) a *= 1.0f + 0.2f * k.surge * std::sin(k.time * 9.0f);
    a = minf(a, 0.22f);
    if (a < 0.01f) return;
    const float cx = area.cx(), cy = area.cy();
    const float R = 0.5f * minf(area.w, area.h) * 1.02f;
    const float far = 0.5f * std::sqrt(area.w * area.w + area.h * area.h);
    const float spin = k.reduced ? 0.0f : k.time * 0.05f;
    const float lw = k.hair;
    const float fill_a = minf(0.5f, a * 2.4f) * k.alpha;
    switch (k.a->field) {
        case kFieldAlchemy: {
            k.color(dl, k.acc(kAccent), a);
            circle(dl, cx, cy, R, lw);
            circle(dl, cx, cy, R * 0.82f, lw);
            circle(dl, cx, cy, R * 0.45f, lw);
            spokes(dl, cx, cy, R * 0.94f, R, 36, spin, lw);
            float tri[8];
            for (int pass = 0; pass < 2; ++pass) {
                for (int i = 0; i < 3; ++i) {
                    const float ang = spin + (pass ? 0.5f * kPi : -0.5f * kPi) + kTau * static_cast<float>(i) / 3.0f;
                    tri[2 * i] = cx + std::cos(ang) * R * 0.82f;
                    tri[2 * i + 1] = cy + std::sin(ang) * R * 0.82f;
                }
                tri[6] = tri[0];
                tri[7] = tri[1];
                dl.polyline(lw, 4, tri);
                if (k.r2 < 0.5f) break;   // the second triangle joins at MANIFEST
            }
            break;
        }
        case kFieldSunburst: {
            const int n = 24;
            k.color(dl, k.acc(kAccentField), fill_a);
            for (int i = 0; i < n; i += 2) {
                const float a0 = spin + kTau * static_cast<float>(i) / n;
                const float a1 = spin + kTau * static_cast<float>(i + 1) / n;
                const float xy[6] = {cx, cy, cx + std::cos(a0) * far, cy + std::sin(a0) * far, cx + std::cos(a1) * far, cy + std::sin(a1) * far};
                dl.polygon(3, xy);
            }
            k.color(dl, k.acc(kAccent), a);
            spokes(dl, cx, cy, R * 0.18f, far, n, spin, lw);
            circle(dl, cx, cy, R * 0.3f, lw);
            circle(dl, cx, cy, R * 0.62f, lw);
            break;
        }
        case kFieldLuopan: {
            k.color(dl, k.acc(kAccent), a);
            static const float kRing[4] = {0.35f, 0.55f, 0.75f, 0.95f};
            static const int kTicks[4] = {24, 36, 48, 72};
            for (int i = 0; i < 4; ++i) {
                circle(dl, cx, cy, R * kRing[i], lw);
                spokes(dl, cx, cy, R * kRing[i], R * (kRing[i] + 0.035f), kTicks[i], spin * (i % 2 ? -1.0f : 1.0f), lw);
            }
            dl.line(cx - R, cy, cx + R, cy, lw);
            dl.line(cx, cy - R, cx, cy + R, lw);
            break;
        }
        case kFieldTorii: {
            const float w = area.w, h = area.h;
            const float px0 = cx - 0.26f * w, px1 = cx + 0.26f * w;
            const float top = area.y + 0.16f * h, bot = area.bottom();
            const float pw = maxf(3.0f, w * 0.018f);
            k.color(dl, k.acc(kAccentField), fill_a);
            const float kasa[12] = {cx - 0.40f * w, top - 0.03f * h, cx - 0.30f * w, top + 0.02f * h, cx + 0.30f * w, top + 0.02f * h,
                                    cx + 0.40f * w, top - 0.03f * h, cx + 0.34f * w, top + 0.06f * h, cx - 0.34f * w, top + 0.06f * h};
            dl.polygon(6, kasa);
            dl.rect(px0 - pw, top + 0.06f * h, 2.0f * pw, bot - top);
            dl.rect(px1 - pw, top + 0.06f * h, 2.0f * pw, bot - top);
            k.color(dl, k.acc(kAccent), a);
            dl.rect_stroke(px0 - pw, top + 0.06f * h, 2.0f * pw, bot - top, lw);
            dl.rect_stroke(px1 - pw, top + 0.06f * h, 2.0f * pw, bot - top, lw);
            dl.line(cx - 0.33f * w, top + 0.2f * h, cx + 0.33f * w, top + 0.2f * h, lw);
            dl.line(cx, top + 0.06f * h, cx, top + 0.2f * h, lw);
            circle(dl, cx, cy + 0.1f * h, R * 0.35f, lw);
            break;
        }
        default: break;
    }
}

// ---- emblem -------------------------------------------------------------------------------------

namespace {

// Left edge of a mirrored glyph's silhouette at row gy (glyph units): the smallest x where any polyline
// that touches the mirror axis (x = 16) crosses the row. Those polylines close with their mirror into
// the outline. 16 = nothing spans the row (outside).
float silhouette_x(const Glyph& g, float gy) {
    float best = 16.0f;
    const int8_t* s = g.strokes;
    while (s && *s) {
        const int n = *s++;
        bool axis = false;
        for (int i = 0; i < n; ++i) axis = axis || s[2 * i] == 16;
        if (axis) {
            for (int i = 0; i + 1 < n; ++i) {
                const float x0 = s[2 * i], y0 = s[2 * i + 1], x1 = s[2 * i + 2], y1 = s[2 * i + 3];
                if ((gy < y0 && gy < y1) || (gy > y0 && gy > y1)) continue;
                const float x = y1 != y0 ? x0 + (x1 - x0) * (gy - y0) / (y1 - y0) : minf(x0, x1);
                best = minf(best, x);
            }
        }
        s += 2 * n;
    }
    return best;
}

}  // namespace

void emblem(DrawList& dl, const Look& k, Rect box, const float* bands, int count, float eye) {
    if (k.r1 <= 0.01f) return;
    const float side = minf(box.w, box.h) * 0.8f;
    if (!(side > 12.0f)) return;
    const glyph::Xform xf{box.cx() - 0.5f * side, box.cy() - 0.5f * side, side, 0};
    const float lw = maxf(k.hair * 1.2f, side * 0.012f);
    const float poss = k.surge;

    if (k.r2 > 0.01f) {
        k.color(dl, k.acc(kAccent), 0.1f * k.r2 * (1.0f - poss));
        glyph::fill(dl, k.a->emblem, xf);
    }

    if (poss > 0.02f && k.a->emblem.matrix) {   // POSSESSED: dot matrix lit by the spectrum
        // keep only the cells inside the traced silhouette, so the lit bars never cross the outline
        const Glyph& g = k.a->emblem;
        uint32_t rows[kGlyphMatrixRows];
        const float cell = side / static_cast<float>(kGlyphMatrixCols);
        const float gu = static_cast<float>(kGlyphGrid) / side;   // glyph units per px
        for (int r = 0; r < kGlyphMatrixRows; ++r) {
            rows[r] = g.matrix[r];
            if (!g.mirror_x) continue;
            const float gy = (static_cast<float>(r) + 0.5f) * cell * gu;
            const float edge = silhouette_x(g, gy);
            for (int c = 0; c < kGlyphMatrixCols; ++c) {
                const float gx = (static_cast<float>(c) + 0.5f) * cell * gu;
                const float half = gx < 16.0f ? gx : 32.0f - gx;
                if (half < edge + 0.6f) rows[r] &= ~(1u << (kGlyphMatrixCols - 1 - c));
            }
        }
        const Glyph masked{g.strokes, rows, g.mirror_x};
        dl.set_glow(0.75f);
        glyph::matrix(dl, masked, Rect{xf.x, xf.y, side, side}, bands, count, 0.5f + 0.7f * poss, 0.8f,
                      k.acc(kAccentHot), 0.95f * poss * k.alpha, k.acc(kAccentField), 0.9f * poss * k.alpha);
        dl.set_glow(0.0f);
    }

    // outline: traced on in AWAKE, full in MANIFEST, and brightest in POSSESSED, drawn over the matrix
    dl.set_glow(0.3f + 0.5f * k.r2 + 0.4f * poss);
    k.color(dl, k.acc(poss > 0.5f ? kAccentHot : kAccent), clamp01(0.42f * k.r1 + 0.55f * k.r2 + 0.5f * poss));
    glyph::trace(dl, k.a->emblem, xf, smooth01(k.r1), lw * (1.0f + 0.6f * k.r2 + 0.4f * poss));
    dl.set_glow(0.0f);

    // POSSESSED: the eyes flare. Per eye a hard bright core, then a lens-flare cross (a long horizontal
    // streak and a short vertical one, each tapered in three steps). The two eyes flicker out of step on
    // an irregular beat of two incommensurate sines, so the light looks alien rather than a lamp.
    // Alpha is absolute (the caller's eye level); the flicker freezes with the scene clock on pause.
    const float* e = k.a->eye;
    if (eye > 0.005f && e[2] > 0.0f) {
        const float gu = side / static_cast<float>(kGlyphGrid);   // px per glyph unit
        const float lwf = maxf(k.hair, side * 0.008f);
        for (int side_i = 0; side_i < 2; ++side_i) {
            const float ph = static_cast<float>(side_i) * 1.7f;
            const float fl = k.reduced ? 1.0f
                : 0.55f + 0.45f * std::fabs(std::sin(k.time * 23.0f + ph) * std::sin(k.time * 7.3f + 2.0f * ph));
            const float a = clamp01(eye) * fl;
            float ex = 0.0f, ey = 0.0f;
            xf.apply(side_i ? 32.0f - e[0] : e[0], e[1], &ex, &ey);
            const float L = gu * (5.0f + 9.0f * a);   // horizontal streak half-length
            const float V = 0.4f * L;
            dl.set_glow(1.0f);
            static const float kStep[3] = {0.34f, 0.67f, 1.0f};
            static const float kFade[3] = {1.0f, 0.45f, 0.18f};
            for (int s = 2; s >= 0; --s) {
                dl.set_color(k.acc(kAccentGlow), kFade[s] * a);
                dl.line(ex - L * kStep[s], ey, ex + L * kStep[s], ey, lwf);
                dl.line(ex, ey - V * kStep[s], ex, ey + V * kStep[s], lwf);
            }
            // core: a small diamond, white-hot accent
            const float r = gu * (0.9f + 0.6f * a);
            const float core[8] = {ex - r, ey, ex, ey - 0.6f * r, ex + r, ey, ex, ey + 0.6f * r};
            dl.set_color(k.acc(kAccentHot), a);
            dl.polygon(4, core);
        }
        dl.set_glow(0.0f);
    }
}

// ---- scope --------------------------------------------------------------------------------------

// ---- aura (POSSESSED, around the emblem) --------------------------------------------------------

namespace {

float band_at(const float* bands, int count, float t) {   // t 0..1 across the bands
    if (!bands || count <= 0) return 0.5f;
    int i = static_cast<int>(clamp01(t) * static_cast<float>(count - 1) + 0.5f);
    return unit(bands[i]);
}

float fract(float v) { return v - std::floor(v); }

}  // namespace

void aura(DrawList& dl, const Look& k, Rect box, const float* bands, int count, float hit) {
    if (!k.a || k.a->aura == kAuraNone) return;
    const float s = smooth01(k.surge);
    if (s <= 0.01f) return;
    const float side = minf(box.w, box.h);
    if (!(side > 24.0f)) return;
    const float cx = box.cx(), cy = box.cy();
    const float R = 0.47f * side;                   // ring radius, just outside the emblem (0.4)
    const float lw = maxf(k.hair, side * 0.006f);
    const float h = clamp01(hit);
    const float t = k.reduced ? 0.0f : k.time;

    switch (k.a->aura) {
        case kAuraEmf: {
            // EMF detector ring: 48 radial ticks whose length is the band value, the ring turning slowly;
            // two chamfered octagon pulses expand outward, brighter on the low hit.
            constexpr int kTicks = 48;
            const float rot = t * 0.25f;
            dl.set_glow(0.6f);
            k.color(dl, k.acc(kAccent2), 0.9f * s);
            for (int i = 0; i < kTicks; ++i) {
                const float a = rot + kTau * static_cast<float>(i) / kTicks;
                const float tb = static_cast<float>(i < kTicks / 2 ? i : kTicks - 1 - i) / (0.5f * kTicks);
                const float v = band_at(bands, count, tb);
                const float r0 = R, r1 = R + side * (0.015f + 0.07f * v) * (i % 4 == 0 ? 1.3f : 1.0f);
                const float c = std::cos(a), sn = std::sin(a);
                dl.line(cx + c * r0, cy + sn * r0, cx + c * r1, cy + sn * r1, lw);
            }
            for (int j = 0; j < 2; ++j) {
                const float p = fract(t * 0.6f + 0.5f * static_cast<float>(j));
                const float rr = R * (0.9f + 0.35f * p);
                float xy[18];
                for (int q = 0; q <= 8; ++q) {
                    const float a = kTau * (static_cast<float>(q) + 0.5f) / 8.0f;
                    xy[2 * q] = cx + std::cos(a) * rr;
                    xy[2 * q + 1] = cy + std::sin(a) * rr;
                }
                k.color(dl, k.acc(kAccentHot), (1.0f - p) * (0.35f + 0.5f * h) * s);
                dl.polyline(lw, 9, xy);
            }
            dl.set_glow(0.0f);
            break;
        }
        case kAuraTrigrams: {
            // Trigram ring turning slowly around the sealed corpse: 8 trigrams of 3 bars (broken = yin),
            // each bar lit by a band; ash sparks rise past the emblem and flare on the low hit.
            static const int kTri[8] = {7, 3, 5, 1, 6, 2, 4, 0};
            const float rot = t * 0.12f;
            const float bl = side * 0.075f;        // bar half-length (tangential)
            const float gap = side * 0.018f;       // radial step between bars
            dl.set_glow(0.5f);
            for (int i = 0; i < 8; ++i) {
                const float a = rot + kTau * static_cast<float>(i) / 8.0f;
                const float c = std::cos(a), sn = std::sin(a);
                const float tx = -sn, ty = c;       // tangent
                for (int b = 0; b < 3; ++b) {
                    const float rr = R + gap * static_cast<float>(b);
                    const float v = band_at(bands, count, (static_cast<float>(i) * 3.0f + b) / 23.0f);
                    k.color(dl, k.acc(kAccent2), (0.45f + 0.55f * v) * s);
                    const float bx = cx + c * rr, by = cy + sn * rr;
                    if (kTri[i] & (1 << b)) {
                        dl.line(bx - tx * bl, by - ty * bl, bx + tx * bl, by + ty * bl, 1.6f * lw);
                    } else {
                        dl.line(bx - tx * bl, by - ty * bl, bx - tx * 0.25f * bl, by - ty * 0.25f * bl, 1.6f * lw);
                        dl.line(bx + tx * 0.25f * bl, by + ty * 0.25f * bl, bx + tx * bl, by + ty * bl, 1.6f * lw);
                    }
                }
            }
            // ash sparks: 14 small diamonds rising on fixed lanes, wrapping every few seconds
            constexpr int kAsh = 14;
            float ash[2 * kAsh];
            for (int i = 0; i < kAsh; ++i) {
                const float lane = (static_cast<float>(i) + 0.5f) / kAsh;
                const float p = fract(t * (0.12f + 0.05f * fract(lane * 7.31f)) + fract(lane * 3.7f));
                ash[2 * i] = cx + (lane - 0.5f) * 1.1f * side + std::sin(t * 1.3f + lane * 9.0f) * side * 0.02f;
                ash[2 * i + 1] = cy + (0.55f - 1.1f * p) * side;
            }
            k.color(dl, k.acc(kAccent), (0.5f + 0.5f * h) * s);
            dl.dots(maxf(k.hair * 2.0f, side * 0.012f), kAsh, ash);
            dl.set_glow(0.0f);
            break;
        }
        case kAuraWisps: {
            // Hitodama circling the mask: 5 will-o'-wisps on a wobbling orbit, each a flame-diamond head
            // sized by a band and a trail of fading dots behind it; the low hit swells the heads.
            constexpr int kWisp = 5, kTrail = 7;
            for (int w = 0; w < kWisp; ++w) {
                const float base = kTau * static_cast<float>(w) / kWisp;
                const float v = band_at(bands, count, static_cast<float>(w) / (kWisp - 1));
                float trail[2 * kTrail];
                float hx = 0.0f, hy = 0.0f;
                for (int q = 0; q <= kTrail; ++q) {
                    const float tt = t - 0.07f * static_cast<float>(q);
                    const float a = base + tt * 0.55f;
                    const float rr = R * (1.0f + 0.08f * std::sin(tt * 2.1f + base * 3.0f));
                    const float px = cx + std::cos(a) * rr, py = cy + std::sin(a) * rr * 0.92f;
                    if (q == 0) { hx = px; hy = py; }
                    else { trail[2 * (q - 1)] = px; trail[2 * (q - 1) + 1] = py; }
                }
                dl.set_glow(0.8f);
                for (int q = 0; q < kTrail; ++q) {
                    k.color(dl, k.acc(kAccent2), (0.6f * (1.0f - static_cast<float>(q) / kTrail)) * s);
                    dl.dots(side * (0.016f - 0.0015f * static_cast<float>(q)), 1, &trail[2 * q]);
                }
                // head: a flame diamond pointing up (wisps rise), white-hot core
                const float hr = side * (0.02f + 0.02f * v + 0.015f * h);
                const float head[8] = {hx, hy - 1.8f * hr, hx + hr, hy, hx, hy + hr, hx - hr, hy};
                k.color(dl, k.acc(kAccent2), 0.95f * s);
                dl.polygon(4, head);
                const float core[8] = {hx, hy - 0.8f * hr, hx + 0.4f * hr, hy, hx, hy + 0.4f * hr, hx - 0.4f * hr, hy};
                k.color(dl, k.acc(kAccent3), s);
                dl.polygon(4, core);
            }
            dl.set_glow(0.0f);
            break;
        }
        default: break;
    }
}

// ---- scope --------------------------------------------------------------------------------------

namespace {

void trace_polyline(DrawList& dl, Rect plot, const float* pts, float centre, float amp, float lw, float lift) {
    float xy[kScopePoints * 2];
    const float dx = plot.w / static_cast<float>(kScopePoints - 1);
    for (int p = 0; p < kScopePoints; ++p) {
        xy[2 * p] = plot.x + static_cast<float>(p) * dx;
        xy[2 * p + 1] = centre - pts[p] * amp - lift;
    }
    dl.polyline(lw, kScopePoints, xy);
}

}  // namespace

void scope(DrawList& dl, const Look& k, Rect plot, const ScopeTraces& tr) {
    if (!(plot.w > 20.0f && plot.h > 10.0f)) return;
    const float amp = plot.h * 0.22f;
    const float centre[2] = {plot.y + plot.h * 0.27f, plot.y + plot.h * 0.73f};
    const int data_slot[2] = {kSlotPrimary, kSlotSecondary};
    static const float kTrail[kScopeTrail] = {0.32f, 0.18f, 0.08f};
    const int frames = tr.valid > 0 ? tr.valid : 1;
    const float lw = maxf(1.0f, 1.6f * k.s);
    const float neutral_a = 1.0f - k.r2;

    // neutral line (Phase 1 mapping)
    if (neutral_a > 0.01f) {
        for (int age = frames - 1; age >= 0; --age) {
            dl.set_glow(age == 0 ? 0.8f : 0.25f);
            for (int ch = 0; ch < 2; ++ch) {
                k.color(dl, data_slot[ch], (age == 0 ? 0.97f : kTrail[age - 1] * 0.97f) * neutral_a);
                trace_polyline(dl, plot, tr.points[age][ch], centre[ch], amp, age == 0 ? lw : lw * 0.75f, 0.0f);
            }
        }
        dl.set_glow(0.0f);
    }
    if (k.r2 <= 0.01f) return;

    const float a = k.r2;
    const float boost = 0.7f + 0.3f * k.surge;
    switch (k.a->scope) {
        case kScopeSpikes: {
            for (int age = frames - 1; age >= 0; --age) {
                dl.set_glow(age == 0 ? 0.8f * boost : 0.3f);
                for (int ch = 0; ch < 2; ++ch) {
                    k.color(dl, ch == 0 ? k.acc(kAccent) : k.acc(kAccent2), (age == 0 ? 0.97f : kTrail[age - 1]) * a);
                    trace_polyline(dl, plot, tr.points[age][ch], centre[ch], amp, age == 0 ? lw : lw * 0.75f, 0.0f);
                }
            }
            // EMF anomaly spikes at transient peaks
            const float dx = plot.w / static_cast<float>(kScopePoints - 1);
            dl.set_glow(0.9f);
            k.color(dl, k.acc(kAccentHot), 0.95f * a);
            float tips[2 * 48];
            int nt = 0;
            for (int ch = 0; ch < 2; ++ch) {
                const float* pts = tr.points[0][ch];
                for (int p = 1; p < kScopePoints - 1 && nt < 48; ++p) {
                    const float v = std::fabs(pts[p]);
                    if (v > 0.5f && v >= std::fabs(pts[p - 1]) && v > std::fabs(pts[p + 1])) {
                        const float x = plot.x + static_cast<float>(p) * dx;
                        const float y = centre[ch] - pts[p] * amp;
                        dl.line(x, centre[ch], x, y, k.hair * 1.2f);
                        tips[2 * nt] = x;
                        tips[2 * nt + 1] = y;
                        ++nt;
                    }
                }
            }
            if (nt > 0) dl.dots(maxf(2.0f, 2.4f * k.s), nt, tips);
            break;
        }
        case kScopeDotted: {
            float xy[2 * 90];
            for (int age = (frames < 2 ? frames : 2) - 1; age >= 0; --age) {
                for (int pass = 0; pass < 3; ++pass) {
                    dl.set_glow(age == 0 ? 0.7f : 0.2f);
                    k.color(dl, k.acc(pass == 0 ? kAccent : (pass == 1 ? kAccent2 : kAccent3)), (age == 0 ? 0.97f : 0.3f) * a);
                    for (int ch = 0; ch < 2; ++ch) {
                        int n = 0;
                        const float dx = plot.w / static_cast<float>(kScopePoints - 1);
                        for (int p = pass; p < kScopePoints && n < 90; p += 3) {
                            xy[2 * n] = plot.x + static_cast<float>(p) * dx;
                            xy[2 * n + 1] = centre[ch] - tr.points[age][ch][p] * amp;
                            ++n;
                        }
                        dl.dots(maxf(2.0f, 2.8f * k.s), n, xy);
                    }
                }
            }
            break;
        }
        case kScopeBrush: {
            for (int ch = 0; ch < 2; ++ch) {
                dl.set_glow(0.5f * boost);
                k.color(dl, k.acc(kAccent), 0.32f * a);
                trace_polyline(dl, plot, tr.points[0][ch], centre[ch], amp, lw * 3.4f, 0.0f);
                k.color(dl, k.acc(ch == 0 ? kAccent : kAccent2), 0.98f * a);
                trace_polyline(dl, plot, tr.points[0][ch], centre[ch], amp, lw * 1.5f, 0.0f);
                if (frames > 1) {
                    k.color(dl, k.acc(kAccent), 0.2f * a);
                    trace_polyline(dl, plot, tr.points[1][ch], centre[ch], amp, lw * 2.0f, 0.0f);
                }
            }
            if (!k.reduced) {   // cinnabar scan line
                const float sx = plot.x + std::fmod(k.time * 0.3f, 1.0f) * plot.w;
                dl.set_glow(0.7f);
                k.color(dl, k.acc(kAccentHot), 0.55f * a);
                dl.line(sx, plot.y, sx, plot.bottom(), k.hair * 1.5f);
            }
            break;
        }
        case kScopeWisp: {
            for (int age = frames - 1; age >= 0; --age) {
                dl.set_glow(age == 0 ? 0.95f : 0.8f);
                for (int ch = 0; ch < 2; ++ch) {
                    const float al = age == 0 ? 0.97f : (age == 1 ? 0.5f : (age == 2 ? 0.3f : 0.15f));
                    k.color(dl, ch == 0 ? k.acc(kAccent2) : k.acc(kAccent3), al * a);
                    trace_polyline(dl, plot, tr.points[age][ch], centre[ch], amp, age == 0 ? lw : lw * 1.4f,
                                   static_cast<float>(age) * plot.h * 0.012f);
                }
            }
            break;
        }
        default: break;
    }
    dl.set_glow(0.0f);
}

}  // namespace forms
}  // namespace grwave
