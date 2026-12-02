#include "render/shapes.h"

namespace grwave {
namespace shapes {

int chamfer_points(Rect r, float c, int mask, float* xy) {
    c = clampf(c, 0.0f, 0.5f * minf(r.w, r.h));
    int n = 0;
    auto add = [&](float x, float y) {
        xy[2 * n] = x;
        xy[2 * n + 1] = y;
        ++n;
    };
    const float x0 = r.x, y0 = r.y, x1 = r.right(), y1 = r.bottom();
    if (mask & kTL) { add(x0, y0 + c); add(x0 + c, y0); } else add(x0, y0);
    if (mask & kTR) { add(x1 - c, y0); add(x1, y0 + c); } else add(x1, y0);
    if (mask & kBR) { add(x1, y1 - c); add(x1 - c, y1); } else add(x1, y1);
    if (mask & kBL) { add(x0 + c, y1); add(x0, y1 - c); } else add(x0, y1);
    return n;
}

void chamfer_fill(DrawList& dl, Rect r, float c, int mask) {
    if (!(r.w > 0.0f && r.h > 0.0f)) return;
    float xy[16];
    const int n = chamfer_points(r, c, mask, xy);
    dl.polygon(n, xy);
}

void chamfer_stroke(DrawList& dl, Rect r, float c, float lw, int mask) {
    if (!(r.w > 0.0f && r.h > 0.0f)) return;
    float xy[20];
    const int n = chamfer_points(r, c, mask, xy);
    // Repeat the first two points so the closing corner is mitred too.
    xy[2 * n] = xy[0];
    xy[2 * n + 1] = xy[1];
    xy[2 * n + 2] = xy[2];
    xy[2 * n + 3] = xy[3];
    dl.polyline(lw, n + 2, xy);
}

void tick_scale(DrawList& dl, float x, float y, float len, bool vertical, int divisions, int major_every,
                float minor_len, float major_len, int dir, float lw) {
    if (divisions < 1 || !(len > 0.0f)) return;
    if (major_every < 1) major_every = 1;
    const float sgn = dir < 0 ? -1.0f : 1.0f;
    for (int i = 0; i <= divisions; ++i) {
        const float t = len * static_cast<float>(i) / static_cast<float>(divisions);
        const float l = (i % major_every == 0 ? major_len : minor_len) * sgn;
        if (vertical)
            dl.line(x, y + t, x + l, y + t, lw);
        else
            dl.line(x + t, y, x + t, y + l, lw);
    }
}

void bracket(DrawList& dl, Rect r, int corner, float arm, float lw) {
    float xy[6];
    const bool right = corner == kTR || corner == kBR;
    const bool bottom = corner == kBR || corner == kBL;
    const float cx = right ? r.right() : r.x;
    const float cy = bottom ? r.bottom() : r.y;
    const float sx = right ? -1.0f : 1.0f;
    const float sy = bottom ? -1.0f : 1.0f;
    xy[0] = cx; xy[1] = cy + sy * arm;
    xy[2] = cx; xy[3] = cy;
    xy[4] = cx + sx * arm; xy[5] = cy;
    dl.polyline(lw, 3, xy);
}

void hairline_grid(DrawList& dl, Rect r, int cols, int rows, float lw) {
    for (int i = 1; i < cols; ++i) {
        const float x = r.x + r.w * static_cast<float>(i) / static_cast<float>(cols);
        dl.line(x, r.y, x, r.bottom(), lw);
    }
    for (int i = 1; i < rows; ++i) {
        const float y = r.y + r.h * static_cast<float>(i) / static_cast<float>(rows);
        dl.line(r.x, y, r.right(), y, lw);
    }
}

unsigned seven_seg_mask(int digit) {
    // Standard segment table, bits a..g = 0..6 (a top, b top-right, c bottom-right, d bottom,
    // e bottom-left, f top-left, g middle).
    static const unsigned char kSeg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    return digit >= 0 && digit <= 9 ? kSeg[digit] : 0x40u;   // out of range: a dash
}

// Adapted from the author's prior MIT project (see README Provenance): 7-segment digit with ghost
// segments, re-drawn as hard rects with a one-thickness gap at the joints.
void seven_seg(DrawList& dl, float x, float y, float w, float h, float t, int digit, bool lit) {
    const unsigned m = seven_seg_mask(digit);
    const float g = 0.3f * t;              // joint gap
    const float hh = 0.5f * h;
    const float up0 = y + t + g, up1 = y + hh - 0.5f * t - g;            // upper verticals
    const float lo0 = y + hh + 0.5f * t + g, lo1 = y + h - t - g;        // lower verticals
    const float hx = x + t + g, hw = w - 2.0f * (t + g);
    struct Seg { float x, y, w, h; };
    const Seg s[7] = {
        {hx, y, hw, t},                          // a
        {x + w - t, up0, t, up1 - up0},          // b
        {x + w - t, lo0, t, lo1 - lo0},          // c
        {hx, y + h - t, hw, t},                  // d
        {x, lo0, t, lo1 - lo0},                  // e
        {x, up0, t, up1 - up0},                  // f
        {hx, y + hh - 0.5f * t, hw, t},          // g
    };
    for (int i = 0; i < 7; ++i) {
        if (((m >> i) & 1u) != (lit ? 1u : 0u)) continue;
        dl.rect(s[i].x, s[i].y, s[i].w, s[i].h);
    }
}

}  // namespace shapes
}  // namespace grwave
