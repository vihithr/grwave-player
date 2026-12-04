// Adapted from the author's prior MIT project (see README Provenance).
// Telemetry bay of the face footer: the prior telemetry side bay (LO / MD / HI bars, correlation bar,
// clip latch LEDs) and its 7-segment clock (ghost segments, colon that blinks only while playing),
// re-laid out as one compact block in stage units with palette slots.
#include <cmath>

#include "costumes/forms.h"
#include "render/pixel_font.h"
#include "render/shapes.h"

namespace grwave {
namespace forms {

namespace {

float txt(DrawList& dl, const Look& k, const BayIn& in, float x, float y, int slot, float a, const char* s,
          int align = kAlignLeft) {
    k.color(dl, slot, a);
    return pixel_font::draw(dl, x, y, in.px, s, align, 1.0f, in.sink);
}

float snap_dev(float v, float hair) { return std::floor(v / hair + 0.5f) * hair; }

void lamp(DrawList& dl, const Look& k, float x, float y, float s, bool on, int on_slot) {
    k.color(dl, kSlotInkDim, 0.8f);
    dl.rect_stroke(x, y, s, s, k.hair);
    k.color(dl, on ? on_slot : kSlotGrid, 1.0f);
    const float in = maxf(k.hair, 0.2f * s);
    dl.rect(x + in, y + in, s - 2.0f * in, s - 2.0f * in);
}

}  // namespace

void bay(DrawList& dl, const Look& k, Rect b, float u, const BayIn& in) {
    if (!(b.w > 20.0f && b.h > 10.0f)) return;
    const float hair = k.hair;
    const float px = in.px;
    const float th = 7.0f * px;   // pixel-font line height

    // ---- 7-segment play time ------------------------------------------------------------------
    txt(dl, k, in, b.x, b.y, kSlotHudDim, 1.0f, "PLAY TIME");
    const float dh = snap_dev(22.0f * u, hair), dw = snap_dev(12.0f * u, hair);
    const float t = maxf(hair * 2.0f, snap_dev(2.2f * u, hair));
    const float gap = snap_dev(3.0f * u, hair);
    const float cw = snap_dev(5.0f * u, hair);
    const float dy = snap_dev(b.y + th + 4.0f * u, hair);
    float secs = in.position_s > 0.0f ? in.position_s : 0.0f;
    if (secs > 359999.0f) secs = 359999.0f;
    const unsigned total = static_cast<unsigned>(secs);
    const unsigned mm = total / 60, ss = total % 60;
    int digits[7];
    int nd = 0;
    if (mm >= 100) digits[nd++] = static_cast<int>((mm / 100) % 10);
    digits[nd++] = static_cast<int>((mm / 10) % 10);
    digits[nd++] = static_cast<int>(mm % 10);
    const int colon_at = nd;
    digits[nd++] = static_cast<int>(ss / 10);
    digits[nd++] = static_cast<int>(ss % 10);
    float xs[7];
    float x = b.x;
    for (int i = 0; i < nd; ++i) {
        if (i == colon_at) x += cw + gap;
        xs[i] = x;
        x += dw + gap;
    }
    const float clock_r = x - gap;
    for (int pass = 0; pass < 2; ++pass) {   // ghost segments, then lit ones
        // unlit segments at 6 % (they composite to ~15 % on screen), lit ones in full HUD ink, so
        // "00:28" never reads as "88:28" (QA #6, review #1)
        if (pass == 0) k.color(dl, kSlotInk, 0.06f);
        else k.color(dl, kSlotHud, 1.0f);
        for (int i = 0; i < nd; ++i) shapes::seven_seg(dl, xs[i], dy, dw, dh, t, digits[i], pass == 1);
    }
    const bool colon_on = !in.playing || std::fmod(secs, 1.0f) < 0.5f;
    k.color(dl, colon_on ? kSlotHud : kSlotInk, colon_on ? 1.0f : 0.06f);
    const float cx = xs[colon_at] - gap - cw + 0.5f * (cw - t);
    dl.rect(cx, dy + 0.3f * dh - 0.5f * t, t, t);
    dl.rect(cx, dy + 0.7f * dh - 0.5f * t, t, t);
    // total length under the clock
    {
        char buf[16];
        TextBuf tb{buf, 15, 0};
        tb.append("/ ");
        tb.append_mmss(in.duration_s);
        buf[tb.len] = '\0';
        txt(dl, k, in, clock_r, snap_dev(dy + dh + 4.0f * u, hair), kSlotHudDim, 1.0f, buf, kAlignRight);
    }
    // ---- right column: LO / MD / HI, correlation, pan, clip latches ------------------------------
    const float rx = snap_dev(maxf(clock_r + 10.0f * u, b.x + 96.0f * u), hair);
    const float label_w = pixel_font::width_n(3, px) + 2.0f * px;
    const float bx0 = rx + label_w, bx1 = b.right();
    if (bx1 - bx0 < 12.0f * u) return;
    const float bw = bx1 - bx0;
    const float bh = maxf(hair * 3.0f, snap_dev(4.0f * u, hair));
    // six rows (LO MD HI COR PAN CLP) always end inside the bay, whatever the font rounding (QA #19)
    // one font pixel more pitch than before (review #5: COR and PAN touched); the 2 u group gap above COR
    // went into the pitch, so the six rows still fit the same bay
    const float row = snap_dev(minf(maxf(th + 3.0f * u, 11.0f * u) + px, (b.h - th - 1.0f * u) / 5.0f), hair);
    const char* tag[3] = {"LO", "MD", "HI"};
    const float val[3] = {unit(in.lo), unit(in.md), unit(in.hi)};
    const int slot[3] = {kSlotPrimary, kSlotSecondary, kSlotInk};
    for (int i = 0; i < 3; ++i) {
        const float y = b.y + row * static_cast<float>(i);
        txt(dl, k, in, rx, y, kSlotHudDim, 1.0f, tag[i]);
        const float by = snap_dev(y + 0.5f * th - 0.5f * bh, hair);
        k.color(dl, kSlotGrid, 1.0f);
        dl.rect(bx0, by, bw, bh);
        if (val[i] > 0.002f) {
            k.color(dl, slot[i], 0.95f);
            dl.rect(bx0, by, snap_dev(bw * val[i], hair), bh);
        }
        // quarter ticks
        k.color(dl, kSlotScreen, 1.0f);
        for (int q = 1; q < 4; ++q) dl.rect(snap_dev(bx0 + bw * 0.25f * static_cast<float>(q), hair), by, hair, bh);
    }
    // correlation: -1 .. 0 .. +1 slot with a centre tick; out of phase (< -0.2) warns
    {
        const float y = b.y + row * 3.0f;
        txt(dl, k, in, rx, y, kSlotHudDim, 1.0f, "COR");
        const float by = snap_dev(y + 0.5f * th - 0.5f * bh, hair);
        k.color(dl, kSlotGrid, 1.0f);
        dl.rect(bx0, by, bw, bh);
        const float mid = snap_dev(bx0 + 0.5f * bw, hair);
        const float c = clampf(in.corr == in.corr ? in.corr : 0.0f, -1.0f, 1.0f);
        const float reach = snap_dev(c * (0.5f * bw - hair), hair);
        k.color(dl, c < -0.2f ? kSlotWarn : kSlotPrimary, 0.95f);
        if (reach >= 0.0f) dl.rect(mid, by, reach, bh);
        else dl.rect(mid + reach, by, -reach, bh);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect(mid, by - 2.0f * hair, hair, bh + 4.0f * hair);
    }
    // pan: cursor on a centred rule
    {
        const float y = b.y + row * 4.0f;
        txt(dl, k, in, rx, y, kSlotHudDim, 1.0f, "PAN");
        const float cy = snap_dev(y + 0.5f * th, hair);
        k.color(dl, kSlotInkDim, 0.8f);
        dl.line(bx0, cy, bx1, cy, hair);
        const float mid = snap_dev(bx0 + 0.5f * bw, hair);
        dl.rect(mid, cy - 2.0f * hair, hair, 5.0f * hair);
        for (int q = 0; q <= 4; q += 4) dl.rect(snap_dev(bx0 + bw * 0.25f * static_cast<float>(q), hair) - (q ? hair : 0.0f), cy - 2.0f * hair, hair, 5.0f * hair);
        const float p = clampf(in.pan == in.pan ? in.pan : 0.0f, -1.0f, 1.0f);
        const float cs = maxf(hair * 3.0f, snap_dev(3.0f * u, hair));
        k.color(dl, k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
        dl.rect(snap_dev(mid + p * (0.5f * bw - cs) - 0.5f * cs, hair), cy - 0.5f * cs, cs, cs);
    }
    // clip latches: 1 s after a full-scale sample, per channel
    {
        const float ly = snap_dev(b.y + row * 5.0f, hair);
        float lx = rx;
        lx += txt(dl, k, in, lx, ly, kSlotHudDim, 1.0f, "CLP") + 2.0f * px;
        const float s = snap_dev(th, hair);
        lx = maxf(lx, bx0);
        lamp(dl, k, lx, ly, s, in.clip_l, kSlotWarn);
        lx += s + 2.0f * px;
        lx += txt(dl, k, in, lx, ly, kSlotHudDim, 1.0f, "L") + 6.0f * px;
        lamp(dl, k, lx, ly, s, in.clip_r, kSlotWarn);
        lx += s + 2.0f * px;
        txt(dl, k, in, lx, ly, kSlotHudDim, 1.0f, "R");
    }
}

}  // namespace forms
}  // namespace grwave
