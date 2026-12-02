// S-07 EVP RECORDER: a reel-to-reel spirit-voice recorder (electronic voice phenomena) in the stage window.
// Adapted from the author's prior MIT project (see README Provenance): the DECK layout's linked reels,
// tape head that drops on the hit, 7-segment timecode with a colon that blinks only while playing, and
// the PPM meter pair. Upgraded for GRʷAVE: the tape between the head and the take-up reel carries the
// recorded signal (the live scope trace written onto the tape and carried away at tape speed), the
// reels run on an elastic clock, and the archetype stamps the hubs, labels the spools and frames the bay.
//
// Feature -> visual:
//   position / duration   left (supply) reel radius shrinks, right (take-up) reel grows: progress is physical
//   low_hold, low_hit     reel rotor speed = elastic clock (base + hold + hit), frozen on pause
//   low_hit               tape head drops (4 units at hit 1), head gap lights; the tape is pulled taut down
//   scope traces          the newest trace is printed onto the tape behind the head (amplitude = sample)
//   env_l / env_r         PPM bars (48 cells, length = envelope; rms fallback before the bus lands)
//   env_peak_l / _r       peak cell held; clip_l / clip_r latch lamps
//   playing               colon blinks once a second while playing, steady when paused / stopped; REC lamp
// States: DORMANT a neutral lab recorder in base slots; AWAKE accent seeps into the tape and the meter
// tips; MANIFEST the archetype cap glyph is stamped on each hub and the corner glyph frames the bay;
// POSSESSED the emblem matrix fills each spool label (lit by the spectrum) and the tape glows hot.
#include <cmath>
#include <cstring>

#include "dynamics/clock.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kTapeTrail = 96;   // recorded points kept on the tape between head and take-up guide

struct Mem {
    ElasticClock spin;      // rotor angle (radians)
    int prev_beat;
    float kick;             // head drop envelope
    float tape[kTapeTrail]; // recorded samples, [0] = at the head
    float tape_acc;         // fractional tape advance in samples
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "EVP RECORDER state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
}

void octagon(float cx, float cy, float r, float rot, float* xy) {
    for (int i = 0; i < 8; ++i) {
        const float a = rot + kPi / 8.0f + static_cast<float>(i) * kPi / 4.0f;
        xy[2 * i] = cx + std::cos(a) * r;
        xy[2 * i + 1] = cy + std::sin(a) * r;
    }
}

void oct_ring(DrawList& dl, float cx, float cy, float r, float lw) {
    float xy[18];
    octagon(cx, cy, r, 0.0f, xy);
    xy[16] = xy[0];
    xy[17] = xy[1];
    dl.polyline(lw, 9, xy);
}

struct Reel {
    float cx, cy, r, hub;
};

