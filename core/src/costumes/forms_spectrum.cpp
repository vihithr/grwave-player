// Spectrum mount points: bar form, cap glyph, peak burst. The bar top is ALWAYS
// plot.bottom - band * plot.h, in every form and every state.
#include <cmath>

#include "costumes/forms.h"
#include "render/glyph.h"

namespace grwave {
namespace forms {

namespace {

constexpr float kMinBar = 0.004f;   // bands below this draw nothing

struct Metrics {
    Rect plot;
    BarGrid grid;
    float pitch;     // LED segment pitch (CSS px)
    int segs;
    float gap;
};

Metrics metrics(Rect plot, int count) {
    Metrics m;
    m.plot = plot;
    m.grid = bar_grid(plot, count);
    const float target = clampf(plot.h / 26.0f, 3.5f, 11.0f);
    int segs = static_cast<int>(plot.h / target);
    if (segs < 4) segs = 4;
    m.segs = segs;
    m.pitch = plot.h / static_cast<float>(segs);
    m.gap = maxf(1.0f, m.pitch * 0.28f);
    return m;
}

float top_of(const Metrics& m, float v) { return m.plot.bottom() - unit(v) * m.plot.h; }

// ---- neutral chassis form: exact-height LED segments -------------------------------------------

void bars_segments(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    if (alpha <= 0.002f) return;
    const float bw = m.grid.bar_w;
    const int zone1 = static_cast<int>(static_cast<float>(m.segs) * 0.68f);
    const int zone2 = static_cast<int>(static_cast<float>(m.segs) * 0.88f);
    const int zlo[3] = {0, zone1, zone2};
    const int zhi[3] = {zone1, zone2, m.segs};
    const int zslot[3] = {kSlotPrimary, kSlotSecondary, kSlotWarn};
    dl.set_glow(0.4f);
    for (int z = 0; z < 3; ++z) {
        k.color(dl, zslot[z], 0.97f * alpha);
        for (int b = 0; b < count; ++b) {
            const float v = unit(bands[b]);
            if (v < kMinBar) continue;
            const float y_top = top_of(m, v);
            const float x = m.grid.x(b, m.plot);
            for (int s = zlo[z]; s < zhi[z]; ++s) {
                const float y_hi = m.plot.bottom() - static_cast<float>(s + 1) * m.pitch + m.gap;
                const float y_lo = m.plot.bottom() - static_cast<float>(s) * m.pitch;
                const float a = maxf(y_hi, y_top);
                if (a >= y_lo) {
                    if (y_top >= y_lo) break;
                    continue;
                }
                dl.rect(x, a, bw, y_lo - a);
            }
        }
    }
    dl.set_glow(0.0f);
}

// AWAKE: the accent seeps into the top segment of every bar.
void bars_tint(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    if (alpha <= 0.01f) return;
    k.color(dl, k.acc(kAccent), 0.85f * alpha);
    dl.set_glow(0.5f);
    const float h = maxf(m.pitch - m.gap, 2.0f);
    for (int b = 0; b < count; ++b) {
        const float v = unit(bands[b]);
        if (v < kMinBar) continue;
        const float y_top = top_of(m, v);
        dl.rect(m.grid.x(b, m.plot), y_top, m.grid.bar_w, minf(h, m.plot.bottom() - y_top));
    }
    dl.set_glow(0.0f);
}

// ---- archetype bar forms -----------------------------------------------------------------------

float sway_x(const Look& k, int b, int i, float bar_w, float amount) {
    if (k.reduced) return 0.0f;
    return std::sin(k.time * 1.7f + static_cast<float>(b) * 0.5f + static_cast<float>(i) * 0.9f) * amount * bar_w;
}

// Curved ribs. The top rib's apex sits on the band value; ribs close toward the spine on a surge.
void bars_ribs(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    const float bw = m.grid.bar_w;
    const float rib_pitch = maxf(maxf(m.pitch * 1.15f, 3.5f), m.plot.h / 22.0f);
    const float lw = maxf(k.hair * 1.2f, rib_pitch * 0.26f);
    const float close = k.surge;
    const float half = 0.5f * bw * (1.0f - 0.35f * close);
    const float drop = rib_pitch * 0.62f * (1.0f - 0.55f * close);
    k.color(dl, k.acc(kAccent2), 0.55f * alpha);
    for (int b = 0; b < count; ++b) {   // spine
        const float v = unit(bands[b]);
        if (v < kMinBar) continue;
        const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
        dl.line(xc, top_of(m, v), xc, m.plot.bottom(), k.hair);
    }
    dl.set_glow(0.35f + 0.5f * close);
    for (int pass = 0; pass < 2; ++pass) {   // pass 0: body ribs, pass 1: the top rib in hot colour
        k.color(dl, pass == 0 ? k.acc(kAccent) : k.acc(kAccentHot), (pass == 0 ? 0.92f : 1.0f) * alpha);
        for (int b = 0; b < count; ++b) {
            const float v = unit(bands[b]);
            if (v < kMinBar) continue;
            const float y_top = top_of(m, v);
            const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
            for (int i = (pass == 0 ? 1 : 0); i < (pass == 0 ? 1000 : 1); ++i) {
                const float ay = y_top + 0.5f * lw + static_cast<float>(i) * rib_pitch;
                if (ay > m.plot.bottom() - 0.5f * lw) break;
                const float ly = minf(ay + drop, m.plot.bottom());
                const float sh = sway_x(k, b, i, bw, 0.10f * k.a->sway * k.r2);
                const float xy[10] = {xc - half + sh, ly,
                                      xc - 0.62f * half + sh, ay + 0.35f * (ly - ay),
                                      xc + sh, ay,
                                      xc + 0.62f * half + sh, ay + 0.35f * (ly - ay),
                                      xc + half + sh, ly};
                dl.polyline(lw, 5, xy);
            }
        }
    }
    dl.set_glow(0.0f);
}

// Marigold petal stack: the first petal's tip is on the band value.
void bars_petals(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    const float bw = m.grid.bar_w * 1.06f;
    const float ph = maxf(maxf(m.pitch * 1.9f, bw * 0.95f), m.plot.h / 12.0f);
    const float step = ph * 0.6f;
    for (int pass = 0; pass < 3; ++pass) {
        const int slot = pass == 0 ? k.acc(kAccent) : (pass == 1 ? k.acc(kAccent2) : k.acc(kAccentHot));
        k.color(dl, slot, (pass == 2 ? 1.0f : 0.78f) * alpha);
        dl.set_glow(pass == 2 ? 0.6f + 0.3f * k.surge : 0.3f);
        for (int b = 0; b < count; ++b) {
            const float v = unit(bands[b]);
            if (v < kMinBar) continue;
            const float y_top = top_of(m, v);
            const float xc = m.grid.x(b, m.plot) + 0.5f * m.grid.bar_w;
            for (int i = 0; i < 1000; ++i) {
                const float tip = y_top + static_cast<float>(i) * step;
                if (tip > m.plot.bottom() - 0.35f * ph) break;
                const int which = i == 0 ? 2 : (i % 2 == 1 ? 0 : 1);
                if (which != pass) continue;
                const float h = minf(ph, m.plot.bottom() - tip);
                const float sh = sway_x(k, b, i, bw, 0.14f * k.a->sway * k.r2);
                const float xy[8] = {xc + sh, tip, xc + 0.5f * bw + sh, tip + 0.4f * h,
                                     xc + sh, tip + h, xc - 0.5f * bw + sh, tip + 0.4f * h};
                dl.polygon(4, xy);
            }
        }
    }
    dl.set_glow(0.0f);
}

// Hanging paper strips with invented stroke marks; they ignite edge-first on a surge.
void bars_strips(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    const float bw = m.grid.bar_w * 0.9f;
    const float mark_pitch = maxf(maxf(m.pitch * 1.6f, 4.0f), m.plot.h / 24.0f);
    const float ignite = k.surge;
    // paper
    k.color(dl, k.acc(kAccent2), (0.42f + 0.4f * ignite) * alpha);
    for (int b = 0; b < count; ++b) {
        const float v = unit(bands[b]);
        if (v < kMinBar) continue;
        const float y_top = top_of(m, v);
        dl.rect(m.grid.x(b, m.plot) + 0.5f * (m.grid.bar_w - bw), y_top, bw, m.plot.bottom() - y_top);
    }
    // cinnabar marks: three stroke widths in rotation
    dl.set_glow(0.3f);
    k.color(dl, k.acc(kAccent), 0.95f * alpha);
    static const float kMarkW[3] = {0.72f, 0.42f, 0.58f};
    const float mark_h = maxf(k.hair * 1.4f, mark_pitch * 0.22f);
    for (int b = 0; b < count; ++b) {
        const float v = unit(bands[b]);
        if (v < kMinBar) continue;
        const float y_top = top_of(m, v);
        const float xc = m.grid.x(b, m.plot) + 0.5f * m.grid.bar_w;
        int i = 0;
        for (float y = y_top + mark_pitch * 0.5f; y < m.plot.bottom() - mark_h; y += mark_pitch, ++i) {
            const float w = bw * kMarkW[(i + b) % 3];
            dl.rect(xc - 0.5f * w, y, w, mark_h);
        }
    }
    // tab on the exact top, edge rails
    dl.set_glow(0.6f + 0.35f * ignite);
    k.color(dl, k.acc(kAccentHot), (0.85f + 0.15f * ignite) * alpha);
    for (int b = 0; b < count; ++b) {
        const float v = unit(bands[b]);
        if (v < kMinBar) continue;
        const float y_top = top_of(m, v);
        const float x = m.grid.x(b, m.plot) + 0.5f * (m.grid.bar_w - bw);
        dl.rect(x, y_top, bw, maxf(k.hair * 1.5f, 2.0f));
        if (ignite > 0.02f) {
            const float ew = maxf(k.hair, bw * 0.1f * (0.5f + ignite));
            dl.rect(x, y_top, ew, m.plot.bottom() - y_top);
            dl.rect(x + bw - ew, y_top, ew, m.plot.bottom() - y_top);
        }
    }
    dl.set_glow(0.0f);
}

// Rising hitodama wisps: a flame head whose tip is on the band value, a dotted tail below it.
void bars_wisps(DrawList& dl, const Look& k, const Metrics& m, const float* bands, int count, float alpha) {
    const float bw = m.grid.bar_w;
    const float scatter = 1.0f + 2.4f * k.surge * k.a->burst_spread;
    const float tier_size[3] = {bw * 0.30f, bw * 0.22f, bw * 0.15f};
    const float tier_alpha[3] = {0.85f, 0.55f, 0.3f};
    const float dot_pitch = maxf(maxf(m.pitch * 1.25f, 4.0f), m.plot.h / 30.0f);
    float xy[2 * 96];
    for (int tier = 0; tier < 3; ++tier) {
        k.color(dl, k.acc(kAccent2), tier_alpha[tier] * alpha * (1.0f - 0.35f * k.surge * static_cast<float>(tier)));
        dl.set_glow(0.55f);
        for (int b = 0; b < count; ++b) {
            const float v = unit(bands[b]);
            if (v < kMinBar) continue;
            const float y_top = top_of(m, v);
            const float len = m.plot.bottom() - y_top;
            const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
            int n = 0;
            for (int i = 1; i < 1000 && n < 96; ++i) {
                const float y = y_top + static_cast<float>(i) * dot_pitch;
                if (y > m.plot.bottom() - 0.5f * tier_size[tier]) break;
                const float f = (y - y_top) / maxf(len, 1.0f);   // 0 at the head, 1 at the foot
                const int t = f < 0.34f ? 0 : (f < 0.67f ? 1 : 2);
                if (t != tier) continue;
                const float wob = k.reduced ? 0.0f
                                            : std::sin(k.time * 3.1f + static_cast<float>(b) * 1.3f + y * 0.045f);
                xy[2 * n] = xc + wob * bw * (0.16f + 0.3f * k.a->sway * f) * scatter;
                xy[2 * n + 1] = y;
                ++n;
            }
            if (n > 0) dl.dots(tier_size[tier], n, xy);
        }
    }
    // heads
    dl.set_glow(0.8f + 0.2f * k.surge);
    for (int pass = 0; pass < 2; ++pass) {
        k.color(dl, pass == 0 ? k.acc(kAccent3) : k.acc(kAccentHot), (pass == 0 ? 0.95f : 1.0f) * alpha);
        for (int b = 0; b < count; ++b) {
            const float v = unit(bands[b]);
            if (v < kMinBar) continue;
            const float y_top = top_of(m, v);
            const float hh = minf(maxf(bw * 1.9f, 4.0f), m.plot.bottom() - y_top);
            const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
            const float wob = k.reduced ? 0.0f : std::sin(k.time * 4.3f + static_cast<float>(b) * 0.9f) * bw * 0.06f;
            if (pass == 0) {
                const float xs[12] = {xc + wob, y_top,
                                      xc + 0.30f * bw, y_top + 0.35f * hh,
                                      xc + 0.5f * bw, y_top + 0.75f * hh,
                                      xc, y_top + hh,
                                      xc - 0.5f * bw, y_top + 0.75f * hh,
                                      xc - 0.30f * bw, y_top + 0.35f * hh};
                dl.polygon(6, xs);
            } else {
                const float c = maxf(bw * 0.2f, 1.2f);
                dl.rect(xc - 0.5f * c, y_top + 0.5f * hh, c, c);
            }
        }
    }
    dl.set_glow(0.0f);
}

// ---- caps ------------------------------------------------------------------------------------

void caps(DrawList& dl, const Look& k, const Metrics& m, const float* bands, const float* peaks, int count) {
    const float bw = m.grid.bar_w;
    const float cap_h = clampf(m.pitch * 0.45f, 1.5f, 4.0f);
    const float tick_a = (1.0f - k.r2);
    if (tick_a > 0.01f) {   // thin tick, accent seeps in while AWAKE
        k.color(dl, kSlotInk, 0.9f * tick_a);
        for (int b = 0; b < count; ++b) {
            const float p = unit(peaks[b]);
            if (p < 0.015f) continue;
            dl.rect(m.grid.x(b, m.plot) + 0.08f * bw, m.plot.bottom() - p * m.plot.h - cap_h, bw * 0.84f, cap_h);
        }
        if (k.r1 > 0.01f) {
            k.color(dl, k.acc(kAccent), 0.9f * k.r1 * tick_a);
            for (int b = 0; b < count; ++b) {
                const float p = unit(peaks[b]);
                if (p < 0.015f) continue;
                dl.rect(m.grid.x(b, m.plot) + 0.08f * bw, m.plot.bottom() - p * m.plot.h - cap_h, bw * 0.84f, cap_h);
            }
        }
    }
    if (k.r2 <= 0.01f) return;
    const float gsz = clampf(bw * 1.3f, 8.0f, 28.0f) * (1.0f + 0.4f * k.surge);
    const float lw = maxf(k.hair, gsz * 0.065f);
    const bool use_glyph = k.a->cap_form == kCapGlyph && gsz >= 9.0f;
    if (!use_glyph) {   // too small for a glyph: accent tick
        k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
        for (int b = 0; b < count; ++b) {
            const float p = unit(peaks[b]);
            if (p < 0.015f) continue;
            dl.rect(m.grid.x(b, m.plot) + 0.08f * bw, m.plot.bottom() - p * m.plot.h - cap_h, bw * 0.84f, cap_h);
        }
        return;
    }
    // POSSESSED thins the glyph caps out: only held peaks (a peak standing clear of its bar that is
    // also a local maximum) keep the glyph; every other bar keeps a plain accent tick on its peak.
    auto glyph_cap = [&](int b) {
        if (k.surge < 0.05f) return true;
        const float p = unit(peaks[b]);
        const float held = p - unit(bands[b]);
        const float l = b > 0 ? unit(peaks[b - 1]) : 0.0f;
        const float r = b + 1 < count ? unit(peaks[b + 1]) : 0.0f;
        return held > 0.035f && p > 0.2f && p >= l && p >= r;
    };
    if (k.surge >= 0.05f) {
        k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
        for (int b = 0; b < count; ++b) {
            const float p = unit(peaks[b]);
            if (p < 0.015f || glyph_cap(b)) continue;
            dl.rect(m.grid.x(b, m.plot) + 0.08f * bw, m.plot.bottom() - p * m.plot.h - cap_h, bw * 0.84f, cap_h);
        }
    }
    // fill pass, then stroke pass
    k.color(dl, k.acc(kAccent), 0.26f * k.r2);
    for (int b = 0; b < count; ++b) {
        const float p = unit(peaks[b]);
        if (p < 0.015f || !glyph_cap(b)) continue;
        const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
        const glyph::Xform xf{xc - 0.5f * gsz, m.plot.bottom() - p * m.plot.h - gsz, gsz, 0};
        glyph::fill(dl, k.a->cap, xf);
    }
    dl.set_glow(0.55f + 0.4f * k.surge);
    k.color(dl, k.acc(kAccentHot), 0.98f * k.r2);
    for (int b = 0; b < count; ++b) {
        const float p = unit(peaks[b]);
        if (p < 0.015f || !glyph_cap(b)) continue;
        const float xc = m.grid.x(b, m.plot) + 0.5f * bw;
        const glyph::Xform xf{xc - 0.5f * gsz, m.plot.bottom() - p * m.plot.h - gsz, gsz, 0};
        glyph::stroke(dl, k.a->cap, xf, lw);
    }
    dl.set_glow(0.0f);
}

}  // namespace

BarGrid bar_grid(Rect plot, int count) {
    BarGrid g;
    g.slot_w = count > 0 ? plot.w / static_cast<float>(count) : plot.w;
    g.bar_w = g.slot_w * 0.74f;
    return g;
}

void burst(DrawList& dl, const Look& k, Rect plot, const float* peaks, int count) {
    if (k.surge < 0.03f || k.reduced) return;
    const Metrics m = metrics(plot, count);
    const float spread = k.a->burst_spread * k.surge * plot.h * 0.3f;
    const float size = clampf(m.grid.bar_w * 0.22f, 1.5f, 5.0f);
    const int per = 3;
    float xy[2 * 3 * 48];
    // Three colour passes keep this to three DOTS-batches per 48 bars.
    for (int pass = 0; pass < 3; ++pass) {
        k.color(dl, k.acc(pass == 0 ? kAccent : (pass == 1 ? kAccent2 : kAccentHot)), 0.9f * k.surge);
        dl.set_glow(0.7f);
        int n = 0;
        for (int b = 0; b < count && n + per <= 3 * 48; ++b) {
            const float p = unit(peaks[b]);
            if (p < 0.03f) continue;
            const float xc = m.grid.x(b, plot) + 0.5f * m.grid.bar_w;
            const float yc = plot.bottom() - p * plot.h;
            for (int i = 0; i < per; ++i) {
                if ((i + b) % 3 != pass) continue;   // one particle per cap in each pass
                const unsigned seed = static_cast<unsigned>(b * 31 + i * 7 + 5);
                const float ph = std::fmod(k.time * 0.9f + hash01(seed), 1.0f);
                const float side = hash01(seed + 101u) * 2.0f - 1.0f;
                float x, y;
                switch (k.a->bar) {
                    case kBarPetals:   // shower: fall past the bars
                        x = xc + side * m.grid.bar_w * 0.9f + std::sin(ph * 6.0f + static_cast<float>(b)) * m.grid.bar_w * 0.4f;
                        y = yc + ph * spread * 2.0f;
                        break;
                    case kBarWisps:    // scatter sideways and up
                        x = xc + side * ph * spread * 1.4f;
                        y = yc - ph * spread * 0.6f;
                        break;
                    case kBarStrips:   // sparks off the burning top edge
                        x = xc + side * m.grid.bar_w * 0.5f;
                        y = yc - ph * spread * 1.1f;
                        break;
                    default:           // ribs: dust shaken off the cage
                        x = xc + side * (0.5f + ph) * m.grid.bar_w;
                        y = yc - ph * spread * 0.5f;
                        break;
                }
                if (y < plot.y || y > plot.bottom() || x < plot.x || x > plot.right()) continue;
                xy[2 * n] = x;
                xy[2 * n + 1] = y;
                ++n;
            }
        }
        if (n > 0) dl.dots(size, n, xy);
    }
    dl.set_glow(0.0f);
}

void spectrum(DrawList& dl, const Look& k, Rect plot, const float* bands, const float* peaks, int count) {
    if (!(plot.w > 4.0f && plot.h > 4.0f) || count <= 0) return;
    const Metrics m = metrics(plot, count);

    // unlit LED bodies
    dl.set_color(kSlotGrid, 0.55f * k.alpha);
    for (int b = 0; b < count; ++b) dl.rect(m.grid.x(b, plot), plot.y, m.grid.bar_w, plot.h);

    bars_segments(dl, k, m, bands, count, 1.0f - k.r2);
    bars_tint(dl, k, m, bands, count, k.r1 * (1.0f - k.r2));
    if (k.r2 > 0.01f) {
        switch (k.a->bar) {
            case kBarRibs: bars_ribs(dl, k, m, bands, count, k.r2); break;
            case kBarPetals: bars_petals(dl, k, m, bands, count, k.r2); break;
            case kBarStrips: bars_strips(dl, k, m, bands, count, k.r2); break;
            case kBarWisps: bars_wisps(dl, k, m, bands, count, k.r2); break;
            default: bars_segments(dl, k, m, bands, count, k.r2); break;
        }
    }
    caps(dl, k, m, bands, peaks, count);
    burst(dl, k, plot, peaks, count);
}

}  // namespace forms
}  // namespace grwave
