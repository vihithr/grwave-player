// S-08 SPECTRAL RECORD: the live spectrum prints itself into a falling record of the last six seconds, so a
// chord, a melody line and a drum pattern stay readable after they are heard.
// Adapted from the author's prior MIT project (see README Provenance): the SONO layout's print-head strip,
// 15 rows/s waterfall with a fractional scroll taken from the same phase that pushes the ring, -2/-4/-6 s
// time marks and five hard colour steps. Upgraded for GRʷAVE: every beat is printed into the record as a
// margin tick (bars long and numbered when the tempo is locked), so the rhythm can be read back; the print
// head steps 1 -> 3 px on the low hit; the steps are archetype slots and the record wears the archetype.
//
// Feature -> visual:
//   band[b]          mini spectrum bar height = value (live), and the printed cell's colour step
//   history          rows pushed at 15 rows/s (dynamics/history.h), newest at the top; frozen on pause,
//                    cleared on seek / track change
//   beat / downbeat  margin tick on the printed row (long + bar number on a locked downbeat)
//   kick (kit::Kick) print-head bar slams 1 -> 6 px and 4 units down, feed markers drive 24 units in and
//                    double, the fresh paper dents 9 units under the head and the newest rows print thick;
//                    each kick is printed as a hot rule over the low quarter of its row and falls with the record
//   env_l / env_r    L/R meter columns with peak tick and clip latch; corr -> COR readout
// States: DORMANT base slots (grid / secondary / primary / ink), AWAKE the steps move to the archetype
// accents, MANIFEST the cap glyph is the stylus on the print head and the corner glyph frames the record,
// POSSESSED the hottest step glows and the stylus leaves a hot trail.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "dynamics/history.h"
#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

using kit::Line;

constexpr int kRows = 96;           // 6.4 s at 15 rows/s
constexpr float kRate = 15.0f;      // rows per second
constexpr int kShownRows = 90;      // 6 s visible: the -6 s mark sits on the last row
constexpr int kCols = kBandCount + 2;   // bands, beat flag (0 none, 1 beat, 2 downbeat | kKickBit), bar % 250
constexpr uint8_t kKickBit = 4;         // a kick fired on this row

struct Mem {
    HistoryRing<kRows, kCols, uint8_t> ring;
    int prev_beat;
    uint8_t pending;      // flags waiting for the next printed row: beat (1) / downbeat (2), | kKickBit
    uint8_t pending_bar;
    kit::Kick kk;         // discrete kick event from low_hit
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "SPECTRAL RECORD state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    m->ring.clear();
    m->prev_beat = -1;
    m->pending = 0;
    m->pending_bar = 0;
    m->kk = kit::Kick{};
}

// Five hard steps (prior SONO thresholds 20 / 70 / 135 / 205 of 255).
int step_of(uint8_t v) { return v < 20 ? 0 : (v <= 70 ? 1 : (v <= 135 ? 2 : (v <= 205 ? 3 : 4))); }

int step_slot(const forms::Look& k, int s) {
    static const int kBase[5] = {kSlotScreen, kSlotGrid, kSlotSecondary, kSlotPrimary, kSlotInk};
    // One hue ramp in the archetype (field -> half accent -> accent -> hot): the record reads as heat,
    // not as a patchwork of the archetype's second colour.
    static const int kAcc[5] = {0, kAccentField, kAccent, kAccent, kAccentHot};
    return k.r1 > 0.5f && s > 0 ? k.acc(kAcc[s]) : kBase[s];
}