void draw_reel(DrawList& dl, const forms::Look& k, const Frame& f, const Reel& rl, float spin, float hair, float u,
               int side) {
    float xy[16];
    // tape pack: opaque platter, wound rings every 6 units
    octagon(rl.cx, rl.cy, rl.r, 0.0f, xy);
    k.color(dl, kSlotScreen, 1.0f);
    dl.polygon(8, xy);
    const int pack = k.r1 > 0.01f ? k.acc(kAccentInk) : kSlotInk;
    k.color(dl, pack, 0.16f + 0.10f * k.r1);
    dl.polygon(8, xy);
    k.color(dl, kSlotInkDim, 0.35f);
    for (float rr = rl.r - 6.0f * u; rr > rl.hub + 2.0f * u; rr -= 6.0f * u) oct_ring(dl, rl.cx, rl.cy, rr, hair);
    k.color(dl, kSlotInkDim, 0.85f);
    oct_ring(dl, rl.cx, rl.cy, rl.r, maxf(hair, 1.0f * u));
    // aiming stubs on the cardinal points (static chassis)
    for (int i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * 0.5f * kPi;
        dl.line(rl.cx + std::cos(a) * (rl.r + 2.0f * u), rl.cy + std::sin(a) * (rl.r + 2.0f * u),
                rl.cx + std::cos(a) * (rl.r + 7.0f * u), rl.cy + std::sin(a) * (rl.r + 7.0f * u), hair);
    }
    // POSSESSED: the spool label is the archetype emblem as a dot matrix lit by the spectrum
    if (k.surge > 0.02f && k.a->emblem.matrix) {
        const float gs = rl.r * 1.1f;
        glyph::matrix(dl, k.a->emblem, Rect{rl.cx - 0.5f * gs, rl.cy - 0.5f * gs, gs, gs}, f.bands, kBandCount,
                      k.surge, 0.72f, k.acc(kAccentHot), 0.55f * k.surge * k.alpha, k.acc(kAccentField),
                      0.18f * k.surge * k.alpha);
    }
    // hub: lock ring + three rotating vanes + pin
    octagon(rl.cx, rl.cy, rl.hub, 0.0f, xy);
    k.color(dl, kSlotScreen, 1.0f);
    dl.polygon(8, xy);
    k.color(dl, kSlotInkDim, 0.9f);
    oct_ring(dl, rl.cx, rl.cy, rl.hub, hair);
    const float vane_lw = maxf(hair, 1.0f * u);
    k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk, 0.9f);
    for (int i = 0; i < 3; ++i) {
        const float a = spin * (side ? 1.0f : 1.0f) + static_cast<float>(i) * kTau / 3.0f;
        const float r0 = rl.hub * 0.22f, r1 = rl.hub * 0.78f;
        const float v[8] = {rl.cx + std::cos(a - 0.35f) * r0, rl.cy + std::sin(a - 0.35f) * r0,
                            rl.cx + std::cos(a) * r1,         rl.cy + std::sin(a) * r1,
                            rl.cx + std::cos(a + 0.35f) * r0, rl.cy + std::sin(a + 0.35f) * r0,
                            rl.cx + std::cos(a - 0.35f) * r0, rl.cy + std::sin(a - 0.35f) * r0};
        dl.polyline(vane_lw, 4, v);
    }
    // MANIFEST: the cap glyph stamped on the hub (does not rotate: a label, not a vane)
    if (k.r2 > 0.01f) {
        const float gs = rl.hub * 0.62f;
        k.color(dl, k.acc(kAccentHot), 0.9f * k.r2);
        glyph::stroke(dl, k.a->cap, glyph::Xform{rl.cx - 0.5f * gs, rl.cy - 0.5f * gs, gs, 0}, maxf(hair, 0.8f * u));
    } else {
        const float pin = maxf(2.0f * hair, kit::snap(3.0f * u, hair));
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary, 1.0f);
        dl.rect(rl.cx - 0.5f * pin, rl.cy - 0.5f * pin, pin, pin);
    }
}

