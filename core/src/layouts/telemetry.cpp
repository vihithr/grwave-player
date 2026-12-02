// TELEMETRY layout: hairline chassis, chamfered panels, pixel-font HUD, archetype forms on top.
// Layer order (design §5/§6): panel + graticule, field, data, mount-point forms, flash, HUD.
#include "layouts/telemetry.h"

#include <cmath>

#include "costumes/archetype.h"
#include "costumes/forms.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"

namespace grwave {
namespace telemetry {

namespace {

const char* const kStateName[4] = {"DORMANT", "AWAKE", "MANIFEST", "POSSESSED"};

struct Metrics {
    float s, hair, tp, lp;
};

Metrics metrics(Rect vp, float dpr) {
    Metrics m;
    m.hair = dpr > 0.0f ? 1.0f / dpr : 1.0f;
    m.s = clampf(minf(vp.w, vp.h * 1.6f) / 1000.0f, 0.45f, 2.4f);
    auto snap = [&](float v) { return maxf(m.hair, std::floor(v / m.hair + 0.5f) * m.hair); };
    m.tp = snap(clampf(1.8f * m.s, 1.3f, 3.4f));
    m.lp = snap(clampf(1.25f * m.s, 1.0f, 2.4f));
    return m;
}

float chamfer_size(const Metrics& m) { return clampf(6.0f * m.s, 3.0f, 10.0f); }
float panel_pad(const Metrics& m) { return maxf(3.0f, 4.0f * m.s); }

// ---------------------------------------------------------------- text helpers

struct Text {
    DrawList& dl;
    const Frame& f;
    float draw(float x, float y, float px, int slot, float alpha, const char* s, int align = kAlignLeft) const {
        dl.set_color(slot, alpha);
        return pixel_font::draw(dl, x, y, px, s, align, 1.0f, f.text_sink);
    }
};

// Terminated buffer helper.
struct Line {
    char buf[96];
    TextBuf t{buf, 95, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

void freq_text(TextBuf& t, float hz) {
    if (hz < 1000.0f) {
        t.append_uint(static_cast<unsigned>(hz + 0.5f), 1);
        t.append("HZ");
    } else {
        t.append_fixed1(hz / 1000.0f);
        t.append("KHZ");
    }
}

// ---------------------------------------------------------------- clip with wipe awareness

struct Clip {
    bool wipe = false;
    Rect r{0, 0, 0, 0};
    void set(DrawList& dl, Rect c) const {
        dl.clip_reset();
        if (wipe) c = intersect(c, r);
        dl.clip_rect(c.x, c.y, c.w, c.h);
    }
    void end(DrawList& dl) const {
        dl.clip_reset();
        if (wipe) dl.clip_rect(r.x, r.y, r.w, r.h);
    }
};

// ---------------------------------------------------------------- chassis

void panel_fill(DrawList& dl, Rect r, const Metrics& m) {
    const float c = chamfer_size(m);
    dl.set_color(kSlotScreen, 1.0f);
    shapes::chamfer_fill(dl, r, c, shapes::kTL | shapes::kBR);
}

void panel_border(DrawList& dl, Rect r, const Metrics& m, float surge, int hot_slot) {
    const float c = chamfer_size(m);
    dl.set_color(kSlotInkDim, 0.6f);
    shapes::chamfer_stroke(dl, r, c, m.hair, shapes::kTL | shapes::kBR);
    if (surge > 0.02f) {
        dl.set_glow(0.7f);
        dl.set_color(hot_slot, 0.8f * surge);
        shapes::chamfer_stroke(dl, r, c, maxf(m.hair, 1.0f), shapes::kTL | shapes::kBR);
        dl.set_glow(0.0f);
    }
}

void panel_title(const Text& tx, Rect r, const Metrics& m, const char* left, const char* right) {
    const float ps = panel_pad(m);
    const float y = r.y + ps;
    tx.draw(r.x + ps * 1.5f + chamfer_size(m) * 0.4f, y, m.lp, kSlotHudDim, 1.0f, left);
    if (right) tx.draw(r.right() - ps * 1.5f, y, m.lp, kSlotHudDim, 1.0f, right, kAlignRight);
    tx.dl.set_color(kSlotInkDim, 0.35f);
    tx.dl.line(r.x + ps, y + 7.0f * m.lp + ps * 0.7f, r.right() - ps, y + 7.0f * m.lp + ps * 0.7f, m.hair);
}

void spectrum_graticule(const Text& tx, const Frame& f, const Panels& P, const Metrics& m) {
    DrawList& dl = tx.dl;
    const Rect pl = P.spectrum_plot;
    if (pl.w < 20.0f || pl.h < 12.0f) return;
    dl.set_color(kSlotInkDim, 0.26f);
    for (float db = -12.0f; db > f.db_floor; db -= 12.0f) {
        const float y = pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor;
        dl.line(pl.x, y, pl.right(), y, m.hair);
    }
    // frame ticks on the left edge: every 6 dB
    dl.set_color(kSlotInkDim, 0.7f);
    for (float db = 0.0f; db > f.db_floor; db -= 6.0f) {
        const float y = pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor;
        dl.line(pl.x - 3.0f, y, pl.x, y, m.hair);
    }
    static const float kMarks[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
    static const char* const kText[] = {"50", "100", "200", "500", "1K", "2K", "5K", "10K"};
    const bool dense = pl.w > 380.0f;
    const float lr = std::log(f.band_hi_hz / f.band_lo_hz);
    for (int i = 0; i < 8; ++i) {
        if (!dense && (i % 3) != 1) continue;
        if (kMarks[i] <= f.band_lo_hz || kMarks[i] >= f.band_hi_hz) continue;
        const float x = pl.x + pl.w * std::log(kMarks[i] / f.band_lo_hz) / lr;
        dl.set_color(kSlotInkDim, 0.2f);
        dl.line(x, pl.y, x, pl.bottom(), m.hair);
        dl.set_color(kSlotInkDim, 0.8f);
        dl.line(x, pl.bottom(), x, pl.bottom() + 3.0f, m.hair);
        tx.draw(x, pl.bottom() + 4.0f, m.lp, kSlotHudDim, 1.0f, kText[i], kAlignCenter);
    }
    // dB labels
    for (float db = 0.0f; db > f.db_floor + 1.0f; db -= 12.0f) {
        const float y = pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor;
        Line ln;
        if (db < 0.0f) ln.t.append("-");
        ln.t.append_uint(static_cast<unsigned>(db < 0.0f ? -db : db), 1);
        float ty = y - 3.5f * m.lp;
        if (ty < pl.y - 1.0f) ty = pl.y - 1.0f;
        tx.draw(pl.x - 5.0f, ty, m.lp, kSlotHudDim, 1.0f, ln.str(), kAlignRight);
    }
}

void scope_graticule(DrawList& dl, const Panels& P, const Metrics& m) {
    const Rect pl = P.scope_plot;
    if (pl.w < 20.0f || pl.h < 10.0f) return;
    dl.set_color(kSlotInkDim, 0.22f);
    for (int i = 1; i < 10; ++i) {
        const float x = pl.x + pl.w * static_cast<float>(i) / 10.0f;
        dl.line(x, pl.y, x, pl.bottom(), m.hair);
    }
    for (int i = 1; i < 8; ++i) {
        const float y = pl.y + pl.h * static_cast<float>(i) / 8.0f;
        dl.line(pl.x, y, pl.right(), y, m.hair);
    }
    dl.set_color(kSlotInkDim, 0.5f);
    const float cx = pl.cx(), cy = pl.cy();
    const float tick = maxf(2.0f, 3.0f * m.s);
    for (int i = 1; i < 50; ++i) {
        const float x = pl.x + pl.w * static_cast<float>(i) / 50.0f;
        dl.line(x, cy - tick, x, cy + tick, m.hair);
    }
    for (int i = 1; i < 40; ++i) {
        const float y = pl.y + pl.h * static_cast<float>(i) / 40.0f;
        dl.line(cx - tick, y, cx + tick, y, m.hair);
    }
    dl.set_color(kSlotInkDim, 0.4f);
    dl.line(pl.x, pl.y + pl.h * 0.27f, pl.right(), pl.y + pl.h * 0.27f, m.hair);   // trace baselines
    dl.line(pl.x, pl.y + pl.h * 0.73f, pl.right(), pl.y + pl.h * 0.73f, m.hair);
}

// DORMANT face of the entity window: a neutral lab reticle with a breathing lamp.
void entity_idle(const Text& tx, const Frame& f, Rect box, const Metrics& m, float fade) {
    if (fade <= 0.01f) return;
    DrawList& dl = tx.dl;
    const float cx = box.cx(), cy = box.cy();
    const float R = 0.5f * minf(box.w, box.h) * 0.72f;
    if (R < 12.0f) return;
    dl.set_color(kSlotInkDim, 0.55f * fade);
    dl.arc(cx, cy, R, 0.0f, kTau, m.hair);
    dl.arc(cx, cy, R * 0.66f, 0.0f, kTau, m.hair);
    dl.arc(cx, cy, R * 0.18f, 0.0f, kTau, m.hair);
    dl.line(cx - R * 1.12f, cy, cx - R * 0.3f, cy, m.hair);
    dl.line(cx + R * 0.3f, cy, cx + R * 1.12f, cy, m.hair);
    dl.line(cx, cy - R * 1.12f, cx, cy - R * 0.3f, m.hair);
    dl.line(cx, cy + R * 0.3f, cx, cy + R * 1.12f, m.hair);
    for (int i = 0; i < 72; ++i) {
        const float a = kTau * static_cast<float>(i) / 72.0f;
        const float r1 = R * (i % 6 == 0 ? 0.9f : 0.95f);
        dl.line(cx + std::cos(a) * r1, cy + std::sin(a) * r1, cx + std::cos(a) * R, cy + std::sin(a) * R, m.hair);
    }
    const float breath = f.reduced_motion ? 0.7f : 0.5f + 0.5f * std::sin(f.time_s * 1.4f);
    dl.set_glow(0.5f);
    dl.set_color(kSlotPrimary, (0.25f + 0.7f * breath) * fade);
    const float lamp = maxf(3.0f, R * 0.09f);
    dl.rect(cx - 0.5f * lamp, cy - 0.5f * lamp, lamp, lamp);
    dl.set_glow(0.0f);
    tx.draw(cx, cy + R * 1.2f, m.lp, kSlotHudDim, fade, "NO ENTITY / SCANNING", kAlignCenter);
}

// Ghost afterimages: earlier band shapes drift upward and fade (Phase 1 behaviour).
void ghosts(DrawList& dl, const Frame& f, Rect pl, float hair, float s) {
    if (f.reduced_motion || !f.ghosts) return;
    float xy[kBandCount * 2];
    const float slot_w = pl.w / static_cast<float>(kBandCount);
    dl.set_glow(0.35f);
    for (int g = 0; g < kGhostSlots; ++g) {
        const Ghost& gh = f.ghosts[g];
        if (!gh.live || gh.age >= f.ghost_life_s) continue;
        const float life = 1.0f - gh.age / f.ghost_life_s;
        const float lift = gh.age * pl.h * 0.45f;
        for (int b = 0; b < kBandCount; ++b) {
            xy[2 * b] = pl.x + (static_cast<float>(b) + 0.5f) * slot_w;
            xy[2 * b + 1] = maxf(pl.y, pl.bottom() - gh.bands[b] * pl.h - lift);
        }
        dl.set_color(kSlotGlow, 0.3f * life * life);
        dl.polyline(maxf(hair, 1.2f * s), kBandCount, xy);
    }
    dl.set_glow(0.0f);
}

// ---------------------------------------------------------------- scene (archetype dependent)

struct Scene {
    DrawList& dl;
    const Frame& f;
    const Panels& P;
    Clip clip;
};

void scene(const Scene& sc, const forms::Look& k) {
    DrawList& dl = sc.dl;
    const Frame& f = sc.f;
    const Panels& P = sc.P;

    // fields behind the data, one clip per panel
    if (k.r1 > 0.01f) {
        sc.clip.set(dl, P.spectrum_plot);
        forms::field(dl, k, P.spectrum_plot, f.energy);
        sc.clip.set(dl, P.entity);
        forms::field(dl, k, P.entity, f.energy);
        sc.clip.end(dl);
    }

    ghosts(dl, f, P.spectrum_plot, P.hair, P.s);
    forms::spectrum(dl, k, P.spectrum_plot, f.bands, f.peaks, kBandCount);

    const Rect ebox = P.entity.inset(panel_pad({P.s, P.hair, P.hud_px, P.label_px}) * 2.0f, 0.0f);
    const Rect e2{ebox.x, P.entity.y + 7.0f * P.label_px + 2.0f * panel_pad({P.s, P.hair, P.hud_px, P.label_px}),
                  ebox.w, P.entity.h - 7.0f * P.label_px - 3.0f * panel_pad({P.s, P.hair, P.hud_px, P.label_px})};
    sc.clip.set(dl, P.entity);
    forms::emblem(dl, k, e2, f.bands, kBandCount);
    sc.clip.end(dl);

    for (int ch = 0; ch < 2; ++ch) {
        const Rect d = P.dial[ch];
        const float ps = panel_pad({P.s, P.hair, P.hud_px, P.label_px});
        const Rect box{d.x + ps, d.y + 7.0f * P.label_px + 2.0f * ps, d.w - 2.0f * ps, d.h - 7.0f * P.label_px - 3.0f * ps};
        forms::dial(dl, k, box, f.levels[ch], f.levels[2 + ch], ch, f.level_db_floor);
    }

    forms::scope(dl, k, P.scope_plot, *f.scope);
    forms::rail(dl, k, P.rail_top, f.bands, kBandCount, true);
    forms::rail(dl, k, P.rail_bot, f.bands, kBandCount, false);
    const Rect corner_box = P.face;
    for (int c : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, corner_box, c, P.corner);
}

}  // namespace

// ---------------------------------------------------------------- geometry

Panels layout(Rect vp, float dpr, int rows) {
    Panels P{};
    P.valid = false;
    if (!(vp.w >= 96.0f && vp.h >= 96.0f)) return P;
    const Metrics m = metrics(vp, dpr);
    P.s = m.s;
    P.hair = m.hair;
    P.hud_px = m.tp;
    P.label_px = m.lp;
    P.narrow = vp.w < kNarrowWidth;
    P.header_rows = rows;

    const float margin = clampf(7.0f * m.s, 3.0f, 16.0f);
    const float pad = clampf(10.0f * m.s, 5.0f, 20.0f);
    const float gap = clampf(8.0f * m.s, 4.0f, 16.0f);
    const float gs = clampf(28.0f * m.s, 16.0f, 44.0f);
    P.corner = gs;
    P.face = vp.inset(margin, margin);
    const Rect face = P.face;

    const float line_h = 7.0f * m.tp;
    const float hh = maxf(gs, static_cast<float>(rows) * line_h + static_cast<float>(rows - 1) * maxf(2.0f, 3.0f * m.s) + pad * 0.6f);
    const float side_pad = gs + pad * 0.9f;
    P.header = Rect{face.x + side_pad, face.y + pad * 0.5f, face.w - 2.0f * side_pad, hh};
    const float rh = maxf(gs, line_h * 1.5f + pad * 0.6f);
    P.readout = Rect{face.x + side_pad, face.bottom() - pad * 0.5f - rh, face.w - 2.0f * side_pad, rh};

    const float rail_h = clampf(13.0f * m.s, 8.0f, 24.0f);
    const float ix = face.x + pad, iw = face.w - 2.0f * pad;
    P.rail_top = Rect{ix, P.header.bottom() + gap * 0.5f, iw, rail_h};
    P.rail_bot = Rect{ix, P.readout.y - gap * 0.5f - rail_h, iw, rail_h};
    const float by = P.rail_top.bottom() + gap;
    const float bh = P.rail_bot.y - gap - by;
    if (bh < 60.0f) return P;

    if (!P.narrow) {
        const float main_h = (bh - gap) * 0.62f;
        const float scope_h = bh - gap - main_h;
        float dcol = (main_h - gap) * 0.5f;
        float side = main_h;
        if (iw - side - dcol - 2.0f * gap < 0.42f * iw) {
            side = minf(main_h, iw * 0.30f);
            dcol = minf(dcol, iw * 0.12f);
        }
        const float spec_w = iw - side - dcol - 2.0f * gap;
        P.spectrum = Rect{ix, by, spec_w, main_h};
        P.entity = Rect{P.spectrum.right() + gap, by, side, main_h};
        const float dh = (main_h - gap) * 0.5f;
        P.dial[0] = Rect{P.entity.right() + gap, by, dcol, dh};
        P.dial[1] = Rect{P.entity.right() + gap, by + dh + gap, dcol, dh};
        P.scope = Rect{ix, by + main_h + gap, iw, scope_h};
    } else {
        const float spec_h = bh * 0.38f;
        const float row_h = bh * 0.30f;
        const float scope_h = bh - spec_h - row_h - 2.0f * gap;
        P.spectrum = Rect{ix, by, iw, spec_h};
        const float side = minf(row_h, iw * 0.46f);
        const float dw = (iw - side - 2.0f * gap) * 0.5f;
        const float ry = by + spec_h + gap;
        P.entity = Rect{ix, ry, side, row_h};
        P.dial[0] = Rect{ix + side + gap, ry, dw, row_h};
        P.dial[1] = Rect{ix + side + 2.0f * gap + dw, ry, dw, row_h};
        P.scope = Rect{ix, ry + row_h + gap, iw, scope_h};
    }

    const float ps = panel_pad(m);
    const float title_h = 7.0f * m.lp + 2.0f * ps;
    const float gl = pixel_font::width_n(3, m.lp) + ps;
    const float bottom_strip = 7.0f * m.lp + 1.5f * ps;
    P.spectrum_plot = Rect{P.spectrum.x + gl + ps, P.spectrum.y + title_h, P.spectrum.w - gl - 2.0f * ps - ps,
                           P.spectrum.h - title_h - bottom_strip};
    P.scope_plot = Rect{P.scope.x + 1.5f * ps, P.scope.y + title_h, P.scope.w - 3.0f * ps, P.scope.h - title_h - 1.5f * ps};
    P.valid = true;
    return P;
}

// ---------------------------------------------------------------- build

void build(DrawList& dl, const Frame& f, Rect vp) {
    dl.clear(kSlotBg);
    const Metrics m = metrics(vp, f.dpr);
    static const ActivationOut kIdle{};
    static const StageOut kIdleStage{};
    const ActivationOut& act = f.act ? *f.act : kIdle;
    const StageOut& stage = f.stage ? *f.stage : kIdleStage;
    const Archetype& arch = archetype(stage.archetype);
    const Archetype& prev = archetype(stage.prev);
    const Text tx{dl, f};

    // ---- HUD strings (also decide how many header rows are needed)
    Line la, lb, lc;
    la.t.append("[");
    la.t.append(arch.code);
    la.t.append("] ");
    la.t.append(arch.name);
    la.t.append(" // ");
    la.t.append(arch.tradition);
    lb.t.append("STATE ");
    const int st = act.state < 0 ? 0 : (act.state > 3 ? 3 : act.state);
    for (int i = 0; i < 4; ++i) lb.t.append(i <= st ? "{" : "}");
    lb.t.append(" ");
    lb.t.append(kStateName[st]);
    const bool wiping = stage.transition_t < 1.0f;
    if (wiping) {
        lc.t.append("TUNING ");
        lc.t.append_fixed2(13.70f + clamp01(stage.transition_t) * (66.60f - 13.70f));
    } else if (stage.mode == 1) {
        lc.t.append("CONTEST ");
        const float left = f.contest_period_s - stage.turn_elapsed_s;
        lc.t.append_mmss(left > 0.0f ? left : 0.0f);
    } else {
        lc.t.append("MANUAL");
    }
    const char* sa = la.str();
    const char* sb = lb.str();
    const char* sc = lc.str();

    Panels P = layout(vp, f.dpr, 2);
    if (!P.valid && vp.w >= 96.0f && vp.h >= 96.0f) P = layout(vp, f.dpr, 2);
    if (!(vp.w >= 96.0f && vp.h >= 96.0f)) return;
    const float gapx = 3.0f * 6.0f * m.tp;
    const float need = pixel_font::width(sa, m.tp) + pixel_font::width(sb, m.tp) + pixel_font::width(sc, m.tp) + 2.0f * gapx;
    const int rows = need <= P.header.w ? 2 : 3;
    if (rows != 2) P = layout(vp, f.dpr, rows);
    if (!P.valid) {   // too small for panels: frame and the HUD only
        dl.set_color(kSlotInkDim, 0.6f);
        dl.rect_stroke(P.face.x, P.face.y, P.face.w, P.face.h, m.hair);
        return;
    }

    // ---- looks
    forms::Look cur;
    cur.a = &arch;
    cur.r1 = unit(act.reveal_awake);
    cur.r2 = unit(act.reveal_manifest);
    cur.surge = unit(act.surge);
    cur.flash = unit(act.flash);
    cur.state = st;
    cur.time = f.time_s;
    cur.hair = m.hair;
    cur.s = m.s;
    cur.reduced = f.reduced_motion;
    forms::Look old = cur;
    old.a = &prev;

    // ---- frame + panels
    const int hot = cur.acc(kAccentHot);
    dl.set_color(kSlotInkDim, 0.5f);
    dl.rect_stroke(P.face.x, P.face.y, P.face.w, P.face.h, m.hair);
    dl.set_color(kSlotInkDim, 0.22f);
    dl.rect_stroke(P.face.x + 3.0f, P.face.y + 3.0f, P.face.w - 6.0f, P.face.h - 6.0f, m.hair);
    if (cur.surge > 0.02f) {
        dl.set_glow(0.8f);
        dl.set_color(hot, 0.7f * cur.surge);
        dl.rect_stroke(P.face.x, P.face.y, P.face.w, P.face.h, maxf(m.hair, 1.0f));
        dl.set_glow(0.0f);
    }
    const Rect panels[5] = {P.spectrum, P.entity, P.dial[0], P.dial[1], P.scope};
    for (const Rect& r : panels) panel_fill(dl, r, m);
    spectrum_graticule(tx, f, P, m);
    scope_graticule(dl, P, m);
    entity_idle(tx, f, P.entity.inset(2.0f, 2.0f), m, 1.0f - 0.85f * cur.r1);

    // ---- scene, with the slice wipe (or a crossfade under reduced motion) between archetypes
    Scene scn{dl, f, P, Clip{}};
    if (wiping && stage.prev != stage.archetype) {
        const float t = clamp01(stage.transition_t);
        if (f.reduced_motion) {
            old.alpha = 1.0f - t;
            cur.alpha = t;
            scene(scn, old);
            scene(scn, cur);
        } else {
            const float scan_y = P.face.y + (1.0f - t) * P.face.h;
            scn.clip = Clip{true, Rect{vp.x, vp.y, vp.w, scan_y - vp.y}};
            scn.clip.set(dl, scn.clip.r);
            scene(scn, old);
            scn.clip = Clip{true, Rect{vp.x, scan_y, vp.w, vp.bottom() - scan_y}};
            scn.clip.set(dl, scn.clip.r);
            scene(scn, cur);
            dl.clip_reset();
            // one-row static band on the scan line
            const float row = maxf(m.hair * 2.0f, 2.0f);
            dl.set_color(kSlotInk, 0.55f);
            dl.rect(P.face.x, scan_y - row * 0.5f, P.face.w, row);
            float xy[2 * 96];
            int n = 0;
            const unsigned seed = static_cast<unsigned>(f.time_s * 60.0f);
            for (int i = 0; i < 96; ++i) {
                const float u = hash01(seed * 131u + static_cast<unsigned>(i) * 17u);
                const float v = hash01(seed * 733u + static_cast<unsigned>(i) * 29u);
                xy[2 * n] = P.face.x + u * P.face.w;
                xy[2 * n + 1] = scan_y + (v - 0.5f) * row * 4.0f;
                ++n;
            }
            dl.set_color(kSlotInkDim, 0.7f);
            dl.dots(maxf(m.hair * 2.0f, 2.0f), n, xy);
        }
    } else {
        scene(scn, cur);
    }
    dl.set_glow(0.0f);
    dl.clip_reset();

    // ---- one controlled flash at the surge rise (limited by the activation module)
    if (cur.flash > 0.01f && !f.reduced_motion) {
        dl.set_color(kSlotFlash, 0.12f * cur.flash);
        dl.rect(P.face.x, P.face.y, P.face.w, P.face.h);
    }

    // ---- HUD, labels, readout (always last, never recoloured below contrast)
    // header row 1: brand + lamps
    const float hx = P.header.x, hy = P.header.y;
    const float line_h = 7.0f * m.tp;
    const float row_gap = maxf(2.0f, 3.0f * m.s);
    const float brand_px = maxf(m.hair, std::floor(m.tp * 1.35f / m.hair + 0.5f) * m.hair);
    dl.set_glow(0.35f);
    const float bw = tx.draw(hx, hy, brand_px, kSlotInk, 1.0f, "GR`AVE");
    dl.set_glow(0.0f);
    tx.draw(hx + bw + 4.0f * m.tp, hy + (7.0f * brand_px - line_h) * 0.5f + 0.0f, m.tp, kSlotHudDim, 1.0f, "// TELEMETRY LAB");
    {   // lamps, right aligned: SIGNAL then PWR
        const float ly = hy + (7.0f * brand_px - 7.0f * m.lp) * 0.5f;
        const float lamp = 5.0f * m.lp;
        float x = P.header.right();
        x -= pixel_font::width("SIGNAL", m.lp);
        tx.draw(x, ly, m.lp, kSlotHudDim, 1.0f, "SIGNAL");
        x -= lamp + 3.0f * m.lp;
        dl.set_color(f.signal ? kSlotWarn : kSlotGrid, 1.0f);
        if (f.signal) dl.set_glow(0.8f);
        dl.rect(x, ly + 1.0f * m.lp, lamp, lamp);
        dl.set_glow(0.0f);
        x -= 4.0f * m.lp + pixel_font::width("PWR", m.lp);
        tx.draw(x, ly, m.lp, kSlotHudDim, 1.0f, "PWR");
        x -= lamp + 3.0f * m.lp;
        dl.set_glow(0.6f);
        dl.set_color(kSlotPrimary, 1.0f);
        dl.rect(x, ly + 1.0f * m.lp, lamp, lamp);
        dl.set_glow(0.0f);
    }
    // header row 2 (and 3)
    const float y2 = hy + 7.0f * brand_px + row_gap;
    const float sw = 3.0f * m.tp;   // accent swatch before the code
    dl.set_color(cur.acc(kAccent), 0.25f + 0.75f * cur.r1);
    dl.rect(hx, y2, sw, line_h);
    tx.draw(hx + sw + 2.0f * m.tp, y2, m.tp, kSlotHud, 1.0f, sa);
    if (rows == 2) {
        const float wb = pixel_font::width(sb, m.tp);
        const float wc = pixel_font::width(sc, m.tp);
        const float mid = hx + sw + 2.0f * m.tp + pixel_font::width(sa, m.tp);
        const float room_l = mid + gapx;
        const float room_r = P.header.right() - wc - gapx;
        tx.draw(room_l + maxf(0.0f, (room_r - room_l - wb) * 0.5f), y2, m.tp, kSlotHud, 1.0f, sb);
        tx.draw(P.header.right(), y2, m.tp, kSlotHud, 1.0f, sc, kAlignRight);
    } else {
        tx.draw(P.header.right(), y2, m.tp, kSlotHud, 1.0f, sc, kAlignRight);
        tx.draw(hx, y2 + line_h + row_gap, m.tp, kSlotHud, 1.0f, sb);
    }

    // panel borders and titles
    for (const Rect& r : panels) panel_border(dl, r, m, cur.surge, hot);
    {
        Line r1;
        int pk = 0;
        for (int b = 1; b < kBandCount; ++b)
            if (f.bands[b] > f.bands[pk]) pk = b;
        if (f.bands[pk] > 0.02f) {
            const float hz = f.band_lo_hz * std::pow(f.band_hi_hz / f.band_lo_hz, (static_cast<float>(pk) + 0.5f) / kBandCount);
            r1.t.append("PK ");
            freq_text(r1.t, hz);
            r1.t.append(" ");
            const int db = static_cast<int>(f.db_floor + unit(f.bands[pk]) * -f.db_floor - 0.5f);
            if (db < 0) r1.t.append("-");
            r1.t.append_uint(static_cast<unsigned>(db < 0 ? -db : db), 1);
            r1.t.append("DB");
        } else {
            r1.t.append("PK --");
        }
        panel_title(tx, P.spectrum, m, "SPECTRUM 43B 30HZ-16KHZ", r1.str());
    }
    {
        const char* e = st == 0 ? "IDLE" : (st == 1 ? "TRACE" : (st == 2 ? "LOCKED" : "SURGE"));
        Line el;
        el.t.append(arch.code);
        el.t.append(" ");
        el.t.append(e);
        panel_title(tx, P.entity, m, "ENTITY", el.str());
    }
    panel_title(tx, P.dial[0], m, "LEVEL L", nullptr);
    panel_title(tx, P.dial[1], m, "LEVEL R", nullptr);
    {
        Line sl;
        if (f.sample_rate > 0) {
            sl.t.append_fixed1(1000.0f * static_cast<float>(f.scope_span_samples) / static_cast<float>(f.sample_rate) / 10.0f);
            sl.t.append(" MS/DIV");
        }
        panel_title(tx, P.scope, m, "SCOPE CH1 L / CH2 R", sl.str());
        tx.draw(P.scope_plot.x + 3.0f, P.scope_plot.y + 3.0f, m.lp, kSlotPrimary, 1.0f, "CH1");
        tx.draw(P.scope_plot.x + 3.0f, P.scope_plot.y + P.scope_plot.h * 0.5f + 3.0f, m.lp, kSlotSecondary, 1.0f, "CH2");
    }

    // readout row
    {
        const Rect r = P.readout;
        const float cy = r.cy();
        dl.set_color(kSlotInkDim, 0.4f);
        dl.line(r.x, r.y, r.right(), r.y, m.hair);
        const float ty = cy - 3.5f * m.tp;
        const float lw = tx.draw(r.x, ty, m.tp, kSlotHudDim, 1.0f, "NOW SUMMONING");
        Line tl;
        tl.t.append_mmss(f.position_s);
        tl.t.append(" / ");
        tl.t.append_mmss(f.duration_s);
        const float tw = tx.draw(r.right(), ty, m.tp, kSlotHud, 1.0f, tl.str(), kAlignRight);
        const float size = clampf(7.0f * m.tp * 1.15f, 9.0f, 24.0f);
        const float x0 = r.x + lw + 4.0f * m.tp;
        const float avail = r.right() - tw - 4.0f * m.tp - x0;
        const int max_cp = static_cast<int>(avail / (0.62f * size));
        char nbuf[kTitleCapacity + 8];
        TextBuf n{nbuf, static_cast<int>(sizeof(nbuf)), 0};
        if (max_cp > 2) {
            if (f.title_len > 0) n.append_utf8_clipped(f.title, f.title_len, max_cp);
            else n.append("\xE2\x80\x94");   // em dash: nothing summoned yet
        }
        if (n.len > 0) {
            dl.set_glow(0.4f);
            dl.set_color(kSlotPrimary, 0.97f);
            dl.text(x0, cy + size * 0.36f, size, kAlignLeft, kFontMono, n.data, n.len);
            dl.set_glow(0.0f);
        }
    }
}

}  // namespace telemetry
}  // namespace grwave
