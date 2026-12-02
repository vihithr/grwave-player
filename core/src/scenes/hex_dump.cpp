// Adapted from the author's prior MIT project (see README Provenance).
// S-09 HEX DUMP: a keygen data wall. Eight frequency channels print as hex columns at 12 rows/s, so the
// rhythm, the bass line and the hats can be read off the wall like a tracker pattern.
// Ported from the prior TRACK layout: the 8-channel band-max grouping, 12 rows/s print clock with a
// fractional scroll taken from the ring's own phase, fixed playhead slot bracketed by two rules, dim hex
// value + wide energy block per cell (block length = value), trigger bars on channels over 0x3C at the
// playhead. Upgraded for GRʷAVE: beat rows come from the tempo grid (downbeats carry the bar number in the
// margin) instead of an attack threshold, a kick (kit::Kick) prints a hot row whose loud cells grow taller
// and get a hot frame, and the archetype wears the headers, markers and corners.
//
// Feature -> visual:
//   band[b]           channel value = max band of its group; header meter length = value (live), the
//                     printed cell's hex text and block length = value at print time
//   history           rows pushed at 12 rows/s (dynamics/history.h), newest at the playhead, older rows slide
//                     down; frozen on pause, cleared on seek / track change
//   beat / downbeat   beat cursor (3 px) + underline on the row; locked downbeat = long cursor + bar number
//   low_hit (kick)    hot row: cells >= 0x60 grow from 45 % to 75 % of the row and get a hot frame
// States: DORMANT base slots; AWAKE headers, markers and loud cells in archetype accents; MANIFEST the cap glyph
// rides the playhead in the margin and corner glyphs frame the wall; POSSESSED hot cells and triggers glow.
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

constexpr int kCh = 8;
constexpr int kRows = 48;           // 4 s at 12 rows/s
constexpr float kRate = 12.0f;      // rows per second
constexpr int kColFlag = kCh;       // 0 none, 1 beat, 2 downbeat
constexpr int kColHit = kCh + 1;    // kick strength 0..255 printed with the row
constexpr int kColBar = kCh + 2;    // bar number (locked downbeats)
constexpr int kCols = kCh + 3;
constexpr int kHead = 2;            // playhead slot (rows from the top); rows above it are the upcoming numbers

// Band groups of the eight channels (43 log bands, same split as the prior layout).
constexpr int kLo[kCh] = {0, 3, 7, 12, 18, 24, 30, 37};
constexpr int kHi[kCh] = {2, 6, 11, 17, 23, 29, 36, 42};
const char* const kName[kCh] = {"01:SUB", "02:BAS", "03:LOW", "04:MID", "05:VOC", "06:HIM", "07:BRL", "08:AIR"};

struct Mem {
    HistoryRing<kRows, kCols, uint16_t> ring;
    int prev_beat;
    unsigned rows;        // rows printed since the last clear (row numbers)
    uint16_t pending;     // beat flag waiting for the next printed row
    uint16_t pending_bar;
    uint16_t pending_hit;
    kit::Kick kk;
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "HEX DUMP state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->ring.clear();
    m->prev_beat = -1;
}

float chan_level(const float* bands, int c) {
    float v = 0.0f;
    for (int b = kLo[c]; b <= kHi[c]; ++b) v = maxf(v, unit(bands[b]));
    return v;
}

