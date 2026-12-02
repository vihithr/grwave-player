// S-07 EVP RECORDER: a reel-to-reel spirit-voice recorder (electronic voice phenomena) in the stage window.
// Adapted from the author's prior MIT project (see README Provenance): the DECK layout's linked reels,
// tape head that drops on the hit, and a 7-segment counter. Upgraded for GRʷAVE: the counter logs takes and
// EVP marks (the face owns play time and the L/R levels), the tape between the head and the take-up reel
// carries the recorded signal (the live scope trace written onto the tape and carried away at tape speed),
// two tension arms ride the tape, the reels run on an elastic clock, and the archetype stamps the hubs,
// labels the spools and frames the bay.
//
// Feature -> visual:
//   position / duration   left (supply) reel radius shrinks, right (take-up) reel grows: progress is physical
//   low_hold, low_hit     reel rotor speed = elastic clock (base + hold + hit), frozen on pause
//   kick (kit::Kick)      tape head slams 10 units down and widens, head gap lights 3 px; the tape snaps taut,
//                         both reels jolt up and lurch a third of a window forward, the free tape spans whip;
//                         a short notch is printed on the tape and rides away to the take-up reel
//   scope traces          the newest trace is printed onto the tape behind the head (amplitude = sample)
//   TAKE counter          a take = one segment of the recording: the first play, every seek, every 8-bar
//                         phrase once the tempo is locked (unlocked: the first hit after >= 1 s of quiet)
//   EVP counter + flags   an EVP mark = a kick that stands out: a return (the first kick after >= 2 bars
//                         locked / 2 s unlocked without one) or a strong kick (it stands out of the recent
//                         kicks and reaches the top of the track's own range) at most once per 4 bars
//                         locked / 2 s unlocked; the mark turns that kick's notch on the tape into a flag
//   crest, low_hold/floor tape tension = 0.55 (1 - crest) + 0.45 (low_hold - low_floor) x 3, plus the kick:
//                         one gauge needle (length of the bar = tension, peak hold) and both tension arms
//                         swing with it; the arm rollers lift the tape when taut and let it sag when slack
//   bpm / beat_phase      locked: reels turn one flange window per beat; beat lamp between the counter pairs
//   playing               REC lamp; counter, needle and reels freeze when paused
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
    float kick;             // kick pulse this frame (kit::Kick value): head slam
    float tape[kTapeTrail]; // recorded samples, [0] = at the head
    float tape_acc;         // fractional tape advance in samples
    unsigned char mark[kTapeTrail];   // marks riding the tape: 1 = kick notch, 2 = EVP flag
    kit::Kick kk;           // discrete kick event from low_hit
    int pending_mark;       // a kick (1) or an EVP mark (2) landed since the last tape step
    // take / EVP log
    int take, evp;          // counters (shown mod 100)
    int started;            // the first play opened take 01
    int last_phrase_bar;    // bar index of the last phrase boundary counted
    int in_break;           // unlocked: >= 1 s of quiet seen, the next hit opens a take
    float since_kick;       // s since the previous kick
    float kick_avg;         // running peak of recent kicks
    float kick_dev;         // running mean deviation of those peaks
    float kick_hi;          // the track's own kick high-water (slow release)
    float kick_pk;          // peak of the kick being judged
    float kick_gap;         // s without a kick before the one being judged
    float judge;            // s left to follow that kick's peak (0 = none pending)
    float since_evp;        // s since the last EVP mark
    int kicks;              // kicks judged since the reset
    // tape tension
    float tn;               // needle 0..1
    float tn_pk, tn_pk_age; // peak hold
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "EVP RECORDER state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
    m->last_phrase_bar = -1;
    m->since_kick = 99.0f;
    m->since_evp = 99.0f;
}

