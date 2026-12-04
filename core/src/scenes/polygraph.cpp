// S-04 POLYGRAPH: a ghost lie detector. Four pens scratch a ruled paper strip that scrolls
// right to left; sudden spectral change is stamped ANOMALY with a frequency readout.
// The strip carries an EVENT channel along its top edge, above the four pen lanes: every anomaly
// is an event-pen tick on that channel's baseline, and a tick gets an ANOMALY stamp in the channel
// when the previous stamp has scrolled at least one stamp width away. Stamps therefore never touch
// a pen lane (no trace is ever covered) and never overlap each other; all stamp metrics are
// multiples of the font pixel, so the text fits its box at every scale.
// Feature -> visual: low / mid / high / onset -> pen 1..4 deflection (deflection = value, 0..1 of
// the lane); flux spike -> event tick + ANOMALY stamp; centroid -> the stamp's and readout's
// frequency.
// Phase 2c: paper speed is an elastic clock (base x (1 + 0.35 low_hold + 0.6 low_hit), no phase jumps),
// bar lines with bar numbers are ruled on the paper on each locked downbeat, pause freezes the paper,
// seek clears what was written (the paper clock keeps running). A kick (kit::Kick) jars the carriage: the chart
// jolts 2.5 units (values stay on their baselines), all pivots recoil and every arm swings together, a strike bar slams across the lanes at the writing line and
// a beat tick is stamped into the EVENT channel; the hot rule and its tick ride away with the paper.
// States: DORMANT a narrow grey strip, neutral stamps; AWAKE accent seeps into the major ruling and
// the stamps; MANIFEST the strip opens, stamps carry the archetype cap glyph as a seal and the
// emblem shows as a faint watermark; POSSESSED the chart runs at double speed, pens write in the
// archetype hot colour with glow, the watermark lights with the spectrum, and the paper's left margin
// opens: ENTITY CONFIRMED is rubber-stamped there (tilted, double outline, round seal, case number =
// anomaly count) and every trace, rule and stamp stops at the margin rule, so it never covers a trace.
// Pens: each pen is a damped galvanometer (5 Hz, damping 0.55) integrated 240 times a second on the value
// interpolated between frames, and the paper stores a sample every 0.6 units, so a jump in the value is
// written as a curved stroke with a small overshoot instead of a step. The stylus shows the live value.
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

constexpr int kPens = 4;
constexpr int kHist = 2048;            // paper samples, one every kStep units: ~1230 units of paper
constexpr float kStep = 0.6f;          // stage units of paper travel per stored pen sample
constexpr int kSub = 240;              // pen dynamics substeps per second (sub-frame interpolation)
constexpr float kPenHz = 5.0f;         // pen galvanometer natural frequency
constexpr float kPenDamp = 0.55f;      // damping ratio: a step overshoots ~12 % and settles in ~0.2 s
constexpr float kChartSpeed = 60.0f;   // stage units per second at 1x ("50 MM/S"): one beat at 120 BPM = 30 units
constexpr int kStamps = 48;            // event ticks on the paper (>= 0.9 s apart, so 48 cover the strip)
constexpr float kOffScale = 0.97f;
constexpr int kBarLines = 48;
constexpr float kStampRot = -0.07f;    // ENTITY CONFIRMED rubber stamp tilt, radians (about -4 degrees)

struct Stamp {
    float dist;   // paper position where it was pressed
    float hz;
    float age;
    int labeled;  // carries an ANOMALY stamp (else a bare tick)
    int live;
};

struct State {
    float val[kHist][kPens];
    float dist[kHist];
    int head;          // next write index
    int count;         // valid samples
    float last_emit;   // paper position of the newest stored sample
    float pen[kPens];  // ink pen position 0..1 (galvanometer: follows the value with mass and damping)
    float penv[kPens]; // pen velocity, lanes per second
    float prev_in[kPens];   // value at the previous frame (sub-frame interpolation starts here)
    int pen_init;
    float paper;       // cumulative paper travel, stage units
    float flux_slow;
    float since_anomaly;
    int anomalies;
    float offscale_t[kPens];   // seconds since the pen last hit its stop
    Stamp stamp[kStamps];
    int stamp_next;
    float speed;       // current chart speed multiplier
    float last_label;  // paper position of the newest labelled stamp
    float label_span;  // paper travel (stage units) one stamp needs, set by build() each frame
    // Phase 2c: bar lines ruled on the paper when the tempo is locked (paper positions, ring)
    float barline[kBarLines];
    int barnum[kBarLines];
    int bar_next;
    int prev_beat;
    int locked;
    float kick;        // kick pulse this frame (kit::Kick value)
    kit::Kick kk;      // discrete kick event
    float kickline[kBarLines];   // paper positions where a kick struck the chart
    int kick_next;
};
static_assert(sizeof(State) <= kSceneMemBytes, "POLYGRAPH state exceeds scene memory");

const char* const kPenName[kPens] = {"LOW", "MID", "HIGH", "ONSET"};

