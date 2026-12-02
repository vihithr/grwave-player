// L/R level dial. The gauge ring is the data (arc = level, tick = peak, same mapping as Phase 1);
// the archetype form lives inside the ring and reacts to the same level.
#include <cmath>

#include "costumes/forms.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"

namespace grwave {
namespace forms {

namespace {

constexpr float kStart = 0.75f * kPi;   // gauge opens at the bottom
constexpr float kSweep = 1.5f * kPi;

struct Ring {
    float cx, cy;
    float R;      // outer radius
    float rt;     // gauge track centre radius
    float t;      // gauge thickness
};

void radial(DrawList& dl, const Ring& g, float ang, float r0, float r1, float lw) {
    const float c = std::cos(ang), s = std::sin(ang);
    dl.line(g.cx + c * r0, g.cy + s * r0, g.cx + c * r1, g.cy + s * r1, lw);
}

// n points on a circle (or ellipse via sx, sy), starting at angle rot.
int ellipse_pts(int n, float cx, float cy, float rx, float ry, float rot, float* xy) {
    const float cr = std::cos(rot), sr = std::sin(rot);
    for (int i = 0; i < n; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(n);
        const float px = rx * std::cos(a), py = ry * std::sin(a);
        xy[2 * i] = cx + px * cr - py * sr;
        xy[2 * i + 1] = cy + px * sr + py * cr;
    }
    return n;
}

// Almond eye outline: 2 * (half + 1) - 2 points, tilted by rot. Needs 2 * (4 * half) floats.
int almond_pts(int half, float cx, float cy, float ew, float eh, float rot, float* xy) {
    const float cr = std::cos(rot), sr = std::sin(rot);
    int n = 0;
    auto put = [&](float px, float py) {
        xy[2 * n] = cx + px * cr - py * sr;
        xy[2 * n + 1] = cy + px * sr + py * cr;
        ++n;
    };
    for (int i = 0; i <= half; ++i) {   // upper lid, left to right
        const float u = 2.0f * static_cast<float>(i) / static_cast<float>(half) - 1.0f;
        put(ew * u, -eh * (1.0f - u * u));
    }
    for (int i = half - 1; i >= 1; --i) {   // lower lid, right to left
        const float u = 2.0f * static_cast<float>(i) / static_cast<float>(half) - 1.0f;
        put(ew * u, eh * (1.0f - u * u));
    }
    return n;
}

void ring_gauge(DrawList& dl, const Look& k, const Ring& g, float level, float peak, int ch, float db_floor) {
    const float v = unit(level);
    const int data_slot = ch == 0 ? kSlotPrimary : kSlotSecondary;
    // outer / inner hairlines
    dl.set_color(kSlotInkDim, 0.6f * k.alpha);
    dl.arc(g.cx, g.cy, g.R, kStart, kStart + kSweep, k.hair);
    dl.arc(g.cx, g.cy, g.rt - 0.5f * g.t - maxf(2.0f, g.t * 0.3f), kStart, kStart + kSweep, k.hair);
    // track and lit arc (exact value), warn zone above 90 %
    dl.set_color(kSlotGrid, 0.9f * k.alpha);
    dl.arc(g.cx, g.cy, g.rt, kStart, kStart + kSweep, g.t);
    if (v > 0.002f) {
        dl.set_glow(0.45f);
        k.color(dl, data_slot, 0.97f);
        dl.arc(g.cx, g.cy, g.rt, kStart, dial_angle(minf(v, 0.9f)), g.t);
        if (v > 0.9f) {
            k.color(dl, kSlotWarn, 0.97f);
            dl.arc(g.cx, g.cy, g.rt, dial_angle(0.9f), dial_angle(v), g.t);
        }
        dl.set_glow(0.0f);
    }
    // LED segment gaps
    dl.set_color(kSlotScreen, 1.0f * k.alpha);
    const float gap = maxf(k.hair, g.t * 0.14f);
    for (int i = 1; i < 30; ++i)
        radial(dl, g, dial_angle(static_cast<float>(i) / 30.0f), g.rt - 0.5f * g.t - 0.5f, g.rt + 0.5f * g.t + 0.5f, gap);
    // dB scale ticks outside the ring: 0, -6, -12, -20, -30, -40 are long
    const float r_out = g.rt + 0.5f * g.t + 2.0f;
    dl.set_color(kSlotInkDim, 0.8f * k.alpha);
    for (int i = 0; i <= 30; ++i) radial(dl, g, dial_angle(static_cast<float>(i) / 30.0f), r_out, r_out + g.t * 0.22f, k.hair);
    static const float kDb[] = {0.0f, -6.0f, -12.0f, -20.0f, -30.0f, -40.0f};
    dl.set_color(kSlotInk, 0.85f * k.alpha);
    for (float db : kDb) {
        const float lv = clamp01((db - db_floor) / -db_floor);
        radial(dl, g, dial_angle(lv), r_out, g.R, k.hair);
    }
    // peak tick across the track
    if (peak > 0.01f) {
        const float p = unit(peak);
        dl.set_glow(0.8f);
        k.color(dl, p > 0.9f ? kSlotWarn : kSlotInk, 0.97f);
        radial(dl, g, dial_angle(p), g.rt - 0.5f * g.t - g.t * 0.3f, g.rt + 0.5f * g.t + g.t * 0.3f, maxf(k.hair * 2.0f, 2.0f));
        dl.set_glow(0.0f);
    }
}

void neutral_reticle(DrawList& dl, const Look& k, const Ring& g, float alpha) {
    if (alpha <= 0.01f) return;
    const float r = g.rt - 0.5f * g.t - maxf(2.0f, g.t * 0.3f) - 3.0f;
    dl.set_color(kSlotInkDim, 0.5f * alpha * k.alpha);
    dl.arc(g.cx, g.cy, r * 0.5f, 0.0f, kTau, k.hair);
    dl.arc(g.cx, g.cy, r * 0.82f, kStart, kStart + kSweep, k.hair);
    dl.line(g.cx - r * 0.82f, g.cy, g.cx + r * 0.82f, g.cy, k.hair);
    dl.line(g.cx, g.cy - r * 0.82f, g.cx, g.cy + r * 0.45f, k.hair);
    for (int i = 0; i < 12; ++i) {
        const float a = kTau * static_cast<float>(i) / 12.0f;
        radial(dl, g, a, r * 0.82f, r * (i % 3 == 0 ? 1.0f : 0.92f), k.hair);
    }
}

// ---- archetype dial forms (all inside the ring, all driven by `level`) ------------------------

void form_eye(DrawList& dl, const Look& k, const Ring& g, float level, float inner) {
    const float v = unit(level);
    const float spin = k.reduced ? 0.0f : k.time * 0.12f * (0.4f + k.a->sway);
    // alchemy circle + inscribed triangle
    k.color(dl, k.acc(kAccent2), 0.55f * k.r2);
    dl.arc(g.cx, g.cy, inner * 0.92f, 0.0f, kTau, k.hair);
    float tri[8];
    for (int i = 0; i < 3; ++i) {
        const float a = spin - 0.5f * kPi + kTau * static_cast<float>(i) / 3.0f;
        tri[2 * i] = g.cx + std::cos(a) * inner * 0.92f;
        tri[2 * i + 1] = g.cy + std::sin(a) * inner * 0.92f;
    }
    tri[6] = tri[0];
    tri[7] = tri[1];
    dl.polyline(k.hair, 4, tri);
    // almond eye, lids open with the level
    const float ew = inner * 0.78f;
    const float eh = inner * (0.13f + 0.27f * v);
    float xy[2 * 40];
    int n = almond_pts(8, g.cx, g.cy, ew, eh, 0.0f, xy);
    k.color(dl, kSlotVoid, 0.92f * k.r2);
    dl.polygon(n, xy);
    dl.set_glow(0.5f + 0.4f * k.surge);
    k.color(dl, k.acc(kAccent), 0.97f * k.r2);
    xy[2 * n] = xy[0];
    xy[2 * n + 1] = xy[1];
    dl.polyline(maxf(k.hair * 1.4f, inner * 0.04f), n + 1, xy);
    // iris + pupil dilate with the level
    const float ri = minf(eh * 0.92f, inner * 0.36f) * (0.55f + 0.45f * v);
    n = ellipse_pts(8, g.cx, g.cy, ri, ri, kPi / 8.0f, xy);
    k.color(dl, k.acc(kAccent2), 0.9f * k.r2);
    dl.polygon(n, xy);
    k.color(dl, kSlotVoid, 1.0f * k.r2);
    n = ellipse_pts(8, g.cx, g.cy, ri * (0.25f + 0.5f * v), ri * (0.25f + 0.5f * v), kPi / 8.0f, xy);
    dl.polygon(n, xy);
    k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
    const float c = maxf(k.hair * 1.5f, ri * 0.22f);
    dl.rect(g.cx - ri * 0.45f, g.cy - ri * 0.55f, c, c);
    dl.set_glow(0.0f);
}

void form_petal_eye(DrawList& dl, const Look& k, const Ring& g, float level, float inner) {
    const float v = unit(level);
    float xy[2 * 40];
    // socket
    int n = ellipse_pts(8, g.cx, g.cy, inner * 0.8f, inner * 0.8f, kPi / 8.0f, xy);
    k.color(dl, kSlotVoid, 0.9f * k.r2);
    dl.polygon(n, xy);
    dl.set_glow(0.45f);
    k.color(dl, k.acc(kAccent), 0.95f * k.r2);
    xy[2 * n] = xy[0];
    xy[2 * n + 1] = xy[1];
    dl.polyline(maxf(k.hair * 1.4f, inner * 0.04f), n + 1, xy);
    // marigold ring of dots
    float dots[2 * 12];
    ellipse_pts(12, g.cx, g.cy, inner * 0.93f, inner * 0.93f, k.reduced ? 0.0f : k.time * 0.1f, dots);
    k.color(dl, k.acc(kAccent3), 0.9f * k.r2);
    dl.dots(maxf(2.0f, inner * 0.07f), 12, dots);
    // petal iris: 8 petals, radius follows the level
    const float ro = inner * (0.2f + 0.52f * v);
    for (int i = 0; i < 16; ++i) {
        const float a = kTau * static_cast<float>(i) / 16.0f;
        const float r = i % 2 == 0 ? ro : ro * 0.42f;
        xy[2 * i] = g.cx + std::cos(a) * r;
        xy[2 * i + 1] = g.cy + std::sin(a) * r;
    }
    k.color(dl, k.acc(kAccent2), 0.78f * k.r2);
    dl.polygon(16, xy);
    k.color(dl, k.acc(kAccentHot), 1.0f * k.r2);
    xy[32] = xy[0];
    xy[33] = xy[1];
    dl.polyline(maxf(k.hair, 1.0f), 17, xy);
    k.color(dl, kSlotVoid, 1.0f * k.r2);
    const float c = maxf(2.0f, ro * 0.3f);
    dl.rect(g.cx - 0.5f * c, g.cy - 0.5f * c, c, c);
    dl.set_glow(0.0f);
}

void form_compass(DrawList& dl, const Look& k, const Ring& g, float level, float inner) {
    // luopan rings, 24 mountain ticks, 8 bold trigram ticks
    dl.set_glow(0.3f);
    k.color(dl, k.acc(kAccent), 0.7f * k.r2);
    dl.arc(g.cx, g.cy, inner * 0.94f, 0.0f, kTau, k.hair);
    dl.arc(g.cx, g.cy, inner * 0.62f, 0.0f, kTau, k.hair);
    k.color(dl, k.acc(kAccent2), 0.85f * k.r2);
    for (int i = 0; i < 24; ++i) {
        const float a = kTau * static_cast<float>(i) / 24.0f;
        radial(dl, g, a, inner * (i % 3 == 0 ? 0.74f : 0.82f), inner * 0.94f, k.hair);
    }
    k.color(dl, k.acc(kAccent), 0.9f * k.r2);
    for (int i = 0; i < 8; ++i)
        radial(dl, g, kTau * static_cast<float>(i) / 8.0f + 0.5f * kPi / 8.0f, inner * 0.62f, inner * 0.72f, maxf(k.hair * 1.6f, 1.5f));
    k.color(dl, kSlotInkDim, 0.5f * k.r2);
    dl.line(g.cx - inner * 0.6f, g.cy, g.cx + inner * 0.6f, g.cy, k.hair);
    dl.line(g.cx, g.cy - inner * 0.6f, g.cx, g.cy + inner * 0.6f, k.hair);
    // needle: the same 270 degree mapping as the ring
    const float a = dial_angle(level);
    const float ca = std::cos(a), sa = std::sin(a);
    const float tip = inner * 0.6f, tail = inner * 0.22f, wd = inner * 0.075f;
    const float px = -sa, py = ca;
    const float front[6] = {g.cx + ca * tip, g.cy + sa * tip, g.cx + px * wd, g.cy + py * wd, g.cx - px * wd, g.cy - py * wd};
    const float back[6] = {g.cx - ca * tail, g.cy - sa * tail, g.cx + px * wd, g.cy + py * wd, g.cx - px * wd, g.cy - py * wd};
    dl.set_glow(0.6f + 0.3f * k.surge);
    k.color(dl, k.acc(kAccentHot), 1.0f * k.r2);
    dl.polygon(3, front);
    k.color(dl, k.acc(kAccent2), 0.9f * k.r2);
    dl.polygon(3, back);
    k.color(dl, kSlotVoid, 1.0f * k.r2);
    const float c = maxf(2.0f, wd * 0.9f);
    dl.rect(g.cx - 0.5f * c, g.cy - 0.5f * c, c, c);
    dl.set_glow(0.0f);
}

void form_slit_eye(DrawList& dl, const Look& k, const Ring& g, float level, float inner) {
    const float v = unit(level);
    const float tilt = -0.28f;
    float xy[2 * 40];
    const float ew = inner * 0.82f, eh = inner * 0.34f;
    int n = almond_pts(8, g.cx, g.cy, ew, eh, tilt, xy);
    k.color(dl, kSlotVoid, 0.92f * k.r2);
    dl.polygon(n, xy);
    dl.set_glow(0.5f + 0.4f * k.surge);
    k.color(dl, k.acc(kAccent), 0.97f * k.r2);
    xy[2 * n] = xy[0];
    xy[2 * n + 1] = xy[1];
    dl.polyline(maxf(k.hair * 1.4f, inner * 0.04f), n + 1, xy);
    // iris disc, pale blue
    const float ri = eh * 0.9f;
    float iris[2 * 8];
    ellipse_pts(8, g.cx, g.cy, ri, ri, kPi / 8.0f, iris);
    k.color(dl, k.acc(kAccent2), 0.85f * k.r2);
    dl.polygon(8, iris);
    // slit pupil: width follows the level
    const float hw = ri * (0.07f + 0.5f * v);
    const float slit[8] = {g.cx, g.cy - ri * 0.98f, g.cx + hw, g.cy, g.cx, g.cy + ri * 0.98f, g.cx - hw, g.cy};
    k.color(dl, kSlotVoid, 1.0f * k.r2);
    dl.polygon(4, slit);
    // three brow strokes
    k.color(dl, k.acc(kAccent3), 0.85f * k.r2);
    for (int i = -1; i <= 1; ++i) {
        const float bx = g.cx + static_cast<float>(i) * inner * 0.22f;
        const float by = g.cy - eh - inner * 0.16f;
        dl.line(bx - inner * 0.06f, by + inner * 0.05f, bx + inner * 0.06f, by - inner * 0.05f, maxf(k.hair, 1.0f));
    }
    dl.set_glow(0.0f);
}

}  // namespace

float dial_angle(float level) { return kStart + unit(level) * kSweep; }

void dial(DrawList& dl, const Look& k, Rect box, float level, float peak, int ch, float db_floor) {
    const float S = minf(box.w, box.h);
    if (!(S > 24.0f)) return;
    Ring g;
    g.cx = box.cx();
    g.cy = box.cy();
    g.R = 0.5f * S - 1.0f;
    g.t = g.R * 0.13f;
    g.rt = g.R * 0.82f - 0.5f * g.t;

    ring_gauge(dl, k, g, level, peak, ch, db_floor);

    const float inner = g.rt - 0.5f * g.t - maxf(2.0f, g.t * 0.3f) - 3.0f;
    neutral_reticle(dl, k, g, 1.0f - k.r2);
    if (k.r2 > 0.01f) {
        switch (k.a->dial) {
            case kDialEye: form_eye(dl, k, g, level, inner); break;
            case kDialPetalEye: form_petal_eye(dl, k, g, level, inner); break;
            case kDialCompass: form_compass(dl, k, g, level, inner); break;
            case kDialSlitEye: form_slit_eye(dl, k, g, level, inner); break;
            default: neutral_reticle(dl, k, g, k.r2); break;
        }
    }
    if (k.surge > 0.02f) {   // POSSESSED: the ring takes the archetype colour
        dl.set_glow(0.9f);
        k.color(dl, k.acc(kAccentHot), 0.7f * k.surge);
        dl.arc(g.cx, g.cy, g.R, kStart, kStart + kSweep, maxf(k.hair * 1.5f, 1.5f));
        dl.set_glow(0.0f);
    }

    // channel tag + dB readout in the gap at the bottom of the gauge
    char buf[16];
    TextBuf t{buf, static_cast<int>(sizeof(buf)) - 1, 0};
    t.append(ch == 0 ? "L " : "R ");
    if (level <= 0.001f) {
        t.append("-INF");
    } else {
        const int idb = static_cast<int>(db_floor + unit(level) * -db_floor - 0.5f);
        if (idb < 0) t.append("-");
        t.append_uint(static_cast<unsigned>(idb < 0 ? -idb : idb), 1);
    }
    buf[t.len] = '\0';
    float px = g.R * 0.2f / 7.0f;
    px = maxf(k.hair, std::floor(px / k.hair + 0.5f) * k.hair);
    dl.set_color(kSlotHud, 1.0f);
    pixel_font::draw(dl, g.cx, g.cy + g.R * 0.58f, px, buf, kAlignCenter, 1.0f);
}

}  // namespace forms
}  // namespace grwave