float step_alpha(const forms::Look& k, int s) {
    // dense masters sit mostly in steps 1-2: keep those dark so the loud steps stand out as shapes
    if (k.r1 > 0.5f) return s == 1 ? 0.35f : (s == 2 ? 0.26f : (s == 3 ? 0.8f : 1.0f));
    return s == 1 ? 0.9f : 1.0f;
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    const forms::Look& k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    if (mu.jumped) {
        m.ring.clear();
        m.pending = 0;
    }
    if (mu.beat) {
        const uint8_t flag = mu.locked && mu.beat_in_bar == 0 ? 2 : 1;
        if (flag > (m.pending & 3)) m.pending = static_cast<uint8_t>((m.pending & kKickBit) | flag);
        m.pending_bar = static_cast<uint8_t>(mu.bar % 250);
    }
    const float kick = m.kk.step(mu) * (k.reduced ? 0.4f : 1.0f);
    if (m.kk.fired) m.pending |= kKickBit;
    {
        uint8_t row[kCols];
        for (int b = 0; b < kBandCount; ++b) row[b] = static_cast<uint8_t>(unit(f.bands[b]) * 255.0f + 0.5f);
        row[kBandCount] = m.pending;
        row[kBandCount + 1] = m.pending_bar;
        if (m.ring.push_on_clock(row, mu.dt, kRate, mu.playing) > 0) m.pending = 0;
    }
    const float lab = 7.0f * px + 5.0f * u;

    // ---- geometry: record on the left, meter column on the right
    const float pad = 10.0f * u;
    const float col_w = maxf(74.0f * u, pixel_font::width("15 ROWS/S", px) + 6.0f * u);
    const float margin = pixel_font::width_n(3, px) + 8.0f * u;   // beat ticks + bar numbers
    const float marks_w = pixel_font::width_n(3, px) + 6.0f * u;  // -2S labels on the right of the record
    const Rect rec{B.x + pad + margin, B.y + pad + lab, B.w - 2.0f * pad - margin - col_w - marks_w - 8.0f * u,
                   B.h - 2.0f * pad - 2.0f * lab - 7.0f * px - 4.0f * u};
    const float mini_h = minf(28.0f * u, rec.h * 0.16f);
    const Rect mini{rec.x, rec.y, rec.w, mini_h};
    const float head_y = kit::snap(mini.bottom() + 2.0f * u, hair);
    const Rect wf{rec.x, head_y + 3.0f * u, rec.w, rec.bottom() - head_y - 3.0f * u};
    const float pitch = rec.w / kBandCount;
    const float bar_w = maxf(hair, pitch * 0.82f);
    const float row_h = wf.h / kShownRows;

    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(rec.x, rec.y, rec.w, rec.h);

    // ---- live mini spectrum: segmented bars, value = height
    {
        const float seg = maxf(hair, kit::snap(3.0f * u, hair));
        k.color(dl, k.r1 > 0.5f ? k.acc(kAccent) : kSlotPrimary, 0.95f);
        for (int b = 0; b < kBandCount; ++b) {
            const float up = unit(f.bands[b]) * mini.h;
            const float x = mini.x + pitch * static_cast<float>(b);
            for (float y = mini.bottom() - seg; y >= mini.bottom() - up - 0.01f; y -= seg)
                dl.rect(x, y + seg * 0.33f, bar_w, seg * 0.67f);
        }
    }
    // ---- print head: hot line with feed markers that close in on a kick
    {
        // a kick slams the head 1 -> 4 px and drives the feed markers 24 units in, twice their size
        // and the bar itself slams down onto the paper (bottom edge follows the dent)
        const float hw = kick > 0.08f ? maxf(2.0f * hair, kit::snap((1.0f + 5.0f * kick) * u, hair))
                                      : kit::kick_width(0.0f, hair, u);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
        dl.rect(rec.x, head_y - 0.5f * hw + kit::snap(4.0f * u * kick, hair), rec.w, hw);
        const float in = 2.0f * u + 24.0f * u * kick;
        const float tri = (4.0f + 4.0f * kick) * u;
        const float l[6] = {rec.x + in, head_y - tri, rec.x + in + tri, head_y, rec.x + in, head_y + tri};
        const float r[6] = {rec.right() - in, head_y - tri, rec.right() - in - tri, head_y, rec.right() - in, head_y + tri};
        dl.polygon(3, l);
        dl.polygon(3, r);
        // MANIFEST: the cap glyph is the stylus, riding the head over the loudest band
        if (k.r2 > 0.01f) {
            int pk = 0;
            for (int b = 1; b < kBandCount; ++b)
                if (f.bands[b] > f.bands[pk]) pk = b;
            const float gs = minf(14.0f * u, mini.h * 0.6f);
            const float gx = mini.x + pitch * (static_cast<float>(pk) + 0.5f) - 0.5f * gs;
            dl.set_glow(0.5f * k.surge);
            k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
            glyph::stroke(dl, k.a->cap, glyph::Xform{gx, head_y - gs - 2.0f * u, gs, 0}, maxf(hair, 0.8f * u));
            dl.set_glow(0.0f);
        }
    }

    // ---- the record: rows newest at the top, sliding down by the ring's own fractional phase
    {
        const float frac = clamp01(m.ring.phase) * row_h;
        // a kick: the head presses the fresh paper down (a dent 9 units deep at the head, easing out over
        // ~14 rows) and the newest rows print thick (up to 2.6 x); both spring back with the kick
        const float dent0 = 9.0f * u * kick;
        auto dent = [&](int r) { return dent0 * std::exp(-static_cast<float>(r) / 14.0f); };
        auto thick = [&](int r) { return r < 6 ? 1.0f + 1.6f * kick * (1.0f - 0.15f * static_cast<float>(r)) : 1.0f; };
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
        dl.clip_rect(wf.x, wf.y, wf.w, wf.h);
        const int n = m.ring.count < kShownRows + 1 ? m.ring.count : kShownRows + 1;
        // one colour pass per step, adjacent cells of the same step merged into one rect
        for (int st = 1; st <= 4; ++st) {
            if (st == 4 && k.surge > 0.02f) dl.set_glow(0.6f * k.surge);
            k.color(dl, step_slot(k, st), step_alpha(k, st));
            for (int r = 0; r < n; ++r) {
                const uint8_t* row = m.ring.row(r);
                const float y = wf.y + static_cast<float>(r) * row_h + frac + dent(r);
                if (y >= wf.bottom()) break;
                const float h = maxf(hair, row_h * 0.78f * thick(r));
                int b = 0;
                while (b < kBandCount) {
                    if (step_of(row[b]) != st) {
                        ++b;
                        continue;
                    }
                    int e = b + 1;
                    while (e < kBandCount && step_of(row[e]) == st) ++e;
                    const float x0 = wf.x + pitch * static_cast<float>(b);
                    dl.rect(x0, y, pitch * static_cast<float>(e - b - 1) + bar_w, h);
                    b = e;
                }
            }
            dl.set_glow(0.0f);
        }
        dl.clip_reset();
        dl.clip_rect(c.clip.x, c.clip.y, c.clip.w, c.clip.h);
        // beat ticks in the left margin, travelling with their rows
        const int bslot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
        for (int r = 0; r < n; ++r) {
            const uint8_t* row = m.ring.row(r);
            const uint8_t flag = row[kBandCount] & 3;
            const bool kicked = (row[kBandCount] & kKickBit) != 0;
            if (!flag && !kicked) continue;
            const float y = kit::snap(wf.y + static_cast<float>(r) * row_h + frac + dent(r), hair);
            if (y >= wf.bottom()) break;
            if (kicked) {   // the kick is printed over the low quarter of the record: the drum pattern reads back
                // ink, not the record's own heat colours: the low bands are the hottest part of the print
                k.color(dl, kSlotInk, 0.9f);
                // starts right of the bar-number column so it never crosses 046 / 045 (review #6)
                dl.rect(wf.x, y, kit::snap(0.25f * wf.w, hair),
                        maxf(hair, kit::snap(2.0f * u, hair)));
            }
            if (!flag) continue;
            const float len = (flag == 2 ? 10.0f : 4.0f) * u;
            k.color(dl, flag == 2 ? bslot : kSlotInkDim, flag == 2 ? 1.0f : 0.8f);
            dl.rect(wf.x - 2.0f * u - len, y, len, maxf(hair, kit::snap((flag == 2 ? 2.0f : 1.0f) * u, hair)));
            if (flag == 2 && y - 7.0f * px - 1.0f * u > wf.y) {
                Line bl;
                bl.t.append_uint(row[kBandCount + 1], 3);
                k.color(dl, kSlotHudDim, 1.0f);
                pixel_font::draw(dl, wf.x - 2.0f * u, y - 7.0f * px - 1.0f * u, px, bl.str(), kAlignRight, 1.0f, f.text_sink);
            }
        }
    }
    // frame, time marks -2S / -4S / -6S on the right edge, frequency ruler below
    k.color(dl, kSlotInkDim, 0.7f);
    dl.rect_stroke(rec.x, rec.y, rec.w, rec.h, hair);
    for (int i = 1; i <= 3; ++i) {
        const float y = kit::snap(wf.y + row_h * kRate * 2.0f * static_cast<float>(i), hair);
        k.color(dl, kSlotInkDim, 0.6f);
        dl.line(wf.right(), y, wf.right() + 4.0f * u, y, hair);
        // the time line is ruled over the record (dashed) so it stays readable on a dense print
        k.color(dl, kSlotInk, 0.45f);
        for (float x = wf.x; x < wf.right(); x += 8.0f * u) dl.line(x, y, minf(wf.right(), x + 4.0f * u), y, hair);
        static const char* const kMark[3] = {"-2S", "-4S", "-6S"};
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, wf.right() + 6.0f * u, minf(y - 3.5f * px, rec.bottom() - 7.0f * px), px, kMark[i - 1],
                         kAlignLeft, 1.0f, f.text_sink);
    }
    {
        static const float kHz[8] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
        static const char* const kTxt[8] = {"50", "100", "200", "500", "1K", "2K", "5K", "10K"};
        const float lr = std::log(f.band_hi_hz > f.band_lo_hz && f.band_lo_hz > 0.0f ? f.band_hi_hz / f.band_lo_hz : 533.0f);
        const float lo = f.band_lo_hz > 0.0f ? f.band_lo_hz : 30.0f;
        for (int i = 0; i < 8; ++i) {
            const float x = kit::snap(rec.x + rec.w * std::log(kHz[i] / lo) / lr, hair);
            if (x <= rec.x || x >= rec.right()) continue;
            k.color(dl, kSlotInkDim, 0.7f);
            dl.line(x, rec.bottom(), x, rec.bottom() + 3.0f * u, hair);
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, x, rec.bottom() + 4.0f * u, px, kTxt[i], kAlignCenter, 1.0f, f.text_sink);
        }
        static const char* const kZone[4] = {"SUB", "LOW", "MID", "HIGH"};
        static const float kZoneHz[4] = {35, 120, 900, 5000};
        for (int i = 0; i < 4; ++i) {
            const float x = rec.x + rec.w * std::log(kZoneHz[i] / lo) / lr;
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, maxf(rec.x, x), rec.y - lab, px, kZone[i], kAlignLeft, 1.0f, f.text_sink);
        }
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, rec, cn, 16.0f * u);

    // ---- meter column: identity, L/R meters with peak and clip, step legend, COR
    {
        const float x0 = B.right() - pad - col_w;
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x0, rec.y - lab, px, "15 ROWS/S", kAlignLeft, 1.0f, f.text_sink);
        const float my0 = rec.y + 12.0f * u, my1 = rec.bottom() - 4.0f * lab;
        const float mh = my1 - my0;
        const float l_env = ft.env_l > 0.0f ? ft.env_l : unit(f.levels ? f.levels[0] : 0.0f);
        const float r_env = ft.env_r > 0.0f ? ft.env_r : unit(f.levels ? f.levels[1] : 0.0f);
        const float lv[2] = {l_env, r_env};
        const float pk[2] = {ft.env_peak_l, ft.env_peak_r};
        const bool clip[2] = {ft.clip_l, ft.clip_r};
        const float mw = 14.0f * u;
        for (int ch = 0; ch < 2; ++ch) {
            const float x = x0 + 6.0f * u + static_cast<float>(ch) * (mw + 16.0f * u);
            const float s = kit::snap(6.0f * u, hair);
            k.color(dl, kSlotInkDim, 0.8f);
            dl.rect_stroke(x + 0.5f * (mw - s), my0 - s - 3.0f * u, s, s, hair);
            if (clip[ch]) {
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
                dl.rect(x + 0.5f * (mw - s) + hair, my0 - s - 3.0f * u + hair, s - 2.0f * hair, s - 2.0f * hair);
            }
            constexpr int kCells = 33;
            const float cp = mh / kCells;
            const int nlit = static_cast<int>(unit(lv[ch]) * kCells + 0.5f);
            k.color(dl, kSlotGrid, 1.0f);
            for (int i = nlit; i < kCells; ++i) dl.rect(x, my1 - cp * static_cast<float>(i + 1), mw, cp * 0.66f);
            k.color(dl, ch ? kSlotSecondary : kSlotPrimary, 0.95f);
            for (int i = 0; i < nlit && i < 26; ++i) dl.rect(x, my1 - cp * static_cast<float>(i + 1), mw, cp * 0.66f);
            if (nlit > 26) {
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
                for (int i = 26; i < nlit; ++i) dl.rect(x, my1 - cp * static_cast<float>(i + 1), mw, cp * 0.66f);
            }
            if (pk[ch] > 0.02f) {
                k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 1.0f);
                dl.rect(x, kit::snap(my1 - unit(pk[ch]) * mh, hair) - 2.0f * hair, mw, 2.0f * hair);
            }
            k.color(dl, kSlotHudDim, 1.0f);
            pixel_font::draw(dl, x + 0.5f * mw, my1 + 3.0f * u, px, ch ? "R" : "L", kAlignCenter, 1.0f, f.text_sink);
        }
        // legend of the five steps
        const float ly = my1 + lab + 4.0f * u;
        const float sw = (col_w - 12.0f * u) / 5.0f;
        for (int s = 0; s < 5; ++s) {
            k.color(dl, s == 0 ? kSlotScreen : step_slot(k, s), s == 0 ? 1.0f : step_alpha(k, s));
            dl.rect(x0 + 6.0f * u + sw * static_cast<float>(s), ly, sw * 0.8f, 5.0f * u);
        }
        k.color(dl, kSlotInkDim, 0.7f);
        dl.line(x0 + 6.0f * u, ly - hair, x0 + 6.0f * u + 5.0f * sw, ly - hair, hair);
        Line cl;
        cl.t.append("COR");
        const int corr = static_cast<int>(clampf(ft.corr, -1.0f, 1.0f) * 99.0f);
        cl.t.append(corr < 0 ? "-" : "+");
        cl.t.append_uint(static_cast<unsigned>(corr < 0 ? -corr : corr), 2);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, x0 + 6.0f * u, ly + 9.0f * u, px, cl.str(), kAlignLeft, 1.0f, f.text_sink);
    }

    // ---- readout row
    {
        const float ry = B.bottom() - 7.0f * px - 4.0f * u;
        Line l;
        l.t.append("RECORD ");
        l.t.append_fixed1(static_cast<float>(m.ring.count < kShownRows ? m.ring.count : kShownRows) / kRate);
        l.t.append(" S");
        if (mu.locked) {
            l.t.append("  BAR ");
            l.t.append_uint(static_cast<unsigned>(mu.bar % 1000), 3);
            l.t.append(".");
            l.t.append_uint(static_cast<unsigned>(mu.beat_in_bar + 1), 1);
        }
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + 10.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append(mu.playing ? "PRINTING" : "HELD");
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - 10.0f * u, ry, px, r.str(), kAlignRight, 1.0f, f.text_sink);
    }
}

}  // namespace

extern const Scene kSceneSpectralRecord = {"S-08", "SPECTRAL RECORD", "HISTORY", &reset, &build};

}  // namespace grwave