struct Line {
    char buf[64];
    TextBuf t{buf, 63, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

float snap(float v, float hair) { return maxf(hair, std::floor(v / hair + 0.5f) * hair); }

void freq_text(TextBuf& t, float hz) {
    if (hz < 1000.0f) {
        t.append_uint(static_cast<unsigned>(hz + 0.5f), 1);
        t.append("HZ");
    } else {
        t.append_fixed1(hz / 1000.0f);
        t.append("KHZ");
    }
}

float centroid_hz(const Frame& fr, float centroid) {
    const float lo = fr.band_lo_hz > 0.0f ? fr.band_lo_hz : 30.0f;
    const float hi = fr.band_hi_hz > lo ? fr.band_hi_hz : 16000.0f;
    const float pos = (unit(centroid) * static_cast<float>(kBandCount - 1) + 0.5f) / static_cast<float>(kBandCount);
    return lo * std::pow(hi / lo, pos);
}

void reset(void* mem) {
    State* s = static_cast<State*>(mem);
    std::memset(s, 0, sizeof(State));
    s->speed = 1.0f;
    s->since_anomaly = 10.0f;
    s->last_label = -1.0e6f;
    for (float& t : s->offscale_t) t = 10.0f;
    for (float& b : s->barline) b = -1.0e9f;
    for (float& b : s->kickline) b = -1.0e9f;
    s->prev_beat = -1;
}

// Seek: the written paper is history (cleared), the paper clock (s.paper) keeps running.
void clear_paper(State& s) {
    s.head = s.count = 0;
    s.last_emit = s.paper;
    s.pen_init = 0;   // the pen restarts on the new value, no swing across the lane
    for (Stamp& st : s.stamp) st.live = 0;
    for (float& b : s.barline) b = -1.0e9f;
    for (float& b : s.kickline) b = -1.0e9f;
    s.last_label = -1.0e6f;
    s.kick = 0.0f;
}

void advance(State& s, const Frame& fr, const Features& ft, const forms::Look& k, const kit::Music& mu) {
    if (mu.jumped) clear_paper(s);
    s.kick = s.kk.step(mu);   // before the dt gate: a seek clears it, a pause holds it
    const float dt = mu.dt;
    s.locked = mu.locked ? 1 : 0;
    if (!(dt > 0.0f)) return;
    if (s.kk.fired) {   // the kick strikes the chart: a hot rule across every lane, carried by the paper
        s.kickline[s.kick_next] = s.paper;
        s.kick_next = (s.kick_next + 1) % kBarLines;
    }
    if (mu.locked && mu.downbeat) {   // rule a bar line under the pens
        s.barline[s.bar_next] = s.paper;
        s.barnum[s.bar_next] = mu.bar;
        s.bar_next = (s.bar_next + 1) % kBarLines;
    }
    const float v[kPens] = {unit(ft.low), unit(ft.mid), unit(ft.high), unit(ft.onset)};
    for (int p = 0; p < kPens; ++p) s.offscale_t[p] = v[p] >= kOffScale ? 0.0f : s.offscale_t[p] + dt;
    // elastic paper clock: base speed, faster on the held low end and on kicks; phase never jumps
    const float base = fr.reduced_motion ? 0.35f : 1.0f + 1.0f * k.surge;
    const float target = base * (1.0f + 0.35f * mu.hold + 0.6f * mu.hit);
    s.speed += (target - s.speed) * (1.0f - std::exp(-dt / 0.08f));
    // Pens at sub-frame rate: the value is interpolated from the previous frame's to this frame's across
    // kSub substeps per second, each pen is a damped galvanometer (mass + spring) that follows it and stops
    // at the lane limits, and a sample is stored every kStep units of paper, interpolated inside the substep.
    // Steps in the value become curved strokes with a small overshoot; slow values stay where they are.
    if (!s.pen_init) {
        for (int p = 0; p < kPens; ++p) s.pen[p] = s.prev_in[p] = v[p], s.penv[p] = 0.0f;
        s.pen_init = 1;
        s.last_emit = s.paper;
    }
    const float travel = kChartSpeed * s.speed * dt;
    int nsub = static_cast<int>(std::ceil(dt * static_cast<float>(kSub)));
    nsub = nsub < 1 ? 1 : (nsub > 32 ? 32 : nsub);
    const float h = dt / static_cast<float>(nsub);
    const float w = kTau * kPenHz;
    for (int j = 0; j < nsub; ++j) {
        const float t = static_cast<float>(j + 1) / static_cast<float>(nsub);
        const float p0 = s.paper;
        float before[kPens];
        for (int p = 0; p < kPens; ++p) {
            before[p] = s.pen[p];
            const float in = s.prev_in[p] + (v[p] - s.prev_in[p]) * t;
            s.penv[p] += (w * w * (in - s.pen[p]) - 2.0f * kPenDamp * w * s.penv[p]) * h;
            s.pen[p] += s.penv[p] * h;
            if (s.pen[p] < 0.0f || s.pen[p] > 1.0f) {   // the pen hits its stop
                s.pen[p] = clamp01(s.pen[p]);
                s.penv[p] = 0.0f;
            }
        }
        s.paper += travel / static_cast<float>(nsub);
        int guard = 0;
        while (s.paper - s.last_emit >= kStep && guard++ < 64) {
            s.last_emit += kStep;
            const float fr01 = clamp01((s.last_emit - p0) / maxf(s.paper - p0, 1e-6f));
            for (int p = 0; p < kPens; ++p) s.val[s.head][p] = before[p] + (s.pen[p] - before[p]) * fr01;
            s.dist[s.head] = s.last_emit;
            s.head = (s.head + 1) % kHist;
            if (s.count < kHist) ++s.count;
        }
        if (s.paper - s.last_emit >= kStep) s.last_emit = s.paper;   // a long stall: drop the backlog
    }
    for (int p = 0; p < kPens; ++p) s.prev_in[p] = v[p];

    // ANOMALY: flux jumps well above its own recent level
    const float flux = unit(ft.flux);
    s.since_anomaly += dt;
    if (flux - s.flux_slow > 0.14f && flux > 0.28f && s.since_anomaly > 0.9f) {
        Stamp& st = s.stamp[s.stamp_next];
        st.dist = s.paper;
        st.hz = centroid_hz(fr, ft.centroid);
        st.age = 0.0f;
        st.labeled = s.paper - s.last_label >= s.label_span ? 1 : 0;
        if (st.labeled) s.last_label = s.paper;
        st.live = 1;
        s.stamp_next = (s.stamp_next + 1) % kStamps;
        ++s.anomalies;
        s.since_anomaly = 0.0f;
    }
    s.flux_slow += (flux - s.flux_slow) * (1.0f - std::exp(-dt / 1.2f));
    for (Stamp& st : s.stamp)
        if (st.live) st.age += dt;
}

// ENTITY CONFIRMED as a rubber stamp: a tilted, double-outlined box with a round seal (the archetype cap)
// and three lines of dot text, pressed in the paper's left margin where no pen writes. The text dots are
// rotated with the box; about one dot in seventeen did not take the ink (worn rubber), never enough to
// lose a letter. Local metrics: [2 pad][seal][pad][line][pad][line][pad][line][2 pad], centred lines.
struct StampDim {
    float w, h;     // unrotated box
    float bw, bh;   // axis-aligned bounds of the rotated box
};

StampDim stamp_dim(float px, float spad, float seal_sz) {
    StampDim d;
    d.w = 4.0f * spad + pixel_font::width("CONFIRMED", px);
    d.h = 4.0f * spad + seal_sz + spad + 3.0f * 7.0f * px + 2.0f * spad + 2.0f * spad;
    const float c = std::fabs(std::cos(kStampRot)), s = std::fabs(std::sin(kStampRot));
    d.bw = d.w * c + d.h * s;
    d.bh = d.w * s + d.h * c;
    return d;
}

void rubber_stamp(DrawList& dl, const forms::Look& k, float cx, float cy, const StampDim& d, float px, float spad,
                  float seal_sz, float u, float a, float glow, int anomalies, TextBuf* sink) {
    const float hair = k.hair;
    const float c = std::cos(kStampRot), s = std::sin(kStampRot);
    auto put = [&](float lx, float ly, float* o) {
        o[0] = cx + lx * c - ly * s;
        o[1] = cy + lx * s + ly * c;
    };
    const float hw = 0.5f * d.w, hh = 0.5f * d.h;
    float q[10];
    put(-hw, -hh, q), put(hw, -hh, q + 2), put(hw, hh, q + 4), put(-hw, hh, q + 6), put(-hw, -hh, q + 8);
    k.color(dl, kSlotScreen, 0.6f * a);
    dl.polygon(4, q);
    const int ink = k.acc(kAccentHot);
    dl.set_glow(glow);
    k.color(dl, ink, 0.9f * a);
    dl.polyline(maxf(hair, 1.5f * u), 5, q);
    float qi[10];
    put(-hw + px, -hh + px, qi), put(hw - px, -hh + px, qi + 2), put(hw - px, hh - px, qi + 4),
        put(-hw + px, hh - px, qi + 6), put(-hw + px, -hh + px, qi + 8);
    dl.polyline(hair, 5, qi);
    // seal: two rings and the cap glyph (rings do not care about the tilt)
    float sx, sy;
    {
        float o[2];
        put(0.0f, -hh + 2.0f * spad + 0.5f * seal_sz, o);
        sx = o[0], sy = o[1];
    }
    dl.arc(sx, sy, 0.5f * seal_sz, 0.0f, kTau, maxf(hair, 1.2f * u));
    dl.arc(sx, sy, 0.5f * seal_sz - px, 0.0f, kTau, hair);
    const float gs = 0.62f * seal_sz;
    glyph::stroke(dl, k.a->cap, glyph::Xform{sx - 0.5f * gs, sy - 0.5f * gs, gs, 0}, maxf(hair, 1.0f * u));
    dl.set_glow(0.0f);
    // three lines of tilted dot text
    Line l3;
    l3.t.append("CASE ");
    l3.t.append_uint(static_cast<unsigned>(anomalies % 1000), 3);
    const char* lines[3] = {"ENTITY", "CONFIRMED", l3.str()};
    float xy[2 * 9 * 35];
    unsigned hash = 2166136261u;
    k.color(dl, ink, 0.92f * a);
    for (int li = 0; li < 3; ++li) {
        const char* str = lines[li];
        if (sink) {
            sink->append(str);
            sink->append("\n");
        }
        const float lx0 = -0.5f * pixel_font::width(str, px);
        const float ly0 = -hh + 2.0f * spad + seal_sz + spad + static_cast<float>(li) * (7.0f * px + spad);
        int n = 0;
        for (int ci = 0; str[ci] && ci < 9; ++ci) {
            const unsigned char* rows = pixel_font::glyph_rows(str[ci]);
            if (!rows || str[ci] == ' ') continue;
            for (int r = 0; r < pixel_font::kRows; ++r)
                for (int col = 0; col < pixel_font::kCols; ++col) {
                    if (!(rows[r] & (16 >> col))) continue;
                    hash = (hash ^ static_cast<unsigned>(li * 977 + ci * 131 + r * 17 + col)) * 16777619u;
                    if (hash % 17u == 0u) continue;   // worn rubber
                    put(lx0 + (static_cast<float>(ci * pixel_font::kAdvance + col) + 0.5f) * px,
                        ly0 + (static_cast<float>(r) + 0.5f) * px, xy + 2 * n);
                    ++n;
                }
        }
        if (n > 0) dl.dots(0.94f * px, n, xy);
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

    const float hair = k.hair;
    const float glow = 0.3f * k.r2 + 0.7f * k.surge;
    const float enter = smooth01(c.cut_t);
    const float px = snap(1.5f * u, hair);

    // ---- stamp metrics, all in font pixels so the text fits the box at every scale:
    // [pad][seal 16 px][pad][two 7 px lines, pad between][pad], pad = 2 px; box height 20 px.
    const float spad = 2.0f * px;
    const float seal_sz = 2.0f * 7.0f * px + spad;
    const float sh = seal_sz + 2.0f * spad;
    const float band_gap = 1.5f * px;
    const float band_h = sh + 2.0f * band_gap;
    // widest stamp: seal + 8 characters ("22.1KHZ" is 7), plus one font pixel of clear paper
    s.label_span = (3.0f * spad + seal_sz + pixel_font::width_n(8, px) + 4.0f * px) / u;
    const kit::Music mu = kit::read(fr, c.dt, &s.prev_beat);
    advance(s, fr, ft, k, mu);

    // ---- geometry: the strip opens with the state
    const float open = 0.48f + 0.10f * k.r1 + 0.16f * k.r2 + 0.12f * k.surge;
    const float ph = B.h * open;
    const float pen_x = B.x + 0.80f * B.w;
    // a kick jars the carriage: the pivots recoil 14 units and settle, so every arm swings at once (the pen
    // tips stay on their data); arms thicken and the counterweights throw out
    const float pivot_x = B.x + 0.905f * B.w + 14.0f * u * kit::shock(s.kk) * (fr.reduced_motion ? 0.4f : 1.0f);
    const float x_left = B.x + 0.04f * B.w;
    const float x0 = pen_x - (pen_x - x_left) * enter;
    // a kick jolts the whole chart (paper, ruling, traces, stamps and pen tips together, so every value
    // stays on its own baseline) 2.5 units and back
    const float jolt = 2.5f * u * kit::shock(s.kk) * (fr.reduced_motion ? 0.4f : 1.0f);
    const Rect P{x0, B.y + 0.47f * B.h - 0.5f * ph + jolt, B.right() - 0.02f * B.w - x0, ph};
    const Rect paper{P.x, P.y, pen_x + 0.03f * B.w - P.x, P.h};
    // the EVENT channel runs along the top of the strip, the four pen lanes below it
    const Rect L{P.x, P.y + band_h, P.w, P.h - band_h};
    const float lane_h = L.h / kPens;
    const float pad = 0.14f * lane_h;
    const float lw1 = maxf(hair, 1.0f * u);
    // POSSESSED: the paper's left margin opens for the ENTITY CONFIRMED stamp; pens, rules, ticks and
    // ANOMALY stamps stop at the margin rule, so the stamp never covers a trace
    const bool entity = k.surge > 0.03f;
    const StampDim sd = stamp_dim(px, spad, seal_sz);
    const float margin = entity ? sd.bw + 4.0f * px : 0.0f;
    const float x_ink = paper.x + margin;   // leftmost x any pen trace or paper event reaches

    // paper sheet
    k.color(dl, kSlotScreen, 1.0f);
    dl.rect(paper.x, paper.y, paper.w, paper.h);
    k.color(dl, kSlotInk, 0.045f + 0.02f * k.r2);
    dl.rect(paper.x, paper.y, paper.w, paper.h);

    // ruling: horizontal quarter lines per lane, vertical lines scrolling with the paper
    k.color(dl, kSlotGrid, 1.0f);
    for (int p = 0; p < kPens; ++p) {
        for (int q = 1; q < 4; ++q) {
            const float y = L.y + lane_h * static_cast<float>(p) + pad + (lane_h - 2.0f * pad) * static_cast<float>(q) / 4.0f;
            dl.line(paper.x, y, paper.right(), y, hair);
        }
    }
    const float minor = 8.0f * u;
    const float off = std::fmod(s.paper * u, 5.0f * minor);
    const int nv = static_cast<int>(paper.w / minor) + 6;
    // pass 0 minors (grid), pass 1 majors (neutral), pass 2 majors again in accent while AWAKE+
    for (int pass = 0; pass < 3; ++pass) {
        if (pass == 0) k.color(dl, kSlotGrid, 1.0f);
        else if (pass == 1) k.color(dl, kSlotInkDim, 0.38f * (1.0f - k.r1));
        else if (k.r1 > 0.01f) k.color(dl, k.acc(kAccent), 0.32f * k.r1);
        else break;
        for (int i = 0; i < nv; ++i) {
            const float x = paper.right() + 5.0f * minor - static_cast<float>(i) * minor - off;
            if (x <= paper.x || x >= paper.right()) continue;
            const bool major = (i % 5) == 0;
            if (major != (pass > 0)) continue;
            dl.line(x, paper.y, x, paper.bottom(), hair);
        }
    }
    // paper edge, event baseline and lane separators; pen baselines
    k.color(dl, kSlotInkDim, 0.7f);
    dl.line(paper.x, P.y, paper.right(), P.y, hair);
    for (int p = 0; p <= kPens; ++p) {
        const float y = L.y + lane_h * static_cast<float>(p);
        dl.line(paper.x, y, paper.right(), y, hair);
    }
    k.color(dl, kSlotInkDim, 0.45f);
    for (int p = 0; p < kPens; ++p) {
        const float yb = L.y + lane_h * static_cast<float>(p + 1) - pad;
        dl.line(paper.x, yb, paper.right(), yb, hair);
    }
    // writing line
    k.color(dl, kSlotInkDim, 0.6f);
    dl.line(pen_x, paper.y, pen_x, paper.bottom(), hair);
    // margin: unruled paper and a double margin rule
    if (margin > 0.0f) {
        k.color(dl, kSlotScreen, 0.88f);
        dl.rect(paper.x, paper.y, margin, paper.h);
        k.color(dl, kSlotInk, 0.045f);
        dl.rect(paper.x, paper.y, margin, paper.h);
        k.color(dl, kSlotInkDim, 0.7f);
        dl.line(kit::snap(x_ink, hair), paper.y, kit::snap(x_ink, hair), paper.bottom(), hair);
        dl.line(kit::snap(x_ink - 2.0f * px, hair), paper.y, kit::snap(x_ink - 2.0f * px, hair), paper.bottom(), hair);
    }

    // ---- bar lines (tempo locked): ruled across the pen lanes, scrolling with the paper, bar number on
    // the event baseline. They sit under the traces and the stamps.
    {
        const int bslot = k.r1 > 0.01f ? k.acc(kAccent2) : kSlotInkDim;
        const float bw = maxf(hair, kit::snap(1.0f * u, hair));
        for (int i = 0; i < kBarLines; ++i) {
            const float x = pen_x - (s.paper - s.barline[i]) * u;
            if (x <= x_ink + px || x > pen_x) continue;
            k.color(dl, bslot, 0.55f);
            dl.rect(kit::snap(x, hair), L.y, bw, L.h);
            Line bn;
            bn.t.append_uint(static_cast<unsigned>(s.barnum[i] % 1000), 3);
            const float tx = x + 2.0f * u;
            if (tx + pixel_font::width_n(3, px) < pen_x - 2.0f * u) {
                k.color(dl, kSlotHudDim, 0.9f);
                // above the onset baseline (L.bottom - pad), not on it (review #7)
                pixel_font::draw(dl, tx, L.bottom() - pad - 7.0f * px - 2.0f * u, px, bn.str(), kAlignLeft, 1.0f, fr.text_sink);
            }
        }
    }

    // ---- kick rules: each kick is a hot rule over all four lanes, 3 px at the pens thinning to 1 px
    // as the paper carries it away; the live kick also throws a band under the pens
    {
        const int kslot = k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn;
        const float span = pen_x - paper.x;
        for (int i = 0; i < kBarLines; ++i) {
            const float x = pen_x - (s.paper - s.kickline[i]) * u;
            if (x <= x_ink + px || x > pen_x) continue;
            const float t = clamp01((pen_x - x) / maxf(span, 1.0f));
            const float w = maxf(hair, kit::snap((3.0f - 2.0f * minf(1.0f, 4.0f * t)) * u, hair));
            k.color(dl, kslot, 0.75f - 0.45f * t);
            dl.rect(kit::snap(x - 0.5f * w, hair), L.y, w, L.h);
            const float tk = 6.0f * u;   // the stamped beat tick rides away with its rule
            const float tri[6] = {x - 0.5f * tk, P.y + 1.0f * u, x + 0.5f * tk, P.y + 1.0f * u, x,
                                  minf(L.y - 1.0f * u, P.y + 1.0f * u + tk)};
            dl.polygon(3, tri);
        }
        if (s.kick > 0.05f) {
            const float bw = 48.0f * u * s.kick;
            k.color(dl, kslot, 0.22f * s.kick);
            dl.rect(pen_x - bw, L.y, bw, L.h);
            // the strike: a solid bar slams across all lanes at the writing line and a beat tick is
            // stamped into the EVENT channel above it (both shrink back with the kick)
            const float sw = kit::snap(6.0f * u * s.kick, hair);
            k.color(dl, kslot, 0.9f);
            if (sw >= hair) dl.rect(kit::snap(pen_x - 0.5f * sw, hair), L.y, sw, L.h);
            const float tk = (6.0f + 8.0f * s.kick) * u;
            const float tri[6] = {pen_x - 0.5f * tk, P.y + 1.0f * u, pen_x + 0.5f * tk, P.y + 1.0f * u, pen_x,
                                  minf(L.y - 1.0f * u, P.y + 1.0f * u + tk)};
            dl.polygon(3, tri);
        }
    }

    // ---- MANIFEST+: emblem watermark (field layer, alpha <= 0.22), lit by the spectrum in POSSESSED
    if (k.r2 > 0.01f && k.a->emblem.matrix) {
        const float gs = minf(L.h * 0.9f, (pen_x - x_ink) * 0.5f);
        const Rect gb{x_ink + 0.5f * (pen_x - x_ink) - 0.5f * gs, L.cy() - 0.5f * gs, gs, gs};
        // MANIFEST: a faint watermark; it hands over to the shared emblem as the costume peaks
        const float wa = 0.08f * k.r2 * (1.0f - smooth01(k.surge)) * k.alpha;
        if (wa > 0.004f)
            glyph::matrix(dl, k.a->emblem, gb, fr.bands, kBandCount, k.surge, 0.7f, k.acc(kAccentField), wa,
                          k.acc(kAccentField), 0.35f * wa);
        // POSSESSED: the shared emblem behind the pens (lit dots inside a bright outline, flaring eyes)
        if (k.surge > 0.02f) {
            const float es = minf(L.h, gs / 0.8f);   // forms::emblem draws at 0.8 of its box
            forms::Look ke = k;
            ke.alpha = k.alpha * 0.6f * smooth01(clamp01(2.0f * k.surge));
            ke.time = 0.006f * s.paper;   // eye flicker on the paper clock: frozen on pause
            const float hit = fr.feat ? unit(fr.feat->low_hit) : 0.0f;
            const float eye = 0.6f * k.alpha * smooth01(k.surge) * (0.55f + 0.45f * hit);
            forms::emblem(dl, ke, Rect{gb.cx() - 0.5f * es, gb.cy() - 0.5f * es, es, es}, fr.bands, kBandCount, eye);
            dl.set_glow(0.0f);
        }
    }

    // ---- event channel: a faint guide through the lanes (under the traces) and a tick per anomaly
    const int ink = k.r1 > 0.01f ? k.acc(kAccent) : kSlotInk;
    const float ia = k.r1 > 0.01f ? 0.45f + 0.35f * k.r1 : 0.6f;
    for (int i = 0; i < kStamps; ++i) {
        Stamp& st = s.stamp[i];
        if (!st.live) continue;
        const float xt = pen_x - (s.paper - st.dist) * u;
        if (xt <= paper.x) {
            st.live = 0;
            continue;
        }
        if (xt <= x_ink) continue;   // in the margin
        k.color(dl, ink, 0.16f * ia);
        dl.line(xt, L.y, xt, L.bottom(), hair);
        k.color(dl, ink, ia);
        dl.line(xt, L.y, xt, L.y - 0.5f * sh, lw1);
    }
    // ---- ANOMALY stamps: in the channel, right edge on their tick, at most one per stamp width
    const bool seal = k.r2 > 0.01f;
    for (int i = 0; i < kStamps; ++i) {
        const Stamp& st = s.stamp[i];
        if (!st.live || !st.labeled) continue;
        Line l2;
        freq_text(l2.t, st.hz);
        const char* t1 = "ANOMALY";
        const float tw = maxf(pixel_font::width(t1, px), pixel_font::width(l2.str(), px));
        const float w = spad + (seal ? seal_sz + spad : 0.0f) + tw + spad;
        const Rect r{pen_x - (s.paper - st.dist) * u - w, P.y + band_gap, w, sh};
        if (r.x < x_ink + px) continue;   // scrolling into the margin: the tick stays
        const float press = fr.reduced_motion ? 1.0f : smooth01(st.age / 0.12f);
        const float a = 0.35f + 0.65f * press;
        k.color(dl, kSlotScreen, 0.92f * a);
        shapes::chamfer_fill(dl, r, spad, shapes::kTL | shapes::kBR);
        if (press < 1.0f) dl.set_glow(glow * (1.0f - press));
        k.color(dl, ink, ia * a);
        shapes::chamfer_stroke(dl, r, spad, lw1, shapes::kTL | shapes::kBR);
        float tx = r.x + spad;
        if (seal) {
            k.color(dl, k.acc(kAccentHot), 0.95f * k.r2 * a);
            glyph::stroke(dl, k.a->cap, glyph::Xform{tx, r.y + spad, seal_sz, 0}, maxf(hair, 0.9f * u));
            tx += seal_sz + spad;
        }
        dl.set_glow(0.0f);
        k.color(dl, ink, minf(1.0f, ia + 0.2f) * a);
        pixel_font::draw(dl, tx, r.y + spad, px, t1, kAlignLeft, 1.0f, fr.text_sink);
        pixel_font::draw(dl, tx, r.y + 2.0f * spad + 7.0f * px, px, l2.str(), kAlignLeft, 1.0f, fr.text_sink);
    }

    // ---- POSSESSED: ENTITY CONFIRMED rubber-stamped into the left margin
    if (entity) {
        const float scx = paper.x + 2.0f * px + 0.5f * sd.bw;
        const float lo = L.y + 0.5f * sd.bh + px, hi = L.bottom() - 0.5f * sd.bh - px;
        const float scy = lo <= hi ? clampf(L.y + 0.42f * L.h, lo, hi) : L.cy();
        rubber_stamp(dl, k, scx, scy, sd, px, spad, seal_sz, u, minf(1.0f, k.surge * 1.5f), glow, s.anomalies,
                     fr.text_sink);
    }

    // ---- traces
    const float vals_live[kPens] = {unit(ft.low), unit(ft.mid), unit(ft.high), unit(ft.onset)};
    float xy[2 * (kHist + 2)];
    const float lw = maxf(hair, 1.0f * u);
    const float ink_hot = k.surge;
    for (int p = 0; p < kPens; ++p) {
        const float yb = L.y + lane_h * static_cast<float>(p + 1) - pad;
        const float span = lane_h - 2.0f * pad;
        int n = 0;
        xy[0] = pen_x;
        xy[1] = yb - vals_live[p] * span;
        n = 1;
        for (int i = 0; i < s.count; ++i) {
            const int idx = (s.head - 1 - i + kHist) % kHist;
            const float x = pen_x - (s.paper - s.dist[idx]) * u;
            if (x < x_ink) {
                // close the line exactly at the margin rule (the paper edge outside POSSESSED)
                if (n > 0) {
                    const float xp = xy[2 * (n - 1)], yp = xy[2 * (n - 1) + 1];
                    const float yv = yb - unit(s.val[idx][p]) * span;
                    const float t = (xp - x_ink) / maxf(xp - x, 1e-3f);
                    xy[2 * n] = x_ink;
                    xy[2 * n + 1] = yp + (yv - yp) * t;
                    ++n;
                }
                break;
            }
            xy[2 * n] = x;
            xy[2 * n + 1] = yb - unit(s.val[idx][p]) * span;
            ++n;
        }
        if (n < 2) continue;
        // MANIFEST: the pens write in the archetype's ink colour
        k.color(dl, k.r2 > 0.5f ? k.acc(kAccent) : kSlotInk, 0.88f * (1.0f - ink_hot));
        dl.polyline(lw, n, xy);
        if (ink_hot > 0.01f) {
            dl.set_glow(glow);
            k.color(dl, k.acc(kAccentHot), ink_hot);
            dl.polyline(lw, n, xy);
            dl.set_glow(0.0f);
        }
    }

    // ---- pen carriage: arms, pivots, counterweights, labels
    const float lx = B.right() - 4.0f * u;
    for (int p = 0; p < kPens; ++p) {
        const float yb = L.y + lane_h * static_cast<float>(p + 1) - pad;
        const float span = lane_h - 2.0f * pad;
        const float v = vals_live[p];
        const float ty = yb - v * span;
        const float py = L.y + lane_h * (static_cast<float>(p) + 0.5f);
        const bool off_scale = s.offscale_t[p] < 0.4f;
        // arm: a kick jars the carriage, arms 1 -> 3 px and styli double (pen positions stay the data)
        const bool jar = s.kick > 0.15f;
        k.color(dl, jar && k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.9f);
        dl.line(pivot_x, py, pen_x, ty, maxf(hair, kit::snap((1.0f + 2.0f * minf(1.0f, s.kick)) * u, hair)));
        const float dx = pivot_x - pen_x, dy = py - ty;
        const float len = maxf(std::sqrt(dx * dx + dy * dy), 1.0f);
        const float cw = (14.0f + 10.0f * minf(1.0f, s.kick)) * u;
        dl.line(pivot_x, py, pivot_x + dx / len * cw, py + dy / len * cw, maxf(hair, 3.0f * u));
        // stylus
        const float sz = (3.0f + 3.0f * minf(1.0f, s.kick)) * u;
        const float tri[6] = {pen_x, ty, pen_x + 2.0f * sz, ty - sz, pen_x + 2.0f * sz, ty + sz};
        if (off_scale) {
            dl.set_glow(glow);
            k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn, 1.0f);
        }
        dl.polygon(3, tri);
        dl.set_glow(0.0f);
        // pivot
        k.color(dl, kSlotInkDim, 0.9f);
        dl.arc(pivot_x, py, 5.0f * u, 0.0f, kTau, hair);
        k.color(dl, kSlotInk, 1.0f);
        dl.rect(pivot_x - 1.5f * u, py - 1.5f * u, 3.0f * u, 3.0f * u);
        // stops at the lane limits
        k.color(dl, kSlotInkDim, 0.8f);
        dl.line(pen_x + 6.0f * u, yb - span, pen_x + 12.0f * u, yb - span, hair);
        dl.line(pen_x + 6.0f * u, yb, pen_x + 12.0f * u, yb, hair);
        // label + value
        Line nl;
        nl.t.append_uint(static_cast<unsigned>(p + 1), 1);
        nl.t.append(" ");
        nl.t.append(kPenName[p]);
        k.color(dl, off_scale ? (k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotWarn) : kSlotHudDim, 1.0f);
        // name above, value below the pivot line, kept tight so each pair reads as one pen in narrow lanes
        // one font pixel either side of the pivot line, so the pair is 2 px tighter and the next pen's
        // name no longer touches this value (review #7)
        pixel_font::draw(dl, lx, py - 7.0f * px - px, px, nl.str(), kAlignRight, 1.0f, fr.text_sink);
        Line vl;
        vl.t.append_fixed2(v);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, lx, py + px, px, vl.str(), kAlignRight, 1.0f, fr.text_sink);
    }

    // ---- event pen: rides the channel baseline and kicks up for each anomaly
    {
        const float epy = P.y + 0.5f * band_h;
        const float ey = L.y - (s.since_anomaly < 0.15f ? 0.5f * sh : 0.0f);
        k.color(dl, kSlotInk, 0.9f);
        dl.line(pivot_x, epy, pen_x, ey, lw1);
        const float sz = 3.0f * u;
        const float tri[6] = {pen_x, ey, pen_x + 2.0f * sz, ey - sz, pen_x + 2.0f * sz, ey + sz};
        if (s.since_anomaly < 0.15f) k.color(dl, ink, 1.0f);
        dl.polygon(3, tri);
        k.color(dl, kSlotInk, 1.0f);
        dl.rect(pivot_x - 1.5f * u, epy - 1.5f * u, 3.0f * u, 3.0f * u);
        k.color(dl, kSlotHudDim, 1.0f);
        pixel_font::draw(dl, lx, epy - 3.5f * px, px, "EVENT", kAlignRight, 1.0f, fr.text_sink);
    }

    // ---- readouts
    const float ry = B.bottom() - 7.0f * px - 6.0f * u;
    int pen_off = -1;
    for (int p = 0; p < kPens; ++p)
        if (s.offscale_t[p] < 0.4f) { pen_off = p; break; }
    Line l;
    if (pen_off >= 0) {
        l.t.append("PEN ");
        l.t.append_uint(static_cast<unsigned>(pen_off + 1), 1);
        l.t.append(" OFF-SCALE");
    } else {
        l.t.append("PENS NOMINAL");
    }
    l.t.append("  ANOMALIES ");
    l.t.append_uint(static_cast<unsigned>(s.anomalies % 100), 2);
    k.color(dl, kSlotHud, 1.0f);
    pixel_font::draw(dl, B.x + 8.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
    Line r;
    r.t.append("CHART ");
    r.t.append_uint(static_cast<unsigned>(50.0f * s.speed + 0.5f), 2);
    r.t.append(" MM/S  CENTROID ");
    freq_text(r.t, centroid_hz(fr, ft.centroid));
    if (s.locked) {
        r.t.append("  ");
        r.t.append_uint(static_cast<unsigned>(mu.bpm + 0.5f), 3);
        r.t.append(" BPM");
    }
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, B.right() - 8.0f * u, ry, px, r.str(), kAlignRight, 1.0f, fr.text_sink);
}

}  // namespace

const Scene kScenePolygraph = {"S-04", "POLYGRAPH", "PEN", &reset, &build};

}  // namespace grwave