// One PPM row: 48 cells, length = level, hot above 36, peak cell, ghost cells.
void ppm(DrawList& dl, const forms::Look& k, float x, float y, float w, float h, float level, float peak, int ch,
         float hair) {
    constexpr int kCells = 48;
    const float pitch = w / kCells;
    const float cw = maxf(hair, pitch * 0.78f);
    const int n = static_cast<int>(unit(level) * kCells + 0.5f);
    // ghost cells, lit cells, hot cells: three colour runs
    k.color(dl, kSlotGrid, 1.0f);
    for (int i = n; i < kCells; ++i) dl.rect(x + pitch * static_cast<float>(i), y, cw, h);
    k.color(dl, ch == 0 ? kSlotPrimary : kSlotSecondary, 0.95f);
    for (int i = 0; i < n && i < 36; ++i) dl.rect(x + pitch * static_cast<float>(i), y, cw, h);
    if (n > 36) {
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
        for (int i = 36; i < n; ++i) dl.rect(x + pitch * static_cast<float>(i), y, cw, h);
    }
    if (peak > 0.02f) {
        const int pc = static_cast<int>(minf(47.0f, unit(peak) * kCells));
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
        dl.rect(x + pitch * static_cast<float>(pc), y - 2.0f * hair, cw, 2.0f * hair);
    }
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    forms::Look k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    m.spin.step(mu.dt, mu.playing, 2.2f, 1.6f, mu.hold, 3.0f, mu.hit);
    k.time = m.spin.t;
    if (mu.dt > 0.0f) m.kick = maxf(mu.hit, m.kick * std::exp(-mu.dt / 0.10f));
    if (mu.jumped) {   // seek: the tape so far is erased, the reels keep their angle
        m.kick = 0.0f;
        for (float& t : m.tape) t = 0.0f;
    }
    const float p = f.duration_s > 0.0f ? clamp01(f.position_s / f.duration_s) : 0.0f;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);
    const float lab = 7.0f * px + 5.0f * u;

    // ---- geometry: deck bay on top (reels, head, timecode), meter bay below
    const float pad = 10.0f * u;
    const float meter_h = 2.0f * 8.0f * u + 3.0f * lab + 4.0f * u;
    const Rect deck{B.x + pad, B.y + pad, B.w - 2.0f * pad, B.h - 2.0f * pad - meter_h - 6.0f * u - 7.0f * px};
    const Rect meters{B.x + pad, deck.bottom() + 6.0f * u, B.w - 2.0f * pad, meter_h};
    const float Rmax = minf(deck.h * 0.40f, deck.w * 0.16f);
    const float ly = deck.y + deck.h * 0.44f;
    const float lx = deck.x + deck.w * 0.20f, rx = deck.right() - deck.w * 0.20f;
    // prior DECK radii 52 - 20 p / 32 + 20 p (of 52)
    const Reel left{lx, ly, Rmax * (1.0f - 0.385f * p), Rmax * 0.38f};
    const Reel right{rx, ly, Rmax * (0.615f + 0.385f * p), Rmax * 0.38f};

    // deck bay frame + archetype corners
    k.color(dl, kSlotInkDim, 0.5f * enter);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, deck, cn, 10.0f * u, hair);
    if (k.r1 > 0.01f) {
        k.color(dl, k.acc(kAccent), 0.5f * k.r1);
        dl.line(deck.x, deck.bottom(), deck.right(), deck.bottom(), hair);
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, deck, cn, 18.0f * u);

    // ---- tape path: supply reel -> guide -> head -> guide -> take-up reel
    const float gy = deck.y + deck.h * 0.86f;
    const float g1x = deck.x + deck.w * 0.33f, g2x = deck.right() - deck.w * 0.33f;
    const float hx = B.cx();
    const float drop = 4.0f * u * minf(1.0f, m.kick) * enter;
    const float hy = gy + drop;
    const int tslot = k.surge > 0.02f ? k.acc(kAccentHot) : (k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk);
    {
        const float path[10] = {left.cx, left.cy + left.r, g1x, gy, hx, hy, g2x, gy, right.cx, right.cy + right.r};
        if (k.surge > 0.02f) dl.set_glow(0.6f * k.surge);
        k.color(dl, tslot, 0.75f);
        dl.polyline(maxf(hair, 1.0f * u), 5, path);
        dl.set_glow(0.0f);
    }
    // the recorded signal rides the tape from the head to the take-up guide
    {
        // tape speed: one trail point per (1/60 s * spin rate), frozen on pause
        if (mu.dt > 0.0f) {
            m.tape_acc += mu.dt * 60.0f * (0.6f + 0.4f * (1.0f + mu.hold));
            float sample = 0.0f;
            if (f.scope && f.scope->valid > 0) {
                const float* L = f.scope->points[0][0];
                const float* R = f.scope->points[0][1];
                float pk = 0.0f;
                for (int i = 0; i < kScopePoints; i += 8) {
                    const float v = 0.5f * (L[i] + R[i]);
                    if (std::fabs(v) > std::fabs(pk)) pk = v;
                }
                sample = pk;
            }
            int guard = 0;
            while (m.tape_acc >= 1.0f && guard++ < 8) {
                m.tape_acc -= 1.0f;
                std::memmove(m.tape + 1, m.tape, sizeof(float) * (kTapeTrail - 1));
                m.tape[0] = sample;
            }
            if (m.tape_acc >= 1.0f) m.tape_acc = 0.0f;
        }
        float xy[2 * kTapeTrail];
        const float amp = 7.0f * u;
        for (int i = 0; i < kTapeTrail; ++i) {
            const float t = static_cast<float>(i) / (kTapeTrail - 1);
            xy[2 * i] = hx + (g2x - hx) * t;
            xy[2 * i + 1] = hy + (gy - hy) * t - clampf(m.tape[i], -1.0f, 1.0f) * amp * (1.0f - 0.6f * t);
        }
        k.color(dl, k.r2 > 0.5f ? k.acc(kAccentHot) : kSlotPrimary, 0.9f);
        dl.polyline(hair, kTapeTrail, xy);
    }
    // guide rollers
    for (float gx : {g1x, g2x}) {
        const float s = kit::snap(5.0f * u, hair);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect_stroke(gx - 0.5f * s, gy - 0.5f * s, s, s, hair);
    }
    // stepped head block: base, pickup, gap line (hot on the hit)
    {
        const float w0 = 22.0f * u, h0 = 6.0f * u, w1 = 10.0f * u, h1 = 7.0f * u;
        k.color(dl, kSlotScreen, 1.0f);
        dl.rect(hx - 0.5f * w0, hy + 2.0f * u, w0, h0);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect_stroke(hx - 0.5f * w0, hy + 2.0f * u, w0, h0, hair);
        dl.rect_stroke(hx - 0.5f * w1, hy - 5.0f * u, w1, h1, hair);
        const bool hot = mu.hit > kit::kHitOn;
        k.color(dl, hot ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn) : kSlotInkDim, hot ? 1.0f : 0.6f);
        dl.rect(hx - 0.5f * w1 + hair, hy + 1.0f * u, w1 - 2.0f * hair, maxf(hair, kit::snap((hot ? 2.0f : 1.0f) * u, hair)));
    }
    draw_reel(dl, k, f, left, m.spin.t, hair, u, 0);
    draw_reel(dl, k, f, right, m.spin.t, hair, u, 1);

    // ---- VFD timecode window between the reels
    {
        const float dh = minf(deck.h * 0.30f, 34.0f * u), dw = dh * 18.0f / 34.0f, t = maxf(hair, kit::snap(dh * 3.0f / 34.0f, hair));
        const float gap = dw * 0.33f, colon = dw * 0.9f;
        const float tw0 = 4.0f * dw + 3.0f * gap + colon;
        const float status_w = pixel_font::width("STOP", px) + pixel_font::width("000 BPM SYNC", px) + 4.0f * u + 16.0f * u;
        const float tw = maxf(tw0, status_w);
        const Rect vfd{hx - 0.5f * tw - 8.0f * u, deck.y + 10.0f * u, tw + 16.0f * u, dh + 2.0f * lab + 12.0f * u};
        k.color(dl, kSlotScreen, 1.0f);
        dl.rect(vfd.x, vfd.y, vfd.w, vfd.h);
        k.color(dl, kSlotInkDim, 0.7f);
        dl.rect_stroke(vfd.x, vfd.y, vfd.w, vfd.h, hair);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, vfd.x + 6.0f * u, vfd.y + 4.0f * u, px, "EVP // TAPE TIME", kAlignLeft, 1.0f, f.text_sink);
        const int secs = f.position_s > 0.0f ? static_cast<int>(f.position_s) : 0;
        const int mm = (secs / 60) % 100, ss = secs % 60;
        const int dv[4] = {mm / 10, mm % 10, ss / 10, ss % 10};
        const float dy = vfd.y + lab + 6.0f * u;
        float dx[4];
        float xx = hx - 0.5f * tw0;
        for (int i = 0; i < 4; ++i) {
            dx[i] = xx;
            xx += dw + (i == 1 ? colon : gap);
        }
        k.color(dl, kSlotGrid, 1.0f);
        for (int i = 0; i < 4; ++i) shapes::seven_seg(dl, dx[i], dy, dw, dh, t, dv[i], false);
        const int seg = k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary;
        k.color(dl, seg, 1.0f);
        for (int i = 0; i < 4; ++i) shapes::seven_seg(dl, dx[i], dy, dw, dh, t, dv[i], true);
        // colon: blinks once a second only while playing (phase from the playhead), steady otherwise
        const bool on = !mu.playing || std::fmod(f.position_s, 1.0f) < 0.5f;
        k.color(dl, on ? seg : kSlotGrid, 1.0f);
        const float cx = dx[1] + dw + 0.5f * colon;
        dl.rect(cx - 0.5f * t, dy + dh * 0.3f, t, t);
        dl.rect(cx - 0.5f * t, dy + dh * 0.62f, t, t);
        // status row: REC lamp, SYNC on hit, tempo
        const float sy = dy + dh + 5.0f * u;
        const float lamp = kit::snap(4.0f * u, hair);
        k.color(dl, mu.playing ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn) : kSlotGrid, 1.0f);
        dl.rect(vfd.x + 6.0f * u, sy + 0.5f * (7.0f * px - lamp), lamp, lamp);
        k.color(dl, mu.playing ? kSlotHud : kSlotHudDim, 1.0f);
        pixel_font::draw(dl, vfd.x + 6.0f * u + lamp + 3.0f * u, sy, px, mu.playing ? "REC" : (f.state == 2 ? "HOLD" : "STOP"),
                         kAlignLeft, 1.0f, f.text_sink);
        Line r;
        if (mu.locked) {
            r.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
            r.t.append(" BPM ");
        }
        r.t.append("SYNC");
        k.color(dl, mu.hit > kit::kHitOn ? kSlotHud : kSlotHudDim, 1.0f);
        pixel_font::draw(dl, vfd.right() - 6.0f * u, sy, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }

    // ---- PPM pair with fixed dB row and clip latches
    {
        const float lw0 = pixel_font::width_n(2, px) + 6.0f * u;
        const float mx = meters.x + lw0, mw = meters.w - lw0 - 14.0f * u;
        const float cell_h = 8.0f * u;
        const float l_env = ft.env_l > 0.0f ? ft.env_l : unit(f.levels ? f.levels[0] : 0.0f);
        const float r_env = ft.env_r > 0.0f ? ft.env_r : unit(f.levels ? f.levels[1] : 0.0f);
        const float lv[2] = {l_env, r_env};
        const float pk[2] = {ft.env_peak_l, ft.env_peak_r};
        const bool clip[2] = {ft.clip_l, ft.clip_r};
        for (int ch = 0; ch < 2; ++ch) {
            const float y = meters.y + lab + static_cast<float>(ch) * (cell_h + lab + 4.0f * u);
            ppm(dl, k, mx, y, mw, cell_h, lv[ch], pk[ch], ch, hair);
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, meters.x, y + 0.5f * (cell_h - 7.0f * px), px, ch ? "R" : "L", kAlignLeft, 1.0f, f.text_sink);
            const float s = kit::snap(6.0f * u, hair);
            k.color(dl, kSlotInkDim, 0.8f);
            dl.rect_stroke(meters.right() - s, y + 0.5f * (cell_h - s), s, s, hair);
            if (clip[ch]) {
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
                dl.rect(meters.right() - s + hair, y + 0.5f * (cell_h - s) + hair, s - 2.0f * hair, s - 2.0f * hair);
            }
        }
        // fixed dB scale between the rows (prior cells 0, 15, 26, 35, 39, 44, 47 of 48)
        static const int kCell[7] = {0, 15, 26, 35, 39, 44, 47};
        static const char* const kDb[7] = {"-30", "-20", "-10", "-5", "-3", "0", "+3"};
        const float sy = meters.y + lab + cell_h + 4.0f * u;
        for (int i = 0; i < 7; ++i) {
            const float x = mx + mw * (static_cast<float>(kCell[i]) + 0.4f) / 48.0f;
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, x, sy, px, kDb[i], kAlignCenter, 1.0f, f.text_sink);
        }
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, meters.x, meters.y, px, "PPM L/R", kAlignLeft, 1.0f, f.text_sink);
    }

    // ---- readout row
    {
        const float ry = B.bottom() - 7.0f * px - 4.0f * u;
        Line l;
        l.t.append("TAPE ");
        l.t.append_uint(static_cast<unsigned>(p * 100.0f + 0.5f), 2);
        l.t.append("%  REEL ");
        l.t.append_fixed2(left.r / Rmax);
        l.t.append(" / ");
        l.t.append_fixed2(right.r / Rmax);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + 10.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append("HEAD ");
        r.t.append_fixed1(drop / u);
        r.t.append("  SPIN ");
        r.t.append_fixed1(2.2f + 1.6f * mu.hold + 3.0f * mu.hit);
        r.t.append(" RAD/S");
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - 10.0f * u, ry, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneEvpRecorder = {"S-07", "EVP RECORDER", "TAPE", &reset, &build};

}  // namespace grwave
