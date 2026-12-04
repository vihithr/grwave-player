// Adapted from the author's prior MIT project (see README Provenance).
// Channel wing mount point: the prior "Fold" wing (row width = channel envelope, read against fixed
// edge ticks drawn by the face) re-placed for the 960 x 540 stage, with the archetype forms of
// Phase 2c replacing the flat bars from MANIFEST up. The form is picked by the archetype's rail form
// id (bones -> ribs, papel picado -> cut flags, trigrams -> talisman strips, shide -> zigzag paper).
#include <cmath>

#include "costumes/forms.h"

namespace grwave {
namespace forms {

namespace {

constexpr float kMinRow = 0.004f;   // rows below this envelope draw nothing
constexpr float kHot = 0.25f;       // heat above this draws the hit colour (the attack, not the tail)

struct Rows {
    Rect area;
    float pitch;
    float reach;
    float cx;
    const float* width;
    const float* heat;
    int n;
    float y(int i) const { return area.y + (static_cast<float>(i) + 0.5f) * pitch; }
    float hw(int i) const { return unit(width[i]) * reach; }
    float h(int i) const { return heat ? unit(heat[i]) : 0.0f; }
    // A hit thickens its row (geometry, not glow); the kick travels with the row through the history.
    float th(int i) const { return minf(1.0f + 2.2f * h(i), 2.4f); }
};

int data_slot(int side) { return side == 0 ? kSlotPrimary : kSlotSecondary; }

// DORMANT / AWAKE: flat bars, alternating row tone (the prior Fold look), hit rows white-hot,
// the accent seeps into the row ends while AWAKE.
void flat(DrawList& dl, const Look& k, const Rows& r, int side, float a) {
    if (a <= 0.01f) return;
    const float t = maxf(k.hair * 2.0f, r.pitch * 0.36f);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, data_slot(side), (pass == 0 ? 0.95f : 0.62f) * a);
        for (int i = pass; i < r.n; i += 2) {
            const float w = r.hw(i);
            if (w < kMinRow * r.reach) continue;
            dl.rect(r.cx - w, r.y(i) - 0.5f * t * r.th(i), 2.0f * w, t * r.th(i));
        }
    }
    const bool accent = k.r1 > 0.35f;
    k.color(dl, accent ? k.acc(kAccentHot) : kSlotInk, 0.95f * a);
    for (int i = 0; i < r.n; ++i) {
        const float w = r.hw(i), h = r.h(i);
        if (h < kHot || w < kMinRow * r.reach) continue;
        dl.rect(r.cx - w, r.y(i) - 0.5f * t * r.th(i), 2.0f * w, t * r.th(i));
    }
    if (k.r1 > 0.01f) {   // accent end caps
        const float c = maxf(k.hair * 2.0f, r.pitch * 0.3f);
        k.color(dl, k.acc(kAccent), 0.9f * k.r1 * a);
        for (int i = 0; i < r.n; ++i) {
            const float w = r.hw(i);
            if (w < c) continue;
            dl.rect(r.cx - w, r.y(i) - 0.5f * t, c, t);
            dl.rect(r.cx + w - c, r.y(i) - 0.5f * t, c, t);
        }
    }
}

// C-01 ribs: one curved rib per row on a spine; the rib cage opens with the envelope.
void ribs(DrawList& dl, const Look& k, const Rows& r, float a) {
    int first = -1, last = -1;
    for (int i = 0; i < r.n; ++i) {
        if (r.hw(i) < kMinRow * r.reach) continue;
        if (first < 0) first = i;
        last = i;
    }
    if (first < 0) return;
    const float p = r.pitch;
    k.color(dl, k.acc(kAccent2), 0.7f * a);
    dl.line(r.cx, r.y(first) - 0.3f * p, r.cx, r.y(last) + 0.3f * p, maxf(k.hair * 1.5f, p * 0.2f));
    const float lw = maxf(k.hair * 1.2f, p * 0.26f);
    dl.set_glow(0.3f + 0.4f * k.surge);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccent) : k.acc(kAccentHot), (pass == 0 ? 0.92f : 1.0f) * a);
        for (int i = first; i <= last; ++i) {
            const float w = r.hw(i);
            if (w < kMinRow * r.reach) continue;
            if ((r.h(i) >= kHot) != (pass == 1)) continue;
            const float y = r.y(i);
            const float xy[14] = {r.cx - w, y + 0.42f * p, r.cx - 0.8f * w, y + 0.05f * p, r.cx - 0.4f * w, y - 0.18f * p,
                                  r.cx, y - 0.1f * p,
                                  r.cx + 0.4f * w, y - 0.18f * p, r.cx + 0.8f * w, y + 0.05f * p, r.cx + w, y + 0.42f * p};
            dl.polyline(lw * r.th(i), 7, xy);
        }
    }
    dl.set_glow(0.0f);
}