constexpr float kEvpReturn = 2.0f;   // unlocked: s without a kick before a hit counts as a return
constexpr float kEvpStand = 1.15f;   // a strong kick: peak over the running kick average ...
constexpr float kEvpSpread = 1.0f;  // ... and >= 1 mean deviation above it ...
constexpr float kEvpTop = 0.9f;      // ... and within the top of the track's own kick range
constexpr float kEvpFollow = 0.12f;  // s a kick's peak is followed before it is judged
constexpr float kEvpHiRelease = 30.0f;   // s for the high-water to fall back (a quiet section re-ranges)
constexpr int kEvpWarm = 6;          // kicks seen before "strong" can be judged
constexpr int kPhraseBars = 8;

// Judges the followed kick. An EVP mark is a return (the first kick after >= 2 bars locked, >= 2 s
// unlocked, without one) or a strong kick (its peak >= 1.15 x the running average of the real kicks,
// >= one mean deviation above it and >= 90 % of the track's own high-water). A return may follow the
// last mark after a bar (1.5 s unlocked), a strong kick only after 4 bars (2 s unlocked): a loud steady
// groove gets one flag per phrase, not one per bar (a compressed master once planted ~0.5 / s).
void judge_kick(Mem& m, const kit::Music& mu) {
    m.judge = 0.0f;
    const float bar_s = mu.locked && mu.bpm > 1.0f ? 240.0f / mu.bpm : 0.0f;
    const bool back = m.kick_gap >= (bar_s > 0.0f ? 2.0f * bar_s : kEvpReturn);
    const float p = m.kick_pk;
    const bool strong = m.kicks >= kEvpWarm && p >= kEvpTop * m.kick_hi &&
                        p >= maxf(kEvpStand * m.kick_avg, m.kick_avg + kEvpSpread * m.kick_dev);
    // the average and spread follow the real kicks only: a weak re-fire between them (an off-beat
    // bass) would pull the average down and make every real kick look strong
    if (m.kicks == 0) m.kick_avg = p;
    else if (p >= 0.5f * m.kick_hi) {
        m.kick_dev = 0.9f * m.kick_dev + 0.1f * std::fabs(p - m.kick_avg);
        m.kick_avg = 0.9f * m.kick_avg + 0.1f * p;
    }
    m.kick_hi = maxf(m.kick_hi, p);
    ++m.kicks;
    const float gap = back ? (bar_s > 0.0f ? bar_s : 1.5f) : (bar_s > 0.0f ? 4.0f * bar_s : 2.0f);
    if (!(back || strong) || m.since_evp < gap) return;
    ++m.evp;
    m.since_evp = 0.0f;
    // the kick's notch becomes a flag (it is at most a few tape points past the head by now)
    if (m.pending_mark == 1) {
        m.pending_mark = 2;
        return;
    }
    for (int i = 0; i < 16; ++i) {
        if (m.mark[i] == 1) {
            m.mark[i] = 2;
            return;
        }
    }
    m.pending_mark = 2;
}

// Take and EVP bookkeeping for one frame (after the kick step). Frozen while not playing.
void log_takes(Mem& m, const kit::Music& mu, const Features& ft) {
    if (mu.jumped && m.started) ++m.take;   // a seek starts a new take
    if (!(mu.dt > 0.0f)) return;
    if (!m.started) {
        m.started = 1;
        m.take = 1;
    }
    if (mu.locked && mu.downbeat && mu.bar > 0 && mu.bar % kPhraseBars == 0 && mu.bar != m.last_phrase_bar) {
        m.last_phrase_bar = mu.bar;
        ++m.take;
    }
    if (!mu.locked && ft.quiet_s > 1.0f) m.in_break = 1;
    m.since_kick += mu.dt;
    m.since_evp += mu.dt;
    m.kick_hi -= m.kick_hi * minf(1.0f, mu.dt / kEvpHiRelease);
    // kick strength: the low rise saturates on most real kicks, so the raw attack (its peak over the
    // follow window) ranks the saturated ones
    const float a = 0.5f * (mu.hit + unit(ft.kick_now));
    if (m.judge > 0.0f && !m.kk.fired) {
        m.kick_pk = maxf(m.kick_pk, a);
        m.judge -= mu.dt;
        if (m.judge <= 0.0f || !m.kk.latched) judge_kick(m, mu);
    }
    if (m.kk.fired) {
        if (m.judge > 0.0f) judge_kick(m, mu);   // the previous kick is judged on what was seen
        if (m.in_break) {
            m.in_break = 0;
            ++m.take;
        }
        m.kick_gap = m.since_kick;
        m.since_kick = 0.0f;
        m.kick_pk = a;
        m.judge = kEvpFollow;
        if (m.pending_mark == 0) m.pending_mark = 1;
    }
}