// Cell colour class: 0 quiet, 1 normal, 2 loud, 3 hot (loud cell in a kick row).
int cell_class(int v, int hit) {
    if (v <= 0) return -1;
    if (v >= 0x60 && hit >= static_cast<int>(kit::kHitOn * 255.0f)) return 3;
    return v >= 0xC0 ? 2 : (v >= 0x60 ? 1 : 0);
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 80.0f * u && B.h > 60.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    const forms::Look& k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    m.kk.step(mu);
    if (mu.jumped) {
        m.ring.clear();
        m.rows = 0;
        m.pending = m.pending_hit = 0;
    }
    if (mu.beat) {
        const uint16_t flag = mu.locked && mu.beat_in_bar == 0 ? 2 : 1;
        if (flag > m.pending) m.pending = flag;
        m.pending_bar = static_cast<uint16_t>(mu.bar % 1000);
    }
    if (m.kk.fired) {
        const uint16_t h = static_cast<uint16_t>(m.kk.amp * 255.0f + 0.5f);
        if (h > m.pending_hit) m.pending_hit = h;
    }
    float lv[kCh];
    for (int ch = 0; ch < kCh; ++ch) lv[ch] = chan_level(f.bands, ch);
    {
        uint16_t row[kCols];
        for (int ch = 0; ch < kCh; ++ch) row[ch] = static_cast<uint16_t>(lv[ch] * 255.0f + 0.5f);
        row[kColFlag] = m.pending;
        row[kColHit] = m.pending_hit;
        row[kColBar] = m.pending_bar;
        const int n = m.ring.push_on_clock(row, mu.dt, kRate, mu.playing);
        if (n > 0) {
            m.pending = m.pending_hit = 0;
            m.rows += static_cast<unsigned>(n);
        }
    }

    const bool acc = k.r1 > 0.5f;
    const int hot_slot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk;
    const int mark_slot = acc ? k.acc(kAccent) : kSlotHud;
    const float lab = 7.0f * px;

    // ---- geometry: margin (bar number + row number + beat cursor), 8 channel columns
    const float pad = 8.0f * u;
    const float margin = pixel_font::width_n(6, px) + 10.0f * u;
    const Rect grid{B.x + pad + margin, B.y + pad, B.w - 2.0f * pad - margin, 0.0f};
    const float col_w = grid.w / kCh;
    const float meter_h = maxf(hair, kit::snap(6.0f * u, hair));
    const float head_h = lab + 4.0f * u + meter_h + 6.0f * u;
    const float foot = lab + 6.0f * u;
    const Rect wall{B.x + pad, B.y + pad + head_h, B.w - 2.0f * pad, B.h - 2.0f * pad - head_h - foot};
    const float row_h = maxf(12.0f * u, 7.0f * px + 5.0f * u);
    const int shown = static_cast<int>(wall.h / row_h);
    if (shown < kHead + 2) return;
    const float play_y = kit::snap(wall.y + kHead * row_h, hair);
    const float hex_w = pixel_font::width_n(2, px);
    const float blk_x0 = hex_w + 5.0f * u;                 // block start inside a column
    const float blk_w = maxf(4.0f * u, col_w - blk_x0 - 6.0f * u);

    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(wall.x, wall.y, wall.w, wall.h);

    // ---- header: channel names (archetype accent) and live meters (length = value)
    for (int ch = 0; ch < kCh; ++ch) {
        const float x = grid.x + col_w * static_cast<float>(ch);
        k.color(dl, mark_slot, 1.0f);
        pixel_font::draw(dl, x + 2.0f * u, B.y + pad, px, kName[ch], kAlignLeft, 1.0f, f.text_sink);
        const float my = B.y + pad + lab + 4.0f * u;
        const float mw = col_w - 8.0f * u;
        const float seg = maxf(hair * 2.0f, kit::snap(3.0f * u, hair));
        const int nseg = static_cast<int>(mw / seg);
        const int lit = static_cast<int>(lv[ch] * static_cast<float>(nseg) + 0.5f);
        k.color(dl, kSlotGrid, 1.0f);
        for (int i = lit; i < nseg; ++i) dl.rect(x + 2.0f * u + seg * static_cast<float>(i), my, seg * 0.66f, meter_h);
        k.color(dl, kSlotPrimary, 0.95f);
        for (int i = 0; i < lit; ++i) dl.rect(x + 2.0f * u + seg * static_cast<float>(i), my, seg * 0.66f, meter_h);
        if (lv[ch] > 0.7f) {   // channel over 0xB4: hot lamp at the meter end
            k.color(dl, hot_slot, 1.0f);
            dl.rect(x + 2.0f * u + seg * static_cast<float>(nseg) - seg, my - 3.0f * u, seg * 0.66f, 2.0f * u);
        }
        if (ch > 0) {
            k.color(dl, kSlotInkDim, 0.45f);
            dl.line(kit::snap(x - 1.0f * u, hair), wall.y, kit::snap(x - 1.0f * u, hair), wall.bottom(), hair);
        }
    }
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, B.x + pad + pixel_font::width_n(3, px), B.y + pad, px, "ROW", kAlignLeft, 1.0f, f.text_sink);

    // ---- the wall: rows newest at the playhead, older rows sliding down by the ring's fractional phase
    const float frac = clamp01(m.ring.phase) * row_h;
    const int avail = m.ring.count;
    const int max_age = shown - kHead;
    auto row_y = [&](int age) { return play_y + static_cast<float>(age) * row_h + frac; };
    auto visible = [&](float y) { return y >= wall.y && y + row_h <= wall.bottom(); };
    // energy blocks, one colour pass per class
    for (int cls = 0; cls < 4; ++cls) {
        if (cls == 3 && k.surge > 0.02f) dl.set_glow(0.6f * k.surge);
        for (int age = 0; age < avail && age <= max_age; ++age) {
            const float y = row_y(age);
            if (!visible(y)) continue;
            const uint16_t* row = m.ring.row(age);
            const float fade = 1.0f - 0.6f * minf(1.0f, static_cast<float>(age) / static_cast<float>(max_age));
            static const int kBase[4] = {kSlotPrimary, kSlotPrimary, kSlotInk, kSlotInk};
            int slot = kBase[cls];
            if (acc && cls == 2) slot = k.acc(kAccent);
            if (cls == 3) slot = hot_slot;
            k.color(dl, slot, (cls == 0 ? 0.45f : 1.0f) * fade);
            for (int ch = 0; ch < kCh; ++ch) {
                const int v = row[ch];
                if (cell_class(v, row[kColHit]) != cls) continue;
                const float bh = row_h * (cls == 3 ? 0.75f : 0.45f);
                const float bx = grid.x + col_w * static_cast<float>(ch) + blk_x0;
                const float w = maxf(hair, blk_w * static_cast<float>(v) / 255.0f);
                dl.rect(bx, y + 0.5f * (row_h - bh), w, bh);
                if (cls == 3) dl.rect_stroke(bx - 2.0f * hair, y + 1.0f * hair, blk_w + 4.0f * hair, row_h - 2.0f * hair, hair);
            }
        }
        dl.set_glow(0.0f);
    }
    // hex values (dim, silent cells stay blank) and the margin
    for (int age = -kHead; age <= max_age; ++age) {
        const float y = row_y(age);
        if (!visible(y)) continue;
        const bool has = age >= 0 && age < avail;
        const unsigned num = (m.rows - static_cast<unsigned>(age)) & 0xFFu;
        const float ty = y + 0.5f * (row_h - lab);
        const uint16_t* row = has ? m.ring.row(age) : nullptr;
        const int flag = row ? row[kColFlag] : 0;
        if (row) {
            k.color(dl, kSlotHudDim, 1.0f);
            for (int ch = 0; ch < kCh; ++ch) {
                if (!row[ch]) continue;
                Line hl;
                hl.t.append_hex(row[ch] > 255 ? 255u : row[ch], 2);
                pixel_font::draw(dl, grid.x + col_w * static_cast<float>(ch) + 2.0f * u, ty, px, hl.str(), kAlignLeft,
                                 1.0f, f.text_sink);
            }
        }
        // row number: beat rows (or every 4th row before the grid locks) in the marker colour
        const bool strong = flag > 0 || (!mu.locked && num % 4 == 0);
        Line rl;
        rl.t.append_hex(num, 2);
        k.color(dl, strong && has ? mark_slot : kSlotHudDim, has ? 1.0f : 0.5f);
        pixel_font::draw(dl, B.x + pad + pixel_font::width_n(4, px), ty, px, rl.str(), kAlignLeft, 1.0f, f.text_sink);
        if (flag == 2 && !(age == 0 && k.r2 > 0.01f)) {   // the playhead row's margin holds the cap glyph
            Line bl;
            bl.t.append_uint(row[kColBar], 3);
            k.color(dl, mark_slot, 1.0f);
            pixel_font::draw(dl, B.x + pad, ty, px, bl.str(), kAlignLeft, 1.0f, f.text_sink);
        }
        if (flag > 0) {   // beat cursor + underline seam
            const float cw = maxf(hair, kit::snap((flag == 2 ? 3.0f : 2.0f) * u, hair));
            k.color(dl, hot_slot, flag == 2 ? 1.0f : 0.8f);
            dl.rect(grid.x - 4.0f * u - cw, y + hair, cw, row_h - 2.0f * hair);
            k.color(dl, flag == 2 ? mark_slot : kSlotInkDim, flag == 2 ? 0.8f : 0.5f);
            dl.rect(grid.x - 4.0f * u, kit::snap(y + row_h, hair) - hair, grid.w + 4.0f * u, hair);
        }
    }
    // ---- playhead slot: two rules bracket the passing row, trigger bars on sounding channels
    {
        k.color(dl, mark_slot, 0.9f);
        dl.rect(wall.x, play_y - hair, wall.w, hair);
        dl.rect(wall.x, kit::snap(play_y + row_h, hair), wall.w, hair);
        if (avail > 0) {
            const uint16_t* row = m.ring.row(0);
            const float tw = maxf(hair, kit::kick_width(mu.hit, hair, u));
            if (k.surge > 0.02f) dl.set_glow(0.5f * k.surge);
            k.color(dl, hot_slot, 1.0f);
            for (int ch = 0; ch < kCh; ++ch) {
                if (row[ch] <= 0x3C) continue;
                const float bx = grid.x + col_w * static_cast<float>(ch) + blk_x0;
                dl.rect(bx, play_y + frac, blk_w, maxf(tw, 2.0f * hair));
            }
            dl.set_glow(0.0f);
        }
        // MANIFEST: the cap glyph rides the playhead in the margin
        if (k.r2 > 0.01f) {
            const float gs = minf(row_h * 1.1f, pixel_font::width_n(3, px));
            k.color(dl, k.acc(kAccentHot), 0.95f * k.r2);
            glyph::stroke(dl, k.a->cap, glyph::Xform{B.x + pad, play_y + 0.5f * (row_h - gs), gs, 0},
                          maxf(hair, 0.8f * u));
        }
    }
    k.color(dl, kSlotInkDim, 0.7f);
    dl.rect_stroke(wall.x, wall.y, wall.w, wall.h, hair);
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, wall, cn, 14.0f * u);

    // ---- readout row
    {
        const float ry = B.bottom() - pad - lab;
        Line l;
        l.t.append("12 ROWS/S  HIST ");
        l.t.append_fixed1(static_cast<float>(avail < max_age + 1 ? avail : max_age + 1) / kRate);
        l.t.append(" S");
        if (mu.locked) {
            l.t.append("  BAR ");
            l.t.append_uint(static_cast<unsigned>(mu.bar % 1000), 3);
            l.t.append(".");
            l.t.append_uint(static_cast<unsigned>(mu.beat_in_bar + 1), 1);
        }
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + pad, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - pad, ry, px, mu.playing ? "DUMPING" : "HELD", kAlignRight, 1.0f, f.text_sink);
    }
}

}  // namespace

extern const Scene kSceneHexDump = {"S-09", "HEX DUMP", "ROWS", &reset, &build};

}  // namespace grwave
