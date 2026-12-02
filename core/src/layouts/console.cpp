// Console layout: a haunted rack unit. Bezel with four screws, a header strip with lamps,
// a CRT spectrum with segmented LED bars and candle peak caps, twin segmented VU columns,
// a dual-trace phosphor oscilloscope and a recessed readout window.
//
// Text y coordinates are alphabetic baselines (canvas default).
#include "layouts/console.h"

#include <cmath>

#include "render/text_format.h"
#include "render/theme_slots.h"

namespace grwave {
namespace console {

namespace {

constexpr float kTau = 6.28318531f;
constexpr float kMonoAdvance = 0.62f;     // approx glyph advance / font size
constexpr float kDisplayAdvance = 0.66f;
constexpr float kBaseline = 0.36f;        // baseline offset from visual centre / font size

// "GRʷAVE · HAUNTED AUDIO CONSOLE" (U+02B7, U+00B7)
constexpr char kHeader[] = "GR\xCA\xB7" "AVE \xC2\xB7 HAUNTED AUDIO CONSOLE";
constexpr int kHeaderCodepoints = 30;
constexpr char kSummon[] = "NOW SUMMONING: ";

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float minf(float a, float b) { return a < b ? a : b; }
float maxf(float a, float b) { return a > b ? a : b; }

struct Style {
    float s;        // global scale (1 ~ 1000 px wide face)
    float hair;     // one device pixel in CSS px
    float lit;      // base alpha for emitted light, includes the energy-tied flicker
    float noise;    // -1..1 haunt noise, 0 when reduced motion
};

// Deterministic, smooth-ish flicker from the ambient clock.
float haunt_noise(float t) {
    return 0.5f * std::sin(t * 23.1f) + 0.3f * std::sin(t * 7.7f + 1.3f) + 0.2f * std::sin(t * 61.3f + 0.4f);
}

float baseline(float centre_y, float size) { return centre_y + size * kBaseline; }

// ---------------------------------------------------------------- hardware bits

void screw(DrawList& dl, float cx, float cy, float r, float angle, const Style& st) {
    dl.set_color(kSlotBg, 0.7f);
    dl.arc(cx + r * 0.12f, cy + r * 0.18f, r * 1.12f, 0.0f, kTau, 0.0f);   // drop shadow
    dl.set_color(kSlotInkDim, 0.85f);
    dl.arc(cx, cy, r, 0.0f, kTau, 0.0f);
    dl.set_color(kSlotBezel, 1.0f);
    dl.arc(cx, cy, r * 0.78f, 0.0f, kTau, 0.0f);
    dl.set_color(kSlotInk, 0.18f);
    dl.arc(cx, cy, r * 0.92f, kTau * 0.55f, kTau * 0.8f, maxf(st.hair, r * 0.12f));  // rim highlight
    const float dx = std::cos(angle) * r * 0.7f;
    const float dy = std::sin(angle) * r * 0.7f;
    dl.set_color(kSlotBg, 0.9f);
    dl.line(cx - dx, cy - dy, cx + dx, cy + dy, maxf(1.0f, r * 0.26f));
}

void lamp(DrawList& dl, float cx, float cy, float r, bool lit, int slot, const Style& st) {
    dl.set_color(kSlotBg, 0.9f);
    dl.arc(cx, cy, r * 1.45f, 0.0f, kTau, 0.0f);          // bezel well
    dl.set_color(kSlotInkDim, 0.55f);
    dl.arc(cx, cy, r * 1.3f, 0.0f, kTau, maxf(st.hair, r * 0.18f));
    if (lit) {
        dl.set_glow(0.95f);
        dl.set_color(slot, st.lit);
        dl.arc(cx, cy, r, 0.0f, kTau, 0.0f);
        dl.set_glow(0.0f);
        dl.set_color(kSlotInk, 0.55f);
        dl.arc(cx - r * 0.3f, cy - r * 0.32f, r * 0.32f, 0.0f, kTau, 0.0f);  // lens hotspot
    } else {
        dl.set_color(kSlotGrid, 1.0f);
        dl.arc(cx, cy, r, 0.0f, kTau, 0.0f);
        dl.set_color(kSlotInkDim, 0.25f);
        dl.arc(cx - r * 0.3f, cy - r * 0.32f, r * 0.3f, 0.0f, kTau, 0.0f);
    }
}

void bezel(DrawList& dl, Rect b, Rect panel, float outer_r, float inner_r, const Style& st) {
    dl.set_color(kSlotBezel, 1.0f);
    dl.round_rect(b.x, b.y, b.w, b.h, outer_r, 0.0f);
    dl.set_color(kSlotInk, 0.08f);
    dl.round_rect(b.x + 0.5f, b.y + 0.5f, b.w - 1.0f, b.h - 1.0f, outer_r, 1.0f);   // top-lit edge

    dl.set_color(kSlotPanel, 1.0f);
    dl.round_rect(panel.x, panel.y, panel.w, panel.h, inner_r, 0.0f);
    // Light falling from above onto the faceplate.
    dl.linear_gradient_rect(panel.x, panel.y + inner_r, panel.w, panel.h * 0.32f, kSlotBezel, kSlotPanel, 0.65f);

    // Brushed metal: faint, irregular horizontal strokes.
    const float pitch = maxf(3.0f, 3.5f * st.s);
    const float x0 = panel.x + inner_r;
    const float x1 = panel.right() - inner_r;
    dl.set_color(kSlotInk, 0.025f);
    int i = 0;
    for (float y = panel.y + inner_r; y < panel.bottom() - inner_r; y += pitch, ++i) {
        const unsigned h = static_cast<unsigned>(i) * 2654435761u;
        const float jitter = static_cast<float>((h >> 24) & 0xFF) / 255.0f;
        const float len = (x1 - x0) * (0.55f + 0.45f * jitter);
        const float start = x0 + (x1 - x0 - len) * static_cast<float>((h >> 16) & 0xFF) / 255.0f;
        dl.line(start, y, start + len, y, st.hair);
    }
    dl.set_color(kSlotBg, 0.85f);
    dl.round_rect(panel.x, panel.y, panel.w, panel.h, inner_r, maxf(1.0f, 1.5f * st.s));  // seam
}

// CRT / LED window: dark glass with a recessed frame.
void screen_base(DrawList& dl, Rect r, float radius, const Style& st) {
    dl.set_color(kSlotBg, 1.0f);
    dl.round_rect(r.x - 2.0f * st.s, r.y - 2.0f * st.s, r.w + 4.0f * st.s, r.h + 4.0f * st.s, radius + 2.0f * st.s, 0.0f);
    dl.set_color(kSlotScreen, 1.0f);
    dl.round_rect(r.x, r.y, r.w, r.h, radius, 0.0f);
    dl.linear_gradient_rect(r.x, r.y + radius, r.w, r.h - 2.0f * radius, kSlotScreen, kSlotGrid, 0.18f);
}

void screen_overlay(DrawList& dl, Rect r, float radius, const Frame& f, const Style& st) {
    dl.set_glow(0.0f);
    // Static scanlines.
    const float pitch = maxf(3.0f, 3.0f * st.s);
    dl.set_color(kSlotBg, 0.24f);
    for (float y = r.y + pitch * 0.5f; y < r.bottom() - 1.0f; y += pitch)
        dl.line(r.x + 1.0f, y, r.right() - 1.0f, y, maxf(st.hair, pitch * 0.33f));

    if (!f.reduced_motion) {
        // Slow rolling refresh band, brighter with signal.
        const float band_h = r.h * 0.14f;
        const float pos = std::fmod(f.time_s * 0.09f, 1.0f) * (r.h + band_h) - band_h;
        float y0 = r.y + pos;
        float y1 = y0 + band_h;
        if (y0 < r.y) y0 = r.y;
        if (y1 > r.bottom()) y1 = r.bottom();
        if (y1 - y0 > 0.5f)
            dl.linear_gradient_rect(r.x, y0, r.w, y1 - y0, kSlotScreen, kSlotGlow, 0.025f + 0.04f * f.energy);
        // Energy-tied flicker wash.
        dl.set_color(kSlotGlow, clampf(0.018f * f.energy * (1.0f + st.noise), 0.0f, 0.05f));
        dl.rect(r.x, r.y, r.w, r.h);
    }
    // Curved-glass reflection on the upper part.
    dl.linear_gradient_rect(r.x + radius, r.y + 1.0f, r.w - 2.0f * radius, r.h * 0.3f, kSlotInk, kSlotScreen, 0.05f);
    dl.set_color(kSlotInkDim, 0.35f);
    dl.round_rect(r.x, r.y, r.w, r.h, radius, maxf(1.0f, st.s));
}

void screen_label(DrawList& dl, float x, float y, float size, int slot, const char* s, int align = kAlignLeft) {
    dl.set_color(slot, 0.8f);
    dl.text(x, y, size, align, kFontMono, s);
}

// ---------------------------------------------------------------- header + readout

void header(DrawList& dl, Rect h, const Frame& f, const Style& st) {
    const float label = clampf(h.h * 0.3f, 8.0f, 14.0f);
    const float lr = label * 0.42f;
    const float gap = label * 0.7f;
    const float cy = h.y + h.h * 0.5f;

    // Lamps, right to left: SIGNAL then PWR.
    float x = h.right();
    dl.set_color(kSlotInkDim, 1.0f);
    dl.text(x, baseline(cy, label), label, kAlignRight, kFontMono, "SIGNAL");
    x -= 6 * kMonoAdvance * label + gap * 0.6f + lr;
    lamp(dl, x, cy, lr, f.signal, kSlotWarn, st);
    x -= lr + gap * 1.6f;
    dl.set_color(kSlotInkDim, 1.0f);
    dl.text(x, baseline(cy, label), label, kAlignRight, kFontMono, "PWR");
    x -= 3 * kMonoAdvance * label + gap * 0.6f + lr;
    lamp(dl, x, cy, lr, true, kSlotPrimary, st);
    const float lamps_left = x - lr * 1.5f;

    const float avail = lamps_left - h.x - gap;
    const float size = clampf(minf(h.h * 0.5f, avail / (kHeaderCodepoints * kDisplayAdvance)), 6.0f, 40.0f);
    dl.set_glow(0.3f);
    dl.set_color(kSlotInk, 0.92f);
    dl.text(h.x, baseline(cy, size), size, kAlignLeft, kFontDisplay, kHeader);
    dl.set_glow(0.0f);

    // Engraved rule under the strip.
    dl.set_color(kSlotBg, 0.8f);
    dl.line(h.x, h.bottom(), h.right(), h.bottom(), maxf(1.0f, st.s));
    dl.set_color(kSlotInk, 0.06f);
    dl.line(h.x, h.bottom() + maxf(1.0f, st.s), h.right(), h.bottom() + maxf(1.0f, st.s), st.hair);
}

void readout(DrawList& dl, Rect r, const Frame& f, const Style& st) {
    const float radius = 4.0f * st.s;
    screen_base(dl, r, radius, st);
    // Fit the prefix, the clock and at least ~10 title characters on one line.
    const float fit = (r.w * 0.92f) / ((static_cast<float>(sizeof(kSummon) - 1) + 13.0f + 10.0f) * kMonoAdvance + 1.6f);
    const float size = clampf(minf(r.h * 0.44f, fit), 7.0f, 22.0f);
    const float pad = size * 0.8f;
    const float cy = r.y + r.h * 0.5f;

    char tbuf[32];
    TextBuf t{tbuf, static_cast<int>(sizeof(tbuf)), 0};
    t.append_mmss(f.position_s);
    t.append(" / ");
    t.append_mmss(f.duration_s);
    const float time_w = static_cast<float>(utf8_codepoints(t.data, t.len)) * kMonoAdvance * size;

    char nbuf[kTitleCapacity + 32];
    TextBuf n{nbuf, static_cast<int>(sizeof(nbuf)), 0};
    n.append(kSummon);
    const int max_cp = static_cast<int>((r.w - 2.0f * pad - time_w - size) / (kMonoAdvance * size));
    const int title_cp = max_cp - static_cast<int>(sizeof(kSummon) - 1);
    if (f.title_len > 0 && title_cp > 0)
        n.append_utf8_clipped(f.title, f.title_len, title_cp);
    else if (title_cp > 0)
        n.append("\xE2\x80\x94");  // em dash: nothing summoned yet

    dl.set_glow(0.45f);
    dl.set_color(kSlotPrimary, st.lit);
    if (title_cp > 0) dl.text(r.x + pad, baseline(cy, size), size, kAlignLeft, kFontMono, n.data, n.len);
    dl.text(r.right() - pad, baseline(cy, size), size, kAlignRight, kFontMono, t.data, t.len);
    dl.set_glow(0.0f);
    screen_overlay(dl, r, radius, f, st);
}

// ---------------------------------------------------------------- spectrum

float freq_to_x(float hz, float lo, float hi, Rect plot) {
    return plot.x + plot.w * std::log(hz / lo) / std::log(hi / lo);
}

void spectrum(DrawList& dl, Rect r, const Frame& f, const Style& st) {
    const float radius = 6.0f * st.s;
    screen_base(dl, r, radius, st);

    const float lbl = clampf(9.5f * st.s, 7.5f, 13.0f);
    const float pad_x = clampf(10.0f * st.s, 5.0f, 18.0f);
    const Rect plot{r.x + pad_x, r.y + lbl * 2.2f, r.w - 2.0f * pad_x, r.h - lbl * 2.2f - lbl * 1.9f};
    if (plot.w < 20.0f || plot.h < 12.0f) {
        screen_overlay(dl, r, radius, f, st);
        return;
    }

    // Graticule: dB rows and decade columns.
    dl.set_color(kSlotGrid, 0.9f);
    for (float db = -12.0f; db > f.db_floor; db -= 12.0f) {
        const float y = plot.bottom() - plot.h * (db - f.db_floor) / -f.db_floor;
        dl.line(plot.x, y, plot.right(), y, st.hair);
    }
    static const float kMarks[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
    static const char* const kMarkText[] = {"50", "100", "200", "500", "1k", "2k", "5k", "10k"};
    const bool dense = plot.w > 420.0f;
    for (int i = 0; i < 8; ++i) {
        if (!dense && (i % 3) != 1) continue;  // 100, 1k, 10k on small screens
        if (kMarks[i] <= f.band_lo_hz || kMarks[i] >= f.band_hi_hz) continue;
        const float x = freq_to_x(kMarks[i], f.band_lo_hz, f.band_hi_hz, plot);
        dl.set_color(kSlotGrid, 0.9f);
        dl.line(x, plot.y, x, plot.bottom(), st.hair);
        dl.set_color(kSlotInkDim, 0.9f);
        dl.text(x, plot.bottom() + lbl * 1.35f, lbl, kAlignCenter, kFontMono, kMarkText[i]);
    }
    screen_label(dl, r.x + pad_x, r.y + lbl * 1.45f, lbl, kSlotInkDim, "SPECTRAL ANALYZER  43 BANDS");
    screen_label(dl, r.right() - pad_x, r.y + lbl * 1.45f, lbl, kSlotInkDim, "dB", kAlignRight);

    const float slot_w = plot.w / kBandCount;
    const float bar_w = slot_w * 0.74f;
    const float pitch_target = clampf(plot.h / 26.0f, 3.5f, 11.0f);
    int segs = static_cast<int>(plot.h / pitch_target);
    if (segs < 4) segs = 4;
    const float pitch = plot.h / static_cast<float>(segs);
    const int zone1 = static_cast<int>(segs * 0.68f);
    const int zone2 = static_cast<int>(segs * 0.88f);

    // Unlit LED bodies.
    dl.set_color(kSlotGrid, 0.55f);
    for (int b = 0; b < kBandCount; ++b)
        dl.rect(plot.x + b * slot_w + (slot_w - bar_w) * 0.5f, plot.y, bar_w, plot.h);

    // Lit segments, batched by colour zone.
    const int zone_lo[3] = {0, zone1, zone2};
    const int zone_hi[3] = {zone1, zone2, segs};
    const int zone_slot[3] = {kSlotPrimary, kSlotSecondary, kSlotWarn};
    dl.set_glow(0.45f);
    for (int z = 0; z < 3; ++z) {
        dl.set_color(zone_slot[z], st.lit);
        for (int b = 0; b < kBandCount; ++b) {
            const int lit = static_cast<int>(clampf(f.bands[b], 0.0f, 1.0f) * segs + 0.5f);
            const int a = zone_lo[z];
            const int e = lit < zone_hi[z] ? lit : zone_hi[z];
            if (e <= a) continue;
            const float x = plot.x + b * slot_w + (slot_w - bar_w) * 0.5f;
            dl.rect(x, plot.bottom() - e * pitch, bar_w, (e - a) * pitch);
        }
    }
    dl.set_glow(0.0f);
    // Segment gaps cut every bar at once.
    dl.set_color(kSlotScreen, 1.0f);
    const float gap = maxf(1.0f, pitch * 0.3f);
    for (int k = 1; k < segs; ++k) {
        const float y = plot.bottom() - k * pitch;
        dl.line(plot.x, y, plot.right(), y, gap);
    }

    // Ghost afterimages: earlier band shapes drift upward and fade.
    if (!f.reduced_motion && f.ghosts) {
        float xy[kBandCount * 2];
        dl.set_glow(0.35f);
        for (int g = 0; g < kGhostSlots; ++g) {
            const Ghost& gh = f.ghosts[g];
            if (!gh.live || gh.age >= f.ghost_life_s) continue;
            const float life = 1.0f - gh.age / f.ghost_life_s;
            const float lift = gh.age * plot.h * 0.45f;
            for (int b = 0; b < kBandCount; ++b) {
                xy[2 * b] = plot.x + (b + 0.5f) * slot_w;
                xy[2 * b + 1] = maxf(plot.y, plot.bottom() - gh.bands[b] * plot.h - lift);
            }
            dl.set_color(kSlotGlow, 0.3f * life * life);
            dl.polyline(maxf(1.0f, 1.4f * st.s), kBandCount, xy);
        }
        dl.set_glow(0.0f);
    }

    // Peak caps as little candles: wax cap plus a flame that gutters with the music.
    const float cap_h = clampf(pitch * 0.45f, 1.5f, 4.0f);
    dl.set_color(kSlotInk, 0.9f);
    for (int b = 0; b < kBandCount; ++b) {
        const float p = f.peaks[b];
        if (p < 0.015f) continue;
        const float x = plot.x + b * slot_w + slot_w * 0.5f;
        const float y = plot.bottom() - clampf(p, 0.0f, 1.0f) * plot.h;
        dl.rect(x - bar_w * 0.42f, y - cap_h, bar_w * 0.84f, cap_h);
    }
    const float flame_r = clampf(bar_w * 0.22f, 1.2f, 5.5f);
    for (int pass = 0; pass < 3; ++pass) {
        dl.set_glow(pass == 2 ? 0.0f : 1.0f);
        for (int b = 0; b < kBandCount; ++b) {
            const float p = f.peaks[b];
            if (p < 0.015f) continue;
            const float strength = clampf(p * 5.0f, 0.0f, 1.0f);   // candles snuff out near the floor
            const float wobble = f.reduced_motion
                                     ? 0.0f
                                     : 0.22f * std::sin(f.time_s * 12.7f + b * 2.31f) *
                                           std::sin(f.time_s * 5.3f + b * 0.77f);
            const float fr = flame_r * (0.6f + 0.4f * strength) * (1.0f + wobble);
            const float x = plot.x + b * slot_w + slot_w * 0.5f + wobble * fr * 0.6f;
            const float base = plot.bottom() - clampf(p, 0.0f, 1.0f) * plot.h - cap_h;
            if (pass == 0) {
                dl.set_color(kSlotGlow, 0.75f * strength * st.lit);
                dl.arc(x, base - fr * 1.05f, fr, 0.0f, kTau, 0.0f);
            } else if (pass == 1) {
                dl.set_color(kSlotSecondary, 0.65f * strength * st.lit);
                dl.arc(x, base - fr * 2.0f, fr * 0.55f, 0.0f, kTau, 0.0f);   // flame tip
            } else {
                dl.set_color(kSlotInk, 0.9f * strength);
                dl.arc(x, base - fr * 0.95f, fr * 0.42f, 0.0f, kTau, 0.0f);  // hot core
            }
        }
    }
    dl.set_glow(0.0f);
    screen_overlay(dl, r, radius, f, st);
}

// ---------------------------------------------------------------- VU meters

// Segmented LED strip. vertical: fills bottom -> top, else left -> right.
void led_strip(DrawList& dl, Rect r, bool vertical, float value, float peak, float pitch_target,
               const Style& st) {
    const float len = vertical ? r.h : r.w;
    if (len < 4.0f) return;
    int segs = static_cast<int>(len / pitch_target);
    if (segs < 4) segs = 4;
    const float pitch = len / static_cast<float>(segs);
    const int zone1 = static_cast<int>(segs * 0.72f);
    const int zone2 = static_cast<int>(segs * 0.9f);
    const int lit = static_cast<int>(clampf(value, 0.0f, 1.0f) * segs + 0.5f);

    dl.set_color(kSlotGrid, 0.6f);
    dl.rect(r.x, r.y, r.w, r.h);

    const int lo[3] = {0, zone1, zone2};
    const int hi[3] = {zone1, zone2, segs};
    const int slot[3] = {kSlotPrimary, kSlotSecondary, kSlotWarn};
    dl.set_glow(0.5f);
    for (int z = 0; z < 3; ++z) {
        const int e = lit < hi[z] ? lit : hi[z];
        if (e <= lo[z]) continue;
        dl.set_color(slot[z], st.lit);
        if (vertical)
            dl.rect(r.x, r.bottom() - e * pitch, r.w, (e - lo[z]) * pitch);
        else
            dl.rect(r.x + lo[z] * pitch, r.y, (e - lo[z]) * pitch, r.h);
    }
    dl.set_glow(0.0f);
    dl.set_color(kSlotScreen, 1.0f);
    const float gap = maxf(1.0f, pitch * 0.28f);
    for (int k = 1; k < segs; ++k) {
        if (vertical) {
            const float y = r.bottom() - k * pitch;
            dl.line(r.x, y, r.right(), y, gap);
        } else {
            const float x = r.x + k * pitch;
            dl.line(x, r.y, x, r.bottom(), gap);
        }
    }
    if (peak > 0.01f) {
        const float p = clampf(peak, 0.0f, 1.0f);
        const float th = maxf(2.0f, pitch * 0.5f);
        dl.set_glow(0.8f);
        dl.set_color(p > 0.9f ? kSlotWarn : kSlotInk, 0.95f);
        if (vertical)
            dl.rect(r.x - 1.0f, r.bottom() - p * len, r.w + 2.0f, th);
        else
            dl.rect(r.x + p * len - th, r.y - 1.0f, th, r.h + 2.0f);
        dl.set_glow(0.0f);
    }
}

// dB scale ticks along a meter: 0, -6, -12, -20, -30, -40.
float level_pos(float db, float floor_db) { return clampf((db - floor_db) / -floor_db, 0.0f, 1.0f); }

void vu_column(DrawList& dl, Rect r, const Frame& f, int ch, const char* label, const Style& st) {
    const float radius = 4.0f * st.s;
    screen_base(dl, r, radius, st);
    const float lbl = clampf(r.w * 0.28f, 8.0f, 14.0f);
    const float pad = clampf(r.w * 0.22f, 4.0f, 14.0f);
    const Rect strip{r.x + pad, r.y + lbl * 2.0f, r.w - 2.0f * pad, r.h - lbl * 3.4f};
    dl.set_glow(0.3f);
    dl.set_color(ch == 0 ? kSlotPrimary : kSlotSecondary, 0.9f);
    dl.text(r.x + r.w * 0.5f, r.y + lbl * 1.45f, lbl, kAlignCenter, kFontDisplay, label);
    dl.set_glow(0.0f);

    static const float kTicks[] = {0.0f, -6.0f, -12.0f, -20.0f, -30.0f, -40.0f};
    dl.set_color(kSlotInkDim, 0.8f);
    for (float db : kTicks) {
        const float y = strip.bottom() - level_pos(db, f.level_db_floor) * strip.h;
        dl.line(r.x + pad * 0.25f, y, strip.x - 1.5f, y, st.hair);
        dl.line(strip.right() + 1.5f, y, r.right() - pad * 0.25f, y, st.hair);
    }
    led_strip(dl, strip, true, f.levels[ch], f.levels[2 + ch], clampf(strip.h / 30.0f, 3.5f, 9.0f), st);

    // dB readout under the strip, like a tiny nixie window.
    char buf[16];
    TextBuf t{buf, static_cast<int>(sizeof(buf)), 0};
    const float db = f.level_db_floor + f.levels[ch] * -f.level_db_floor;
    if (f.levels[ch] <= 0.001f) {
        t.append("-\xE2\x88\x9E");  // minus infinity
    } else {
        const int idb = static_cast<int>(db - 0.5f);
        if (idb < 0) t.append("-");
        t.append_uint(static_cast<unsigned>(idb < 0 ? -idb : idb), 1);
    }
    const float size = clampf(r.w * 0.24f, 7.0f, 13.0f);
    dl.set_color(kSlotInkDim, 0.95f);
    dl.text(r.x + r.w * 0.5f, r.bottom() - lbl * 0.55f, size, kAlignCenter, kFontMono, t.data, t.len);
    screen_overlay(dl, r, radius, f, st);
}

void vu_rows(DrawList& dl, Rect r, const Frame& f, const Style& st) {
    const float radius = 4.0f * st.s;
    screen_base(dl, r, radius, st);
    const float row_h = r.h / 2.0f;
    const float lbl = clampf(row_h * 0.5f, 8.0f, 13.0f);
    const float pad = clampf(row_h * 0.25f, 3.0f, 8.0f);
    const char* labels[2] = {"L", "R"};
    for (int ch = 0; ch < 2; ++ch) {
        const float y = r.y + ch * row_h;
        dl.set_glow(0.3f);
        dl.set_color(ch == 0 ? kSlotPrimary : kSlotSecondary, 0.9f);
        dl.text(r.x + pad + lbl * 0.4f, baseline(y + row_h * 0.5f, lbl), lbl, kAlignCenter, kFontDisplay, labels[ch]);
        dl.set_glow(0.0f);
        const Rect strip{r.x + pad * 2.0f + lbl, y + pad, r.w - pad * 3.0f - lbl, row_h - 2.0f * pad};
        led_strip(dl, strip, false, f.levels[ch], f.levels[2 + ch], clampf(strip.w / 40.0f, 3.5f, 9.0f), st);
    }
    screen_overlay(dl, r, radius, f, st);
}

// ---------------------------------------------------------------- oscilloscope

void scope(DrawList& dl, Rect r, const Frame& f, const Style& st) {
    const float radius = 6.0f * st.s;
    screen_base(dl, r, radius, st);
    const float lbl = clampf(9.5f * st.s, 7.5f, 13.0f);
    const float pad = clampf(10.0f * st.s, 5.0f, 18.0f);
    const Rect plot{r.x + pad, r.y + pad, r.w - 2.0f * pad, r.h - 2.0f * pad};
    if (plot.w < 20.0f || plot.h < 10.0f) {
        screen_overlay(dl, r, radius, f, st);
        return;
    }

    // Graticule 10 x 8 with minor ticks on the centre axes.
    dl.set_color(kSlotGrid, 0.85f);
    for (int i = 1; i < 10; ++i) {
        const float x = plot.x + plot.w * i / 10.0f;
        dl.line(x, plot.y, x, plot.bottom(), st.hair);
    }
    for (int i = 1; i < 8; ++i) {
        const float y = plot.y + plot.h * i / 8.0f;
        dl.line(plot.x, y, plot.right(), y, st.hair);
    }
    dl.set_color(kSlotInkDim, 0.45f);
    const float cx = plot.x + plot.w * 0.5f;
    const float cy = plot.y + plot.h * 0.5f;
    const float tick = maxf(2.0f, 3.0f * st.s);
    for (int i = 1; i < 50; ++i) {
        const float x = plot.x + plot.w * i / 50.0f;
        dl.line(x, cy - tick, x, cy + tick, st.hair);
    }
    for (int i = 1; i < 40; ++i) {
        const float y = plot.y + plot.h * i / 40.0f;
        dl.line(cx - tick, y, cx + tick, y, st.hair);
    }

    // Dual trace: CH1 (L) upper half, CH2 (R) lower half, with phosphor persistence.
    const ScopeTraces& tr = *f.scope;
    const float amp = plot.h * 0.22f;
    const float centre[2] = {plot.y + plot.h * 0.27f, plot.y + plot.h * 0.73f};
    const int slot[2] = {kSlotPrimary, kSlotSecondary};
    static const float kTrailAlpha[kScopeTrail] = {0.32f, 0.18f, 0.08f};
    float xy[kScopePoints * 2];
    const float dx = plot.w / static_cast<float>(kScopePoints - 1);
    const int frames = tr.valid > 0 ? tr.valid : 1;
    for (int age = frames - 1; age >= 0; --age) {
        const bool current = age == 0;
        dl.set_glow(current ? 0.8f : 0.25f);
        for (int ch = 0; ch < 2; ++ch) {
            const float* pts = tr.points[age][ch];
            for (int p = 0; p < kScopePoints; ++p) {
                xy[2 * p] = plot.x + p * dx;
                xy[2 * p + 1] = centre[ch] - pts[p] * amp;
            }
            dl.set_color(slot[ch], current ? st.lit : kTrailAlpha[age - 1] * st.lit);
            dl.polyline(maxf(1.0f, (current ? 1.6f : 1.2f) * st.s), kScopePoints, xy);
        }
    }
    dl.set_glow(0.0f);

    // Channel tags and timebase, painted on the glass like a real scope readout.
    char buf[48];
    TextBuf t{buf, static_cast<int>(sizeof(buf)), 0};
    if (f.sample_rate > 0) {
        t.append_fixed1(1000.0f * static_cast<float>(f.scope_span_samples) / static_cast<float>(f.sample_rate) / 10.0f);
        t.append(" ms/DIV");
    }
    screen_label(dl, plot.x + lbl * 0.3f, plot.y + lbl * 1.2f, lbl, kSlotPrimary, "CH1 L");
    screen_label(dl, plot.x + lbl * 0.3f, plot.y + plot.h * 0.5f + lbl * 1.2f, lbl, kSlotSecondary, "CH2 R");
    if (t.len > 0) {
        dl.set_color(kSlotInkDim, 0.85f);
        dl.text(plot.right() - lbl * 0.3f, plot.bottom() - lbl * 0.5f, lbl, kAlignRight, kFontMono, t.data, t.len);
    }
    screen_overlay(dl, r, radius, f, st);
}

}  // namespace

void build(DrawList& dl, const Frame& f, Rect vp) {
    dl.clear(kSlotBg);
    if (!(vp.w >= 48.0f && vp.h >= 48.0f)) return;

    const float s = clampf(minf(vp.w, vp.h * 1.6f) / 1000.0f, 0.45f, 2.4f);
    Style st;
    st.s = s;
    st.hair = f.dpr > 0.0f ? maxf(0.5f, 1.0f / f.dpr) : 1.0f;
    st.noise = f.reduced_motion ? 0.0f : haunt_noise(f.time_s);
    st.lit = clampf(0.97f * (1.0f + 0.02f * f.energy * st.noise), 0.0f, 1.0f);

    // Bezel, faceplate and the four corner screws.
    const float margin = clampf(8.0f * s, 3.0f, 20.0f);
    const float bezel_w = clampf(15.0f * s, 8.0f, 30.0f);
    const Rect outer{vp.x + margin, vp.y + margin, vp.w - 2.0f * margin, vp.h - 2.0f * margin};
    const Rect panel = outer.inset(bezel_w, bezel_w);
    const float outer_r = clampf(16.0f * s, 6.0f, 32.0f);
    const float inner_r = clampf(9.0f * s, 4.0f, 18.0f);
    bezel(dl, outer, panel, outer_r, inner_r, st);
    const float sr = bezel_w * 0.27f;
    const float so = bezel_w * 0.5f + outer_r * 0.12f;
    screw(dl, outer.x + so, outer.y + so, sr, 0.6f, st);
    screw(dl, outer.right() - so, outer.y + so, sr, 2.2f, st);
    screw(dl, outer.x + so, outer.bottom() - so, sr, 1.25f, st);
    screw(dl, outer.right() - so, outer.bottom() - so, sr, -0.35f, st);

    const float pad = clampf(12.0f * s, 6.0f, 28.0f);
    const Rect c = panel.inset(pad, pad * 0.6f);
    if (c.w < 60.0f || c.h < 60.0f) return;
    const float gap = clampf(10.0f * s, 5.0f, 18.0f);
    const float head_h = clampf(c.h * 0.075f, 20.0f, 54.0f);
    const float read_h = clampf(c.h * 0.075f, 20.0f, 50.0f);

    header(dl, Rect{c.x, c.y, c.w, head_h}, f, st);
    const Rect ro{c.x, c.bottom() - read_h, c.w, read_h};
    readout(dl, ro, f, st);

    const float body_y = c.y + head_h + gap;
    const float body_h = ro.y - gap - body_y;
    if (body_h < 30.0f) return;

    if (vp.w >= kNarrowWidth) {
        const float top_h = (body_h - gap) * 0.6f;
        const float vu_w = clampf(c.w * 0.055f, 34.0f, 96.0f);
        const Rect spec{c.x, body_y, c.w - 2.0f * vu_w - 2.0f * gap, top_h};
        spectrum(dl, spec, f, st);
        vu_column(dl, Rect{spec.right() + gap, body_y, vu_w, top_h}, f, 0, "L", st);
        vu_column(dl, Rect{spec.right() + 2.0f * gap + vu_w, body_y, vu_w, top_h}, f, 1, "R", st);
        scope(dl, Rect{c.x, body_y + top_h + gap, c.w, body_h - top_h - gap}, f, st);
    } else {
        // Narrow: VU rows slide under the spectrum, the scope gives up height.
        const float vu_h = clampf(body_h * 0.16f, 26.0f, 56.0f);
        const float spec_h = (body_h - vu_h - 2.0f * gap) * 0.62f;
        const Rect spec{c.x, body_y, c.w, spec_h};
        spectrum(dl, spec, f, st);
        vu_rows(dl, Rect{c.x, spec.bottom() + gap, c.w, vu_h}, f, st);
        const float scope_y = spec.bottom() + gap + vu_h + gap;
        scope(dl, Rect{c.x, scope_y, c.w, ro.y - gap - scope_y}, f, st);
    }
}

}  // namespace console
}  // namespace grwave