// C-02 papel picado: cut-paper flags with swallowtail ends and punched holes, in three festival colours.
// Body rows stay thin and calm so the row structure survives a loud master; the hit rows are taller,
// brighter and glow, so the travelling kick reads against them.
void flags(DrawList& dl, const Look& k, const Rows& r, float a) {
    const float p = r.pitch;
    static const int kCol[3] = {kAccent, kAccent2, kAccent3};
    for (int pass = 0; pass < 4; ++pass) {   // three colours, then hit rows
        const bool hot_pass = pass == 3;
        dl.set_glow(hot_pass ? 0.35f + 0.35f * k.surge : 0.0f);
        k.color(dl, hot_pass ? k.acc(kAccentHot) : k.acc(kCol[pass]), (hot_pass ? 1.0f : 0.62f) * a);
        for (int i = 0; i < r.n; ++i) {
            const float w = r.hw(i);
            if (w < kMinRow * r.reach) continue;
            const bool hot = r.h(i) >= kHot;
            if (!hot_pass ? (hot || i % 3 != pass) : !hot) continue;
            const float fl = k.reduced ? 0.0f : std::sin(k.time * 2.3f + static_cast<float>(i) * 0.8f) * k.a->sway * 0.08f * w;
            const float x0 = r.cx - w + fl, x1 = r.cx + w + fl;
            const float hh = hot ? minf(0.24f * p * r.th(i), 0.44f * p) : 0.22f * p;
            const float yt = r.y(i) - hh, yb = r.y(i) + hh, yc = r.y(i);
            const float notch = minf(0.45f * p, 0.4f * w);
            const float xy[12] = {x0, yt, x1, yt, x1 - notch, yc, x1, yb, x0, yb, x0 + notch, yc};
            dl.polygon(6, xy);
        }
    }
    dl.set_glow(0.0f);
    // punched diamonds on the hit rows only (the cut-paper detail where the eye goes)
    k.color(dl, kSlotVoid, 0.95f * a);
    const float d = 0.15f * p;
    for (int i = 0; i < r.n; ++i) {
        const float w = r.hw(i);
        if (w < 2.2f * p || r.h(i) < kHot) continue;
        const float fl = k.reduced ? 0.0f : std::sin(k.time * 2.3f + static_cast<float>(i) * 0.8f) * k.a->sway * 0.08f * w;
        const int holes = static_cast<int>((2.0f * w - 1.6f * p) / (1.6f * p));
        for (int j = 0; j < holes; ++j) {
            const float xc = r.cx + fl - 0.5f * static_cast<float>(holes - 1) * 1.6f * p + static_cast<float>(j) * 1.6f * p;
            const float yc = r.y(i);
            const float xy[8] = {xc, yc - d, xc + d, yc, xc, yc + d, xc - d, yc};
            dl.polygon(4, xy);
        }
    }
}

// C-03 talisman strips: paper rows with invented cinnabar marks, hanging from the top and swinging
// a little; a hit ignites the strip edge-first.
void strips(DrawList& dl, const Look& k, const Rows& r, float a) {
    const float p = r.pitch;
    const float swing = k.reduced ? 0.0f : std::sin(k.time * 1.25f) * k.a->sway * p * 2.2f;
    auto off = [&](int i) { return swing * static_cast<float>(i) / static_cast<float>(r.n); };
    k.color(dl, k.acc(kAccent2), (0.5f + 0.35f * k.surge) * a);
    for (int i = 0; i < r.n; ++i) {
        const float w = r.hw(i);
        if (w < kMinRow * r.reach) continue;
        dl.rect(r.cx - w + off(i), r.y(i) - 0.27f * p * r.th(i), 2.0f * w, 0.54f * p * r.th(i));
    }
    static const float kMarkW[3] = {0.72f, 0.42f, 0.58f};
    dl.set_glow(0.3f);
    k.color(dl, k.acc(kAccent), 0.95f * a);
    const float mh = maxf(k.hair * 1.4f, 0.2f * p);
    for (int i = 0; i < r.n; ++i) {
        const float w = r.hw(i);
        if (w < 1.2f * p) continue;
        const float mw = w * kMarkW[i % 3];
        dl.rect(r.cx - mw + off(i), r.y(i) - 0.5f * mh, 2.0f * mw, mh);
    }
    dl.set_glow(0.6f + 0.3f * k.surge);
    k.color(dl, k.acc(kAccentHot), a);
    for (int i = 0; i < r.n; ++i) {
        const float w = r.hw(i);
        if (w < kMinRow * r.reach || r.h(i) < kHot) continue;
        const float ew = maxf(k.hair * 1.5f, w * (0.1f + 0.25f * r.h(i)));
        dl.rect(r.cx - w + off(i), r.y(i) - 0.27f * p, ew, 0.54f * p);
        dl.rect(r.cx + w - ew + off(i), r.y(i) - 0.27f * p, ew, 0.54f * p);
    }
    dl.set_glow(0.0f);
}

