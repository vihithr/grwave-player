#include "layouts/stage.h"

#include <cmath>

#include "costumes/archetype.h"
#include "layouts/face.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"

namespace grwave {
namespace stage {

namespace {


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
    // A narrow upright viewport (a phone in portrait) gets the stacked 480-unit face: the landscape
    // face would letterbox to a third of the screen with ~4 px type (QA #7).
    if (vp.h > 1.2f * vp.w && vp.w < 600.0f) g.lay = portrait_rects(vp.h * (480.0f / vp.w));
    g.u = minf(vp.w / g.lay.w, vp.h / g.lay.h);
    const float w = g.lay.w * g.u, h = g.lay.h * g.u;
    g.st = Rect{g.snap(vp.x + 0.5f * (vp.w - w)), g.snap(vp.y + 0.5f * (vp.h - h)), w, h};
    // Face type: 1.5 units rounds to 2 device px per font pixel from about u = 1.0 (a 1280 x 720
    // window letterboxes the stage at u ~ 1.33), 3 px at 1920 x 1080; a 7-px line stays inside the
    // 13-unit window tab at every scale.
    g.px = device_px(1.5f, g.u, g.dpr);
    g.px_mark = device_px(2.4f, g.u, g.dpr);
    g.px_big = device_px(3.4f, g.u, g.dpr);
    g.valid = true;
    return g;
}

Rect body(const Geo& g) {
    // The face's stage window, snapped inward to whole device pixels.
    const Rect& w = g.lay.window;
    const float x0 = std::ceil(g.sx(w.x) * g.dpr) / g.dpr;
    const float y0 = std::ceil(g.sy(w.y) * g.dpr) / g.dpr;
    const float x1 = std::floor(g.sx(w.right()) * g.dpr) / g.dpr;
    const float y1 = std::floor(g.sy(w.bottom()) * g.dpr) / g.dpr;
    return Rect{x0, y0, maxf(0.0f, x1 - x0), maxf(0.0f, y1 - y0)};
}

float scene_u(const Geo& g) { return g.u * minf(1.0f, g.lay.window.w / kLandscape.window.w); }

float scene_px(const Geo& g) {
    if (!g.lay.portrait) return g.px;
    return device_px(1.5f, scene_u(g), g.dpr);
}

FaceRects portrait_rects(float h_avail) {
    FaceRects r;
    r.portrait = true;
    r.w = 480.0f;
    // Base stack (721 units): two-row header, a 464 x 261 window, the L and R bars, a 90-unit
    // spectrum strip, now playing + overview, six 16-unit list rows, the telemetry bay. A phone held
    // upright has ~1040 units: the spare height goes to the window (up to +100: scenes are composed
    // for a wide window), the spectrum (up to +40), taller list rows (up to 24 units) and then more
    // rows (up to kPortraitMaxRows). Anything left is letterbox (the stage is centred).
    constexpr float kGap = 4.0f, kCell0 = 16.0f;
    constexpr float kBase = 721.0f;
    float extra = h_avail > kBase ? h_avail - kBase : 0.0f;
    const float win_extra = minf(0.4f * extra, 100.0f);
    const float strip_extra = minf(0.15f * extra, 40.0f);
    extra -= win_extra + strip_extra;
    int rows = 6;
    const float cell = kCell0 + minf(extra / 6.0f, 8.0f);
    extra -= 6.0f * (cell - kCell0);
    while (rows < kPortraitMaxRows && extra >= cell + kGap) {
        ++rows;
        extra -= cell + kGap;
    }
    r.header = Rect{0.0f, 0.0f, 480.0f, 38.0f};   // row 1: mark, transport, state, tempo; row 2: archetype
    r.rail_top = Rect{8.0f, 38.0f, 464.0f, 6.0f};
    r.tab = Rect{8.0f, 46.0f, 464.0f, 13.0f};
    r.window = Rect{8.0f, 59.0f, 464.0f, 261.0f + win_extra};
    float y = r.window.bottom() + 5.0f;
    r.wing_l = Rect{8.0f, y, 464.0f, 14.0f};   // two stacked horizontal level bars, L above R
    r.wing_r = Rect{8.0f, y + 17.0f, 464.0f, 14.0f};
    r.wing_label_h = 0.0f;
    y += 35.0f;
    const float sh = 90.0f + strip_extra;
    r.strip = Rect{8.0f, y, 464.0f, sh};
    r.plot = Rect{12.0f, y + 3.0f, 456.0f, sh - 28.0f};
    y += sh + 2.0f;
    r.rail_bottom = Rect{8.0f, y, 464.0f, 5.0f};
    y += 6.0f;
    r.now_y = y + 4.0f;
    r.overview = Rect{8.0f, y + 18.0f, 464.0f, 24.0f};
    r.list = Rect{8.0f, y + 50.0f, 464.0f, static_cast<float>(rows) * cell + static_cast<float>(rows - 1) * kGap};
    r.list_cols = 1;
    r.list_rows = rows;
    r.bay = Rect{8.0f, r.list.bottom() + 8.0f, 464.0f, 83.0f};
    r.h = r.bay.bottom() + 6.0f;
    r.footer = Rect{0.0f, y, 480.0f, r.h - y};
    return r;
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
    (void)k;   // window brackets and costume corners belong to the face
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
    // The track that just ended (the core keeps its title / length; the host already sent the next one).
    Line ln;
    ln.t.append("CARRIER 0.00   LAST CONTACT ");
    ln.t.append_mmss(f.position_s);
    ln.t.append(" / ");
    ln.t.append_mmss(f.duration_s > 0.0f ? f.duration_s : sh.lost_track_s);
    txt(dl, f, b.cx(), cy + 8.0f * u, g.px, kSlotHudDim, a, ln.str(), kAlignCenter);
    if (f.title_len > 0) {
        const float size = maxf(5.0f * g.hair, g.snap(7.0f * g.px * 1.15f));
        const int max_cp = static_cast<int>((b.w - 48.0f * u) / (0.62f * size));
        char nbuf[kTitleCapacity + 8];
        TextBuf nb{nbuf, static_cast<int>(sizeof(nbuf)), 0};
        if (max_cp > 2) nb.append_utf8_clipped(f.title, f.title_len, max_cp);
        if (nb.len > 0) {
            dl.set_color(kSlotPrimary, 0.9f * a);
            dl.text(b.cx(), g.snap(cy + 8.0f * u + 9.0f * g.px + size), size, kAlignCenter, kFontMono, nb.data, nb.len);
        }
    }
}

}  // namespace

void field_emblem(DrawList& dl, const Geo& g, const Frame& f, const Scene& scene, Rect b, const forms::Look& k) {
    if (!g.valid || k.r1 <= 0.01f || !k.a) return;
    // per-scene presence: where the scene draws the emblem itself, the field one steps aside
    float gain = 1.0f;
    if (&scene == &kSceneCandleCircle || &scene == &kSceneTelemetry) return;              // the scene draws its own
    if (&scene == &kScenePolygraph) gain = 1.0f - k.r2;                                   // own MANIFEST watermark
    else if (&scene == &kSceneProcession || &scene == &kSceneEmfSweep) gain = 0.7f * (1.0f - k.surge);
    else if (&scene == &kSceneEvpRecorder) gain = 0.8f;                                   // spool labels in POSSESSED
    else if (&scene == &kSceneSpectralRecord) gain = 0.5f;                                // dense print: quieter
    // 0.13 + 0.04 + 0.05 = 0.22 at full POSSESSED: the field cap (§5). EVP RECORDER's emblem stands
    // between the reels (no text behind it): in POSSESSED it rises like the S-01 emblem (owner, 2026-12-04).
    float a = gain * (0.13f * k.r1 + 0.04f * k.r2 + 0.05f * k.surge);
    if (&scene == &kSceneEvpRecorder) a += 0.42f * smooth01(k.surge);
    if (a <= 0.005f) return;
    // centred, clear of the scene's top and bottom readout rows; it swells a little as the costume takes over
    const float su = scene_u(g);
    const float side = minf(b.w, b.h - 60.0f * su) * (1.0f + 0.06f * k.r2 + 0.08f * k.surge);
    if (!(side > 24.0f)) return;
    forms::Look fl = k;
    fl.alpha = k.alpha * a;
    // POSSESSED: the eyes glow above the field cap (small, never behind text), pulsing with the low hit
    const float hit = f.feat ? unit(f.feat->low_hit) : 0.0f;
    const float eye = gain * 0.6f * k.alpha * smooth01(k.surge) * (0.55f + 0.45f * hit);
    dl.clip_rect(b.x, b.y, b.w, b.h);
    const Rect ebox{b.cx() - 0.5f * side, b.cy() - 0.5f * side, side, side};
    forms::Look ka = k;
    ka.alpha = k.alpha * gain * 0.35f;   // field layer under the scene: quieter than in S-01
    forms::aura(dl, ka, ebox, f.bands, kBandCount, hit);
    forms::emblem(dl, fl, ebox, f.bands, kBandCount, eye);
    dl.set_glow(0.0f);
    dl.clip_reset();
}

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
        const char* s = f.state == 2                                   ? "HOLD  //  SIGNAL PAUSED"
                        : (f.title_len > 0 && f.duration_s > 0.0f) ? "STOPPED  //  PRESS PLAY"
                                                                     : "STANDBY  //  SUMMON A TRACK";
        const float w = pixel_font::width(s, g.px) + 16.0f * u, h = 7.0f * g.px + 10.0f * u;
        // landscape: centred on S-01's scope panel, in the empty band between the CH1 trace and the CH2
        // label (review #3); portrait keeps the body centre
        const float pcx = g.lay.portrait ? b.cx() : b.x + 0.555f * b.w;
        const float pcy = g.lay.portrait ? b.cy() : b.y + 0.41f * b.h;
        const Rect pl = g.rect((pcx - g.st.x) / u - 0.5f * w / u, (pcy - g.st.y) / u - 0.5f * h / u, w / u, h / u);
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
        // rows from the real font heights (the name used to start inside the code line at small scales)
        const float ny = g.snap(y + 7.0f * g.px + 4.0f * u);       // name (big type)
        const float rule_y = g.snap(ny + 8.5f * g.px_big);         // growing underline
        const float ry = g.snap(rule_y + 4.0f * u);                // READOUT line
        {   // opaque plate over the window's top-left corner, where scenes keep their own header row:
            // the card covers that row while it shows instead of overprinting it (QA #4)
            Line rd;
            rd.t.append("READOUT ");
            rd.t.append(scene.readout);
            const float tw = maxf(maxf(pixel_font::width(scene.code, g.px), pixel_font::width(scene.name, g.px_big)),
                                  pixel_font::width(rd.str(), g.px));
            const float pw = g.snap(28.0f * u + tw);                                     // 14 u each side
            const float ph = g.snap(ry + 7.0f * g.px + 6.0f * u - b.y);                 // 12 u top, 6 u bottom
            dl.set_color(kSlotScreen, 0.96f * a);
            dl.rect(b.x, b.y, pw, ph);
            dl.set_color(k.r1 > 0.05f ? k.acc(kAccent) : kSlotInkDim, 0.7f * a);
            dl.rect(b.x, b.y + ph, pw, g.hair);
            dl.rect(b.x + pw, b.y, g.hair, ph + g.hair);
        }
        txt(dl, f, x, y, g.px, kSlotHudDim, a, scene.code);
        const float w = txt(dl, f, x, ny, g.px_big, kSlotHud, a, scene.name);
        dl.set_color(k.r1 > 0.05f ? k.acc(kAccent) : kSlotPrimary, 0.8f * a);
        const float grow = k.reduced ? 1.0f : smooth01(sh.card_t / 0.25f);
        dl.line(x, rule_y, x + w * grow, rule_y, g.hair);
        Line ln;
        ln.t.append("READOUT ");
        ln.t.append(scene.readout);
        txt(dl, f, x, ry, g.px, kSlotHudDim, a, ln.str());
    }
}

}  // namespace stage
}  // namespace grwave