// Tape tension 0..1: a dense master (low crest) and a held low end above its floor pull the tape taut,
// a kick snaps it. Needle follows in 0.12 s; the peak tick holds 1.5 s then falls 0.5 / s.
void step_tension(Mem& m, const Features& ft, float dt, float kick) {
    if (!(dt > 0.0f)) return;
    const float dens = 1.0f - clamp01(ft.crest);
    const float held = clamp01((ft.low_hold - ft.low_floor) * 3.0f);
    const float raw = clamp01(0.55f * dens + 0.45f * held + 0.3f * kick);
    m.tn += (raw - m.tn) * (1.0f - std::exp(-dt / 0.12f));
    m.tn_pk_age += dt;
    if (m.tn >= m.tn_pk) {
        m.tn_pk = m.tn;
        m.tn_pk_age = 0.0f;
    } else if (m.tn_pk_age > 1.5f) {
        m.tn_pk = maxf(m.tn, m.tn_pk - 0.5f * dt);
    }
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

// One window of the flange: an annular sector (a0..a1 between r0 and r1) as a closed outline.
void window_outline(DrawList& dl, float cx, float cy, float r0, float r1, float a0, float a1, float lw) {
    constexpr int kSeg = 6;
    float xy[2 * (2 * (kSeg + 1) + 1)];
    int n = 0;
    for (int i = 0; i <= kSeg; ++i) {
        const float a = a0 + (a1 - a0) * static_cast<float>(i) / kSeg;
        xy[n++] = cx + std::cos(a) * r1;
        xy[n++] = cy + std::sin(a) * r1;
    }
    for (int i = kSeg; i >= 0; --i) {
        const float a = a0 + (a1 - a0) * static_cast<float>(i) / kSeg;
        xy[n++] = cx + std::cos(a) * r0;
        xy[n++] = cy + std::sin(a) * r0;
    }
    xy[n++] = xy[0];
    xy[n++] = xy[1];
    dl.polyline(lw, n / 2, xy);
}

// Filled annular sector as n convex quads (the current colour).
void fill_sector(DrawList& dl, float cx, float cy, float r0, float r1, float a0, float a1, int n) {
    for (int i = 0; i < n; ++i) {
        const float b0 = a0 + (a1 - a0) * static_cast<float>(i) / n;
        const float b1 = a0 + (a1 - a0) * static_cast<float>(i + 1) / n;
        const float q[8] = {cx + std::cos(b0) * r0, cy + std::sin(b0) * r0, cx + std::cos(b0) * r1,
                            cy + std::sin(b0) * r1, cx + std::cos(b1) * r1, cy + std::sin(b1) * r1,
                            cx + std::cos(b1) * r0, cy + std::sin(b1) * r0};
        dl.polygon(4, q);
    }
}

// A spool: fixed flange (radius F) with three rotating windows, the tape pack (radius r = progress)
// seen through them, and the hub. The windows make the rotation readable at full reel size.
void draw_reel(DrawList& dl, const forms::Look& k, const Frame& f, const Reel& rl, float F, float spin, float hair,
               float u) {
    float xy[16];
    const float lw = maxf(hair, 1.0f * u);
    const int ink = k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk;
    // flange disc
    octagon(rl.cx, rl.cy, F, 0.0f, xy);
    k.color(dl, kSlotScreen, 1.0f);
    dl.polygon(8, xy);
    // tape pack: oxide-dark disc with its winding, radius = how much tape this spool holds
    octagon(rl.cx, rl.cy, rl.r, 0.0f, xy);
    k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.14f + 0.08f * k.r1);
    dl.polygon(8, xy);
    k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotInkDim, 0.28f);
    for (float rr = rl.r - 5.0f * u; rr > rl.hub + 2.0f * u; rr -= 5.0f * u) oct_ring(dl, rl.cx, rl.cy, rr, hair);
    k.color(dl, ink, 0.75f);
    oct_ring(dl, rl.cx, rl.cy, rl.r, hair);
    // the flange is solid: three spokes, the inner ring and the rim cover the pack, which shows only
    // through three windows turning with the reel (one window per beat once the tempo is locked)
    const float w0 = rl.hub * 1.25f, w1 = F * 0.90f, half = 0.62f;
    k.color(dl, kSlotScreen, 1.0f);
    fill_sector(dl, rl.cx, rl.cy, w1, F * 0.92f, 0.0f, kTau, 24);   // inside the octagon's edge radius
    fill_sector(dl, rl.cx, rl.cy, rl.hub, w0, 0.0f, kTau, 12);
    for (int i = 0; i < 3; ++i) {
        const float a = spin + static_cast<float>(i) * kTau / 3.0f;
        fill_sector(dl, rl.cx, rl.cy, w0 - hair, w1 + hair, a + half, a + kTau / 3.0f - half, 4);
    }
    k.color(dl, ink, 0.85f);
    for (int i = 0; i < 3; ++i) {
        const float a = spin + static_cast<float>(i) * kTau / 3.0f;
        window_outline(dl, rl.cx, rl.cy, w0, w1, a - half, a + half, hair);
    }
    // POSSESSED: the spool label is the archetype emblem as a dot matrix lit by the spectrum
    if (k.surge > 0.02f && k.a->emblem.matrix) {
        const float gs = F * 1.05f;
        glyph::matrix(dl, k.a->emblem, Rect{rl.cx - 0.5f * gs, rl.cy - 0.5f * gs, gs, gs}, f.bands, kBandCount,
                      k.surge, 0.72f, k.acc(kAccentHot), 0.60f * k.surge * k.alpha, k.acc(kAccent),
                      0.28f * k.surge * k.alpha);
    }
    k.color(dl, kSlotInkDim, 0.9f);
    oct_ring(dl, rl.cx, rl.cy, F, lw);
    // aiming stubs on the cardinal points (static chassis)
    for (int i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * 0.5f * kPi;
        dl.line(rl.cx + std::cos(a) * (F + 2.0f * u), rl.cy + std::sin(a) * (F + 2.0f * u),
                rl.cx + std::cos(a) * (F + 7.0f * u), rl.cy + std::sin(a) * (F + 7.0f * u), hair);
    }
    // hub: lock ring + three rotating vanes + label
    octagon(rl.cx, rl.cy, rl.hub, 0.0f, xy);
    k.color(dl, kSlotScreen, 1.0f);
    dl.polygon(8, xy);
    k.color(dl, kSlotInkDim, 0.9f);
    oct_ring(dl, rl.cx, rl.cy, rl.hub, hair);
    k.color(dl, ink, 0.9f);
    for (int i = 0; i < 3; ++i) {
        const float a = spin + kPi / 3.0f + static_cast<float>(i) * kTau / 3.0f;
        const float r0 = rl.hub * 0.55f, r1 = rl.hub * 0.92f;
        dl.line(rl.cx + std::cos(a) * r0, rl.cy + std::sin(a) * r0, rl.cx + std::cos(a) * r1,
                rl.cy + std::sin(a) * r1, lw);
    }
    // MANIFEST: the cap glyph stamped on the hub (does not rotate: a label, not a vane)
    if (k.r2 > 0.01f) {
        const float gs = rl.hub * 0.85f;
        k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
        glyph::stroke(dl, k.a->cap, glyph::Xform{rl.cx - 0.5f * gs, rl.cy - 0.5f * gs, gs, 0}, maxf(hair, 0.8f * u));
    } else {
        const float pin = maxf(2.0f * hair, kit::snap(3.0f * u, hair));
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotPrimary, 1.0f);
        dl.rect(rl.cx - 0.5f * pin, rl.cy - 0.5f * pin, pin, pin);
    }
}

