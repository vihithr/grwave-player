// Adapted from the author's prior MIT project (see README Provenance).
// S-10 DESCENT: a shaft with one coil per channel. A kick enters at the mouth and travels DOWN the coil, wide
// stereo pulls the two shafts apart, and the depth gauge says how far into the track you are.
// Ported from the prior SINK layout: two coils orbiting as a rigid pair, coil radius from a depth-delayed
// envelope (0.25 live + 0.75 of the envelope that entered the mouth `depth` clock rows ago), orbit radius
// from 1 - corr, bonds carrying the signed waveform, a history pushed once per elastic clock unit,
// two-layer parallax walls with rolling D-nn tags, a depth gauge with a -NNNNM readout. Upgraded for GRʷAVE:
// fractional depth (the bulge glides instead of stepping), beat rings recorded with the envelope so the
// tempo grid travels down the shaft with the hits (locked: four clock rows per beat), the archetype's
// rope form on the bonds (rib chain, papel picado garland, talisman rope, shide rope) sized by the delayed
// envelope, and a FALL gauge for the clock speed.
//
// Feature -> visual:
//   env_l / env_r        coil radius at each depth = 0.25 * live + 0.75 * the envelope recorded at that depth
//   hit_l / hit_r        bonds of that coil darken less (onset), costume pieces swing out
//   corr                 orbit radius of the pair: mono = tight, wide = shafts open (1 - corr)
//   low_hold / low_hit   fall speed = elastic clock (rows/s), walls and coils move with it; frozen on pause
//   beat / downbeat      a ring enters at the mouth and travels down; downbeat ring 2 px + bar number
//   scope                bonds carry 13 signed samples of their channel at their depth
//   position / duration  depth gauge cursor and -NNNNM readout
// States: DORMANT plain strands in data slots; AWAKE strands in archetype accents; MANIFEST the rope form
// hangs on the bonds and corner glyphs frame the shaft; POSSESSED the front strands glow.
#include <cmath>
#include <cstring>

#include "dynamics/clock.h"
#include "dynamics/history.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kHist = 64;
constexpr float kDepthRows = 36.0f;   // rows of history between the mouth and the floor
constexpr int kMaxPts = 160;
constexpr int kBondEvery = 4;

struct Mem {
    ElasticClock clock;                  // clock rows fallen (phase only grows)
    HistoryRing<kHist, 4, float> hist;   // env_l, env_r, beat flag (0/1/2), bar number
    int prev_beat;
    float pending;
    float pending_bar;
    float rate;                          // rows/s of the last playing frame (FALL gauge)
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "DESCENT state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->hist.clear();
    m->prev_beat = -1;
    m->rate = 6.5f;
}

struct P3 {
    float x, y, z;
};

