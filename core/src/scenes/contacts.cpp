// S-15 CONTACTS: a seance contact board. 43 contacts, one per band, sit on a serpentine wiring path; each
// arm travels with its band value and closes onto its pad at 60 %.
// Adapted from the author's prior MIT project (see README Provenance): the RELAY layout (43 contacts on a
// serpentine 4-6-8-7-8-6-4, arm travel = band / 0.60, closed at 0.60, five teeth for the continuous level,
// the index route, CLOSED / OPEN / PEAK BAND readout). Upgraded for GRʷAVE: every contact chatters on the
// low hit like a real relay bouncing (the arm bounces, the closed state stays the band's), a planchette
// walks the wiring path once per bar on the tempo grid, the wire segment of a closed contact carries
// current, and the board wears the archetype.
//
// Feature -> visual:
//   bands[b]           arm travel (band / 0.60, clamped), closed at >= 0.60; five teeth = band level
//   low_hit            contact chatter: each arm tip bounces by up to 3 units, decaying in ~0.12 s
//   beat grid          locked: the planchette walks the 43 contacts once per bar, the contact under it is
//                      framed; unlocked: it walks on an elastic clock (faster on hold and hits)
//   playing            chatter and planchette freeze on pause; a seek stops the chatter
// States: DORMANT flat lab relay board in data slots; AWAKE accent on closed arms and live wire; MANIFEST the
// archetype cap glyph stamped beside every closed contact and corner glyphs; POSSESSED glow on closed
// contacts and the live wire.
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

constexpr int kRows = 7;
constexpr int kRowCount[kRows] = {4, 6, 8, 7, 8, 6, 4};   // 43 contacts
constexpr float kClose = 0.60f;

struct Mem {
    int prev_beat;
    float chat;          // chatter envelope
    ElasticClock clk;    // chatter phase
    ElasticClock walk;   // planchette (contacts walked)
    float cursor;        // 0..43, frozen on pause
};
static_assert(sizeof(Mem) <= kSceneMemBytes, "CONTACTS state exceeds scene memory");

void reset(void* mem) {
    Mem* m = static_cast<Mem*>(mem);
    std::memset(m, 0, sizeof(Mem));
    m->prev_beat = -1;
}