// The single tape-tension gauge: bar length = tension, hot above 0.8, a needle and a peak tick.
void tension_gauge(DrawList& dl, const forms::Look& k, const Frame& f, Rect r, float px, float lab, float u,
                   float hair, float tn, float pk, float arm_deg) {
    const float gy = r.y + lab + 2.0f * u;   // top of the bar
    const float bh = kit::snap(7.0f * u, hair);
    const float x0 = r.x, w = r.w;
    // ghost track, then the bar (two colour runs), then the hot zone frame
    k.color(dl, kSlotGrid, 1.0f);
    dl.rect(x0, gy, w, bh);
    const float t = clamp01(tn);
    k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary, 0.95f);
    dl.rect(x0, gy, w * minf(t, 0.8f), bh);
    if (t > 0.8f) {
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
        dl.rect(x0 + 0.8f * w, gy, w * (t - 0.8f), bh);
    }
    k.color(dl, kSlotInkDim, 0.8f);
    dl.rect_stroke(x0 + 0.8f * w, gy - 2.0f * hair, 0.2f * w, bh + 4.0f * hair, hair);
    // scale: ticks every 0.05, long every 0.25
    const float ty = gy + bh + 2.0f * u;
    for (int i = 0; i <= 20; ++i) {
        const float x = kit::snap(x0 + w * static_cast<float>(i) / 20.0f, hair);
        dl.line(x, ty, x, ty + (i % 5 == 0 ? 5.0f : 2.5f) * u, hair);
    }
    static const char* const kLab[5] = {"SLACK", "0.25", "0.50", "0.75", "TAUT"};
    k.color(dl, kSlotHudDim, 1.0f);
    for (int i = 0; i < 5; ++i) {
        const float x = x0 + w * static_cast<float>(i) / 4.0f;
        pixel_font::draw(dl, x, ty + 7.0f * u, px, kLab[i], i == 0 ? kAlignLeft : (i == 4 ? kAlignRight : kAlignCenter),
                         1.0f, f.text_sink);
    }
    // peak tick and the needle (a pointer above the bar and a hair through it)
    if (pk > 0.02f) {
        const float x = kit::snap(x0 + w * clamp01(pk), hair);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.9f);
        dl.rect(x - hair, gy - 3.0f * u, 2.0f * hair, bh + 3.0f * u);
    }
    const float nx = kit::snap(x0 + w * t, hair);
    k.color(dl, kSlotInk, 1.0f);
    dl.line(nx, gy - 4.0f * u, nx, gy + bh + 1.0f * u, maxf(hair, kit::snap(1.0f * u, hair)));
    const float tri[6] = {nx - 4.0f * u, gy - 8.0f * u, nx + 4.0f * u, gy - 8.0f * u, nx, gy - 3.0f * u};
    dl.polygon(3, tri);
    // header: name left, value and arm angle right
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, r.x, r.y - 4.0f * u, px, "TAPE TENSION", kAlignLeft, 1.0f, f.text_sink);
    Line v;
    v.t.append("ARM ");
    v.t.append_uint(static_cast<unsigned>(maxf(0.0f, arm_deg) + 0.5f), 2);
    v.t.append(" DEG  ");
    v.t.append_fixed2(t);
    k.color(dl, kSlotHud, 1.0f);
    pixel_font::draw(dl, r.right(), r.y - 4.0f * u, px, v.str(), kAlignRight, 1.0f, f.text_sink);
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
    // Locked tempo: the reels turn one window (a third of a turn) per beat, a hit tugs them forward.
    const float spin_base = mu.locked ? kTau / 3.0f * mu.bpm / 60.0f : 2.2f;
    const float spin_hold = mu.locked ? 0.6f : 1.6f, spin_hit = mu.locked ? 2.0f : 3.0f;
    m.spin.step(mu.dt, mu.playing, spin_base, spin_hold, mu.hold, spin_hit, mu.hit);
    k.time = m.spin.t;
    m.kick = m.kk.step(mu) * (k.reduced ? 0.4f : 1.0f);   // a seek clears it, a pause holds it
    log_takes(m, mu, ft);
    step_tension(m, ft, mu.dt, m.kick);
    if (mu.jumped) {   // seek: the tape so far is erased, the reels keep their angle
        m.pending_mark = 0;
        for (float& t : m.tape) t = 0.0f;
        std::memset(m.mark, 0, sizeof(m.mark));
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
    // a kick jolts both reels: they jump 4 units up and settle (overshoot), their windows lurch a third of a
    // window forward, and the free tape between reel and guide whips (visual only: clocks are untouched)
    const float sh = kit::shock(m.kk) * (k.reduced ? 0.4f : 1.0f);
    const float jy = -4.0f * u * sh;
    const Reel left{lx, ly + jy, Rmax * (1.0f - 0.385f * p), Rmax * 0.38f};
    const Reel right{rx, ly + jy, Rmax * (0.615f + 0.385f * p), Rmax * 0.38f};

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
    // a kick slams the head 10 units down (the tape snaps taut into a V) and springs back
    const float drop = 10.0f * u * minf(1.0f, m.kick) * enter;
    const float hy = gy + drop;
    const int tslot = k.surge > 0.02f ? k.acc(kAccentHot) : (k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk);
    // tension arms: a pivot under the tape between each reel and its guide; the arm leans toward its reel
    // when the tape is slack (the roller drops, the tape sags) and stands up when taut (the roller lifts it)
    const float arm_py = minf(gy + 16.0f * u, deck.bottom() - 3.0f * u);
    const float arm_l = (arm_py - gy) * 1.15f + 2.0f * u;
    const float arm_th = 1.25f - 1.05f * clamp01(m.tn);
    const float roll_r = 4.0f * u;
    const float arm_px[2] = {left.cx + (g1x - left.cx) * 0.6f, right.cx + (g2x - right.cx) * 0.6f};
    float roll_x[2], roll_y[2];
    for (int s = 0; s < 2; ++s) {
        roll_x[s] = arm_px[s] + (s ? 1.0f : -1.0f) * arm_l * std::sin(arm_th);
        roll_y[s] = arm_py - arm_l * std::cos(arm_th);
    }
    {
        // free spans reel -> arm roller bow out on a kick (the tape whips), opposite ways on the two sides
        constexpr int kSpan = 12;
        float path[2 * (2 * kSpan + 5)];
        int n = 0;
        auto span = [&](float x0, float y0, float x1, float y1, float bow) {
            const float dx = x1 - x0, dy = y1 - y0, len = maxf(1e-3f, std::sqrt(dx * dx + dy * dy));
            for (int i = 0; i <= kSpan; ++i) {
                const float t = static_cast<float>(i) / kSpan;
                const float b = bow * std::sin(kPi * t) * std::cos(1.5f * kPi * t);
                path[n++] = x0 + dx * t - dy / len * b;
                path[n++] = y0 + dy * t + dx / len * b;
            }
        };
        const float whip = 10.0f * u * sh;
        span(left.cx, left.cy + left.r, roll_x[0], roll_y[0] - roll_r, whip);
        path[n++] = g1x;
        path[n++] = gy;
        path[n++] = hx;
        path[n++] = hy;
        path[n++] = g2x;
        path[n++] = gy;
        span(roll_x[1], roll_y[1] - roll_r, right.cx, right.cy + right.r, -whip);
        if (k.surge > 0.02f) dl.set_glow(0.6f * k.surge);
        k.color(dl, tslot, 0.75f);
        dl.polyline(maxf(hair, (1.0f + 1.5f * minf(1.0f, m.kick)) * u), n / 2, path);
        dl.set_glow(0.0f);
    }
    // the arms themselves: pivot block, arm, roller
    for (int s = 0; s < 2; ++s) {
        const float ps = kit::snap(5.0f * u, hair);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect_stroke(arm_px[s] - 0.5f * ps, arm_py - 0.5f * ps, ps, ps, hair);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk, 0.9f);
        dl.line(arm_px[s], arm_py, roll_x[s], roll_y[s], maxf(hair, kit::snap(2.0f * u, hair)));
        dl.arc(roll_x[s], roll_y[s], roll_r, 0.0f, kTau, maxf(hair, kit::snap(1.0f * u, hair)));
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
                std::memmove(m.mark + 1, m.mark, kTapeTrail - 1);
                m.tape[0] = sample;
                m.mark[0] = static_cast<unsigned char>(m.pending_mark);
                m.pending_mark = 0;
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
        // marks riding away to the take-up reel: every kick prints a short notch, an EVP mark plants a
        // flag (a tall staff with a pennant); the line ops stay the mark colour (kSlotWarn in DORMANT)
        const float mk = 9.0f * u;
        for (int i = 0; i < kTapeTrail; ++i) {
            if (!m.mark[i]) continue;
            const float t = static_cast<float>(i) / (kTapeTrail - 1);
            const float x = kit::snap(xy[2 * i], hair), y = hy + (gy - hy) * t;
            const int ms = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn;
            k.color(dl, ms, 1.0f - 0.6f * t);
            if (m.mark[i] == 1) {
                dl.line(x, y - 0.5f * mk, x, y + 0.5f * mk, hair);
                continue;
            }
            const float top = y - 2.0f * mk;
            dl.line(x, top, x, y + 0.5f * mk, maxf(hair, kit::snap(1.0f * u, hair)));
            const float pen[6] = {x, top, x + 9.0f * u, top + 3.0f * u, x, top + 6.0f * u};
            dl.polygon(3, pen);
        }
    }
    // guide rollers
    for (float gx : {g1x, g2x}) {
        const float s = kit::snap(5.0f * u, hair);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect_stroke(gx - 0.5f * s, gy - 0.5f * s, s, s, hair);
    }
    // stepped head block: base, pickup, gap line (hot on the hit)
    {
        const float w0 = 22.0f * u * (1.0f + 0.5f * minf(1.0f, m.kick)), h0 = 6.0f * u, w1 = 10.0f * u, h1 = 7.0f * u;
        k.color(dl, kSlotScreen, 1.0f);
        dl.rect(hx - 0.5f * w0, hy + 2.0f * u, w0, h0);
        k.color(dl, kSlotInkDim, 1.0f);
        dl.rect_stroke(hx - 0.5f * w0, hy + 2.0f * u, w0, h0, hair);
        dl.rect_stroke(hx - 0.5f * w1, hy - 5.0f * u, w1, h1, hair);
        const bool hot = m.kick > 0.15f;
        k.color(dl, hot ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn) : kSlotInkDim, hot ? 1.0f : 0.6f);
        dl.rect(hx - 0.5f * w1 + hair, hy + 1.0f * u, w1 - 2.0f * hair, maxf(hair, kit::snap((hot ? 3.0f : 1.0f) * u, hair)));
    }
    const float lurch = 0.7f * minf(1.0f, m.kick);   // radians: a third of a window pitch
    draw_reel(dl, k, f, left, Rmax, m.spin.t + lurch, hair, u);
    draw_reel(dl, k, f, right, Rmax, m.spin.t + lurch, hair, u);
    // a kick knocks a ring off each spool: 3 px at the flange, thinning as it leaves (at most 8 units out)
    if (m.kick > 0.05f && m.kk.amp > 0.0f) {
        const float kt = clamp01(1.0f - m.kick / (m.kk.amp * (k.reduced ? 0.4f : 1.0f)));
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.9f * m.kick);
        for (const Reel* r : {&left, &right})
            dl.arc(r->cx, r->cy, r->r + 2.0f * u + 6.0f * u * kt, 0.0f, kTau, maxf(hair, kit::snap(3.0f * u * m.kick, hair)));
    }

    // ---- VFD timecode window between the reels
    {
        const float dh = minf(deck.h * 0.30f, 34.0f * u), dw = dh * 18.0f / 34.0f, t = maxf(hair, kit::snap(dh * 3.0f / 34.0f, hair));
        const float gap = dw * 0.33f, colon = dw * 0.9f;
        const float tw0 = 4.0f * dw + 3.0f * gap + colon;
        const float status_w = pixel_font::width("STOP", px) + pixel_font::width("000 BPM SYNC", px) + 4.0f * u + 16.0f * u;
        const float tw = maxf(tw0, status_w);
        const Rect vfd{hx - 0.5f * tw - 8.0f * u, deck.y + 10.0f * u, tw + 16.0f * u, dh + 3.0f * lab + 12.0f * u};
        k.color(dl, kSlotScreen, 1.0f);
        dl.rect(vfd.x, vfd.y, vfd.w, vfd.h);
        k.color(dl, kSlotInkDim, 0.7f);
        dl.rect_stroke(vfd.x, vfd.y, vfd.w, vfd.h, hair);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, vfd.x + 6.0f * u, vfd.y + 4.0f * u, px, "EVP // COUNTER", kAlignLeft, 1.0f, f.text_sink);
        // a session log, not a clock (the face owns the play time): takes recorded | EVP marks caught.
        // Freezes on pause; a seek opens a new take; stop / track change clears it.
        const int tk = m.take % 100, ev = m.evp % 100;
        const int dv[4] = {tk / 10, tk % 10, ev / 10, ev % 10};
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
        // beat lamp between the digit pairs: lit for the first quarter of each beat once the tempo is
        // locked (on the hit before that), dark when not playing
        const bool on = mu.playing && (mu.locked ? mu.beat_phase < 0.25f : m.kick > 0.15f);
        k.color(dl, on ? seg : kSlotGrid, 1.0f);
        const float cx = dx[1] + dw + 0.5f * colon, bs = 2.0f * t;
        dl.rect(cx - 0.5f * bs, dy + 0.5f * (dh - bs), bs, bs);
        // pair labels under the digits
        const float ly2 = dy + dh + 4.0f * u;
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, 0.5f * (dx[0] + dx[1] + dw), ly2, px, "TAKE", kAlignCenter, 1.0f, f.text_sink);
        pixel_font::draw(dl, 0.5f * (dx[2] + dx[3] + dw), ly2, px, "EVP", kAlignCenter, 1.0f, f.text_sink);
        // status row: REC lamp, SYNC on hit, tempo
        const float sy = ly2 + lab;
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
        k.color(dl, m.kick > 0.15f ? kSlotHud : kSlotHudDim, 1.0f);
        pixel_font::draw(dl, vfd.right() - 6.0f * u, sy, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }

    // ---- one tape-tension gauge (the face owns the L/R levels)
    tension_gauge(dl, k, f, Rect{meters.x, meters.y + 4.0f * u, meters.w, meters.h - 4.0f * u}, px, lab, u, hair, m.tn,
                  m.tn_pk, arm_th * 57.29578f);

    // ---- readout row
    {
        const float ry = B.bottom() - 7.0f * px - 4.0f * u;
        Line l;
        l.t.append("TAKE ");
        l.t.append_uint(static_cast<unsigned>(m.take % 100), 2);
        l.t.append("  EVP ");
        l.t.append_uint(static_cast<unsigned>(m.evp % 100), 2);
        l.t.append("  REEL ");
        l.t.append_fixed2(left.r / Rmax);
        l.t.append(" / ");
        l.t.append_fixed2(right.r / Rmax);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + 10.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append("HEAD ");
        r.t.append_fixed1(drop / u);
        r.t.append("  SPIN ");
        r.t.append_fixed1(mu.playing ? spin_base + spin_hold * mu.hold + spin_hit * mu.hit : 0.0f);
        r.t.append(" RAD/S");
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - 10.0f * u, ry, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneEvpRecorder = {"S-07", "EVP RECORDER", "TAPE", &reset, &build};

}  // namespace grwave
