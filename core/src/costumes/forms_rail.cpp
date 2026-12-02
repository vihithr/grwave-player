// Rail mount point: a thin pattern strip on the top / bottom border of the face.
#include <cmath>

#include "costumes/forms.h"
#include "render/shapes.h"

namespace grwave {
namespace forms {

namespace {

float mid_energy(const float* bands, int count) {
    if (!bands || count < 30) return 0.0f;
    float s = 0.0f;
    for (int i = 14; i < 28; ++i) s += unit(bands[i]);
    return s / 14.0f;
}

float cell_band(const float* bands, int count, int i, int cells) {
    if (!bands || count <= 0 || cells <= 0) return 0.0f;
    int idx = i * count / cells;
    if (idx >= count) idx = count - 1;
    return unit(bands[idx]);
}

void neutral_ticks(DrawList& dl, const Look& k, Rect r, bool top, float alpha) {
    if (alpha <= 0.01f) return;
    const float pitch = maxf(5.0f, 6.0f * k.s);
    const int n = static_cast<int>(r.w / pitch);
    if (n < 2) return;
    const float len = r.w;
    const float y = top ? r.bottom() : r.y;
    const int dir = top ? -1 : 1;
    dl.set_color(kSlotInkDim, 0.75f * alpha * k.alpha);
    dl.line(r.x, y, r.right(), y, k.hair);
    shapes::tick_scale(dl, r.x, y, len, false, n, 5, r.h * 0.35f, r.h * 0.7f, dir, k.hair);
}

void rail_bones(DrawList& dl, const Look& k, Rect r, const float* bands, int count, float a) {
    const float u = r.h * 3.4f;
    const int n = static_cast<int>(r.w / u);
    const float mid = mid_energy(bands, count);
    const float cy = r.cy();
    const float shaft_h = r.h * 0.22f, knob = r.h * 0.34f;
    dl.set_glow(0.25f + 0.4f * k.surge);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccentInk) : k.acc(kAccent), (pass == 0 ? 0.8f : 0.95f) * a);
        for (int i = 0; i < n; ++i) {
            const float sway = k.reduced ? 0.0f : std::sin(k.time * 2.0f + static_cast<float>(i) * 0.7f) * k.a->sway * mid * r.h * 0.5f;
            const float amp = 1.0f + (k.surge > 0.02f ? 0.5f * cell_band(bands, count, i, n) * k.surge : 0.0f);
            const float x0 = r.x + (static_cast<float>(i) + 0.15f) * u + sway;
            const float x1 = x0 + u * 0.7f;
            if (pass == 0) {
                dl.rect(x0, cy - 0.5f * shaft_h * amp, x1 - x0, shaft_h * amp);
            } else {
                dl.rect(x0 - 0.3f * knob, cy - 0.95f * knob, knob, knob);
                dl.rect(x0 - 0.3f * knob, cy - 0.05f * knob, knob, knob);
                dl.rect(x1 - 0.7f * knob, cy - 0.95f * knob, knob, knob);
                dl.rect(x1 - 0.7f * knob, cy - 0.05f * knob, knob, knob);
            }
        }
    }
    // vertebra links between bones
    k.color(dl, k.acc(kAccent2), 0.6f * a);
    for (int i = 0; i < n; ++i) {
        const float x = r.x + (static_cast<float>(i) + 0.85f) * u;
        dl.line(x, cy, x + u * 0.3f, cy, k.hair);
    }
    dl.set_glow(0.0f);
}

void rail_flags(DrawList& dl, const Look& k, Rect r, const float* bands, int count, float a, bool top) {
    const float fw = r.h * 1.9f;
    const int n = static_cast<int>(r.w / fw);
    const float mid = mid_energy(bands, count);
    const float y0 = top ? r.y + r.h * 0.12f : r.bottom() - r.h * 0.12f;
    const float dir = top ? 1.0f : -1.0f;
    k.color(dl, kSlotInkDim, 0.7f * a);
    dl.line(r.x, y0, r.right(), y0, k.hair);
    static const int kCol[3] = {kAccent, kAccent2, kAccent3};
    for (int pass = 0; pass < 3; ++pass) {
        k.color(dl, k.acc(kCol[pass]), 0.92f * a);
        dl.set_glow(0.3f);
        for (int i = pass; i < n; i += 3) {
            const float react = 0.25f * (k.r2 * mid + k.surge * cell_band(bands, count, i, n));
            const float sway = k.reduced ? 0.0f : std::sin(k.time * 2.2f + static_cast<float>(i) * 0.9f) * k.a->sway * mid * fw * 0.1f;
            const float h = r.h * (0.62f + react) * 0.88f;
            const float x0 = r.x + static_cast<float>(i) * fw + fw * 0.08f + sway;
            const float x1 = x0 + fw * 0.84f;
            const float xc = 0.5f * (x0 + x1);
            // flag body with a zigzag fringe along the bottom
            const float xy[16] = {x0, y0, x1, y0, x1, y0 + dir * h * 0.82f, x1 - fw * 0.21f, y0 + dir * h,
                                  xc, y0 + dir * h * 0.82f, x0 + fw * 0.21f, y0 + dir * h, x0, y0 + dir * h * 0.82f, x0, y0};
            dl.polygon(7, xy);
        }
    }
    // punched diamonds
    k.color(dl, kSlotVoid, 0.95f * a);
    for (int i = 0; i < n; ++i) {
        const float h = r.h * (0.62f + 0.25f * (k.r2 * mid + k.surge * cell_band(bands, count, i, n))) * 0.88f;
        const float xc = r.x + static_cast<float>(i) * fw + fw * 0.5f;
        const float yc = y0 + dir * h * 0.38f;
        const float d = fw * 0.12f;
        const float xy[8] = {xc, yc - d, xc + d, yc, xc, yc + d, xc - d, yc};
        dl.polygon(4, xy);
    }
    dl.set_glow(0.0f);
}