void build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    const Rect B = c.body;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    if (!(B.w > 60.0f * u && B.h > 40.0f * u) || !f.bands || !c.look.a) return;
    Mem& m = *static_cast<Mem*>(c.mem);
    forms::Look k = c.look;
    const float hair = k.hair > 0.0f ? k.hair : 1.0f;
    float px = c.px > 0.0f ? c.px : kit::snap(1.3f * u, hair);
    if (px < hair) px = hair;
    const kit::Music mu = kit::read(f, c.dt, &m.prev_beat);
    const float lab = 7.0f * px;

    if (mu.jumped) m.chat = 0.0f;   // a seek stops the chatter; the planchette clock keeps going
    if (mu.playing) {
        m.clk.step(mu.dt, true, 1.0f);
        if (mu.locked) {
            m.cursor = mu.bar_phase * kBandCount;
        } else {
            m.walk.step(mu.dt, true, 4.0f, 4.0f, mu.hold, 8.0f, mu.hit);
            m.cursor = m.walk.t - kBandCount * std::floor(m.walk.t / kBandCount);
        }
    }
    if (mu.dt > 0.0f) m.chat = maxf(mu.hit, m.chat * std::exp(-mu.dt / 0.12f));
    k.time = m.clk.t;
    const float enter = k.reduced ? 1.0f : smooth01(c.cut_t);

    // ---- geometry
    const float pad = 10.0f * u;
    const Rect G{B.x + pad, B.y + pad + lab + 6.0f * u, B.w - 2.0f * pad, B.h - 2.0f * pad - 2.0f * lab - 12.0f * u};
    const float rp = G.h / kRows;                      // row pitch
    const float cp = minf((G.w - 56.0f * u) / 8.0f, 96.0f * u);   // contact pitch
    const float arm = 0.44f * cp;                      // arm length (pivot to pad)
    const float rise = minf(0.48f * rp, 18.0f * u);    // open arm tip height above the pad
    const float cx0 = G.cx();
    float px_[kBandCount], py_[kBandCount];            // contact centre, wire height
    {
        int b = 0;
        for (int row = 0; row < kRows; ++row) {
            const int n = kRowCount[row];
            const float first = cx0 - 0.5f * static_cast<float>(n - 1) * cp;
            const float y = kit::snap(G.y + rp * (static_cast<float>(row) + 0.66f), hair);
            for (int col = 0; col < n; ++col, ++b) {
                px_[b] = first + static_cast<float>(row % 2 ? n - 1 - col : col) * cp;
                py_[b] = y;
            }
        }
    }

    // board
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(G.x, G.y, G.w, G.h);

    // ---- wiring path (index route 00 > 42, not a simulated circuit)
    const int wire = kSlotInkDim;
    {
        int b = 0;
        for (int row = 0; row < kRows; ++row) {
            const int n = kRowCount[row];
            const float first = cx0 - 0.5f * static_cast<float>(n - 1) * cp, last = first + static_cast<float>(n - 1) * cp;
            const float y = py_[b];
            k.color(dl, wire, 0.55f * enter);
            dl.line(first - 0.45f * cp, y, last + 0.45f * cp, y, hair);
            if (row + 1 < kRows) {
                const int nn = kRowCount[row + 1];
                const float nf = cx0 - 0.5f * static_cast<float>(nn - 1) * cp, nl = nf + static_cast<float>(nn - 1) * cp;
                const bool right = row % 2 == 0;
                const float from = right ? last + 0.45f * cp : first - 0.45f * cp;
                const float to = right ? nl + 0.45f * cp : nf - 0.45f * cp;
                const float bend = right ? maxf(from, to) + 12.0f * u : minf(from, to) - 12.0f * u;
                const float ny = kit::snap(G.y + rp * (static_cast<float>(row + 1) + 0.66f), hair);
                const float route[8] = {from, y, bend, y, bend, ny, to, ny};
                dl.polyline(hair, 4, route);
            }
            b += n;
        }
    }

    // ---- contacts
    const int cur = static_cast<int>(m.cursor) % kBandCount;
    int closed = 0, peak_band = 0;
    float peak = -1.0f;
    const int hot = k.r1 > 0.01f ? k.acc(kAccent) : kSlotPrimary;
    for (int b = 0; b < kBandCount; ++b) {
        const float v = unit(f.bands[b]);
        const bool is_closed = v >= kClose;
        if (is_closed) ++closed;
        if (v > peak) peak = v, peak_band = b;
        const float x = px_[b], y = py_[b];
        const float x0 = kit::snap(x - 0.5f * arm, hair), x1 = kit::snap(x + 0.5f * arm, hair);
        // clear the wire under the contact cell; a closed contact's wire carries current
        k.color(dl, kSlotScreen, 1.0f);
        dl.rect(x0 - 3.0f * u, y - rise - 3.0f * u, arm + 6.0f * u, rise + 6.0f * u);
        if (is_closed) {
            if (k.surge > 0.02f) dl.set_glow(0.5f * k.surge);
            k.color(dl, hot, 0.9f);
            dl.line(x - 0.45f * cp, y, x0 - 3.0f * u, y, maxf(hair, kit::snap(1.0f * u, hair)));
            dl.line(x1 + 3.0f * u, y, x + 0.45f * cp, y, maxf(hair, kit::snap(1.0f * u, hair)));
            dl.set_glow(0.0f);
        }
        // arm: pivot at the left terminal, tip travels down to the pad (band / 0.60)
        const float travel = clamp01(v / kClose);
        const float bounce = std::fabs(std::sin(m.clk.t * 40.0f + static_cast<float>(b) * 1.9f)) * m.chat *
                             3.0f * u * (is_closed ? 1.0f : 0.5f);
        const float tip = minf(y, y - (1.0f - travel) * rise - bounce);
        const float tw = maxf(hair, kit::snap((is_closed ? 2.0f : 1.0f) * u, hair));
        const int ink = is_closed ? hot : kSlotSecondary;
        if (is_closed && k.surge > 0.02f) dl.set_glow(0.45f * k.surge);
        k.color(dl, ink, is_closed ? 1.0f : 0.75f);
        dl.line(x0, y, x1, tip, tw);
        dl.set_glow(0.0f);
        const float t = kit::snap(4.0f * u, hair);
        dl.rect(x0 - 0.5f * t, y - 0.5f * t, t, t);   // pivot terminal
        dl.rect(x1 - 0.5f * t, y - 0.5f * t, t, t);   // pad
        dl.line(x1, y, x1, y - 0.35f * rise, hair);   // pad post: the arm closes onto its top

        // five teeth: the continuous level under the binary contact
        const int teeth = static_cast<int>(v * 5.0f + 0.5f);
        const float tp = arm / 5.0f, tsz = maxf(hair, kit::snap(2.0f * u, hair));
        for (int i = 0; i < 5; ++i) {
            k.color(dl, i < teeth ? ink : kSlotGrid, 1.0f);
            dl.rect(kit::snap(x0 + tp * (static_cast<float>(i) + 0.2f), hair), y + 3.0f * u, tp * 0.6f, tsz);
        }
        // band number left of the pivot
        Line l;
        l.t.append_uint(static_cast<unsigned>(b), 2);
        k.color(dl, is_closed ? kSlotHud : kSlotHudDim, 1.0f);
        pixel_font::draw(dl, x0 - 4.0f * u, y - lab - 2.0f * u, px, l.str(), kAlignRight, 1.0f, f.text_sink);
        // MANIFEST: the archetype cap glyph stamped beside a closed contact
        if (is_closed && k.r2 > 0.01f) {
            const float gs = minf(rise + 2.0f * u, 11.0f * u);
            k.color(dl, k.acc(kAccent2), 0.9f * k.r2);
            glyph::stroke(dl, k.a->cap, glyph::Xform{x1 + 4.0f * u, y - gs - 2.0f * u, gs, 0}, hair);
        }
        if (b == cur) {   // planchette frame on the contact it is over
            k.color(dl, mu.locked ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : kSlotInkDim, 1.0f);
            const Rect fr{x0 - 6.0f * u, y - rise - 4.0f * u, arm + 12.0f * u, rise + 11.0f * u};
            for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) shapes::bracket(dl, fr, cn, 4.0f * u, hair);
        }
    }
    // the planchette itself, gliding between contact cur and the next along the path
    {
        const int nx = cur + 1 < kBandCount ? cur + 1 : cur;
        const float fr = m.cursor - std::floor(m.cursor);
        const float x = lerpf(px_[cur], px_[nx], fr), y = lerpf(py_[cur], py_[nx], fr) - rise - 7.0f * u;
        const float s = 5.0f * u;
        const float tri[8] = {x - s, y - s, x + s, y - s, x, y + 0.6f * s, x - s, y - s};
        k.color(dl, mu.locked ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk) : kSlotInkDim, 0.95f);
        dl.polyline(maxf(hair, kit::snap(1.0f * u, hair)), 4, tri);
        dl.arc(x, y - 0.35f * s, 0.32f * s, 0.0f, kTau, hair);
    }
    for (int cn : {shapes::kTL, shapes::kTR, shapes::kBR, shapes::kBL}) forms::corner(dl, k, G, cn, 16.0f * u);

    // ---- header and readout (no title / time: the face owns them)
    {
        const float ty = B.y + pad;
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.x + pad, ty, px, "SEANCE CONTACT BOARD", kAlignLeft, 1.0f, f.text_sink);
        Line r;
        r.t.append("THRESHOLD 60%");
        if (mu.locked) {
            r.t.append("  1 WALK/BAR ");
            r.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
            r.t.append(" BPM");
        }
        pixel_font::draw(dl, B.right() - pad, ty, px, r.str(), kAlignRight, 1.0f, f.text_sink);
        const float ry = B.bottom() - pad - lab;
        Line l;
        l.t.append("CLOSED ");
        l.t.append_uint(static_cast<unsigned>(closed), 2);
        l.t.append("  OPEN ");
        l.t.append_uint(static_cast<unsigned>(kBandCount - closed), 2);
        l.t.append("  PEAK BAND ");
        l.t.append_uint(static_cast<unsigned>(peak_band), 2);
        k.color(dl, kSlotHud, 1.0f);
        pixel_font::draw(dl, B.x + pad, ry, px, l.str(), kAlignLeft, 1.0f, f.text_sink);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, B.right() - pad, ry, px, "00 > 42", kAlignRight, 1.0f, f.text_sink);
    }
    dl.set_glow(0.0f);
}

}  // namespace

extern const Scene kSceneContacts = {"S-15", "CONTACTS", "CONTACT", &reset, &build};

}  // namespace grwave