// C-04 shide: a zigzag paper strip under a twisted rope; it sways, a hit turns rows vermilion.
void shide(DrawList& dl, const Look& k, const Rows& r, float a) {
    const float p = r.pitch;
    const float amp = 0.55f * p;
    auto zig = [&](float s) {   // triangle wave, period 4 rows
        const float f = s * 0.25f - std::floor(s * 0.25f);
        return (f < 0.5f ? 4.0f * f - 1.0f : 3.0f - 4.0f * f) * amp;
    };
    auto sway = [&](int i) {
        return k.reduced ? 0.0f : std::sin(k.time * 2.6f + static_cast<float>(i) * 0.22f) * k.a->sway * 0.35f * p;
    };
    // rope
    const float ry = r.area.y + 0.15f * p;
    const float rw = 0.5f * r.area.w * 0.86f;
    k.color(dl, k.acc(kAccent3), 0.75f * a);
    dl.line(r.cx - rw, ry, r.cx + rw, ry, maxf(k.hair * 1.5f, 0.28f * p));
    k.color(dl, kSlotVoid, 0.8f * a);
    for (float x = r.cx - rw; x < r.cx + rw; x += 0.7f * p) dl.line(x, ry - 0.14f * p, x + 0.3f * p, ry + 0.14f * p, k.hair);
    dl.set_glow(0.3f + 0.3f * k.surge);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccent3) : k.acc(kAccent), (pass == 0 ? 0.72f : 1.0f) * a);
        for (int i = 0; i < r.n; ++i) {
            const float w = r.hw(i);
            if (w < kMinRow * r.reach) continue;
            if ((r.h(i) >= kHot) != (pass == 1)) continue;
            const float s = static_cast<float>(i);
            const float o0 = zig(s) + sway(i), o1 = zig(s + 1.0f) + sway(i);
            const float hh = minf(0.3f * p * r.th(i), 0.48f * p);
            const float yt = r.y(i) - hh, yb = r.y(i) + hh;
            const float ww = w * 0.82f;
            const float xy[10] = {r.cx - ww + o0, yt, r.cx + ww + o0, yt, r.cx + ww + o1, yb, r.cx - ww + o1, yb,
                                  r.cx - ww + o0, yt};
            // unlit rows are paper outlines (hot ones in vermilion); only the attack front of a hit (heat rising
            // over the next older row) is filled, so a loud master whose heat stays high no longer reads as a
            // solid wing pegged at full (review #8). The row width is the envelope either way.
            const int older = i < r.n / 2 ? i - 1 : i + 1;   // history flows outward from the head row
            const float h_old = older >= 0 && older < r.n ? r.h(older) : 0.0f;
            if (pass == 1 && r.h(i) - h_old > 0.1f) dl.polygon(4, xy);
            else dl.polyline(maxf(k.hair * 1.2f, 0.12f * p), 5, xy);
        }
    }
    dl.set_glow(0.0f);
}

}  // namespace

float wing_reach(Rect area, const Look& k) {
    (void)k;
    return maxf(0.0f, 0.43f * area.w);
}

void wing(DrawList& dl, const Look& k, Rect area, const float* width, const float* heat, int rows, int side) {
    if (!width || rows <= 0 || !(area.w > 4.0f && area.h > 4.0f)) return;
    Rows r{area, area.h / static_cast<float>(rows), wing_reach(area, k), area.cx(), width, heat, rows};
    flat(dl, k, r, side, 1.0f - k.r2);
    const float a = k.r2;
    if (a <= 0.01f) return;
    switch (k.a->rail) {
        case kRailBones: ribs(dl, k, r, a); break;
        case kRailPapelPicado: flags(dl, k, r, a); break;
        case kRailTrigrams: strips(dl, k, r, a); break;
        case kRailShide: shide(dl, k, r, a); break;
        default: flat(dl, k, r, side, a); break;
    }
}

}  // namespace forms
}  // namespace grwave
