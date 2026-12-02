#include "layouts/stage.h"

#include <cmath>

#include "costumes/archetype.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"
#include "render/theme_slots.h"

namespace grwave {
namespace stage {

namespace {

const char* const kStateName[4] = {"DORMANT", "AWAKE", "MANIFEST", "POSSESSED"};

// Terminated line buffer.
struct Line {
    char buf[128];
    TextBuf t{buf, 127, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
    void clear() { t.len = 0; }
};

float txt(DrawList& dl, const Frame& f, float x, float y, float px, int slot, float alpha, const char* s,
          int align = kAlignLeft) {
    dl.set_color(slot, alpha);
    return pixel_font::draw(dl, x, y, px, s, align, 1.0f, f.text_sink);
}

float device_px(float units, float u, float dpr) {
    const float d = std::floor(units * u * dpr + 0.5f);
    return (d < 1.0f ? 1.0f : d) / dpr;
}

int clamp_state(int s) { return s < 0 ? 0 : (s > 3 ? 3 : s); }

}  // namespace

float Geo::snap(float v) const { return std::floor(v * dpr + 0.5f) / dpr; }

Rect Geo::rect(float x, float y, float w, float h) const {
    const float x0 = snap(sx(x)), y0 = snap(sy(y));
    return Rect{x0, y0, snap(sx(x + w)) - x0, snap(sy(y + h)) - y0};
}

Geo fit(Rect vp, float dpr) {
    Geo g;
    g.vp = vp;
    g.dpr = dpr > 0.0f && dpr == dpr ? dpr : 1.0f;
    g.hair = 1.0f / g.dpr;
    if (!(vp.w >= 32.0f && vp.h >= 18.0f)) return g;
    g.u = minf(vp.w / kW, vp.h / kH);
    const float w = kW * g.u, h = kH * g.u;
    g.st = Rect{g.snap(vp.x + 0.5f * (vp.w - w)), g.snap(vp.y + 0.5f * (vp.h - h)), w, h};
    // HUD type: 1.7 units rounds to 2 device px per font pixel from about u = 0.9 (a 1280 x 720
    // window letterboxes the stage at u ~ 1.25), 3 px at 1920 x 1080.
    g.px = device_px(1.7f, g.u, g.dpr);
    g.px_mark = device_px(2.8f, g.u, g.dpr);
    g.px_big = device_px(3.4f, g.u, g.dpr);
    g.valid = true;
    return g;
}

float header_h(float bleed) { return lerpf(32.0f, 25.0f, unit(bleed)); }
float footer_h(float bleed) { return lerpf(30.0f, 25.0f, unit(bleed)); }

Rect body(const Geo& g, float open, float bleed) {
    // Safe area: the body never reaches under the strips at this bleed (the HUD draws them at
    // header_h(bleed) / footer_h(bleed)), so scene readouts at the body edge stay visible.
    const float top_min = header_h(bleed) + 2.0f;
    const float bottom_max = kH - footer_h(bleed) - 2.0f;
    open = smooth01(open);
    bleed = smooth01(bleed);
    // DORMANT: a small clinical window; MANIFEST: the whole space between the strips;
    // POSSESSED: the full stage width, clear of the retracted strips (scene readouts stay visible).
    const float d[4] = {112.0f, 62.0f, 736.0f, 414.0f};
    const float m[4] = {12.0f, header_h(0.0f) + 6.0f, kW - 24.0f, kH - header_h(0.0f) - footer_h(0.0f) - 12.0f};
    const float full[4] = {0.0f, header_h(1.0f) + 2.0f, kW, kH - header_h(1.0f) - footer_h(1.0f) - 4.0f};
    float r[4];
    for (int i = 0; i < 4; ++i) r[i] = lerpf(lerpf(d[i], m[i], open), full[i], bleed);
    const float y0 = maxf(r[1], top_min);
    const float y1 = minf(r[1] + r[3], bottom_max);
    // Snap inward so the device-pixel rounding never pushes the edge under a strip.
    const Rect out = g.rect(r[0], y0, r[2], y1 - y0);
    const float lo = g.sy(top_min), hi = g.sy(bottom_max);
    const float oy0 = out.y < lo ? std::ceil(lo * g.dpr) / g.dpr : out.y;
    const float oy1 = out.bottom() > hi ? std::floor(hi * g.dpr) / g.dpr : out.bottom();
    return Rect{out.x, oy0, out.w, oy1 - oy0};
}

// ------------------------------------------------------------------------------------- backdrop

void backdrop(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, Rect b, const forms::Look& k) {
    (void)f;
    dl.clear(kSlotBg);
    if (!g.valid) return;
    const Rect st = g.st;
    dl.set_color(kSlotScreen, 1.0f);
    dl.rect(st.x, st.y, st.w, st.h);

    const float hair = g.hair;
    const float clinical = (1.0f - smooth01(sh.open)) * (1.0f - sh.bleed);
    const float u = g.u;
    // DORMANT: a hairline instrument window with a tick scale; it dissolves as the scene opens.
    if (clinical > 0.01f) {
        dl.set_color(kSlotInkDim, 0.45f * clinical);
        dl.rect_stroke(b.x, b.y, b.w, b.h, hair);
        dl.set_color(kSlotInkDim, 0.5f * clinical);
        const int n = 48;
        for (int i = 1; i < n; ++i) {
            const float x = g.snap(b.x + b.w * static_cast<float>(i) / n);
            const float len = (i % 8 == 0 ? 5.0f : 2.5f) * u;
            dl.line(x, b.y, x, b.y + len, hair);
            dl.line(x, b.bottom() - len, x, b.bottom(), hair);
        }
        for (int i = 1; i < 28; ++i) {
            const float y = g.snap(b.y + b.h * static_cast<float>(i) / 28);
            const float len = (i % 7 == 0 ? 5.0f : 2.5f) * u;
            dl.line(b.x, y, b.x + len, y, hair);
            dl.line(b.right() - len, y, b.right(), y, hair);
        }
    }
    // Corner brackets of the body in every state (the fixed grammar of the stage).
    const float arm = 10.0f * u;
    dl.set_color(kSlotInkDim, 0.75f * (1.0f - 0.6f * sh.bleed));
    for (int c : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, b, c, arm, hair);
    // Accent ticks seep into the brackets from AWAKE on (base slots only in DORMANT).
    if (k.r1 > 0.02f) {
        dl.set_color(k.acc(kAccent), 0.6f * k.r1 * (1.0f - sh.bleed));
        const float a2 = 4.0f * u;
        dl.line(b.x - 3.0f * u, b.y + arm + 3.0f * u, b.x - 3.0f * u, b.y + arm + 3.0f * u + a2, hair);
        dl.line(b.right() + 3.0f * u, b.bottom() - arm - 3.0f * u - a2, b.right() + 3.0f * u, b.bottom() - arm - 3.0f * u,
                hair);
    }
}

// ------------------------------------------------------------------------------------- overlays

bool replaces_scene(const ShowOut& sh) { return sh.phase == kPhaseBoot || sh.phase == kPhaseLost; }

namespace {

void boot(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, Rect b) {
    const float u = g.u, hair = g.hair;
    const float t = sh.phase_t;
    const float len = sh.phase_len > 0.1f ? sh.phase_len : 1.0f;
    const float cx = b.cx(), cy = b.cy();
    const float big = g.px_big;
    if (sh.relock) {
        const float a = clamp01(t / 0.2f) * (1.0f - clamp01((t - len + 0.25f) / 0.25f));
        txt(dl, f, cx, cy - 3.5f * big, big, kSlotPrimary, a, "SIGNAL LOCKED", kAlignCenter);
        txt(dl, f, cx, cy + 6.0f * big, g.px, kSlotHudDim, a, "NEXT CARRIER ACQUIRED", kAlignCenter);
        return;
    }
    // 0 .. 62 %: CALIBRATING with a cursor sweeping the 43 band ticks; then SIGNAL LOCKED.
    const float cal_end = 0.62f * len;
    const float rowW = minf(b.w * 0.7f, 430.0f * u);
    const float x0 = g.snap(cx - 0.5f * rowW);
    const float ty = g.snap(cy + 8.0f * u);
    const float sweep = f.reduced_motion ? 1.0f : clamp01((t - 0.15f) / maxf(0.1f, cal_end - 0.25f));
    const int lit = static_cast<int>(sweep * 43.0f + 0.5f);
    for (int i = 0; i < 43; ++i) {
        const float x = g.snap(x0 + rowW * (static_cast<float>(i) + 0.5f) / 43.0f);
        const bool on = i < lit;
        dl.set_color(on ? kSlotPrimary : kSlotInkDim, on ? 0.9f : 0.4f);
        dl.line(x, ty, x, ty + (i % 6 == 0 ? 9.0f : 5.0f) * u, maxf(hair, g.snap(1.0f * u)));
    }
    dl.set_color(kSlotInkDim, 0.5f);
    dl.line(x0, ty - 3.0f * u, x0 + rowW, ty - 3.0f * u, hair);
    if (t < cal_end) {
        txt(dl, f, cx, cy - 22.0f * u, big, kSlotHud, 1.0f, "CALIBRATING", kAlignCenter);
        Line ln;
        ln.t.append("BAND ");
        ln.t.append_uint(static_cast<unsigned>(lit < 43 ? lit : 43), 2);
        ln.t.append("/43   CH1 ");
        ln.t.append(sweep > 0.4f ? "OK" : "--");
        ln.t.append("   CH2 ");
        ln.t.append(sweep > 0.8f ? "OK" : "--");
        txt(dl, f, cx, ty + 16.0f * u, g.px, kSlotHudDim, 1.0f, ln.str(), kAlignCenter);
    } else {
        const float a = clamp01((t - cal_end) / 0.12f);
        dl.set_color(kSlotPrimary, 0.9f * a);
        txt(dl, f, cx, cy - 22.0f * u, big, kSlotPrimary, a, "SIGNAL LOCKED", kAlignCenter);
        txt(dl, f, cx, ty + 16.0f * u, g.px, kSlotHudDim, a, "43 BANDS  2 CHANNELS  ENTITY SCAN ARMED", kAlignCenter);
    }
}

void lost(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, Rect b) {
    const float u = g.u, hair = g.hair;
    const float a = clamp01(sh.phase_t / 0.15f) * (1.0f - clamp01((sh.phase_t - sh.phase_len + 0.4f) / 0.4f));
    const float cy = g.snap(b.cy() + 14.0f * u);
    dl.set_color(kSlotInkDim, 0.7f * a);
    dl.line(b.x + 24.0f * u, cy, b.right() - 24.0f * u, cy, hair);   // the flatline
    txt(dl, f, b.cx(), b.cy() - 18.0f * u, g.px_big, kSlotWarn, a, "SIGNAL LOST", kAlignCenter);
    Line ln;
    ln.t.append("CARRIER 0.00   LAST CONTACT ");
    ln.t.append_mmss(sh.lost_track_s);
    txt(dl, f, b.cx(), cy + 8.0f * u, g.px, kSlotHudDim, a, ln.str(), kAlignCenter);
}

}  // namespace

void overlay(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene, Rect b,
             const forms::Look& k) {
    if (!g.valid) return;
    if (sh.phase == kPhaseBoot) {
        boot(dl, g, f, sh, b);
        return;
    }
    if (sh.phase == kPhaseLost) {
        lost(dl, g, f, sh, b);
        return;
    }
    const float u = g.u;
    // Standby, or paused mid-track (the scene stays, the plate says why the levels read -INF).
    if ((sh.phase == kPhaseIdle && f.state != 1) || (sh.phase == kPhaseLive && f.state == 2)) {
        // A small plate centred on the body, on a screen backing so it never reads over scene lines.
        const char* s = f.state == 2 ? "HOLD  //  SIGNAL PAUSED" : "STANDBY  //  SUMMON A TRACK";
        const float w = pixel_font::width(s, g.px) + 16.0f * u, h = 7.0f * g.px + 10.0f * u;
        const Rect pl = g.rect((b.cx() - g.st.x) / u - 0.5f * w / u, (b.cy() - g.st.y) / u - 0.5f * h / u, w / u, h / u);
        dl.set_color(kSlotScreen, 0.92f);
        dl.rect(pl.x, pl.y, pl.w, pl.h);
        dl.set_color(kSlotInkDim, 0.6f);
        dl.rect_stroke(pl.x, pl.y, pl.w, pl.h, g.hair);
        txt(dl, f, pl.cx(), g.snap(pl.cy() - 3.5f * g.px), g.px, kSlotHud, 1.0f, s, kAlignCenter);
    }
    // Scene title card after a cut: code, name and the scene's own measured variable.
    if (sh.card_t < 1.0f && sh.phase == kPhaseLive) {
        const float a = 1.0f - smooth01((sh.card_t - 0.6f) / 0.4f);
        const float x = b.x + 14.0f * u, y = b.y + 12.0f * u;
        txt(dl, f, x, y, g.px, kSlotHudDim, a, scene.code);
        const float w = txt(dl, f, x, y + 10.0f * u, g.px_big, kSlotHud, a, scene.name);
        dl.set_color(k.r1 > 0.05f ? k.acc(kAccent) : kSlotPrimary, 0.8f * a);
        const float grow = k.reduced ? 1.0f : smooth01(sh.card_t / 0.25f);
        dl.line(x, y + 10.0f * u + 9.0f * g.px_big, x + w * grow, y + 10.0f * u + 9.0f * g.px_big, g.hair);
        Line ln;
        ln.t.append("READOUT ");
        ln.t.append(scene.readout);
        txt(dl, f, x, y + 14.0f * u + 9.0f * g.px_big, g.px, kSlotHudDim, a, ln.str());
    }
}

// ------------------------------------------------------------------------------------- HUD

void hud(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene, const forms::Look& k) {
    if (!g.valid) return;
    static const ActivationOut kIdle{};
    static const StageOut kIdleStage{};
    const ActivationOut& act = f.act ? *f.act : kIdle;
    const StageOut& stg = f.stage ? *f.stage : kIdleStage;
    const Archetype& arch = archetype(stg.archetype);
    const float u = g.u, hair = g.hair;
    const Rect st = g.st;
    const float hh = header_h(sh.bleed) * u, fh = footer_h(sh.bleed) * u;
    const float margin = 16.0f * u;
    const float px = g.px, pm = g.px_mark;

    // POSSESSED: the strips sit over the scene; a backing keeps them readable (>= 4.5:1).
    if (sh.bleed > 0.01f) {
        dl.set_color(kSlotBg, 0.85f * smooth01(sh.bleed));
        dl.rect(st.x, st.y, st.w, g.snap(hh));
        dl.rect(st.x, g.snap(st.bottom() - fh), st.w, g.snap(fh));
    }

    // ---------------- header: mark | scene | archetype ........ state meter
    const float hy = st.y + 0.5f * hh;
    const int s = clamp_state(act.state);
    dl.set_glow(0.35f * k.r2);
    const float mark_y = g.snap(hy - 3.5f * pm);
    float x = g.snap(st.x + margin);
    x += txt(dl, f, x, mark_y, pm, kSlotInk, 1.0f, "GR\xCA\xB7" "AVE");
    dl.set_glow(0.0f);
    const float ty = g.snap(hy - 3.5f * px);
    const float gap = 6.0f * px * 2.0f;

    Line st_full, st_mid;
    st_full.t.append("STATE ");
    for (int i = 0; i < 4; ++i) st_mid.t.append(i <= s ? "{" : "}");
    st_mid.t.append(" ");
    st_mid.t.append(kStateName[s]);
    st_full.t.append(st_mid.str());
    const char* sv[3] = {st_full.str(), st_mid.str(), kStateName[s]};

    Line a_full, a_mid;
    a_mid.t.append("[");
    a_mid.t.append(arch.code);
    a_mid.t.append("] ");
    a_mid.t.append(arch.name);
    a_full.t.append(a_mid.str());
    a_full.t.append(" // ");
    a_full.t.append(arch.tradition);
    Line a_min;
    a_min.t.append("[");
    a_min.t.append(arch.code);
    a_min.t.append("]");
    const char* av[3] = {a_full.str(), a_mid.str(), a_min.str()};

    const float right = g.snap(st.right() - margin);
    const float sw = 3.0f * px;   // accent swatch before the archetype
    const float scene_x = x + gap;
    const float code_w = pixel_font::width(scene.code, px) + 6.0f * px;
    const float scene_w = code_w + pixel_font::width(scene.name, px);
    int ai = 0, si = 0;
    bool show_scene_name = true;
    auto fits = [&]() {
        const float sx = scene_x + (show_scene_name ? scene_w : pixel_font::width(scene.code, px));
        const float ax = sx + gap + sw + 2.0f * px + pixel_font::width(av[ai], px);
        return ax + gap <= right - pixel_font::width(sv[si], px);
    };
    // Drop detail from the right-hand items first, then the scene name.
    while (!fits()) {
        if (ai < 1) ++ai;
        else if (si < 1) ++si;
        else if (ai < 2) ++ai;
        else if (si < 2) ++si;
        else if (show_scene_name) show_scene_name = false;
        else break;
    }
    txt(dl, f, scene_x, ty, px, kSlotHudDim, 1.0f, scene.code);
    float ax = scene_x + pixel_font::width(scene.code, px);
    if (show_scene_name) ax = scene_x + code_w + txt(dl, f, scene_x + code_w, ty, px, kSlotHud, 1.0f, scene.name);
    ax += gap;
    dl.set_color(k.acc(kAccent), 0.25f + 0.75f * k.r1);
    dl.rect(g.snap(ax), ty, g.snap(sw), 7.0f * px);
    txt(dl, f, ax + sw + 2.0f * px, ty, px, kSlotHud, 1.0f, av[ai]);
    txt(dl, f, right, ty, px, kSlotHud, 1.0f, sv[si], kAlignRight);
    // header rule
    dl.set_color(kSlotInkDim, 0.35f * (1.0f - 0.5f * sh.bleed));
    dl.line(st.x + margin, g.snap(st.y + hh) - hair, st.right() - margin, g.snap(st.y + hh) - hair, hair);

    // ---------------- footer: progress line, title ........ mode  lamp  time
    const float fy0 = g.snap(st.bottom() - fh);
    const float pr = f.duration_s > 0.0f ? clamp01(f.position_s / f.duration_s) : 0.0f;
    const float lx0 = st.x + margin, lx1 = st.right() - margin;
    dl.set_color(kSlotInkDim, 0.45f);
    dl.line(lx0, fy0, lx1, fy0, hair);
    if (pr > 0.0f) {
        dl.set_color(kSlotPrimary, 0.95f);
        dl.rect(lx0, fy0 - hair, g.snap((lx1 - lx0) * pr), maxf(hair * 2.0f, g.snap(1.0f * u)));
    }
    const float fcy = fy0 + 0.5f * fh;
    const float fty = g.snap(fcy - 3.5f * px);
    Line tl;
    tl.t.append_mmss(f.position_s);
    tl.t.append(" / ");
    tl.t.append_mmss(f.duration_s);
    const float tw = txt(dl, f, right, fty, px, kSlotHud, 1.0f, tl.str(), kAlignRight);
    // signal lamp
    const float lamp = 5.0f * px;
    float rx = right - tw - 2.0f * px * 3.0f - lamp;
    dl.set_color(f.signal ? kSlotWarn : kSlotGrid, 1.0f);
    dl.rect(g.snap(rx), g.snap(fcy - 0.5f * lamp), g.snap(lamp), g.snap(lamp));
    rx -= 3.0f * px * 2.0f;
    Line ml;
    if (stg.transition_t < 1.0f) {
        ml.t.append("TUNING ");
        ml.t.append_fixed2(13.70f + clamp01(stg.transition_t) * (66.60f - 13.70f));
    } else if (stg.mode == 1) {
        ml.t.append("CONTEST ");
        const float left = f.contest_period_s - stg.turn_elapsed_s;
        ml.t.append_mmss(left > 0.0f ? left : 0.0f);
    } else {
        ml.t.append("MANUAL");
    }
    if (sh.show) ml.t.append("  SHOW");
    const float mw = txt(dl, f, rx, fty, px, kSlotHud, 1.0f, ml.str(), kAlignRight);
    // title
    const float lw = txt(dl, f, lx0, fty, px, kSlotHudDim, 1.0f, "NOW SUMMONING");
    const float size = maxf(5.0f * g.hair, g.snap(7.0f * px * 1.15f));
    const float x0 = lx0 + lw + 4.0f * px;
    const float avail = rx - mw - 4.0f * px * 2.0f - x0;
    const int max_cp = static_cast<int>(avail / (0.62f * size));
    char nbuf[kTitleCapacity + 8];
    TextBuf n{nbuf, static_cast<int>(sizeof(nbuf)), 0};
    if (max_cp > 2) {
        if (f.title_len > 0) n.append_utf8_clipped(f.title, f.title_len, max_cp);
        else n.append("\xE2\x80\x94");   // em dash: nothing summoned yet
    }
    if (n.len > 0) {
        dl.set_color(kSlotPrimary, 0.97f);
        dl.text(x0, g.snap(fcy + size * 0.36f), size, kAlignLeft, kFontMono, n.data, n.len);
    }
}

}  // namespace stage
}  // namespace grwave
