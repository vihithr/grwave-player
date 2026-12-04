// S-05 EMF SWEEP: a radar disc. The sweep paints each band as a blip when it passes the band's
// bearing; the paint fades as phosphor afterglow (older paints drawn dimmer, no blur).
// Feature -> visual: band index -> blip bearing (43 bands round the disc); band value -> blip
// distance from the centre (distance = value * radius, data never lies); rms -> sweep speed;
// beat -> a contact ping ringing out from the strongest return.
// Phase 2c: with the tempo locked the sweep makes one revolution per bar (phase-pulled onto the bar, no
// jumps), the ping also fires on each low_hit rise; a kick (kit::Kick) pulses the range rings and the rim
// outward, thickens them, sends a shock ring out and flares the sweep wedge (~0.15 s decay); pause freezes the
// sweep and the phosphor, seek clears the phosphor and pings and keeps the bearing.
// States: DORMANT a small clinical scope in the data colour; AWAKE accent seeps into the bearing
// ring; MANIFEST the disc opens, strong returns show the archetype cap glyph, the archetype corner
// glyph marks the four cardinal points; POSSESSED the archetype emblem surfaces at the centre as a
// dot matrix lit by the spectrum and range rings ripple outward from it.
#include <cmath>
#include <cstring>

#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

constexpr int kPaints = 5;     // paints kept per band (afterglow depth)
constexpr int kPings = 12;
constexpr float kStrong = 0.5f;   // a "contact" is a return at or above this value

struct Paint {
    float v;
    float t;   // scene time of the paint
};

struct Ping {
    float bearing;   // radians
    float dist;      // 0..1 of the radius
    float age;
    int live;        // the ring is still ringing out
    int logged;      // the ping is in the log (cleared by a seek)
    int no;          // running ping number
    int bar;         // bar and beat it landed on (tempo locked), -1 when unlocked
    int beat;
};

struct State {
    Paint paint[kBandCount][kPaints];
    int pn[kBandCount];   // next paint slot per band
    Ping ping[kPings];
    int ping_next;
    float sweep;          // bearing radians 0..tau (0 = up, clockwise)
    float rps;
    float t;
    float last_bearing_deg;
    int pings_total;
    int prev_beat;
    int locked;
    float prev_hit;
    kit::Kick kk;   // discrete kick event: the disc punches out, a shock ring leaves the centre
    float last_ping;
};
static_assert(sizeof(State) <= kSceneMemBytes, "EMF SWEEP state exceeds scene memory");