void rail_trigrams(DrawList& dl, const Look& k, Rect r, const float* bands, int count, float a) {
    const float cw = r.h * 1.6f;
    const int n = static_cast<int>(r.w / cw);
    const float lh = maxf(k.hair * 1.2f, r.h * 0.13f);
    dl.set_glow(0.3f);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccent2) : k.acc(kAccentHot), (pass == 0 ? 0.65f : 1.0f) * a);
        for (int i = 0; i < n; ++i) {
            const float b = cell_band(bands, count, i, n);
            if ((b > 0.55f) != (pass == 1)) continue;
            const unsigned code = static_cast<unsigned>(i) % 8u;   // the eight line patterns
            const float x0 = r.x + static_cast<float>(i) * cw + cw * 0.12f;
            const float w = cw * 0.76f;
            for (int line = 0; line < 3; ++line) {
                const float y = r.y + r.h * (0.2f + 0.3f * static_cast<float>(line));
                if ((code >> line) & 1u) {
                    dl.rect(x0, y, w, lh);
                } else {
                    dl.rect(x0, y, w * 0.42f, lh);
                    dl.rect(x0 + w * 0.58f, y, w * 0.42f, lh);
                }
            }
        }
    }
    // ring-segment brackets between cells
    k.color(dl, k.acc(kAccent), 0.7f * a);
    for (int i = 0; i <= n; i += 2) dl.line(r.x + static_cast<float>(i) * cw, r.y, r.x + static_cast<float>(i) * cw, r.bottom(), k.hair);
    dl.set_glow(0.0f);
}

void rail_shide(DrawList& dl, const Look& k, Rect r, const float* bands, int count, float a, bool top) {
    const float y0 = top ? r.y + r.h * 0.2f : r.bottom() - r.h * 0.2f;
    const float dir = top ? 1.0f : -1.0f;
    const float mid = mid_energy(bands, count);
    // rope: two twisted strands
    k.color(dl, k.acc(kAccent3), 0.7f * a);
    dl.line(r.x, y0, r.right(), y0, maxf(k.hair * 1.5f, 1.5f));
    const float tw = maxf(4.0f, r.h * 0.4f);
    k.color(dl, kSlotVoid, 0.9f * a);
    for (float x = r.x; x < r.right(); x += tw) dl.line(x, y0 - 2.0f, x + tw * 0.4f, y0 + 2.0f, k.hair);
    // shide: zigzag paper strips
    const float sp = r.h * 2.1f;
    const int n = static_cast<int>(r.w / sp);
    dl.set_glow(0.35f);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccent3) : k.acc(kAccent), (pass == 0 ? 0.92f : 0.95f) * a);
        for (int i = pass; i < n; i += 2) {
            const float react = 0.2f * (k.r2 * mid + k.surge * cell_band(bands, count, i, n));
            const float sway = k.reduced ? 0.0f : std::sin(k.time * 2.6f + static_cast<float>(i) * 1.1f) * k.a->sway * (0.2f + mid) * r.h * 0.18f;
            const float h = r.h * (0.78f + react);
            const float xc = r.x + (static_cast<float>(i) + 0.5f) * sp;
            const float w = r.h * 0.3f;
            float xy[2 * 10];
            // zigzag strip as a polygon: left edge down, right edge up
            const float ys[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
            for (int j = 0; j < 5; ++j) {
                const float off = (j % 2 == 0 ? -1.0f : 1.0f) * w * 0.5f + sway * ys[j];
                xy[2 * j] = xc + off - w * 0.18f;
                xy[2 * j + 1] = y0 + dir * h * ys[j];
                xy[2 * (9 - j)] = xc + off + w * 0.18f;
                xy[2 * (9 - j) + 1] = y0 + dir * h * ys[j];
            }
            dl.polygon(10, xy);
        }
    }
    dl.set_glow(0.0f);
}

}  // namespace

void rail(DrawList& dl, const Look& k, Rect r, const float* bands, int count, bool top) {
    if (!(r.w > 20.0f && r.h > 4.0f)) return;
    neutral_ticks(dl, k, r, top, 1.0f - 0.8f * k.r1);
    const float a = clamp01(0.45f * k.r1 + 0.55f * k.r2);
    if (a <= 0.01f) return;
    switch (k.a->rail) {
        case kRailBones: rail_bones(dl, k, r, bands, count, a); break;
        case kRailPapelPicado: rail_flags(dl, k, r, bands, count, a, top); break;
        case kRailTrigrams: rail_trigrams(dl, k, r, bands, count, a); break;
        case kRailShide: rail_shide(dl, k, r, bands, count, a, top); break;
        default: break;
    }
}

}  // namespace forms
}  // namespace grwave
