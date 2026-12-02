// S-01 TELEMETRY: the lab bench, refined for the stage. Fewer boxes, more air, flat.
// Framed regions: spectrum (brackets) and scope (screen frame); the entity reticle and the L/R dials
// stand free. Feature -> visual: band -> bar height (= value), peaks -> caps, rms/peak -> dial angle,
// scope -> traces, centroid -> the BRIGHT readout, crest -> the PUNCH readout.
#include <cmath>

#include "costumes/archetype.h"
#include "costumes/forms.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/text_format.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"

namespace grwave {

namespace {

struct Line {
    char buf[96];
    TextBuf t{buf, 95, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

struct Ctx {
    DrawList& dl;
    const Frame& f;
    const SceneCtx& c;
    float u, hair, px;
    float snap(float v) const { return std::floor(v / hair + 0.5f) * hair; }
    float text(float x, float y, int slot, float a, const char* s, int align = kAlignLeft) const {
        dl.set_color(slot, a);
        return pixel_font::draw(dl, x, y, px, s, align, 1.0f, f.text_sink);
    }
    // Clip to r inside the stage clip (the painter nests clips by intersection).
    void clip(Rect r) const {
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
        dl.clip_rect(r.x, r.y, r.w, r.h);
    }
    void unclip() const {
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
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

void db_text(TextBuf& t, float db) {
    const int v = static_cast<int>(std::floor(db + 0.5f));
    if (v < 0) t.append("-");
    t.append_uint(static_cast<unsigned>(v < 0 ? -v : v), 1);
    t.append("DB");
}

struct Layout {
    Rect spec, plot, entity, dial[2], scope, rail_top, rail_bot;
    bool narrow;
};

Layout layout(const Rect b, float u, float px) {
    Layout L{};
    const float pad = 14.0f * u;
    const float lab = 7.0f * px + 6.0f * u;           // a label row
    const float gap = 16.0f * u;
    L.rail_top = Rect{b.x + pad, b.y + 3.0f * u, b.w - 2.0f * pad, 7.0f * u};
    L.rail_bot = Rect{b.x + pad, b.bottom() - 10.0f * u, b.w - 2.0f * pad, 7.0f * u};
    const Rect in{b.x + pad, b.y + pad, b.w - 2.0f * pad, b.h - 2.0f * pad};
    const float top_h = (in.h - gap) * 0.62f;
    L.narrow = in.w < 420.0f * u;
    const float spec_w = in.w * (L.narrow ? 1.0f : 0.62f);
    L.spec = Rect{in.x, in.y, spec_w, top_h};
    const float gl = pixel_font::width_n(3, px) + 5.0f * u;   // dB label gutter
    L.plot = Rect{L.spec.x + gl, L.spec.y + lab, L.spec.w - gl, L.spec.h - 2.0f * lab};
    const float side_x = L.spec.right() + gap;
    const float side_w = in.right() - side_x;
    if (!L.narrow) {
        const float ew = side_w * 0.56f;
        L.entity = Rect{side_x, in.y, ew, top_h};
        const float dw = side_w - ew - 8.0f * u;
        const float dh = (top_h - 8.0f * u) * 0.5f;
        L.dial[0] = Rect{side_x + ew + 8.0f * u, in.y, dw, dh};
        L.dial[1] = Rect{side_x + ew + 8.0f * u, in.y + dh + 8.0f * u, dw, dh};
    } else {
        L.entity = Rect{0, 0, 0, 0};
        L.dial[0] = L.dial[1] = Rect{0, 0, 0, 0};
    }
    L.scope = Rect{in.x, in.y + top_h + gap, in.w, in.h - top_h - gap};
    return L;
}

void spectrum_graticule(const Ctx& x, const Rect pl) {
    DrawList& dl = x.dl;
    const Frame& f = x.f;
    if (pl.w < 20.0f || pl.h < 12.0f) return;
    dl.set_color(kSlotInkDim, 0.18f);
    for (float db = -12.0f; db > f.db_floor; db -= 12.0f) {
        const float y = x.snap(pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor);
        dl.line(pl.x, y, pl.right(), y, x.hair);
    }
    dl.set_color(kSlotInkDim, 0.6f);
    for (float db = 0.0f; db > f.db_floor; db -= 6.0f) {
        const float y = x.snap(pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor);
        dl.line(pl.x - 3.0f * x.u, y, pl.x, y, x.hair);
    }
    dl.line(pl.x, x.snap(pl.bottom()), pl.right(), x.snap(pl.bottom()), x.hair);
    static const float kMarks[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
    static const char* const kText[] = {"50", "100", "200", "500", "1K", "2K", "5K", "10K"};
    const float lr = std::log(f.band_hi_hz / f.band_lo_hz);
    const bool dense = pl.w > 300.0f * x.u;
    for (int i = 0; i < 8; ++i) {
        if (!dense && (i % 3) != 1) continue;
        if (kMarks[i] <= f.band_lo_hz || kMarks[i] >= f.band_hi_hz) continue;
        const float mx = x.snap(pl.x + pl.w * std::log(kMarks[i] / f.band_lo_hz) / lr);
        dl.set_color(kSlotInkDim, 0.7f);
        dl.line(mx, pl.bottom(), mx, pl.bottom() + 3.0f * x.u, x.hair);
        x.text(mx, pl.bottom() + 5.0f * x.u, kSlotHudDim, 1.0f, kText[i], kAlignCenter);
    }
    for (float db = 0.0f; db > f.db_floor + 1.0f; db -= 24.0f) {
        const float y = pl.bottom() - pl.h * (db - f.db_floor) / -f.db_floor;
        Line ln;
        if (db < 0.0f) ln.t.append("-");
        ln.t.append_uint(static_cast<unsigned>(db < 0.0f ? -db : db), 1);
        x.text(pl.x - 5.0f * x.u, maxf(pl.y, y - 3.5f * x.px), kSlotHudDim, 1.0f, ln.str(), kAlignRight);
    }
}

void scope_graticule(const Ctx& x, const Rect pl) {
    DrawList& dl = x.dl;
    if (pl.w < 20.0f || pl.h < 10.0f) return;
    dl.set_color(kSlotInkDim, 0.12f);
    for (int i = 1; i < 10; ++i) {
        const float gx = x.snap(pl.x + pl.w * static_cast<float>(i) / 10.0f);
        dl.line(gx, pl.y, gx, pl.bottom(), x.hair);
    }
    dl.set_color(kSlotInkDim, 0.4f);
    const float cy = x.snap(pl.cy());
    const float tick = 2.0f * x.u;
    for (int i = 1; i < 50; ++i) {
        const float gx = x.snap(pl.x + pl.w * static_cast<float>(i) / 50.0f);
        dl.line(gx, cy - tick, gx, cy + tick, x.hair);
    }
    dl.set_color(kSlotInkDim, 0.3f);
    dl.line(pl.x, x.snap(pl.y + pl.h * 0.27f), pl.right(), x.snap(pl.y + pl.h * 0.27f), x.hair);
    dl.line(pl.x, x.snap(pl.y + pl.h * 0.73f), pl.right(), x.snap(pl.y + pl.h * 0.73f), x.hair);
}

// DORMANT face of the entity: a neutral lab reticle with a breathing lamp. No cultural motif.
void entity_idle(const Ctx& x, Rect box, float fade) {
    if (fade <= 0.01f) return;
    DrawList& dl = x.dl;
    const float cx = box.cx(), cy = box.cy();
    const float R = 0.5f * minf(box.w, box.h) * 0.8f;
    if (R < 10.0f) return;
    dl.set_color(kSlotInkDim, 0.5f * fade);
    dl.arc(cx, cy, R, 0.0f, kTau, x.hair);
    dl.arc(cx, cy, R * 0.18f, 0.0f, kTau, x.hair);
    dl.line(cx - R * 1.1f, cy, cx - R * 0.3f, cy, x.hair);
    dl.line(cx + R * 0.3f, cy, cx + R * 1.1f, cy, x.hair);
    dl.line(cx, cy - R * 1.1f, cx, cy - R * 0.3f, x.hair);
    dl.line(cx, cy + R * 0.3f, cx, cy + R * 1.1f, x.hair);
    for (int i = 0; i < 72; ++i) {
        const float a = kTau * static_cast<float>(i) / 72.0f;
        const float r1 = R * (i % 6 == 0 ? 0.92f : 0.96f);
        dl.line(cx + std::cos(a) * r1, cy + std::sin(a) * r1, cx + std::cos(a) * R, cy + std::sin(a) * R, x.hair);
    }
    const float breath = x.f.reduced_motion ? 0.7f : 0.5f + 0.5f * std::sin(x.f.time_s * 1.4f);
    dl.set_color(kSlotPrimary, (0.25f + 0.7f * breath) * fade);
    const float lamp = maxf(3.0f * x.hair, x.snap(R * 0.08f));
    dl.rect(x.snap(cx - 0.5f * lamp), x.snap(cy - 0.5f * lamp), lamp, lamp);
}

void ghosts(const Ctx& x, Rect pl, const forms::Look& k) {
    const Frame& f = x.f;
    if (f.reduced_motion || !f.ghosts || k.r1 < 0.02f) return;   // flat in DORMANT
    float xy[kBandCount * 2];
    const float slot_w = pl.w / static_cast<float>(kBandCount);
    x.dl.set_glow(0.35f * k.r2);
    for (int g = 0; g < kGhostSlots; ++g) {
        const Ghost& gh = f.ghosts[g];
        if (!gh.live || gh.age >= f.ghost_life_s) continue;
        const float life = 1.0f - gh.age / f.ghost_life_s;
        const float lift = gh.age * pl.h * 0.45f;
        for (int b = 0; b < kBandCount; ++b) {
            xy[2 * b] = pl.x + (static_cast<float>(b) + 0.5f) * slot_w;
            xy[2 * b + 1] = maxf(pl.y, pl.bottom() - gh.bands[b] * pl.h - lift);
        }
        k.color(x.dl, kSlotGlow, 0.28f * life * life * k.r1);
        x.dl.polyline(maxf(x.hair, 1.0f * x.u), kBandCount, xy);
    }
    x.dl.set_glow(0.0f);
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect b = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    const float hair = c.look.hair > 0.0f ? c.look.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : std::floor(1.0f * u / hair + 0.5f) * hair;
    if (px < hair) px = hair;
    const Ctx x{dl, f, c, u, hair, px};
    if (!(b.w > 60.0f * u && b.h > 40.0f * u) || !f.bands) return;
    const forms::Look& k = c.look;
    const Features* ft = f.feat;
    const Layout L = layout(b, u, px);
    // Enter after a cut: regions unfold from the left over cut_t (instant under reduced motion).
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    // ---- fields behind the data (archetype pattern, alpha capped by forms::field)
    if (k.r1 > 0.01f) {
        x.clip(L.plot);
        forms::field(dl, k, L.plot, f.energy);
        if (!L.narrow) {
            x.clip(L.entity);
            forms::field(dl, k, L.entity, f.energy);
        }
        x.unclip();
    }

    // ---- spectrum region (framed by brackets)
    {
        const Rect fr = L.spec;
        dl.set_color(kSlotInkDim, 0.55f * enter);
        for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, fr, cn, 7.0f * u, hair);
        spectrum_graticule(x, L.plot);
        ghosts(x, L.plot, k);
        Rect pl = L.plot;
        pl.w *= enter;
        if (enter < 1.0f) x.clip(pl);
        forms::spectrum(dl, k, L.plot, f.bands, f.peaks, kBandCount);
        if (enter < 1.0f) x.unclip();
        x.text(L.plot.x, fr.y + 1.0f * u, kSlotHudDim, 1.0f, "SPECTRUM 43B 30HZ-16KHZ");
        Line r1;
        int pk = 0;
        for (int i = 1; i < kBandCount; ++i)
            if (f.bands[i] > f.bands[pk]) pk = i;
        if (f.bands[pk] > 0.02f) {
            const float hz = f.band_lo_hz * std::pow(f.band_hi_hz / f.band_lo_hz, (static_cast<float>(pk) + 0.5f) / kBandCount);
            r1.t.append("PK ");
            freq_text(r1.t, hz);
            r1.t.append(" ");
            db_text(r1.t, f.db_floor + unit(f.bands[pk]) * -f.db_floor);
        } else {
            r1.t.append("PK --");
        }
        x.text(fr.right(), fr.y + 1.0f * u, kSlotHud, 1.0f, r1.str(), kAlignRight);
    }

    // ---- entity (free-standing) and L/R dials
    if (!L.narrow) {
        const int st = k.state;
        const char* e = st == 0 ? "IDLE" : (st == 1 ? "TRACE" : (st == 2 ? "LOCKED" : "SURGE"));
        Line el;
        el.t.append("ENTITY ");
        el.t.append(k.a->code);
        el.t.append(" ");
        el.t.append(e);
        x.text(L.entity.x, L.entity.y + 1.0f * u, kSlotHudDim, 1.0f, el.str());
        const float lab = 7.0f * px + 8.0f * u;
        const Rect eb{L.entity.x, L.entity.y + lab, L.entity.w, L.entity.h - lab - 14.0f * u};
        entity_idle(x, eb, (1.0f - k.r1) * enter);
        x.clip(L.entity);
        forms::emblem(dl, k, eb, f.bands, kBandCount);
        x.unclip();
        if (ft) {   // the entity's own readouts: brightness and punch
            Line rd;
            rd.t.append("BRIGHT ");
            rd.t.append_uint(static_cast<unsigned>(unit(ft->centroid) * 99.0f + 0.5f), 2);
            rd.t.append("  PUNCH ");
            rd.t.append_uint(static_cast<unsigned>(unit(ft->crest) * 99.0f + 0.5f), 2);
            x.text(L.entity.x, L.entity.bottom() - 7.0f * px, kSlotHudDim, 1.0f, rd.str());
        }
        for (int ch = 0; ch < 2; ++ch) {
            const Rect d = L.dial[ch];
            const Rect box{d.x, d.y + 0.5f * lab, d.w, d.h - lab};
            forms::dial(dl, k, box, f.levels[ch], f.levels[2 + ch], ch, f.level_db_floor);   // labels its own L/R dB

        }
    }

    // ---- scope region (screen frame)
    {
        const Rect fr = L.scope;
        const float lab = 7.0f * px + 6.0f * u;
        const Rect pl{fr.x + 6.0f * u, fr.y + lab, fr.w - 12.0f * u, fr.h - lab - 6.0f * u};
        dl.set_color(kSlotInkDim, 0.5f * enter);
        dl.rect_stroke(x.snap(fr.x), x.snap(fr.y + lab - 3.0f * u), x.snap(fr.w), x.snap(fr.h - lab + 3.0f * u), hair);
        scope_graticule(x, pl);
        if (f.scope) forms::scope(dl, k, pl, *f.scope);
        x.text(fr.x, fr.y, kSlotHudDim, 1.0f, "SCOPE CH1 L / CH2 R");
        Line sl;
        if (f.sample_rate > 0) {
            sl.t.append_fixed1(1000.0f * static_cast<float>(f.scope_span_samples) / static_cast<float>(f.sample_rate) / 10.0f);
            sl.t.append(" MS/DIV");
        }
        if (ft) {
            sl.t.append("   CORR ");
            if (ft->corr < 0.0f) sl.t.append("-");
            sl.t.append_fixed2(std::fabs(ft->corr));
        }
        x.text(fr.right(), fr.y, kSlotHud, 1.0f, sl.str(), kAlignRight);
        x.text(pl.x + 3.0f * u, pl.y + 3.0f * u, kSlotPrimary, 1.0f, "CH1");
        x.text(pl.x + 3.0f * u, pl.y + pl.h * 0.5f + 3.0f * u, kSlotSecondary, 1.0f, "CH2");
    }

    // ---- archetype mount points on the stage edge: rails and corners (they read reveal themselves)
    forms::rail(dl, k, L.rail_top, f.bands, kBandCount, true);
    forms::rail(dl, k, L.rail_bot, f.bands, kBandCount, false);
    const float cs = 22.0f * u;
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, b, cn, cs);
    dl.set_glow(0.0f);
}

void reset(void*) {}

}  // namespace

const Scene kSceneTelemetry = {"S-01", "TELEMETRY", "BENCH", &reset, &build};

}  // namespace grwave