struct Line {
    char buf[64];
    TextBuf t{buf, 63, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

float snap(float v, float hair) { return maxf(hair, std::floor(v / hair + 0.5f) * hair); }

float band_bearing(int b) { return kTau * (static_cast<float>(b) + 0.5f) / static_cast<float>(kBandCount); }

void polar(float cx, float cy, float bearing, float r, float* x, float* y) {
    *x = cx + std::sin(bearing) * r;
    *y = cy - std::cos(bearing) * r;
}

void reset(void* mem) {
    State* s = static_cast<State*>(mem);
    std::memset(s, 0, sizeof(State));
    s->rps = 0.15f;
    s->prev_beat = -1;
    s->last_ping = -10.0f;
    for (auto& row : s->paint)
        for (Paint& p : row) p.t = -100.0f;
}

const Paint& latest(const State& s, int b) { return s.paint[b][(s.pn[b] + kPaints - 1) % kPaints]; }

void advance(State& s, const Frame& fr, const Features& ft, const kit::Music& mu) {
    if (mu.jumped) {   // seek: drop the phosphor and the pings, keep the sweep bearing
        for (auto& row : s.paint)
            for (Paint& p : row) p.t = -100.0f;
        for (Ping& pg : s.ping) pg.live = pg.logged = 0;
    }
    const float dt = mu.dt;
    s.locked = mu.locked ? 1 : 0;
    if (!(dt > 0.0f)) return;
    s.t += dt;
    const float rms = 0.5f * (unit(ft.rms_l) + unit(ft.rms_r));
    float target = fr.reduced_motion ? 0.05f : 0.10f + 0.65f * rms;
    if (mu.locked) {   // one revolution per bar; pulled onto the bar phase without jumping
        target = mu.bpm / 240.0f;
        if (fr.reduced_motion) target *= 0.5f;
        float err = kTau * mu.bar_phase - s.sweep;
        err = std::fmod(err + 3.0f * kPi, kTau) - kPi;
        if (!fr.reduced_motion) target += err / kTau * 0.8f;
    }
    s.rps += (target - s.rps) * (1.0f - std::exp(-dt / (mu.locked ? 0.15f : 0.5f)));
    if (s.rps < 0.02f) s.rps = 0.02f;
    const float prev = s.sweep;
    float next = prev + kTau * s.rps * dt;
    const bool wrap = next >= kTau;
    if (wrap) next -= kTau;
    for (int b = 0; b < kBandCount; ++b) {
        const float br = band_bearing(b);
        const bool crossed = wrap ? (br > prev || br <= next) : (br > prev && br <= next);
        if (!crossed) continue;
        Paint& p = s.paint[b][s.pn[b]];
        p.v = unit(fr.bands ? fr.bands[b] : 0.0f);
        p.t = s.t;
        s.pn[b] = (s.pn[b] + 1) % kPaints;
    }
    s.sweep = next;

    const bool hit_edge = mu.hit > kit::kHitOn && s.prev_hit <= kit::kHitOn;
    s.prev_hit = mu.hit;
    if ((ft.beat || hit_edge) && fr.bands && s.t - s.last_ping > 0.12f) {
        s.last_ping = s.t;
        int best = 0;
        for (int b = 1; b < kBandCount; ++b)
            if (fr.bands[b] > fr.bands[best]) best = b;
        Ping& pg = s.ping[s.ping_next];
        pg.bearing = band_bearing(best);
        pg.dist = unit(fr.bands[best]);
        pg.age = 0.0f;
        pg.live = 1;
        pg.logged = 1;
        pg.no = s.pings_total + 1;
        pg.bar = mu.locked ? mu.bar : -1;
        pg.beat = mu.beat_in_bar;
        s.ping_next = (s.ping_next + 1) % kPings;
        s.last_bearing_deg = pg.bearing * 360.0f / kTau;
        ++s.pings_total;
    }
    for (Ping& pg : s.ping) {
        if (!pg.live) continue;
        pg.age += dt;
        if (pg.age > 1.6f) pg.live = 0;
    }
}

void build(DrawList& dl, const Frame& fr, const SceneCtx& c) {
    State& s = *static_cast<State*>(c.mem);
    static const Features kNone{};
    const Features& ft = fr.feat ? *fr.feat : kNone;
    const forms::Look& k = c.look;
    const Rect B = c.body;
    const float u = c.u;
    if (!(B.w > 8.0f && B.h > 8.0f) || !k.a) return;
    const kit::Music mu = kit::read(fr, c.dt, &s.prev_beat);
    advance(s, fr, ft, mu);
    const float kred = fr.reduced_motion ? 0.4f : 1.0f;
    const float kick = s.kk.step(mu) * kred;

    const float hair = k.hair;
    const float glow = 0.3f * k.r2 + 0.7f * k.surge;
    const float enter = smooth01(c.cut_t);
    const float px = c.px > 0.0f ? c.px : snap(1.5f * u, hair);
    const float lp = snap(1.0f * u, hair);
    const float cx = B.cx(), cy = B.y + 0.5f * B.h;
    // The bearing labels sit 22 units outside the rim: keep them in the body. The readouts live in the two
    // side panels (contacts left, ping log right), so the disc takes the full window height.
    const float r_max = maxf(8.0f * u, 0.5f * B.h - 22.0f * u);
    const float R = minf(r_max, B.h * (0.36f + 0.07f * k.r1 + 0.04f * k.r2 + 0.02f * k.surge)) * (0.6f + 0.4f * enter);
    const float lw = maxf(hair, 1.0f * u);
    // phosphor colour: the data colour, handing over to the archetype accent at MANIFEST
    const int ph_slot = k.r2 > 0.5f ? k.acc(kAccent) : kSlotPrimary;

    // ---- screen and graticule
    k.color(dl, kSlotScreen, 1.0f);
    {
        float xy[2 * 73];
        for (int i = 0; i < 72; ++i) polar(cx, cy, kTau * static_cast<float>(i) / 72.0f, R, &xy[2 * i], &xy[2 * i + 1]);
        dl.polygon(72, xy);
    }
    k.color(dl, kSlotGrid, 1.0f);
    dl.line(cx - R, cy, cx + R, cy, hair);
    dl.line(cx, cy - R, cx, cy + R, hair);
    // a kick is one geometric event on the whole disc: the range rings pulse outward (up to +12 %) and
    // thicken, the rim punches out 6 % and slams 1 -> 4 px, a shock ring runs from the centre to the rim
    // and the sweep wedge flares (below); the blips keep their distance = value * R
    const bool kicked = kick > 0.08f;
    const int hot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
    for (int i = 1; i <= 3; ++i) {
        const float rr = R * 0.25f * static_cast<float>(i) * (1.0f + 0.12f * kick);
        if (kicked) k.color(dl, hot, 0.35f + 0.5f * kick);
        dl.arc(cx, cy, rr, 0.0f, kTau, kicked ? maxf(hair, kit::snap(2.5f * u * kick, hair)) : hair);
    }
    k.color(dl, kicked ? hot : kSlotInkDim, kicked ? 1.0f : 0.8f);
    dl.arc(cx, cy, R * (1.0f + 0.06f * kick), 0.0f, kTau, maxf(lw, kicked ? kit::snap((1.0f + 3.0f * kick) * u, hair) : lw));
    if (kick > 0.04f) {
        const float t = 1.0f - kick / maxf(s.kk.amp * kred, 1e-3f);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.8f * kick);
        dl.arc(cx, cy, R * (0.12f + 0.88f * t), 0.0f, kTau, maxf(hair, kit::snap(2.5f * u * kick, hair)));
    }
    // range labels: ring = band value 0.25 / 0.50 / 0.75
    k.color(dl, kSlotHudDim, 0.8f);
    for (int i = 1; i <= 3; ++i) {
        Line l;
        l.t.append_uint(static_cast<unsigned>(25 * i), 2);
        pixel_font::draw(dl, cx + 2.0f * u, cy - R * 0.25f * static_cast<float>(i) + 1.5f * u, lp, l.str(), kAlignLeft,
                         1.0f, fr.text_sink);
    }
    // bearing ring: 5 deg minors, 30 deg majors with labels; accent seeps in while AWAKE
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 0) k.color(dl, kSlotInkDim, 0.7f * (1.0f - 0.6f * k.r1));
        else if (k.r1 > 0.01f) k.color(dl, k.acc(kAccent), 0.75f * k.r1);
        else break;
        for (int d = 0; d < 360; d += 5) {
            const float br = kTau * static_cast<float>(d) / 360.0f;
            const float len = (d % 30 == 0 ? 7.0f : 3.0f) * u;
            float x0, y0, x1, y1;
            polar(cx, cy, br, R + 1.5f * u, &x0, &y0);
            polar(cx, cy, br, R + 1.5f * u + len, &x1, &y1);
            dl.line(x0, y0, x1, y1, hair);
        }
    }
    for (int d = 0; d < 360; d += 30) {
        Line l;
        l.t.append_uint(static_cast<unsigned>(d), 3);
        float x, y;
        polar(cx, cy, kTau * static_cast<float>(d) / 360.0f, R + 16.0f * u, &x, &y);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, x, y - 3.5f * lp, lp, l.str(), kAlignCenter, 1.0f, fr.text_sink);
    }
    // band index marks inside the rim: where each of the 43 bands is painted
    if (k.r1 > 0.01f) {
        k.color(dl, k.acc(kAccent2), 0.5f * k.r1);
        for (int b = 0; b < kBandCount; ++b) {
            float x0, y0, x1, y1;
            polar(cx, cy, band_bearing(b), R - 1.5f * u, &x0, &y0);
            polar(cx, cy, band_bearing(b), R - 4.5f * u, &x1, &y1);
            dl.line(x0, y0, x1, y1, hair);
        }
    }
    // MANIFEST: archetype corner glyph at the four cardinal points, pointing inward
    if (k.r2 > 0.01f) {
        const float gs = 14.0f * u;
        k.color(dl, k.acc(kAccentHot), 0.85f * k.r2);
        dl.set_glow(glow * 0.5f);
        for (int q = 0; q < 4; ++q) {
            float x, y;
            polar(cx, cy, kTau * (static_cast<float>(q) / 4.0f + 0.125f), R + 9.0f * u, &x, &y);
            glyph::stroke(dl, k.a->corner, glyph::Xform{x - 0.5f * gs, y - 0.5f * gs, gs, (q + 1) % 4},
                          maxf(hair, 1.0f * u));
        }
        dl.set_glow(0.0f);
    }

    // ---- POSSESSED: the emblem surfaces at the centre; range rings ripple outward
    if (k.surge > 0.02f) {
        if (k.a->emblem.matrix) {
            // the shared emblem: lit dots kept inside the outline, a bright outline on top, flaring eyes
            const float gs = R * 0.62f / 0.8f;   // forms::emblem draws at 0.8 of its box
            forms::Look ke = k;
            ke.alpha = k.alpha * smooth01(clamp01(2.0f * k.surge));
            ke.time = s.t;   // eye flicker on the scene clock: frozen on pause
            const float hit = fr.feat ? unit(fr.feat->low_hit) : 0.0f;
            const float eye = 0.6f * ke.alpha * smooth01(k.surge) * (0.55f + 0.45f * hit);
            forms::emblem(dl, ke, Rect{cx - 0.5f * gs, cy - 0.5f * gs, gs, gs}, fr.bands, kBandCount, eye);
            dl.set_glow(0.0f);
        }
        if (!fr.reduced_motion) {
            dl.set_glow(glow * 0.5f);
            for (int i = 0; i < 3; ++i) {
                const float ph = std::fmod(s.t * 0.9f + static_cast<float>(i) / 3.0f, 1.0f);
                k.color(dl, k.acc(kAccent2), 0.5f * k.surge * (1.0f - ph));
                dl.arc(cx, cy, R * (0.3f + 0.7f * ph), 0.0f, kTau, lw);
            }
            dl.set_glow(0.0f);
        }
    }

    // ---- sweep: leading beam plus a fading wedge of phosphor behind it
    {
        const int slices = 10;
        // a kick flares the wedge: 0.55 -> 1.6 rad wide, up to 2.5x as bright, and thickens the beam
        const float span = 0.55f + 1.05f * kick;   // radians of trailing wedge
        for (int i = 0; i < slices; ++i) {
            const float a0 = s.sweep - span * static_cast<float>(i) / slices;
            const float a1 = s.sweep - span * static_cast<float>(i + 1) / slices;
            float tri[6] = {cx, cy, 0, 0, 0, 0};
            polar(cx, cy, a0, R, &tri[2], &tri[3]);
            polar(cx, cy, a1, R, &tri[4], &tri[5]);
            k.color(dl, ph_slot, 0.16f * (1.0f + 1.5f * kick) * (1.0f - static_cast<float>(i) / slices) * (0.5f + 0.5f * enter));
            dl.polygon(3, tri);
        }
        float x, y;
        polar(cx, cy, s.sweep, R, &x, &y);
        dl.set_glow(glow);
        k.color(dl, ph_slot, 0.95f);
        dl.line(cx, cy, x, y, maxf(lw, kit::snap((1.0f + 2.0f * kick) * u, hair)));
        dl.set_glow(0.0f);
    }

    // ---- blips: every paint, faded by its age (phosphor afterglow)
    const float rev = 1.0f / maxf(s.rps, 0.02f);
    // Paints are sorted into a few brightness buckets by age so each bucket is one DOTS record.
    constexpr int kBuckets = 6;
    float bxy[kBuckets][2 * kBandCount * kPaints];
    int bn[kBuckets] = {};
    const float dot = maxf(hair * 2.0f, 3.0f * u);
    for (int b = 0; b < kBandCount; ++b) {
        for (int d = 0; d < kPaints; ++d) {
            const Paint& p = s.paint[b][d];
            const float age = s.t - p.t;
            if (p.v < 0.01f || age < 0.0f) continue;
            const float fade = std::exp(-age / (0.9f * rev));
            if (fade < 0.04f) continue;
            const int q = static_cast<int>(minf(static_cast<float>(kBuckets - 1), fade * kBuckets));
            polar(cx, cy, band_bearing(b), p.v * R, &bxy[q][2 * bn[q]], &bxy[q][2 * bn[q] + 1]);
            ++bn[q];
        }
    }
    for (int q = 0; q < kBuckets; ++q) {   // dimmest first
        if (bn[q] == 0) continue;
        const float a = (static_cast<float>(q) + 0.5f) / kBuckets;
        if (q == kBuckets - 1) dl.set_glow(glow);
        k.color(dl, ph_slot, a);
        dl.dots(dot * (0.6f + 0.4f * a), bn[q], bxy[q]);
        dl.set_glow(0.0f);
    }
    // MANIFEST: strong returns carry the cap glyph
    constexpr int kTop = 6;   // rows in the contact table
    int contacts = 0;
    int top[kTop] = {-1, -1, -1, -1, -1, -1};
    for (int b = 0; b < kBandCount; ++b) {
        const Paint& p = latest(s, b);
        if (p.v < kStrong || s.t - p.t > rev * 1.05f) continue;
        ++contacts;
        for (int j = 0; j < kTop; ++j) {
            if (top[j] < 0 || p.v > latest(s, top[j]).v) {
                for (int m = kTop - 1; m > j; --m) top[m] = top[m - 1];
                top[j] = b;
                break;
            }
        }
        if (k.r2 > 0.01f) {
            const float age = s.t - p.t;
            const float fade = std::exp(-age / (0.9f * rev));
            const float gs = 11.0f * u * (1.0f + 0.3f * k.surge);
            float x, y;
            polar(cx, cy, band_bearing(b), p.v * R, &x, &y);
            dl.set_glow(glow * fade);
            k.color(dl, k.acc(kAccentHot), 0.95f * k.r2 * fade);
            glyph::stroke(dl, k.a->cap, glyph::Xform{x - 0.5f * gs, y - 0.5f * gs, gs, 0}, maxf(hair, 0.9f * u));
            dl.set_glow(0.0f);
        }
    }

    // ---- contact pings
    for (const Ping& pg : s.ping) {
        if (!pg.live) continue;
        float x, y;
        polar(cx, cy, pg.bearing, pg.dist * R, &x, &y);
        const float t = pg.age / 1.6f;
        // the ring may spill past the rim by at most the bearing ticks, never past the body
        const float rr = minf((4.0f + 30.0f * t) * u * (1.0f + 0.8f * k.surge), R * (1.0f - pg.dist) + 20.0f * u);
        const float a = (1.0f - t) * (1.0f - t);
        dl.set_glow(glow * a);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.9f * a);
        dl.arc(x, y, rr, 0.0f, kTau, lw);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.5f * a);
        dl.arc(x, y, rr * 0.6f, 0.0f, kTau, hair);
        dl.set_glow(0.0f);
    }
    // ---- side panels at HUD font size, balanced either side of the disc: the contact table (the six
    // strongest returns of the last revolution) on the left, the ping log (the last six pings and the bar.beat
    // they landed on) on the right. Each row carries a bar whose length is the return's range (value).
    {
        const float rs = 7.0f * px + 5.0f * u;   // row step
        const float gap = 34.0f * u;            // clear of the bearing labels
        const float pad = 10.0f * u;
        const float tw = pixel_font::width_n(16, px);
        const float lx0 = B.x + pad, lpw = maxf(tw, cx - R - gap - lx0);
        const float rx0 = cx + R + gap, rpw = maxf(tw, B.right() - pad - rx0);
        const float barw0 = minf(64.0f * u, lpw - tw - 8.0f * u), barw1 = minf(64.0f * u, rpw - tw - 8.0f * u);
        const float lx = lx0 + 0.5f * (lpw - tw - (barw0 > 6.0f * u ? barw0 + 8.0f * u : 0.0f));
        const float rx = rx0 + 0.5f * (rpw - tw - (barw1 > 6.0f * u ? barw1 + 8.0f * u : 0.0f));
        const float ty0 = kit::snap(cy - 0.5f * (11.0f * rs), hair);
        const float bh = maxf(hair, kit::snap(3.0f * px, hair));
        auto bar = [&](float x, float y, float w, float v, int slot, float a) {
            if (w <= 6.0f * u) return;
            k.color(dl, kSlotInkDim, 0.35f);
            dl.rect(x, y + 2.0f * px, w, hair);
            k.color(dl, slot, a);
            dl.rect(x, y + 2.0f * px, maxf(hair, kit::snap(w * unit(v), hair)), bh);
        };
        auto head = [&](float x, float y, float w, const char* title, const char* cols) {
            k.color(dl, kSlotHud, 1.0f);
            pixel_font::draw(dl, x, y, px, title, kAlignLeft, 1.0f, fr.text_sink);
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, x, y + rs, px, cols, kAlignLeft, 1.0f, fr.text_sink);
            k.color(dl, kSlotInkDim, 0.6f);
            dl.line(x, y + 2.0f * rs - 3.0f * u, x + w, y + 2.0f * rs - 3.0f * u, hair);
        };
        const int hot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotHud;
        // contacts
        head(lx, ty0, tw + maxf(0.0f, barw0 + 8.0f * u), "CONTACTS", "TRACK  BRG  RNG");
        float ty = ty0 + 2.0f * rs;
        for (int j = 0; j < kTop; ++j, ty += rs) {
            Line l;
            if (top[j] >= 0) {
                const float v = latest(s, top[j]).v;
                l.t.append("C");
                l.t.append_uint(static_cast<unsigned>(j + 1), 1);
                l.t.append("     ");
                l.t.append_uint(static_cast<unsigned>(band_bearing(top[j]) * 360.0f / kTau), 3);
                l.t.append("  ");
                l.t.append_fixed2(v);
                k.color(dl, j == 0 ? hot : kSlotHud, 1.0f);
                pixel_font::draw(dl, lx, ty, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
                bar(lx + tw + 8.0f * u, ty, barw0, v, j == 0 ? hot : ph_slot, j == 0 ? 1.0f : 0.8f);
            } else {
                l.t.append("--     ---  ----");
                k.color(dl, kSlotHudDim, 0.7f);
                pixel_font::draw(dl, lx, ty, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
            }
        }
        ty += 0.5f * rs;
        Line c1;
        c1.t.append("CONTACT ");
        c1.t.append_uint(static_cast<unsigned>(contacts), 2);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, lx, ty, px, c1.str(), kAlignLeft, 1.0f, fr.text_sink);
        Line c2;
        c2.t.append("BEARING ");
        c2.t.append_uint(static_cast<unsigned>(s.last_bearing_deg) % 360u, 3);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, lx, ty + rs, px, c2.str(), kAlignLeft, 1.0f, fr.text_sink);

        // ping log, newest first
        head(rx, ty0, tw + maxf(0.0f, barw1 + 8.0f * u), "PING LOG", "PING  BAR    BRG");
        ty = ty0 + 2.0f * rs;
        for (int j = 0; j < kTop; ++j, ty += rs) {
            const Ping& pg = s.ping[(s.ping_next - 1 - j + 2 * kPings) % kPings];
            Line l;
            if (j < kPings && pg.logged) {
                l.t.append_uint(static_cast<unsigned>(pg.no % 1000), 3);
                l.t.append("   ");
                if (pg.bar >= 0) {
                    l.t.append_uint(static_cast<unsigned>(pg.bar) % 1000u, 3);
                    l.t.append(".");
                    l.t.append_uint(static_cast<unsigned>(pg.beat % 4 + 1), 1);
                } else {
                    l.t.append("---.-");
                }
                l.t.append("  ");
                l.t.append_uint(static_cast<unsigned>(pg.bearing * 360.0f / kTau + 0.5f) % 360u, 3);
                // the newest ping stays hot while its ring is still out
                const bool ringing = j == 0 && pg.live;
                k.color(dl, ringing ? hot : kSlotHud, ringing ? 1.0f : 0.85f);
                pixel_font::draw(dl, rx, ty, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
                bar(rx + tw + 8.0f * u, ty, barw1, pg.dist, ringing ? hot : ph_slot, ringing ? 1.0f : 0.7f);
            } else {
                l.t.append("---   ---.-  ---");
                k.color(dl, kSlotHudDim, 0.7f);
                pixel_font::draw(dl, rx, ty, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
            }
        }
        ty += 0.5f * rs;
        Line r1;
        r1.t.append("SWEEP ");
        r1.t.append_fixed2(s.rps);
        r1.t.append(s.locked ? " RPS 1/BAR" : " RPS");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, rx, ty, px, r1.str(), kAlignLeft, 1.0f, fr.text_sink);
        Line r2;
        r2.t.append("PINGS ");
        r2.t.append_uint(static_cast<unsigned>(s.pings_total % 1000), 3);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, rx, ty + rs, px, r2.str(), kAlignLeft, 1.0f, fr.text_sink);
    }
}

}  // namespace

const Scene kSceneEmfSweep = {"S-05", "EMF SWEEP", "CONTACT", &reset, &build};

}  // namespace grwave
