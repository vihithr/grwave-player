// The player face. See face.h. Content of the prior project's shared header / footer (transport word
// with a lamp that blinks while paused, playhead that blinks while paused, seek rail on every layout),
// its track cell rules (selection band + bar, playing lamp, pip every 5th) and its spectrum scale
// (dB dotted references, band dividers, frequency labels, baseline 1 -> 3 px on the low hit, ticks
// that light on the high spark) are re-drawn here for the 960 x 540 stage in palette slots.
// Adapted from the author's prior MIT project (see README Provenance).
#include "layouts/face.h"

#include <cmath>

#include "costumes/archetype.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"
#include "render/theme_slots.h"

namespace grwave {
namespace face {

namespace {

const char* const kStateName[4] = {"DORMANT", "AWAKE", "MANIFEST", "POSSESSED"};

struct Line {
    char buf[160];
    TextBuf t{buf, 159, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

float txt(DrawList& dl, const Frame& f, float x, float y, float px, int slot, float alpha, const char* s,
          int align = kAlignLeft) {
    dl.set_color(slot, alpha);
    return pixel_font::draw(dl, x, y, px, s, align, 1.0f, f.text_sink);
}

// POSSESSED amount 0..1 for the face (the surge envelope; never under reduced motion).
float possessed(const forms::Look& k) { return k.reduced ? 0.0f : smooth01(k.surge * 1.25f); }

Rect R(const stage::Geo& g, Rect r) { return g.rect(r.x, r.y, r.w, r.h); }

int clamp_state(int s) { return s < 0 ? 0 : (s > 3 ? 3 : s); }

// ---- signals with graceful fallbacks while the Phase 2c features are still zero ---------------------
// shortcut: a field that reads exactly 0 falls back to its Phase 2b neighbour; drop the fallbacks once
// every Phase 2c feature is filled (P-B) and tested.
float env_of(const Features& fe, int side) {
    const float e = side == 0 ? fe.env_l : fe.env_r;
    return unit(e > 0.0f ? e : (side == 0 ? fe.rms_l : fe.rms_r));
}
float peak_of(const Features& fe, const Frame& f, int side) {
    const float p = side == 0 ? fe.env_peak_l : fe.env_peak_r;
    if (p > 0.0f) return unit(p);
    return f.levels ? unit(f.levels[2 + side]) : env_of(fe, side);
}
float low_hit_of(const Features& fe) { return unit(fe.low_hit > 0.0f ? fe.low_hit : fe.onset); }
// Wing width (display only): the channel meter is already dB-linear (-54 .. -6 dB -> 0 .. 1); gamma 2
// spreads the loud end a little and keeps quiet passages visible as narrow, calm rows.
float wing_level(float v) { const float x = unit(v); return x * x; }
// Wing kick: the channel's own onset, or the low hit shared out by the channel's envelope (a brickwalled
// master barely moves hit_l / hit_r while its kick drum still reads in low_hit). A silent channel gets none.
float hit_of(const Features& fe, int side) {
    const float own = unit(side == 0 ? fe.hit_l : fe.hit_r);
    const float el = env_of(fe, 0), er = env_of(fe, 1);
    const float share = (side == 0 ? el : er) / maxf(maxf(el, er), 0.05f);
    return maxf(own, low_hit_of(fe) * share * share);
}

bool transport_lamp_on(const Frame& f) {
    if (f.state == 1) return true;
    if (f.state == 2) return std::fmod(f.time_s, 0.5f) < 0.333f;   // prior blink, 20 of 30 frames
    return false;
}

bool loading(const Frame& f) { return f.state == 0 && f.title_len > 0 && !(f.duration_s > 0.0f); }

// ---- header ------------------------------------------------------------------------------------------

void header(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const Features& fe,
            const State& st) {
    static const ActivationOut kIdle{};
    const ActivationOut& act = f.act ? *f.act : kIdle;
    const Archetype& arch = *k.a;
    const float u = g.u, px = g.px, pm = g.px_mark;
    const Rect H = R(g, g.lay.header);
    // portrait: two rows (mark, transport, state, tempo | archetype, bar, loudness)
    const bool two = g.lay.portrait;
    const float hy = two ? g.sy(g.lay.header.y + 12.0f) : H.cy();
    const float gap = 8.0f * px;
    const float left = g.snap(g.sx(g.lay.header.x + 10.0f)), right = g.snap(g.sx(g.lay.header.right() - 10.0f));

    dl.set_glow(0.35f * k.r2);
    float x = left + txt(dl, f, left, g.snap(hy - 3.5f * pm), pm, kSlotInk, 1.0f, "GR\xCA\xB7" "AVE");
    dl.set_glow(0.0f);
    const float ty = g.snap(hy - 3.5f * px);
    const float th = 7.0f * px;
    const float ty2 = two ? g.snap(g.sy(g.lay.header.y + 29.0f) - 3.5f * px) : ty;

    // right cluster strings
    const int s = clamp_state(act.state);
    Line st_full, st_mid;
    st_full.t.append("STATE ");
    for (int i = 0; i < 4; ++i) st_mid.t.append(i <= s ? "{" : "}");
    st_mid.t.append(" ");
    st_mid.t.append(kStateName[s]);
    st_full.t.append(st_mid.str());
    const char* sv[3] = {st_full.str(), st_mid.str(), kStateName[s]};

    const char* tw = f.state == 1 ? "PLAY" : (f.state == 2 ? "PAUSE" : (loading(f) ? "LOAD" : "STOP"));
    const bool locked = fe.bpm_conf >= 0.5f && fe.bpm > 1.0f;
    // paused, or a lock lost less than 8 s ago: the last tempo, dimmed and without a bar count
    const bool held = !locked && st.bpm_held > 1.0f && (f.state == 2 || (f.state == 1 && st.bpm_age < 8.0f));
    Line bpm, bar;
    if (locked) {
        bpm.t.append_uint(static_cast<unsigned>(fe.bpm + 0.5f), 1);
        bpm.t.append(" BPM");
        bar.t.append("BAR ");
        bar.t.append_uint(static_cast<unsigned>(fe.bar < 0 ? 0 : fe.bar) % 1000u, 3);
        bar.t.append(".");
        bar.t.append_uint(static_cast<unsigned>((fe.beat_in_bar < 0 ? 0 : fe.beat_in_bar) % 4 + 1), 1);
    } else if (held) {
        bpm.t.append_uint(static_cast<unsigned>(st.bpm_held + 0.5f), 1);
        bpm.t.append(" BPM");
    } else {
        bpm.t.append("BPM --");
    }
    Line lu;
    if (f.state == 1 && fe.lu_short < -0.05f && fe.lu_short > -99.0f) {
        lu.t.append("LU ");
        lu.t.append_fixed1(fe.lu_short);
    } else {
        lu.t.append("LU --");
    }

    const float lamp = g.snap(5.0f * px);
    const float dot = g.snap(5.0f * px);
    const float w_tr = lamp + 2.0f * px + pixel_font::width(tw, px);
    const float w_bpm = dot + 3.0f * px + pixel_font::width(bpm.str(), px);
    const float w_bar = locked ? pixel_font::width(bar.str(), px) + gap : 0.0f;
    const float w_lu = pixel_font::width(lu.str(), px);

    Line a_full, a_mid, a_min;
    a_mid.t.append("[");
    a_mid.t.append(arch.code);
    a_mid.t.append("] ");
    a_mid.t.append(arch.name);
    a_full.t.append(a_mid.str());
    a_full.t.append(" // ");
    a_full.t.append(arch.tradition);
    a_min.t.append("[");
    a_min.t.append(arch.code);
    a_min.t.append("]");
    const char* av[3] = {a_full.str(), a_mid.str(), a_min.str()};
    const float sw = g.snap(3.0f * px);

    int ai = 0, si = 0;
    bool show_bar = locked, show_lu = true;
    auto fits = [&]() {
        if (two) {
            const float r1 = w_tr + gap + pixel_font::width(sv[si], px) + gap + w_bpm;
            const float l2 = left + sw + 2.0f * px + pixel_font::width(av[ai], px) + gap;
            const float r2 = (show_bar ? w_bar : 0.0f) + (show_lu ? w_lu : 0.0f);
            return x + gap + r1 <= right && l2 + r2 <= right;
        }
        const float l = x + gap + sw + 2.0f * px + pixel_font::width(av[ai], px) + gap;
        const float r = w_tr + gap + pixel_font::width(sv[si], px) + gap + w_bpm + (show_bar ? w_bar : 0.0f) +
                        (show_lu ? gap + w_lu : 0.0f);
        return l + r <= right;
    };
    // short width: LU goes first and the "// tradition" note stays as long as it can (review #4)
    while (!fits()) {
        if (show_lu) show_lu = false;
        else if (si < 1) ++si;
        else if (ai < 1) ++ai;
        else if (ai < 2) ++ai;
        else if (show_bar) show_bar = false;
        else if (si < 2) ++si;
        else break;
    }
    // archetype swatch + name
    const float ax = two ? left : x + gap;
    dl.set_color(k.acc(kAccent), 0.25f + 0.75f * k.r1);
    dl.rect(g.snap(ax), ty2, sw, th);
    txt(dl, f, ax + sw + 2.0f * px, ty2, px, kSlotHud, 1.0f, av[ai]);

    // right cluster, right to left
    float rx = right;
    if (show_lu) {
        txt(dl, f, rx, ty2, px, kSlotHudDim, 1.0f, lu.str(), kAlignRight);
        rx -= w_lu + gap;
    }
    if (show_bar) {
        txt(dl, f, rx, ty2, px, kSlotHud, 1.0f, bar.str(), kAlignRight);
        rx -= w_bar;
    }
    if (two) rx = right;   // row 1 starts again at the right edge
    {
        const float w = txt(dl, f, rx, ty, px, locked ? kSlotHud : kSlotHudDim, 1.0f, bpm.str(), kAlignRight);
        // beat dot: lit for the first quarter of each beat, bigger on the downbeat (geometry, not glow)
        const float dx = g.snap(rx - w - 3.0f * px - dot);
        const float cy = ty + 0.5f * th;
        if (locked) {
            const bool on = fe.beat_phase < 0.25f && f.state == 1;
            const bool down = fe.beat_in_bar == 0;
            const float sz = g.snap(on && down ? dot + 2.0f * px : dot);
            dl.set_color(on ? (k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk) : kSlotGrid, 1.0f);
            dl.rect(g.snap(dx + 0.5f * (dot - sz)), g.snap(cy - 0.5f * sz), sz, sz);
        } else {
            dl.set_color(kSlotInkDim, 0.7f);
            dl.rect_stroke(dx, g.snap(cy - 0.5f * dot), dot, dot, g.hair);
        }
        rx -= w_bpm + gap;
    }
    {
        // POSSESSED: the state readout takes the archetype's light ink (>= 4.5:1 on the field backing)
        const float w = txt(dl, f, rx, ty, px, possessed(k) > 0.3f ? k.acc(kAccentInk) : kSlotHud, 1.0f, sv[si], kAlignRight);
        if (possessed(k) > 0.3f) {   // and a hot underline under it
            dl.set_color(k.acc(kAccentHot), possessed(k));
            dl.rect(rx - w, g.snap(ty + th + 2.0f * px), w, maxf(2.0f * g.hair, g.snap(1.0f * px)));
        }
        rx -= w + gap;
    }
    {
        const bool on = transport_lamp_on(f) || (loading(f) && std::fmod(f.time_s, 0.25f) < 0.125f);
        const float w = txt(dl, f, rx, ty, px, f.state == 1 ? kSlotHud : kSlotHudDim, 1.0f, tw, kAlignRight);
        const float lx = g.snap(rx - w - 2.0f * px - lamp);
        dl.set_color(kSlotInkDim, 0.8f);
        dl.rect_stroke(lx, g.snap(ty + 0.5f * th - 0.5f * lamp), lamp, lamp, g.hair);
        if (on) {
            dl.set_color(k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotPrimary, 1.0f);
            dl.rect(lx, g.snap(ty + 0.5f * th - 0.5f * lamp), lamp, lamp);
        }
    }
    (void)u;
}

// ---- window frame and tab ----------------------------------------------------------------------------

void window_frame(DrawList& dl, const stage::Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene,
                  const forms::Look& k) {
    const float u = g.u, px = g.px, hair = g.hair;
    static const StageOut kIdleStage{};
    const StageOut& stg = f.stage ? *f.stage : kIdleStage;
    const Rect tab = R(g, g.lay.tab);
    const Rect w = R(g, g.lay.window);
    const float ty = g.snap(tab.cy() - 3.5f * px);
    const float inset = (g.lay.portrait ? 30.0f : 2.0f) * u;   // portrait: clear of the body's corner glyphs
    float x = tab.x + inset;
    x += txt(dl, f, x, ty, px, kSlotHudDim, 1.0f, scene.code);
    x += txt(dl, f, x, ty, px, kSlotHudDim, 1.0f, " // ");
    txt(dl, f, x, ty, px, kSlotHud, 1.0f, scene.name);
    Line ml;
    if (stg.transition_t < 1.0f) {
        ml.t.append("TUNING ");
        ml.t.append_fixed2(13.70f + clamp01(stg.transition_t) * (66.60f - 13.70f));
    } else if (stg.mode == 1) {
        ml.t.append("CONTEST ");
        const float left = f.contest_period_s - stg.turn_elapsed_s;
        ml.t.append_mmss(left > 0.0f ? left : 0.0f);
    } else if (!sh.show) {
        ml.t.append("MANUAL");   // only the active mode: SHOW alone replaces MANUAL (QA #11)
    }
    if (sh.show) ml.t.append(ml.t.len > 0 ? "  SHOW" : "SHOW");
    txt(dl, f, tab.right() - inset, ty, px, kSlotHudDim, 1.0f, ml.str(), kAlignRight);
    // window outline + corner brackets (the fixed grammar of the stage)
    dl.set_color(kSlotInkDim, 0.45f);
    dl.rect_stroke(w.x, w.y, w.w, w.h, hair);
    dl.set_color(kSlotInkDim, 0.9f);
    const float arm = 10.0f * u;
    for (int c : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, w, c, arm, maxf(hair, g.snap(1.0f * u)));
    if (k.r1 > 0.02f) {   // accent ticks seep into the brackets from AWAKE on
        dl.set_color(k.acc(kAccent), 0.75f * k.r1);
        const float a2 = 4.0f * u;
        dl.line(w.x - 3.0f * u, w.y + arm + 3.0f * u, w.x - 3.0f * u, w.y + arm + 3.0f * u + a2, hair);
        dl.line(w.right() + 3.0f * u, w.bottom() - arm - 3.0f * u - a2, w.right() + 3.0f * u, w.bottom() - arm - 3.0f * u, hair);
    }
}

// ---- wings ---------------------------------------------------------------------------------------------

void wings(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const State& st,
           const Features& fe) {
    const float u = g.u, px = g.px, hair = g.hair;
    if (g.lay.portrait) {   // portrait: two stacked horizontal level bars, L above R, both grow rightward
        const float lamp = g.snap(5.0f * px);
        const float th = 7.0f * px;
        const float lab = lamp + 3.0f * px + pixel_font::width("L", px) + 5.0f * u;
        for (int side = 0; side < 2; ++side) {
            const Rect B = R(g, side == 0 ? g.lay.wing_l : g.lay.wing_r);
            const bool clip = side == 0 ? fe.clip_l : fe.clip_r;
            const float cy = B.cy();
            // channel lamp (clip latch) + tag
            dl.set_color(clip ? kSlotWarn : kSlotInkDim, clip ? 1.0f : 0.8f);
            if (clip) dl.rect(B.x, g.snap(cy - 0.5f * lamp), lamp, lamp);
            else dl.rect_stroke(B.x, g.snap(cy - 0.5f * lamp), lamp, lamp, hair);
            txt(dl, f, g.snap(B.x + lamp + 3.0f * px), g.snap(cy - 0.5f * th), px, kSlotHudDim, 1.0f, side == 0 ? "L" : "R");
            const float x0 = g.snap(B.x + lab), x1 = g.snap(B.right());
            const float len = x1 - x0;
            // the empty scale: a slot and 10 % ticks on the outer edge (above L, below R), long at 50 / 100 %
            const float slot_h = g.snap(0.55f * B.h);
            dl.set_color(kSlotGrid, 0.9f);
            dl.rect(x0, g.snap(cy - 0.5f * slot_h), len, slot_h);
            dl.set_color(kSlotInkDim, 0.75f);
            for (int i = 0; i <= 10; ++i) {
                const float tl = (i % 5 == 0 ? 0.32f : 0.16f) * B.h;
                const float x = g.snap(x0 + len * static_cast<float>(i) / 10.0f) - (i == 10 ? hair : 0.0f);
                if (side == 0) dl.line(x, B.y, x, B.y + tl, hair);
                else dl.line(x, B.bottom() - tl, x, B.bottom(), hair);
            }
            if (possessed(k) > 0.01f) {
                dl.set_color(k.acc(kAccentHot), possessed(k));
                dl.rect(x0 - 2.0f * hair, B.y, 2.0f * hair, B.h);
                dl.rect(x1 - 2.0f * hair, B.y, 2.0f * hair, B.h);
            }
            // envelope = bar length; a hit thickens it (geometry, not brightness)
            const float w = g.snap(wing_level(env_of(fe, side)) * len);
            const float t = g.snap(minf(B.h, slot_h * (0.6f + 0.8f * unit(hit_of(fe, side)))));
            dl.set_color(k.r1 > 0.35f ? k.acc(side == 0 ? kAccent : kAccent2) : (side == 0 ? kSlotPrimary : kSlotSecondary), 0.95f);
            if (w > 0.0f) dl.rect(x0, g.snap(cy - 0.5f * t), w, t);
            const float pk = peak_of(fe, f, side);
            if (pk > 0.02f) {   // held peak: a full-height tick
                const float lw = maxf(hair, g.snap(u));
                dl.set_color(k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk, 0.9f);
                dl.rect(minf(g.snap(x0 + wing_level(pk) * len), x1 - lw), B.y, lw, B.h);
            }
        }
        (void)st;
        return;
    }
    for (int side = 0; side < 2; ++side) {
        const Rect W = R(g, side == 0 ? kWingL : kWingR);
        const Rect rows = R(g, Rect{(side == 0 ? kWingL : kWingR).x, (side == 0 ? kWingL : kWingR).y + kWingLabelH,
                                    kWingL.w, kWingL.h - kWingLabelH});
        const bool clip = side == 0 ? fe.clip_l : fe.clip_r;
        // label row: channel tag + clip latch
        const float ly = g.snap(W.y + 0.5f * kWingLabelH * u - 3.5f * px);
        const float lamp = g.snap(5.0f * px);
        const char* tag = side == 0 ? "L" : "R";
        const float tw = pixel_font::width(tag, px);
        const float lx = g.snap(W.cx() - 0.5f * (tw + 3.0f * px + lamp));
        txt(dl, f, lx, ly, px, kSlotHudDim, 1.0f, tag);
        const float cx0 = g.snap(lx + tw + 3.0f * px);
        dl.set_color(kSlotInkDim, 0.8f);
        dl.rect_stroke(cx0, g.snap(ly + 3.5f * px - 0.5f * lamp), lamp, lamp, hair);
        if (clip) {
            dl.set_color(kSlotWarn, 1.0f);
            dl.rect(cx0, g.snap(ly + 3.5f * px - 0.5f * lamp), lamp, lamp);
        }

        // rows: head (live envelope) in the middle, history flowing outward both ways
        float width[kWingRows], heat[kWingRows];
        const int c = kWingRows / 2;
        const HistoryRing<kWingHistory, 2>& ring = st.wing[side];
        for (int i = 0; i < kWingRows; ++i) {
            const int d = i < c ? c - i : i - c;
            if (d == 0 || k.reduced) {   // reduced motion: no travelling history, every row reads live
                width[i] = wing_level(env_of(fe, side));
                heat[i] = hit_of(fe, side);
            } else if (d - 1 < ring.count) {
                width[i] = wing_level(ring.row(d - 1)[0]);
                heat[i] = ring.row(d - 1)[1];
            } else {
                width[i] = 0.0f;
                heat[i] = 0.0f;
            }
        }
        // fixed edge ticks: every row short, every 5th from the head long; dotted half-scale reference
        const float reach = forms::wing_reach(rows, k);
        const float pitch = rows.h / static_cast<float>(kWingRows);
        const float ex0 = g.snap(rows.cx() - reach), ex1 = g.snap(rows.cx() + reach);
        // the empty instrument: edge rails and a centre axis, so a silent wing still reads as a scale
        dl.set_color(kSlotGrid, 1.0f);
        dl.line(ex0, rows.y, ex0, rows.bottom(), hair);
        dl.line(ex1, rows.y, ex1, rows.bottom(), hair);
        dl.line(g.snap(rows.cx()), rows.y, g.snap(rows.cx()), rows.bottom(), hair);
        if (possessed(k) > 0.01f) {   // POSSESSED: the wing's edge rails turn into accent bars
            const float lw = maxf(2.0f * hair, g.snap(1.5f * u));
            dl.set_color(k.acc(kAccentHot), possessed(k));
            dl.rect(ex0 - lw, rows.y, lw, rows.h);
            dl.rect(ex1, rows.y, lw, rows.h);
        }
        dl.set_color(kSlotInkDim, 0.75f);
        for (int i = 0; i < kWingRows; ++i) {
            const int d = i < c ? c - i : i - c;
            const float y = g.snap(rows.y + (static_cast<float>(i) + 0.5f) * pitch);
            const float len = (d % 5 == 0 ? 5.0f : 2.0f) * u;
            dl.line(ex0 - len, y, ex0, y, hair);
            dl.line(ex1, y, ex1 + len, y, hair);
        }
        {
            float xy[2 * kWingRows];
            int n = 0;
            for (int i = 0; i < kWingRows; i += 2) {
                xy[2 * n] = g.snap(rows.cx() - 0.5f * reach);
                xy[2 * n + 1] = rows.y + (static_cast<float>(i) + 0.5f) * pitch;
                ++n;
            }
            dl.set_color(kSlotInkDim, 0.45f);
            dl.dots(hair * 1.5f, n, xy);
            for (int j = 0; j < n; ++j) xy[2 * j] = g.snap(rows.cx() + 0.5f * reach);
            dl.dots(hair * 1.5f, n, xy);
        }
        // ghost row slots across the full reach: the wing reads as a meter even in silence
        {
            const float t = maxf(2.0f * hair, g.snap(0.3f * pitch));
            dl.set_color(kSlotGrid, 0.9f);
            for (int i = 0; i < kWingRows; ++i) {
                const float y = g.snap(rows.y + (static_cast<float>(i) + 0.5f) * pitch - 0.5f * t);
                dl.rect(ex0, y, ex1 - ex0, t);
            }
        }
        forms::wing(dl, k, rows, width, heat, kWingRows, side);
        // peak tick: a hairline pair at the held peak width over the head rows
        const float pk = peak_of(fe, f, side);
        if (pk > 0.02f) {
            const float pw = wing_level(pk) * reach;
            const float y0 = rows.y + (static_cast<float>(c) - 3.0f) * pitch, y1 = rows.y + (static_cast<float>(c) + 4.0f) * pitch;
            dl.set_color(k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk, 0.9f);
            const float lw = maxf(hair, g.snap(1.0f * u));
            dl.rect(g.snap(rows.cx() - pw) - lw, y0, lw, y1 - y0);
            dl.rect(g.snap(rows.cx() + pw), y0, lw, y1 - y0);
        }
    }
}

// ---- spectrum strip --------------------------------------------------------------------------------

void strip(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const Features& fe) {
    const float u = g.u, px = g.px, hair = g.hair;
    const Rect P = R(g, g.lay.plot);
    const float lo = f.band_lo_hz > 1.0f ? f.band_lo_hz : 30.0f;
    const float hi = f.band_hi_hz > lo ? f.band_hi_hz : 16000.0f;
    const float span = std::log(hi / lo);
    static const float kHz[8] = {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f};
    static const char* const kLabel[8] = {"50", "100", "200", "500", "1K", "2K", "5K", "10K"};
    auto xhz = [&](float hz) { return g.snap(P.x + P.w * std::log(hz / lo) / span); };

    // dB dotted references (bands are dB-linear: 0 at db_floor, 1 at 0 dB)
    const float floor_db = f.db_floor < -1.0f ? f.db_floor : -72.0f;
    {
        float xy[2 * 160];
        const float step = 6.0f * u;
        for (int r = 1; r <= 4; ++r) {
            const float db = -12.0f * static_cast<float>(r);
            const float v = (db - floor_db) / -floor_db;
            if (v <= 0.02f) continue;
            const float y = g.snap(P.bottom() - v * P.h);
            int n = 0;
            for (float x = P.x + 0.5f * step; x < P.right() && n < 160; x += step) {
                xy[2 * n] = x;
                xy[2 * n + 1] = y;
                ++n;
            }
            dl.set_color(kSlotInkDim, 0.4f);
            dl.dots(maxf(hair, g.snap(1.0f * u)), n, xy);
        }
        // band dividers at the labelled frequencies
        dl.set_color(kSlotGrid, 1.0f);
        for (float hz : kHz) dl.line(xhz(hz), P.y, xhz(hz), P.bottom(), hair);
    }
    forms::spectrum(dl, k, P, f.bands, f.peaks, kBandCount);
    // peak line (the prior FIELD peak trace) while the costume is off
    if (k.r2 < 0.99f && f.peaks) {
        float xy[2 * kBandCount];
        const forms::BarGrid bg = forms::bar_grid(P, kBandCount);
        for (int b = 0; b < kBandCount; ++b) {
            xy[2 * b] = bg.x(b, P) + 0.5f * bg.bar_w;
            xy[2 * b + 1] = P.bottom() - unit(f.peaks[b]) * P.h;
        }
        dl.set_color(kSlotInkDim, 0.55f * (1.0f - k.r2));
        dl.polyline(hair, kBandCount, xy);
    }
    // baseline: 1 px at rest, 3 px hot on a low hit
    const bool kick = low_hit_of(fe) > 0.08f && f.state == 1;
    const int hot = k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk;
    if (kick) {
        dl.set_color(hot, 1.0f);
        dl.rect(P.x, P.bottom(), P.w, maxf(3.0f * hair, g.snap(2.25f * u)));
    } else {
        dl.set_color(kSlotInkDim, 0.8f);
        dl.rect(P.x, P.bottom(), P.w, hair);
    }
    // frequency ticks light on the high spark; labels under them
    const bool spark = fe.high_spark > 0.15f && f.state == 1;
    const float t0 = g.snap(P.bottom() + 3.0f * u), t1 = g.snap(P.bottom() + 6.5f * u);
    dl.set_color(spark ? hot : kSlotInkDim, spark ? 1.0f : 0.8f);
    for (float hz : kHz) dl.rect(xhz(hz), t0, maxf(hair, g.snap(1.0f * u)), t1 - t0);
    const float ly = g.snap(t1 + 1.5f * u);
    for (int i = 0; i < 8; ++i) txt(dl, f, xhz(kHz[i]), ly, px, kSlotHudDim, 1.0f, kLabel[i], kAlignCenter);
    txt(dl, f, P.x, ly, px, kSlotHudDim, 0.8f, "HZ");
}

// ---- footer: now playing, overview, track list ------------------------------------------------------

struct ListGeo {
    Rect cell[kListPage > stage::kPortraitMaxRows ? kListPage : stage::kPortraitMaxRows];
    int cells = 0;             // cells shown on this page
    int first = 0;             // item index of cell 0
    int page = 0, pages = 1;
    bool pager = false;        // pager column (page buttons + the add box): count >= one page
    Rect prev{}, next{};
    Rect add{};                // + SUMMON cell (host opens the file picker)
};

ListGeo list_geo(const stage::Geo& g, const Data& d) {
    ListGeo lg;
    const float u = g.u;
    const Rect L = R(g, g.lay.list);
    const int n = d.count;
    lg.pages = page_count(n);
    lg.page = d.page < 0 ? 0 : (d.page >= lg.pages ? lg.pages - 1 : d.page);
    // The + SUMMON cell is always on screen: the slot after the last track while the list fits one
    // page with room to spare, otherwise a box in the pager column under the page buttons.
    const int cap = g.lay.list_cols * g.lay.list_rows;   // cells on screen (portrait shows more than a page)
    lg.pager = n >= cap;
    const float pager_w = lg.pager ? 66.0f * u : 0.0f;
    const float gx = 4.0f * u, gy = 4.0f * u;
    const float cw = (L.w - pager_w - static_cast<float>(g.lay.list_cols - 1) * gx) / static_cast<float>(g.lay.list_cols);
    const float ch = (L.h - static_cast<float>(g.lay.list_rows - 1) * gy) / static_cast<float>(g.lay.list_rows);
    // The core pages in steps of kListPage. A taller portrait list shows the page and the rows after
    // it, pulled back so the last screen is full.
    lg.first = lg.page * kListPage;
    if (cap > kListPage && lg.first > n - cap) lg.first = n - cap > 0 ? n - cap : 0;
    for (int j = 0; j < cap && lg.first + j < n; ++j) {
        const int col = j % g.lay.list_cols, row = j / g.lay.list_cols;
        lg.cell[j] = Rect{g.snap(L.x + static_cast<float>(col) * (cw + gx)), g.snap(L.y + static_cast<float>(row) * (ch + gy)),
                          g.snap(cw), g.snap(ch)};
        lg.cells = j + 1;
    }
    if (lg.pager) {   // row 0: [<] page [>], row 1: [+ ADD]
        const float bx = g.snap(L.right() - pager_w + 6.0f * u);
        const float bw = g.snap(14.0f * u);
        lg.prev = Rect{bx, g.snap(L.y), bw, g.snap(ch)};
        lg.next = Rect{g.snap(L.right() - bw), g.snap(L.y), bw, g.snap(ch)};
        lg.add = Rect{bx, g.snap(L.y + ch + gy), g.snap(L.right() - bx), g.snap(ch)};
    } else {
        const int col = n % g.lay.list_cols, row = n / g.lay.list_cols;
        lg.add = Rect{g.snap(L.x + static_cast<float>(col) * (cw + gx)), g.snap(L.y + static_cast<float>(row) * (ch + gy)),
                      g.snap(cw), g.snap(ch)};
    }
    return lg;
}

void now_line(DrawList& dl, const stage::Geo& g, const Frame& f, const ShowOut& sh, const Data& d) {
    const float u = g.u, px = g.px;
    const float ty = g.snap(g.sy(g.lay.now_y));
    float x = g.snap(g.sx(g.lay.overview.x));
    const bool lost = sh.phase == kPhaseLost;
    x += txt(dl, f, x, ty, px, lost ? kSlotWarn : kSlotHudDim, 1.0f, lost ? "LAST CONTACT" : "NOW PLAYING") + 5.0f * px;
    Line trk;
    trk.t.append("TRK ");
    if (d.count > 0 && d.current >= 0 && d.current < d.count) {
        trk.t.append_uint(static_cast<unsigned>(d.current + 1), 2);
        trk.t.append("/");
        trk.t.append_uint(static_cast<unsigned>(d.count), 2);
    } else {
        trk.t.append("--/--");
    }
    x += txt(dl, f, x, ty, px, kSlotHud, 1.0f, trk.str()) + 5.0f * px;
    const float size = maxf(5.0f * g.hair, g.snap(7.0f * px * 1.15f));
    const float avail = g.sx(g.lay.overview.right()) - x;
    const int max_cp = static_cast<int>(avail / (0.62f * size));
    char nbuf[kTitleCapacity + 8];
    TextBuf nb{nbuf, static_cast<int>(sizeof(nbuf)), 0};
    if (max_cp > 2) {
        if (f.title_len > 0) nb.append_utf8_clipped(f.title, f.title_len, max_cp);
        else nb.append("\xE2\x80\x94");   // em dash: nothing summoned yet
    }
    if (nb.len > 0) {
        dl.set_color(kSlotPrimary, 0.97f);
        dl.text(x, g.snap(ty + 3.5f * px + size * 0.36f), size, kAlignLeft, kFontMono, nb.data, nb.len);
    }
    (void)u;
}

float peak_db(float p) { return p > 1e-5f ? 20.0f * std::log10(p) : -100.0f; }

// Shape remap (display only): the track's own peak range -> 0..1, gamma 1.4, with a 12 % floor so a
// bar never vanishes inside the range. Heights compare points of THIS track; they are not a dB scale.
float overview_level(float p, const Data& d) {
    if (!(p > 1e-5f)) return 0.0f;
    const float t = clamp01((peak_db(p) - d.ov_lo_db) / maxf(d.ov_hi_db - d.ov_lo_db, 1.0f));
    return 0.12f + 0.88f * std::pow(t, 1.4f);
}

void overview(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const Data& d) {
    const float u = g.u, hair = g.hair;
    const Rect O = R(g, g.lay.overview);
    const float pr = f.duration_s > 0.0f ? clamp01(f.position_s / f.duration_s) : 0.0f;
    const float cy = g.snap(O.cy());
    const float half = 0.5f * O.h - 1.0f * u;
    const float xp = g.snap(O.x + O.w * pr);
    if (d.overview && d.overview_points > 0) {
        const float pitch = maxf(2.0f * hair, g.snap(3.0f * u));
        const float bw = maxf(hair, pitch - maxf(hair, g.snap(1.0f * u)));
        const int cols = static_cast<int>(O.w / pitch);
        const int np = d.overview_points;
        // three passes: played L (primary), played R (secondary), unplayed (dim)
        for (int pass = 0; pass < 3; ++pass) {
            if (pass == 0) dl.set_color(possessed(k) > 0.3f ? k.acc(kAccentHot) : (k.r1 > 0.6f ? k.acc(kAccent) : kSlotPrimary), 0.95f);
            else if (pass == 1) dl.set_color(possessed(k) > 0.3f ? k.acc(kAccent2) : kSlotSecondary, 0.9f);
            else dl.set_color(kSlotInkDim, 0.55f);
            for (int c = 0; c < cols; ++c) {
                const float x = O.x + static_cast<float>(c) * pitch;
                const bool played = x + 0.5f * bw <= xp;
                if ((pass < 2) != played) continue;
                int a = c * np / cols, b = (c + 1) * np / cols;
                if (b <= a) b = a + 1;
                float pl = 0.0f, prr = 0.0f;
                for (int i = a; i < b && i < np; ++i) {
                    pl = maxf(pl, d.overview[2 * i]);
                    prr = maxf(prr, d.overview[2 * i + 1]);
                }
                const float hl = g.snap(maxf(hair, overview_level(pl, d) * half));
                const float hr = g.snap(maxf(hair, overview_level(prr, d) * half));
                if (pass != 1) dl.rect(x, cy - hl, bw, hl);
                if (pass != 0) dl.rect(x, cy, bw, hr);
            }
        }
    } else {   // no overview yet: a plain seek rail with the played part lit
        dl.set_color(kSlotInkDim, 0.5f);
        dl.rect(O.x, cy, O.w, hair);
        if (xp > O.x) {
            dl.set_color(kSlotPrimary, 0.95f);
            dl.rect(O.x, cy - hair, xp - O.x, maxf(2.0f * hair, g.snap(2.0f * u)));
        }
    }
    // tenths along the top edge (long at 0 / 50 / 100 %)
    dl.set_color(kSlotInkDim, 0.6f);
    for (int i = 0; i <= 10; ++i) {
        const float x = g.snap(O.x + O.w * static_cast<float>(i) / 10.0f) - (i == 10 ? hair : 0.0f);
        dl.line(x, O.y - (i % 5 == 0 ? 3.0f : 1.5f) * u, x, O.y, hair);
    }
    // playhead: blinks while paused
    const bool show = f.duration_s > 0.0f && !(f.state == 2 && std::fmod(f.time_s, 0.5f) >= 0.333f);
    if (show) {
        const float lw = maxf(2.0f * hair, g.snap(1.5f * u));
        dl.set_color(k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
        dl.rect(xp - 0.5f * lw, O.y - 1.5f * u, lw, O.h + 3.0f * u);
        const float m = g.snap(4.0f * u);
        dl.rect(g.snap(xp - 0.5f * m), O.y - 2.5f * u, m, g.snap(1.5f * u));
        dl.rect(g.snap(xp - 0.5f * m), O.bottom() + 1.0f * u, m, g.snap(1.5f * u));
    }
}

// + SUMMON: the add-music cell. A cut-corner bracket frame and a crosshair "+" in the HUD grammar;
// wide = the only cell of an empty list (spells out what it does).
void add_cell(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const Rect& C, bool wide) {
    if (C.w < 4.0f * g.u || C.h < 4.0f * g.u) return;
    const float u = g.u, px = g.px, hair = g.hair;
    const float th = 7.0f * px;
    dl.set_color(kSlotScreen, 0.9f);
    dl.rect(C.x, C.y, C.w, C.h);
    dl.set_color(kSlotInkDim, 0.45f);
    dl.rect_stroke(C.x, C.y, C.w, C.h, hair);
    const int hot = k.r1 > 0.35f ? k.acc(kAccent) : kSlotPrimary;
    dl.set_color(hot, 0.95f);
    const float arm = minf(6.0f * u, 0.4f * C.h);
    for (int c : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, C, c, arm, maxf(hair, g.snap(1.0f * u)));
    // crosshair plus
    const float s = g.snap(minf(9.0f * u, 0.55f * C.h)), t = maxf(hair, g.snap(1.5f * u));
    const float cx = g.snap(C.x + 6.0f * u + 0.5f * s), cy = g.snap(C.cy());
    dl.rect(g.snap(cx - 0.5f * s), g.snap(cy - 0.5f * t), s, t);
    dl.rect(g.snap(cx - 0.5f * t), g.snap(cy - 0.5f * s), t, s);
    const float x = cx + 0.5f * s + 4.0f * u, room = C.right() - 4.0f * u - x;
    const char* label = wide && room > pixel_font::width("SUMMON  //  ADD MUSIC", px) ? "SUMMON  //  ADD MUSIC"
                        : room > pixel_font::width("SUMMON", px)                      ? "SUMMON"
                                                                                     : "ADD";
    if (room > pixel_font::width(label, px)) txt(dl, f, x, g.snap(C.cy() - 0.5f * th), px, kSlotHud, 1.0f, label);
}

void track_list(DrawList& dl, const stage::Geo& g, const Frame& f, const forms::Look& k, const State& st,
                const Data& d) {
    const float u = g.u, px = g.px, hair = g.hair;
    const ListGeo lg = list_geo(g, d);
    const float th = 7.0f * px;
    const float size = maxf(5.0f * hair, g.snap(7.0f * px));
    for (int j = 0; j < lg.cells; ++j) {
        const int idx = lg.first + j;
        const Rect C = lg.cell[j];
        const bool cur = idx == d.current;
        const float ty = g.snap(C.cy() - 0.5f * th);
        const float pos = possessed(k);
        if (cur) {
            if (pos > 0.3f) dl.set_color(k.acc(kAccentField), 0.6f);   // hud_dim stays >= 4.5:1 on it
            else dl.set_color(kSlotPanel, 1.0f);
            dl.rect(C.x, C.y, C.w, C.h);
            dl.set_color(pos > 0.3f ? k.acc(kAccentHot) : (k.r1 > 0.35f ? k.acc(kAccent) : kSlotPrimary), 1.0f);
            dl.rect(C.x, C.y, g.snap((2.0f + 2.0f * pos) * u), C.h);
        }
        dl.set_color(pos > 0.3f ? k.acc(kAccent) : kSlotInkDim, cur ? 0.7f : (pos > 0.3f ? 0.6f : 0.35f));
        dl.rect(C.x, C.bottom() - hair, C.w, hair);
        if (idx % 5 == 0) {   // pip every 5th: rack rhythm marker
            dl.set_color(kSlotInkDim, 0.8f);
            dl.rect(C.x, C.bottom() - g.snap(3.0f * u), g.snap(1.0f * u), g.snap(3.0f * u));
        }
        // playing lamp (current cell): pulses on the downbeat / low hit by size, not brightness
        const float lamp_cx = C.x + 7.0f * u, lamp_cy = C.cy();
        if (cur) {
            const bool lit = f.state == 1 || (f.state == 2 && std::fmod(f.time_s, 0.5f) < 0.333f);
            const float pulse = f.state == 1 ? st.pulse : 0.0f;
            const float a_lamp = 1.0f - k.r2;
            if (a_lamp > 0.01f) {
                const float s = g.snap((4.0f + 3.0f * pulse) * u);
                const int slot = !lit ? kSlotGrid : (pulse > 0.3f ? (k.r1 > 0.35f ? k.acc(kAccentHot) : kSlotInk) : kSlotPrimary);
                dl.set_color(slot, a_lamp);
                dl.rect(g.snap(lamp_cx - 0.5f * s), g.snap(lamp_cy - 0.5f * s), s, s);
            }
            if (k.r2 > 0.01f && lit) {   // MANIFEST: the archetype cap glyph replaces the lamp
                const float s = (10.0f + 4.0f * pulse) * u;
                const glyph::Xform xf{lamp_cx - 0.5f * s, lamp_cy - 0.5f * s, s, 0};
                k.color(dl, k.acc(kAccent), 0.3f * k.r2);
                glyph::fill(dl, k.a->cap, xf);
                dl.set_glow(0.5f + 0.4f * pulse);
                k.color(dl, k.acc(kAccentHot), k.r2);
                glyph::stroke(dl, k.a->cap, xf, maxf(hair, s * 0.07f));
                dl.set_glow(0.0f);
            }
        }
        Line num;
        num.t.append_uint(static_cast<unsigned>(idx + 1), 2);
        float x = C.x + 16.0f * u;
        x += txt(dl, f, x, ty, px, cur ? kSlotHud : kSlotHudDim, 1.0f, num.str()) + 4.0f * u;
        float xr = C.right() - 3.0f * u;
        const Item& it = d.items[idx];
        if (it.dur > 0.0f && C.w > 120.0f * u) {
            Line dur;
            dur.t.append_mmss(it.dur);
            xr -= txt(dl, f, xr, ty, px, kSlotHudDim, 1.0f, dur.str(), kAlignRight) + 4.0f * u;
        }
        const float cw_char = 0.72f * size;   // monospace advance with margin (fallback fonts run wider on phones)
        const int max_cp = static_cast<int>((xr - x) / cw_char);
        const int cps = it.len > 0 ? utf8_codepoints(d.text + it.off, it.len) : 0;
        const float base_y = g.snap(ty + 3.5f * px + size * 0.36f);
        dl.set_color(cur ? kSlotPrimary : kSlotHudDim, cur ? 0.97f : 0.9f);
        if (cur && cps > max_cp && max_cp > 4 && !k.reduced) {
            // current cell only: a marquee that steps one whole character at a time (hold 1.5 s, then
            // 6 characters/s; frozen while paused), so no partial glyph ever sits next to the number.
            const int gap = 4, loop = cps + gap;
            const float hold = 1.5f, rate = 6.0f;
            const float cycle = hold + static_cast<float>(loop) / rate;
            const float ph = std::fmod(k.time, cycle);
            const int s = ph < hold ? 0 : static_cast<int>((ph - hold) * rate) % loop;
            char buf[2 * kTitleCapacity + 16];
            TextBuf tb{buf, static_cast<int>(sizeof(buf)), 0};
            const char* t = d.text + it.off;
            int b = 0, cp = 0;   // byte offset of code point s
            while (b < it.len && cp < s) {
                ++b;
                while (b < it.len && (static_cast<unsigned char>(t[b]) & 0xC0) == 0x80) ++b;
                ++cp;
            }
            int skip = s > cps ? s - cps : 0;   // the window starts inside the gap
            for (int n = 0; n < max_cp - 1;) {   // window of max_cp - 1 code points over "title    title"
                if (b < it.len) {
                    int e = b + 1;
                    while (e < it.len && (static_cast<unsigned char>(t[e]) & 0xC0) == 0x80) ++e;
                    tb.append(t + b, e - b);
                    b = e;
                    ++n;
                } else {
                    for (int i = skip; i < gap && n < max_cp - 1; ++i, ++n) tb.append(" ");
                    skip = 0;
                    b = 0;
                }
            }
            dl.text(x, base_y, size, kAlignLeft, kFontMono, buf, tb.len);
        } else if (max_cp > 2 && it.len > 0) {
            char buf[kTitleCapacity + 8];
            TextBuf tb{buf, static_cast<int>(sizeof(buf)), 0};
            tb.append_utf8_clipped(d.text + it.off, it.len, max_cp);
            dl.text(x, base_y, size, kAlignLeft, kFontMono, buf, tb.len);
        }
    }
    if (lg.pager) {
        const Rect* bx[2] = {&lg.prev, &lg.next};
        const char* ar[2] = {"<", ">"};
        const bool en[2] = {lg.page > 0, lg.page + 1 < lg.pages};
        for (int i = 0; i < 2; ++i) {
            const Rect& b = *bx[i];
            dl.set_color(kSlotInkDim, en[i] ? 0.8f : 0.35f);
            dl.rect_stroke(b.x, b.y, b.w, b.h, hair);
            txt(dl, f, b.cx(), g.snap(b.cy() - 0.5f * th), px, en[i] ? kSlotHud : kSlotHudDim, en[i] ? 1.0f : 0.5f, ar[i], kAlignCenter);
        }
        Line pg;
        pg.t.append_uint(static_cast<unsigned>(lg.page + 1), 1);
        pg.t.append("/");
        pg.t.append_uint(static_cast<unsigned>(lg.pages), 1);
        txt(dl, f, g.snap(0.5f * (lg.prev.right() + lg.next.x)), g.snap(lg.prev.cy() - 0.5f * th), px, kSlotHudDim, 1.0f,
            pg.str(), kAlignCenter);
    }
    add_cell(dl, g, f, k, lg.add, d.count == 0 && !lg.pager);
}

}  // namespace

// ---------------------------------------------------------------------------------------------- state

void State::reset() {
    wing[0].clear();
    wing[1].clear();
    pulse = 0.0f;
    bpm_held = 0.0f;
    bpm_age = 1e9f;
    last_hit = 0.0f;
}

void step(State& st, const Features& f, float dt, bool playing, bool reduced_motion) {
    if (f.jumped) {   // seek: drop the trails, keep the clock
        st.wing[0].clear();
        st.wing[1].clear();
    }
    if (playing && dt > 0.0f) st.clock += dt;
    const float lh = low_hit_of(f);
    const bool rise = lh > 0.25f && st.last_hit <= 0.25f;
    st.last_hit = lh;
    if (playing && f.bpm_conf >= 0.5f && f.bpm > 1.0f) {
        st.bpm_held = f.bpm;
        st.bpm_age = 0.0f;
    } else if (playing) {
        st.bpm_age += dt;
    }
    if (playing && (f.downbeat || rise)) st.pulse = maxf(st.pulse, f.downbeat ? 1.0f : 0.75f);
    if (dt > 0.0f) st.pulse *= std::exp(-dt / 0.18f);
    if (!playing && dt > 0.0f) {   // pause / stop: the envelope trail comes to rest with the levels (tau 0.16 s)
        const float k = std::exp(-dt / 0.16f);
        for (auto& w : st.wing)
            for (auto& row : w.data) {
                row[0] = row[0] * k < 0.002f ? 0.0f : row[0] * k;
                row[1] *= k;
            }
    }
    for (int side = 0; side < 2; ++side) {
        const float row[2] = {env_of(f, side), hit_of(f, side)};
        st.wing[side].push_on_clock(row, dt, kWingRate, playing && !reduced_motion);
    }
}

void overview_range(const float* pairs, int points, float* lo_db, float* hi_db) {
    *lo_db = -36.0f;
    *hi_db = 0.0f;
    if (!pairs || points <= 0) return;
    // 64-bin histogram of the per-point peak (max of L, R) over -60..0 dB: no heap, no sort.
    int hist[64] = {};
    float hi = -100.0f;
    int n = 0;
    for (int i = 0; i < points; ++i) {
        const float db = peak_db(maxf(pairs[2 * i], pairs[2 * i + 1]));
        if (db < -60.0f) continue;   // silence at the edges does not set the range
        hi = maxf(hi, db);
        const int b = static_cast<int>((db + 60.0f) * (64.0f / 60.0f));
        hist[b < 0 ? 0 : (b > 63 ? 63 : b)]++;
        ++n;
    }
    if (n == 0) return;
    int acc = 0, b = 0;
    while (b < 63 && (acc += hist[b]) < n / 10) ++b;
    float lo = -60.0f + static_cast<float>(b) * (60.0f / 64.0f);
    if (hi - lo < 4.0f) lo = hi - 4.0f;
    *lo_db = lo;
    *hi_db = hi;
}

int parse_playlist(const char* text, int bytes, Item* items, int max_items) {
    if (!text || bytes <= 0 || !items) return 0;
    int n = 0, i = 0;
    while (i < bytes && n < max_items) {
        int e = i;
        while (e < bytes && text[e] != '\n' && text[e] != '\0') ++e;
        // "<duration>\t<title>"
        int tab = i;
        while (tab < e && text[tab] != '\t') ++tab;
        float dur = 0.0f;
        if (tab < e) {
            float frac = 0.0f, scale = 1.0f;
            bool dot = false;
            for (int j = i; j < tab; ++j) {
                const char c = text[j];
                if (c >= '0' && c <= '9') {
                    if (dot) { scale *= 0.1f; frac += static_cast<float>(c - '0') * scale; }
                    else dur = dur * 10.0f + static_cast<float>(c - '0');
                } else if (c == '.') {
                    dot = true;
                }
            }
            dur += frac;
            if (!(dur < 1e7f)) dur = 0.0f;
        }
        const int ts = tab < e ? tab + 1 : i;
        if (e > i) items[n++] = Item{ts, e - ts, dur};
        if (e < bytes && text[e] == '\0') break;
        i = e + 1;
    }
    return n;
}

Rect window(const stage::Geo& g) { return R(g, g.lay.window); }

void draw(DrawList& dl, const stage::Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene,
          const forms::Look& k, const State& st, const Data& d_in) {
    if (!g.valid) return;
    static const Features kZero{};
    const Features& fe = f.feat ? *f.feat : kZero;
    // No playlist from the host yet: the current title is a one-item list.
    Item solo{0, f.title_len, f.duration_s};
    Data d = d_in;
    if (d.count <= 0 && f.title_len > 0) {
        d.text = f.title;
        d.items = &solo;
        d.count = 1;
        d.current = 0;
        d.page = 0;
    }

    // POSSESSED: the whole face takes the archetype palette for the few seconds of the surge. The
    // backing is the archetype's dark field tone, so light HUD text keeps >= 4.5:1 on it.
    const float pos = possessed(k);
    // POSSESSED keeps the data ground dark (QA #5): no wash over the window, strip, header text or
    // footer list. The archetype tone goes to the frame only: the wing columns and gutters get a low
    // tint (<= 8 %), the stage edges get solid accent bands, header and footer get accent rules.
    if (pos > 0.01f) {
        const Rect H = R(g, g.lay.header), F = R(g, g.lay.footer), W = R(g, g.lay.window);
        const float mid_h = F.y - H.bottom();
        dl.set_color(k.acc(kAccentField), 0.08f * pos);
        dl.rect(g.st.x, H.bottom(), W.x - g.st.x, mid_h);
        dl.rect(W.right(), H.bottom(), g.st.right() - W.right(), mid_h);
        const float band = maxf(2.0f * g.hair, g.snap(3.0f * g.u));
        dl.set_color(k.acc(kAccent), 0.85f * pos);
        dl.rect(g.st.x, g.st.y, g.st.w, band);
        dl.rect(g.st.x, g.st.bottom() - band, g.st.w, band);
        dl.rect(g.st.x, g.st.y, band, g.st.h);
        dl.rect(g.st.right() - band, g.st.y, band, g.st.h);
        const float rule = maxf(g.hair, g.snap(1.0f * g.u));
        dl.set_color(k.acc(kAccentHot), 0.7f * pos);
        dl.rect(g.st.x, g.snap(H.bottom() - rule), g.st.w, rule);
        dl.rect(g.st.x, g.snap(F.y), g.st.w, rule);
    }
    // rails between the strips (costume pattern from AWAKE on, neutral ticks at rest)
    forms::rail(dl, k, R(g, g.lay.rail_top), f.bands, kBandCount, true);
    {   // bottom divider: a plain scale (one costume rail per face keeps the draw list lean)
        const Rect rb = R(g, g.lay.rail_bottom);
        dl.set_color(kSlotInkDim, 0.5f);
        dl.line(rb.x, rb.cy(), rb.right(), rb.cy(), g.hair);
        if (pos > 0.01f) {   // POSSESSED: a solid accent bar
            dl.set_color(k.acc(kAccent), pos);
            dl.rect(rb.x, g.snap(rb.cy() - g.u), rb.w, maxf(2.0f * g.hair, g.snap(2.0f * g.u)));
        }
    }
    header(dl, g, f, k, fe, st);
    window_frame(dl, g, f, sh, scene, k);
    wings(dl, g, f, k, st, fe);
    strip(dl, g, f, k, fe);
    // costume corners on the instrument body (wings + window + strip)
    {
        const Rect body = g.lay.portrait ? R(g, Rect{g.lay.tab.x, g.lay.tab.y, g.lay.tab.w, g.lay.strip.bottom() - g.lay.tab.y})
                                     : R(g, Rect{g.lay.wing_l.x, g.lay.wing_l.y, g.lay.wing_r.right() - g.lay.wing_l.x, g.lay.wing_l.h});
        if (pos > 0.01f) {   // POSSESSED: the instrument body and the window get an accent frame
            const float lw = maxf(2.0f * g.hair, g.snap(1.5f * g.u));
            dl.set_glow(0.5f * pos);
            dl.set_color(k.acc(kAccent), 0.9f * pos);
            dl.rect_stroke(body.x - 3.0f * g.u, body.y - 2.0f * g.u, body.w + 6.0f * g.u, body.h + 4.0f * g.u, lw);
            const Rect w = R(g, g.lay.window);
            dl.set_color(k.acc(kAccentHot), 0.8f * pos);
            dl.rect_stroke(w.x, w.y, w.w, w.h, lw);
            dl.set_glow(0.0f);
        }
        const float cs = (14.0f + 12.0f * pos) * g.u;
        for (int c : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, body, c, cs);
    }
    now_line(dl, g, f, sh, d);
    overview(dl, g, f, k, d);
    track_list(dl, g, f, k, st, d);
    forms::BayIn in;
    in.position_s = f.position_s;
    in.duration_s = f.duration_s;
    in.playing = f.state == 1;
    in.lo = fe.low_hold > 0.0f ? fe.low_hold : fe.low;
    in.md = fe.mid_hold > 0.0f ? fe.mid_hold : fe.mid;
    in.hi = fe.high_spark > 0.0f ? fe.high_spark : fe.high;
    // stopped / SIGNAL LOST: no signal, no correlation reading (QA #13)
    in.corr = (f.state == 0 || sh.phase == kPhaseLost) ? 0.0f : fe.corr;
    in.pan = fe.pan;
    in.clip_l = fe.clip_l;
    in.clip_r = fe.clip_r;
    in.px = g.px;
    in.sink = f.text_sink;
    forms::bay(dl, k, R(g, g.lay.bay), g.u, in);
    // footer rule
    dl.set_color(kSlotInkDim, 0.35f);
    const float fy = g.snap(g.sy(g.lay.footer.y));
    dl.line(g.sx(g.lay.header.x + 10.0f), fy, g.sx(g.lay.header.right() - 10.0f), fy, g.hair);
}

Hit hit_test(const stage::Geo& g, const Data& d, float x, float y) {
    Hit h;
    if (!g.valid) return h;
    auto in = [&](Rect r, float pad) { return x >= r.x - pad && x < r.right() + pad && y >= r.y - pad && y < r.bottom() + pad; };
    const Rect O = R(g, g.lay.overview);
    if (in(O, 3.0f * g.u)) {
        h.kind = 2;
        h.t = clamp01((x - O.x) / maxf(O.w, 1.0f));
        return h;
    }
    const ListGeo lg = list_geo(g, d);
    for (int j = 0; j < lg.cells; ++j) {
        if (in(lg.cell[j], 0.0f)) {
            h.kind = 1;
            h.index = lg.first + j;
            return h;
        }
    }
    if (lg.add.w > 0.0f && in(lg.add, 0.0f)) {
        h.kind = 4;
        return h;
    }
    if (lg.pager) {
        if (in(lg.prev, 1.0f * g.u) && lg.page > 0) {
            h.kind = 3;
            h.index = -1;
            return h;
        }
        if (in(lg.next, 1.0f * g.u) && lg.page + 1 < lg.pages) {
            h.kind = 3;
            h.index = 1;
            return h;
        }
    }
    return h;
}

}  // namespace face
}  // namespace grwave