// Envelope of channel ch at fractional depth d (rows). Rows newer than the newest record read the newest one.
float env_at(const Mem& m, int ch, float d, float live) {
    if (m.hist.count <= 0) return 0.25f * live;
    float i = d - m.hist.phase;
    if (i < 0.0f) i = 0.0f;
    const int i0 = static_cast<int>(i);
    if (i0 >= m.hist.count - 1) return 0.25f * live + 0.75f * m.hist.row(m.hist.count - 1)[ch];
    const float t = i - static_cast<float>(i0);
    const float v = m.hist.row(i0)[ch] * (1.0f - t) + m.hist.row(i0 + 1)[ch] * t;
    return 0.25f * live + 0.75f * v;
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 120.0f * u && B.h > 80.0f * u) || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    const forms::Look& k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float live[2] = {unit(ft.env_l > 0.0f ? ft.env_l : (f.levels ? f.levels[0] : 0.0f)),
                           unit(ft.env_r > 0.0f ? ft.env_r : (f.levels ? f.levels[1] : 0.0f))};
    if (mu.jumped) {
        m.hist.clear();
        m.pending = 0.0f;
    }
    if (mu.beat) {
        const float flag = mu.locked && mu.beat_in_bar == 0 ? 2.0f : 1.0f;
        if (flag > m.pending) m.pending = flag;
        m.pending_bar = static_cast<float>(mu.bar % 1000);
    }
    // fall speed: elastic on low_hold / low_hit; locked = four rows per beat, still elastic around it
    if (mu.dt > 0.0f) {
        m.rate = mu.locked ? 4.0f * mu.bpm / 60.0f * (0.85f + 0.3f * mu.hold + 0.4f * mu.hit)
                           : 6.5f + 3.5f * mu.hold + 5.0f * mu.hit;
        m.clock.step(mu.dt, true, m.rate);
        const float row[4] = {live[0], live[1], m.pending, m.pending_bar};
        if (m.hist.push_on_clock(row, mu.dt, m.rate, true) > 0) m.pending = 0.0f;
    }

    const float lab = 7.0f * px;
    const float pad = 8.0f * u;
    const float bay = maxf(86.0f * u, pixel_font::width_n(7, px) + 12.0f * u);
    const float foot = lab + 6.0f * u;
    const Rect sh{B.x + pad + bay, B.y + pad, B.w - 2.0f * pad - 2.0f * bay, B.h - 2.0f * pad - foot};
    const float wt = sh.y, wb = sh.bottom(), H = sh.h;
    const float cx = sh.cx();
    const float row_px = H / kDepthRows;
    const double clk = m.clock.t;
    const bool acc = k.r1 > 0.5f;
    const int hot_slot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
    const int mark_slot = acc ? k.acc(kAccent) : kSlotHud;

    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(sh.x, sh.y, sh.w, sh.h);
    dl.clip_reset();
    dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
    dl.clip_rect(sh.x, sh.y, sh.w, sh.h);

    // ---- parallax walls: far beams at 0.45x, near ruler + D-nn tags at 1.0x (moves with the hits)
    {
        const double T = clk * row_px;
        const float far_p = 48.0f * u;
        const float off = static_cast<float>(std::fmod(T * 0.45, static_cast<double>(far_p)));
        k.color(dl, kSlotGrid, 0.8f);
        for (float y = wt - far_p + off; y < wb; y += far_p) {
            if (y < wt) continue;
            dl.line(sh.x + 6.0f * u, y, sh.right() - 6.0f * u, y, hair);
            for (int i = 0; i < 3; ++i) {
                const float by = y + (8.0f + 6.0f * static_cast<float>(i)) * u;
                if (by > wb) break;
                dl.line(sh.x + (2.0f + 2.0f * i) * u, by, sh.x + (10.0f + 2.0f * i) * u, by, hair);
                dl.line(sh.right() - (10.0f + 2.0f * i) * u, by, sh.right() - (2.0f + 2.0f * i) * u, by, hair);
            }
        }
        const float tp = 10.0f * u;
        const long base = static_cast<long>(std::floor(T / tp));
        const float o10 = static_cast<float>(T - static_cast<double>(base) * tp);
        k.color(dl, kSlotInkDim, 0.7f);
        for (int i = 0; ; ++i) {
            const float y = wt + o10 + tp * static_cast<float>(i) - tp;
            if (y > wb) break;
            if (y < wt) continue;
            const float len = ((base - i) % 4 == 0 ? 8.0f : 4.0f) * u;
            dl.line(sh.x, y, sh.x + len, y, hair);
            dl.line(sh.right() - len, y, sh.right(), y, hair);
        }
        const float tag_p = 80.0f * u;
        const long tb = static_cast<long>(std::floor(T / tag_p));
        const float o80 = static_cast<float>(T - static_cast<double>(tb) * tag_p);
        for (int i = 0; ; ++i) {
            const float y = wt + o80 + tag_p * static_cast<float>(i) - tag_p;
            if (y > wb - lab - 2.0f * u) break;
            if (y < wt + 2.0f * u) continue;
            Line dlb;
            dlb.t.append("D-");
            dlb.t.append_uint(static_cast<unsigned>((tb - i + 6400) % 64), 2);
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, sh.x + 12.0f * u, y, px, dlb.str(), kAlignLeft, 1.0f, f.text_sink);
        }
    }

    // ---- coil geometry
    const float corr = clampf(ft.corr, -1.0f, 1.0f);
    const float open = 0.5f * (1.0f - corr);   // 0 mono .. 1 out of phase
    const float orbit = (60.0f + 90.0f * open) * u;
    const float yaw = static_cast<float>(std::fmod(clk * 0.16, 6.283185307179586));
    const float twist = 20.2f / H;
    const float tilt = 0.12f;
    const float zs = 1.0f / (180.0f * u);
    const float step = maxf(2.0f * hair, 3.0f * u);
    int n = static_cast<int>(H / step) + 1;
    if (n > kMaxPts) n = kMaxPts;
    const float dy = H / static_cast<float>(n - 1);
    float envd[2][kMaxPts];
    P3 pts[2][2][kMaxPts];
    for (int side = 0; side < 2; ++side) {
        const float hand = side ? 1.0f : -1.0f;
        const float ox = orbit * std::cos(yaw), oz = orbit * std::sin(yaw);
        for (int j = 0; j < n; ++j) {
            const float y = wt + dy * static_cast<float>(j);
            const float d = (y - wt) / H * kDepthRows;
            const float e = env_at(m, side, d, live[side]);
            envd[side][j] = e;
            const float radius = (26.0f + 20.0f * e) * u;
            for (int s = 0; s < 2; ++s) {
                const double turn = (y - wt) * twist + side * 0.8 + clk * (side ? -0.17 : 0.20) + s * 3.14159265;
                const float x = hand * ox + radius * static_cast<float>(std::sin(turn));
                const float z = hand * oz + radius * static_cast<float>(std::cos(turn));
                pts[side][s][j] = P3{cx + x, clampf(y + tilt * z, B.y + hair, B.bottom() - hair), z * zs};
            }
        }
    }
    const int data_slot[2] = {acc ? k.acc(kAccent) : kSlotPrimary, acc ? k.acc(kAccent2) : kSlotSecondary};
    auto strands = [&](bool front, float lw, float alpha) {
        float xy[2 * kMaxPts];
        for (int side = 0; side < 2; ++side) {
            k.color(dl, data_slot[side], alpha);
            for (int s = 0; s < 2; ++s) {
                int cnt = 0;
                for (int j = 0; j < n; ++j) {
                    const P3& p = pts[side][s][j];
                    const bool fr = p.z >= 0.0f;
                    if (fr == front) {
                        xy[2 * cnt] = p.x;
                        xy[2 * cnt + 1] = p.y;
                        ++cnt;
                    }
                    if ((fr != front || j == n - 1) && cnt > 0) {
                        if (cnt >= 2) dl.polyline(lw, cnt, xy);
                        cnt = 0;
                    }
                }
            }
        }
    };
    strands(false, hair, 0.4f);

    // ---- beat rings: recorded with the envelope, so they fall with the hits
    {
        const int rows = m.hist.count;
        for (int r = 0; r < rows; ++r) {
            const float* row = m.hist.row(r);
            if (row[2] < 0.5f) continue;
            const float d = static_cast<float>(r) + m.hist.phase;
            if (d > kDepthRows) break;
            const float y = kit::snap(wt + d * row_px, hair);
            const bool down = row[2] > 1.5f;
            const float half = orbit + 52.0f * u;
            k.color(dl, down ? mark_slot : kSlotInkDim, down ? 0.9f : 0.55f);
            const float lw = down ? maxf(hair, kit::snap(2.0f * u, hair)) : hair;
            dl.rect(cx - half, y, 2.0f * half, lw);
            dl.rect(cx - half, y - 3.0f * u, lw, 6.0f * u);
            dl.rect(cx + half - lw, y - 3.0f * u, lw, 6.0f * u);
            if (down && y + lab + 2.0f * u < wb) {
                Line bl;
                bl.t.append("BAR ");
                bl.t.append_uint(static_cast<unsigned>(row[3]), 3);
                k.color(dl, mark_slot, 1.0f);
                pixel_font::draw(dl, sh.right() - 12.0f * u, y + 2.0f * u, px, bl.str(), kAlignRight, 1.0f,
                                 f.text_sink);
            }
        }
    }

    // ---- bonds: the signed waveform of the channel at that depth; rope form on top in MANIFEST
    {
        const int form = k.a->rail;
        const float r2 = k.r2;
        int bi = 0;
        for (int j = kBondEvery; j < n; j += kBondEvery, ++bi) {
            for (int side = 0; side < 2; ++side) {
                const P3& a = pts[side][0][j];
                const P3& b = pts[side][1][j];
                const float zc = 0.5f * (a.z + b.z);
                const float atk = side ? ft.hit_r : ft.hit_l;
                const float light = clamp01(0.5f + 0.5f * zc);
                k.color(dl, data_slot[side], clamp01(0.25f + 0.45f * light + 0.3f * unit(atk)));
                const float ddx = b.x - a.x, ddy = b.y - a.y;
                const float len = maxf(1.0f, std::sqrt(ddx * ddx + ddy * ddy));
                const float nx = -ddy / len, ny = ddx / len;
                float tr[2 * 13];
                const int centre = static_cast<int>(static_cast<float>(j) / static_cast<float>(n) * (kScopePoints - 1));
                for (int q = 0; q < 13; ++q) {
                    const float t = static_cast<float>(q) / 12.0f;
                    float sgn = 0.0f;
                    if (f.scope && f.scope->valid > 0) {
                        const int idx = (centre + (q - 6) * 2 + kScopePoints) % kScopePoints;
                        sgn = clampf(f.scope->points[0][side][idx], -1.0f, 1.0f);
                    }
                    const float ex = 5.0f * u * sgn * std::fabs(sgn);
                    tr[2 * q] = a.x + ddx * t + nx * ex;
                    tr[2 * q + 1] = clampf(a.y + ddy * t + ny * ex, B.y + hair, B.bottom() - hair);
                }
                dl.polyline(hair, 13, tr);
                if (r2 <= 0.01f || zc < -0.25f || (bi & 1)) continue;
                // rope form, sized by the envelope at its depth (the hit travels down the costume too)
                const float e = envd[side][j];
                const float sz = (0.7f + 0.6f * e) * u;
                const float mx = 0.5f * (a.x + b.x), my = 0.5f * (a.y + b.y);
                const float lim = B.bottom() - hair;
                switch (form) {
                    case kRailBones: {   // rib chain: a bowed rib and a vertebra on the spine strand
                        k.color(dl, k.acc(kAccent3), 0.85f * r2);
                        float rib[2 * 7];
                        for (int q = 0; q < 7; ++q) {   // bowed rib: a parabola over the bond
                            const float t = static_cast<float>(q) / 6.0f;
                            const float bow = 4.0f * t * (1.0f - t) * 8.0f * sz;
                            rib[2 * q] = a.x + ddx * t + nx * bow;
                            rib[2 * q + 1] = minf(lim, a.y + ddy * t + ny * bow);
                        }
                        dl.polyline(maxf(hair, kit::snap(1.5f * u, hair)), 7, rib);
                        k.color(dl, kSlotInk, 0.8f * r2);
                        dl.rect(a.x - 2.0f * sz, a.y - 1.5f * sz, 4.0f * sz, 3.0f * sz);
                        break;
                    }
                    case kRailPapelPicado: {   // garland flag hanging from the bond, festive colours in turn
                        static const int kCol[3] = {kAccent, kAccent2, kAccent3};
                        const float w = 9.0f * sz, h = minf(12.0f * sz, lim - my);
                        if (h < 2.0f * u) break;
                        const float fl[14] = {mx - 0.5f * w, my, mx + 0.5f * w, my, mx + 0.5f * w, my + h,
                                              mx + 0.25f * w, my + 0.82f * h, mx, my + h, mx - 0.25f * w, my + 0.82f * h,
                                              mx - 0.5f * w, my + h};
                        k.color(dl, k.acc(kCol[(bi / 2) % 3]), 0.9f * r2);
                        dl.polygon(7, fl);
                        k.color(dl, kSlotVoid, 0.9f * r2);
                        const float dm[8] = {mx, my + 0.22f * h, mx + 0.18f * w, my + 0.44f * h, mx, my + 0.66f * h,
                                             mx - 0.18f * w, my + 0.44f * h};
                        dl.polygon(4, dm);
                        break;
                    }
                    case kRailTrigrams: {   // talisman rope: a paper strip with invented cinnabar marks
                        const float w = 5.0f * sz, h = minf(16.0f * sz, lim - my);
                        if (h < 3.0f * u) break;
                        k.color(dl, k.acc(kAccent2), 0.8f * r2);
                        dl.rect(mx - 0.5f * w, my, w, h);
                        k.color(dl, k.acc(kAccent), 0.95f * r2);
                        static const float kMw[3] = {0.7f, 0.4f, 0.55f};
                        for (int q = 0; q < 3; ++q) {
                            const float mw = w * kMw[(q + bi) % 3];
                            dl.rect(mx - 0.5f * mw, my + h * (0.2f + 0.25f * q), mw, maxf(hair, 0.15f * h));
                        }
                        break;
                    }
                    case kRailShide: {   // shide: a zigzag of paper hanging from the rope, bone white
                        const float h = minf(14.0f * sz, lim - my);
                        if (h < 3.0f * u) break;
                        const float w = 4.0f * sz;
                        const float z[10] = {mx, my, mx + w, my + 0.25f * h, mx - 0.6f * w, my + 0.5f * h,
                                             mx + w, my + 0.75f * h, mx - 0.3f * w, my + h};
                        k.color(dl, k.acc(kAccent3), 0.9f * r2);
                        dl.polyline(maxf(hair, kit::snap(1.5f * u, hair)), 5, z);
                        break;
                    }
                    default: break;
                }
            }
        }
    }
    if (k.surge > 0.02f) dl.set_glow(0.45f * k.surge);
    strands(true, maxf(hair, kit::snap(2.0f * u, hair)), 0.95f);
    dl.set_glow(0.0f);
    // mouth line: the kick enters here (1 px -> 3 px)
    k.color(dl, hot_slot, 0.9f);
    dl.rect(sh.x, wt, sh.w, kit::kick_width(mu.hit, hair, u));
    dl.clip_reset();
    dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
    k.color(dl, kSlotInkDim, 0.8f);
    dl.rect_stroke(sh.x, sh.y, sh.w, sh.h, hair);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, sh, cn, 14.0f * u);

    // ---- left bay: depth gauge = track progress
    {
        const float prog = f.duration_s > 0.0f ? clamp01(f.position_s / f.duration_s) : 0.0f;
        const float x0 = B.x + pad;
        k.color(dl, mark_slot, 1.0f);
        pixel_font::draw(dl, x0, wt, px, "DEPTH", kAlignLeft, 1.0f, f.text_sink);
        const float gx = kit::snap(x0 + bay * 0.5f, hair);
        const float gt = wt + lab + 8.0f * u, gb = wb - lab - 8.0f * u;
        k.color(dl, kSlotInkDim, 0.8f);
        dl.line(gx, gt, gx, gb, hair);
        for (int i = 0; i <= 10; ++i) {
            const float y = kit::snap(gt + (gb - gt) * static_cast<float>(i) / 10.0f, hair);
            dl.line(gx - (i % 5 == 0 ? 8.0f : 4.0f) * u, y, gx, y, hair);
        }
        const float my = kit::snap(gt + prog * (gb - gt), hair);
        k.color(dl, kSlotPrimary, 1.0f);
        dl.rect(gx - 10.0f * u, my - 3.0f * u, 14.0f * u, 7.0f * u);
        k.color(dl, hot_slot, 1.0f);
        dl.rect(gx - 10.0f * u, my - 3.0f * u, 14.0f * u, 2.0f * u);
        Line dlb;
        dlb.t.append("-");
        dlb.t.append_uint(static_cast<unsigned>(prog * 9999.0f), 4);
        dlb.t.append("M");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x0, wb - lab, px, dlb.str(), kAlignLeft, 1.0f, f.text_sink);
    }
    // ---- right bay: fall speed (the scene's clock) and how far the shafts are open
    {
        const float x1 = B.right() - pad;
        k.color(dl, mark_slot, 1.0f);
        pixel_font::draw(dl, x1, wt, px, "FALL", kAlignRight, 1.0f, f.text_sink);
        const float gt = wt + lab + 8.0f * u, gb = wb - 3.0f * lab - 12.0f * u;
        const float gw = 10.0f * u;
        const float gx = x1 - gw;
        constexpr int kCells = 20;
        const float cp = (gb - gt) / kCells;
        const int lit = static_cast<int>(clamp01((m.rate - 2.0f) / 14.0f) * kCells + 0.5f);
        k.color(dl, kSlotGrid, 1.0f);
        for (int i = lit; i < kCells; ++i) dl.rect(gx, gb - cp * static_cast<float>(i + 1), gw, cp * 0.66f);
        k.color(dl, kSlotSecondary, 0.95f);
        for (int i = 0; i < lit; ++i) dl.rect(gx, gb - cp * static_cast<float>(i + 1), gw, cp * 0.66f);
        Line rl;
        rl.t.append_fixed1(m.rate);
        rl.t.append("/S");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x1, gb + 4.0f * u, px, rl.str(), kAlignRight, 1.0f, f.text_sink);
        Line ol;
        ol.t.append("OPEN ");
        ol.t.append_uint(static_cast<unsigned>(open * 100.0f + 0.5f), 2);
        ol.t.append("%");
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, x1, wb - lab, px, ol.str(), kAlignRight, 1.0f, f.text_sink);
    }
    // ---- readout row
    {
        const float ry = B.bottom() - pad - lab;
        Line l;
        l.t.append("SHAFT 36 ROWS  LAG ");
        l.t.append_fixed1(kDepthRows / maxf(0.5f, m.rate));
        l.t.append(" S");
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, sh.x, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, sh.right(), ry, px, mu.playing ? "DESCENDING" : "HELD", kAlignRight, 1.0f, f.text_sink);
    }
}

}  // namespace

extern const Scene kSceneDescent = {"S-10", "DESCENT", "DEPTH", &reset, &build};

}  // namespace grwave
