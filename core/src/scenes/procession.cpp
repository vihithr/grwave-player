// S-03 PROCESSION: a shadow-play parade on one horizon line.
// Feature -> visual: beat -> a spirit figure enters; onset + crest at the beat -> its size;
// flux -> walking pace of the whole parade; high -> lantern brightness and glow.
// Phase 2c: once the tempo locks (bpm_conf >= 0.5) the parade travels one stride per beat, every figure's
// footfall lands on the beat (shared gait pulled onto beat_phase, never jumping), a new marcher enters on
// each downbeat and a footfall mark per beat (taller on the bar) rides the ground; low_hit steps the
// horizon 1 -> 3 px; a kick (kit::Kick) shakes the whole ground 5 units down and back, stamps the ground
// layers into a V and every marcher stamps (hops). Unlocked it falls back to onset beats and flux pace. Pause freezes; a seek places the parade again for the new position.
// Composition: a far row (half size, slower, on beat 3 of each bar) walks a second horizon inside the screen;
// the sky carries fixed stars and a scanline moon that waxes over the bar (lit fraction = bar phase).
// MARCHERS counts the marchers entered since the track started (one per bar when locked), derived from the
// track state, and on scene entry the parade is placed where it would be had the scene been showing all along.
// States: DORMANT hollow specimen markers on a ruled horizon; AWAKE a faint backlit screen,
// filled silhouettes; MANIFEST the screen opens, figures take the archetype bar form / cap glyph,
// the rail pattern hangs over the screen; POSSESSED the archetype emblem rises as a giant shadow
// behind the parade (dot matrix lit by the spectrum), spirits levitate, lantern sparks rise.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "render/glyph.h"
#include "render/pixel_font.h"
#include "render/shapes.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "scenes/scene_kit.h"

namespace grwave {

namespace {

constexpr int kMaxFigures = 40;
constexpr float kBasePace = 48.0f;      // stage units per second at PACE 1.0
constexpr float kMinSpawnGap = 0.16f;   // seconds between two spawns (tempo locked)
// shortcut: unlocked there is no bar to count, so one marcher enters per kFreeGap seconds of play (on an
// onset when one comes); replace with a real onset count once the core keeps one.
constexpr float kFreeGap = 1.5f;
constexpr float kBackPace = 0.6f;       // the far row walks slower (parallax)
constexpr float kBackScale = 0.52f;     // far row figure height relative to the front row

struct Figure {
    float x;        // feet position, stage units from body.x
    float h;        // height in stage units
    float phase;    // gait phase (radians)
    float seed;     // 0..1 per-figure variation
    int id;         // running number shown on DORMANT markers (front row: the marcher's entry number)
    int live;
    int row;        // 0 front (on the horizon), 1 far row (behind, smaller, slower)
};

struct Mark {
    float x;    // stage units from body.x (travels with the parade)
    int bar;    // 1 = downbeat (long mark)
    int live;
};
constexpr int kMarks = 40;
constexpr float kStride = 30.0f;   // stage units the parade travels per beat when the tempo is locked

struct State {
    Figure fig[kMaxFigures];
    float t;
    float last_spawn;
    float pace;
    int serial;
    // Phase 2c: beat grid
    Mark mark[kMarks];   // footfall marks on the ground, one per beat (long on the downbeat)
    int mark_next;
    float gait;          // shared gait phase when locked: footfalls land on the beat (|sin| = 0)
    int prev_beat;
    int locked;
    kit::Kick kk;        // discrete kick event: the whole parade hops, the horizon buckles
    int started;         // the parade was placed for the current track position (scene entry)
    int back_toggle;     // unlocked: every other front entry also sends a far-row marcher
    float bar_phase;     // 0..1 within the bar (moon), frozen on pause
};
static_assert(sizeof(State) <= kSceneMemBytes, "PROCESSION state exceeds scene memory");

struct Line {
    char buf[64];
    TextBuf t{buf, 63, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

float snap(float v, float hair) { return maxf(hair, std::floor(v / hair + 0.5f) * hair); }

void reset(void* mem) {
    State* s = static_cast<State*>(mem);
    std::memset(s, 0, sizeof(State));
    s->pace = 0.5f;
    s->last_spawn = -10.0f;
}

// A new marcher queued at the entrance of its row. Returns it (nullptr when the row is saturated).
Figure* spawn(State& s, const Features& ft, float body_w_u, int row, int id) {
    const float drive = clamp01(0.55f * unit(ft.onset) + 0.45f * unit(ft.crest));
    // shortcut: +-10 % per-figure jitter so a steady beat is not a row of clones; remove if
    // real tracks already vary enough through onset and crest.
    const unsigned key = static_cast<unsigned>(id * 2 + row);
    const float jit = 0.9f + 0.2f * hash01(key * 747796405u + 3u);
    const float h = (104.0f + 66.0f * drive) * jit * (row ? kBackScale : 1.0f);
    const float gap = 0.55f * h + 10.0f;
    float x = -0.45f * h;
    // Queue behind the last figure of the same row still waiting at the entrance.
    for (const Figure& f : s.fig)
        if (f.live && f.row == row && f.x - gap < x) x = f.x - gap;
    if (x < -0.9f * body_w_u) return nullptr;   // queue full: the parade is saturated
    int slot = -1;
    for (int i = 0; i < kMaxFigures; ++i)
        if (!s.fig[i].live) { slot = i; break; }
    if (slot < 0) {   // recycle the figure furthest along
        slot = 0;
        for (int i = 1; i < kMaxFigures; ++i)
            if (s.fig[i].x > s.fig[slot].x) slot = i;
    }
    Figure& f = s.fig[slot];
    f.x = x;
    f.h = h;
    f.phase = s.gait;
    f.seed = hash01(key * 2654435761u + 17u);
    f.id = id % 100;
    f.live = 1;
    f.row = row;
    return &f;
}

float wrap_pi(float a) {   // to -pi/2..pi/2 (the gait |sin| has period pi)
    a = std::fmod(a + 0.5f * kPi, kPi);
    if (a < 0.0f) a += kPi;
    return a - 0.5f * kPi;
}

float pace_target(const Frame& fr, const Features& ft, const kit::Music& mu) {
    if (mu.locked) {   // the parade travels one stride per beat
        const float t = clampf(kStride * mu.bpm / 60.0f / kBasePace, 0.3f, 2.4f);
        return fr.reduced_motion ? 0.5f * t : t;
    }
    return fr.reduced_motion ? 0.3f + 0.3f * unit(ft.flux) : 0.35f + 1.65f * unit(ft.flux);
}

// Marchers entered since the track started, from the track state alone, so a scene re-entry (scene memory
// is zeroed) or a seek continues the count: one per bar when locked, else estimated from the play time.
int entered_so_far(const Frame& fr, const kit::Music& mu) {
    if (mu.locked) return mu.bar + 1;
    return fr.position_s > 0.0f ? static_cast<int>(fr.position_s / kFreeGap) : 0;
}

// Scene entry: place the parade where it would be had the scene been showing all along. The marcher who
// entered n bars ago has walked n bars of road (the far row from half a bar later, at its slower pace).
void prefill(State& s, const Frame& fr, const Features& ft, const kit::Music& mu, float body_w_u) {
    s.pace = pace_target(fr, ft, mu);
    const float v = kBasePace * s.pace;
    const float period = mu.locked ? 240.0f / mu.bpm : kFreeGap;   // seconds between two entries
    const float frac = mu.locked ? mu.bar_phase : 0.5f;
    if (mu.locked) s.gait = kPi * mu.beat_phase;
    for (int row = 1; row >= 0; --row) {
        const float d = v * period * (row ? kBackPace : 1.0f);
        const float off = row ? std::fmod(frac + 0.5f, 1.0f) : frac;
        float x = 0.0f;
        for (int n = 0; n < s.serial && n < kMaxFigures / 2; ++n) {
            Figure* f = spawn(s, ft, body_w_u, row, s.serial - n);
            if (!f) break;
            // never closer than the entrance queue would have let them walk in
            x = n == 0 ? -0.45f * f->h + off * d : x + maxf(d, 0.55f * f->h + 10.0f);
            f->x = x;
            if (f->x - 0.5f * f->h > body_w_u) {
                f->live = 0;
                break;
            }
        }
    }
    if (mu.locked) {   // the footfall marks of the beats already walked
        const float stride = v * 60.0f / mu.bpm;
        for (int n = 0; n < kMarks; ++n) {
            const float x = (static_cast<float>(n) + mu.beat_phase) * stride;
            if (x > body_w_u) break;
            Mark& m = s.mark[s.mark_next];
            s.mark_next = (s.mark_next + 1) % kMarks;
            m.x = x;
            m.bar = ((mu.beat_in_bar - n) % 4 + 4) % 4 == 0 ? 1 : 0;
            m.live = 1;
        }
    }
}

void advance(State& s, const Frame& fr, const Features& ft, const kit::Music& mu, float body_w_u) {
    if (mu.jumped) {   // seek: the parade is placed again for the new position (it is a function of the track
        // position, like the count); clocks stay
        for (Figure& f : s.fig) f.live = 0;
        for (Mark& m : s.mark) m.live = 0;
        s.serial = entered_so_far(fr, mu);
        s.started = 0;
    }
    const float dt = mu.dt;
    if (!(dt > 0.0f)) return;
    s.t += dt;
    s.locked = mu.locked ? 1 : 0;
    s.bar_phase = mu.bar_phase;
    if (!s.started) {   // first playing frame after a reset: the parade is already under way
        s.started = 1;
        s.serial = entered_so_far(fr, mu);
        prefill(s, fr, ft, mu, body_w_u);
    }
    const float target = pace_target(fr, ft, mu);
    s.pace += (target - s.pace) * (1.0f - std::exp(-dt / 0.6f));
    // a new marcher on each bar once the tempo is locked; unlocked one per kFreeGap seconds of play, taken on
    // an onset beat in the second half of its slot or on the clock at its end, so the count stays derivable
    // from the play time. The far row gets one on beat 3 of each bar (unlocked: every other front entry).
    // shortcut: a host that never sets position_s (unit rigs) runs on the scene clock instead.
    const float pos = fr.position_s > 0.0f ? fr.position_s : s.t;
    const int due = static_cast<int>(pos / kFreeGap);
    const bool free_enter = due > s.serial && (ft.beat || pos - static_cast<float>(due) * kFreeGap > 0.5f * kFreeGap);
    const bool enter = mu.locked ? mu.downbeat : free_enter;
    if (enter && s.t - s.last_spawn >= kMinSpawnGap) {
        if (mu.locked) {
            s.serial = mu.bar + 1;
            spawn(s, ft, body_w_u, 0, s.serial);
        } else {
            ++s.serial;
            spawn(s, ft, body_w_u, 0, s.serial);
            if (s.back_toggle ^= 1) spawn(s, ft, body_w_u, 1, s.serial);
        }
        s.last_spawn = s.t;
    }
    if (mu.locked && mu.beat && mu.beat_in_bar == 2) spawn(s, ft, body_w_u, 1, s.serial);
    if (mu.beat) {   // a footfall mark at the entrance, long on the downbeat
        Mark& m = s.mark[s.mark_next];
        s.mark_next = (s.mark_next + 1) % kMarks;
        m.x = 0.0f;
        m.bar = mu.locked ? (mu.beat_in_bar == 0 ? 1 : 0) : 0;
        m.live = 1;
    }
    const float v = kBasePace * s.pace;
    // shared gait: advances one half cycle per beat and is pulled onto the grid (no phase jumps)
    if (mu.locked) {
        s.gait += dt * kPi * mu.bpm / 60.0f;
        s.gait += wrap_pi(kPi * mu.beat_phase - s.gait) * (1.0f - std::exp(-dt / 0.12f));
        if (s.gait > 1000.0f) s.gait -= 318.0f * kPi;
    }
    for (Figure& f : s.fig) {
        if (!f.live) continue;
        const float fv = v * (f.row ? kBackPace : 1.0f);
        f.x += fv * dt;
        if (mu.locked) f.phase += wrap_pi(s.gait - f.phase) * (1.0f - std::exp(-dt / 0.25f)) + dt * kPi * mu.bpm / 60.0f;
        else f.phase += fv * dt / (0.42f * f.h) * kPi;
        if (f.phase > 1000.0f) f.phase -= 318.0f * kPi;
        if (f.x - 0.5f * f.h > body_w_u) f.live = 0;
    }
    for (Mark& m : s.mark) {
        if (!m.live) continue;
        m.x += v * dt;
        if (m.x > body_w_u) m.live = 0;
    }
}

// ---- drawing ----------------------------------------------------------------------------------

struct Ctx {
    DrawList& dl;
    const Frame& fr;
    const forms::Look& k;
    float u;
    float hz;          // horizon y (px)
    float glow;        // state glow 0..1 (0 in DORMANT)
    float high;
    float left;        // body left edge (px)
};

struct Pose {
    float hx, hy;      // lantern hand
    float pole;        // pole length factor (of H)
};

// Gait offset (px, negative = up) for the archetype bar form.
float bob(BarForm form, float ph, float H, bool reduced) {
    if (reduced) return 0.0f;
    switch (form) {
        case kBarPetals: return -std::fabs(std::sin(ph)) * 0.10f * H;   // dancing hop
        case kBarStrips: return -std::fabs(std::sin(0.5f * ph)) * 0.14f * H;   // two-foot hop
        case kBarWisps: return -0.06f * H - 0.03f * H * std::sin(0.5f * ph);   // hovering glide
        default: return -std::fabs(std::sin(ph)) * 0.025f * H;   // stride
    }
}

void quad(DrawList& dl, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
    const float xy[8] = {x0, y0, x1, y1, x2, y2, x3, y3};
    dl.polygon(4, xy);
}

// DORMANT / AWAKE: a neutral specimen marker (hollow, then filled as the screen lights up).
void marker(const Ctx& c, const Figure& f, float fx, float H, float a, float fill) {
    DrawList& dl = c.dl;
    const float lw = c.k.hair;
    const float stride = c.fr.reduced_motion ? 0.0f : std::sin(f.phase) * 0.07f * H;
    const float y = c.hz;
    const Rect body{fx - 0.12f * H, y - 0.66f * H, 0.24f * H, 0.58f * H};
    const Rect head{fx - 0.09f * H, y - 0.9f * H, 0.18f * H, 0.18f * H};
    if (fill > 0.01f) {
        c.k.color(dl, kSlotVoid, a * fill);
        dl.rect(body.x, body.y, body.w, body.h);
        dl.rect(head.x, head.y, head.w, head.h);
    }
    c.k.color(dl, kSlotInk, 0.72f * a);
    dl.rect_stroke(body.x, body.y, body.w, body.h, lw);
    dl.rect_stroke(head.x, head.y, head.w, head.h, lw);
    dl.line(fx - 0.05f * H, y - 0.08f * H, fx - 0.05f * H + stride, y, lw);
    dl.line(fx + 0.05f * H, y - 0.08f * H, fx + 0.05f * H - stride, y, lw);
    // lantern stub: a lamp square on a short arm, brightness = high
    const float lx = fx + 0.24f * H, ly = y - 0.62f * H;
    dl.line(fx + 0.12f * H, y - 0.5f * H, lx, ly, lw);
    c.k.color(dl, kSlotPrimary, (0.25f + 0.75f * c.high) * a);
    const float ls = 0.07f * H;
    dl.rect(lx - 0.5f * ls, ly, ls, ls);
}

// MANIFEST: the archetype figure. Silhouette in void, rim details in accent. Returns the lantern hand.
Pose spirit(const Ctx& c, const Figure& f, float fx, float fy, float H, float a) {
    DrawList& dl = c.dl;
    const forms::Look& k = c.k;
    const float lw = maxf(k.hair, 0.018f * H);
    const bool rm = c.fr.reduced_motion;
    const float sw = rm ? 0.0f : std::sin(f.phase);
    Pose p{fx + 0.15f * H, fy - 0.5f * H, 0.38f};
    float head_cy = fy - 0.8f * H;
    float head_sz = 0.34f * H;

    switch (k.a->bar) {
        case kBarPetals: {   // dancer: flared petal skirt, petal bodice, arms raised and waving
            const float swish = sw * 0.05f * H;
            k.color(dl, kSlotVoid, a);
            const float sk[12] = {fx - 0.07f * H, fy - 0.46f * H, fx + 0.07f * H, fy - 0.46f * H,
                                  fx + 0.27f * H + swish, fy - 0.12f * H, fx + 0.12f * H + swish, fy - 0.07f * H,
                                  fx - 0.12f * H + swish, fy - 0.07f * H, fx - 0.27f * H + swish, fy - 0.12f * H};
            dl.polygon(6, sk);
            quad(dl, fx, fy - 0.70f * H, fx + 0.09f * H, fy - 0.58f * H, fx, fy - 0.44f * H, fx - 0.09f * H, fy - 0.58f * H);
            const float kick = rm ? 0.0f : sw * 0.08f * H;
            dl.line(fx - 0.05f * H, fy - 0.08f * H, fx - 0.05f * H - kick, fy, lw * 1.6f);
            dl.line(fx + 0.05f * H, fy - 0.08f * H, fx + 0.05f * H + kick, fy, lw * 1.6f);
            const float wave = rm ? 0.0f : std::sin(f.phase * 1.5f + f.seed * 6.0f) * 0.06f * H;
            const float la[6] = {fx - 0.06f * H, fy - 0.64f * H, fx - 0.2f * H, fy - 0.74f * H, fx - 0.25f * H - wave, fy - 0.9f * H};
            const float ra[6] = {fx + 0.06f * H, fy - 0.64f * H, fx + 0.2f * H, fy - 0.74f * H, fx + 0.25f * H + wave, fy - 0.9f * H};
            dl.polyline(lw * 1.6f, 3, la);
            dl.polyline(lw * 1.6f, 3, ra);
            k.color(dl, k.acc(kAccent), 0.9f * a);   // marigold hem and bodice rim
            const float hem[8] = {sk[10], sk[11], sk[8], sk[9], sk[6], sk[7], sk[4], sk[5]};
            dl.polyline(lw, 4, hem);
            k.color(dl, k.acc(kAccent2), 0.85f * a);   // magenta petal seams
            dl.line(fx, fy - 0.46f * H, fx + swish * 0.6f, fy - 0.08f * H, lw);
            dl.line(fx - 0.035f * H, fy - 0.46f * H, fx - 0.16f * H + swish, fy - 0.09f * H, lw);
            dl.line(fx + 0.035f * H, fy - 0.46f * H, fx + 0.16f * H + swish, fy - 0.09f * H, lw);
            p = Pose{ra[4], ra[5], 0.06f};
            head_cy = fy - 0.80f * H;
            head_sz = 0.30f * H;
            break;
        }
        case kBarStrips: {   // hopping figure, arms out front, a paper strip over the face
            k.color(dl, kSlotVoid, a);
            dl.rect(fx - 0.10f * H, fy - 0.68f * H, 0.20f * H, 0.66f * H);
            quad(dl, fx - 0.10f * H, fy - 0.02f * H, fx + 0.10f * H, fy - 0.02f * H, fx + 0.13f * H, fy, fx - 0.13f * H, fy);
            dl.rect(fx, fy - 0.63f * H, 0.32f * H, 0.065f * H);
            k.color(dl, k.acc(kAccent2), 0.55f * a);   // robe seam
            dl.line(fx - 0.02f * H, fy - 0.62f * H, fx - 0.02f * H, fy - 0.04f * H, lw);
            p = Pose{fx + 0.31f * H, fy - 0.6f * H, 0.0f};
            head_cy = fy - 0.83f * H;
            head_sz = 0.28f * H;
            break;
        }
        case kBarWisps: {   // floating robed spirit, ragged hem, wisp trail behind
            const float fl = sw * 0.03f * H;
            k.color(dl, kSlotVoid, a);
            const float rb[16] = {fx - 0.06f * H, fy - 0.70f * H, fx + 0.07f * H, fy - 0.70f * H,
                                  fx + 0.15f * H, fy - 0.45f * H, fx + 0.21f * H + fl, fy - 0.10f * H,
                                  fx + 0.10f * H + fl, fy - 0.16f * H, fx + 0.01f * H + fl, fy - 0.06f * H,
                                  fx - 0.10f * H + fl, fy - 0.15f * H, fx - 0.22f * H + fl, fy - 0.08f * H};
            const float rb2[4] = {fx - 0.16f * H, fy - 0.45f * H, fx - 0.06f * H, fy - 0.70f * H};
            float all[20];
            std::memcpy(all, rb, sizeof(rb));
            std::memcpy(all + 16, rb2, sizeof(rb2));
            dl.polygon(10, all);
            k.color(dl, k.acc(kAccent2), 0.8f * a);
            dl.polyline(lw, 10, all);
            // wisp trail
            float xy[12];
            int n = 0;
            for (int i = 0; i < 6; ++i) {
                const float tt = static_cast<float>(i + 1);
                const float x = fx - (0.18f + 0.11f * tt) * H;
                if (x < c.left) break;   // the trail enters from the wings dot by dot
                xy[2 * n] = x;
                xy[2 * n + 1] = fy - 0.36f * H + (rm ? 0.0f : std::sin(f.phase * 0.7f + tt * 0.9f) * 0.05f * H);
                ++n;
            }
            k.color(dl, k.acc(kAccent2), 0.55f * a);
            if (n > 0) dl.dots(maxf(k.hair * 1.5f, 0.035f * H), n, xy);
            p = Pose{fx + 0.15f * H, fy - 0.48f * H, 0.38f};
            head_cy = fy - 0.84f * H;
            head_sz = 0.30f * H;
            break;
        }
        default: {   // robed walker, curved ribs across the robe
            const float fl = sw * 0.03f * H;
            k.color(dl, kSlotVoid, a);
            quad(dl, fx - 0.11f * H, fy - 0.68f * H, fx + 0.11f * H, fy - 0.68f * H,
                 fx + 0.23f * H + fl, fy - 0.05f * H, fx - 0.23f * H + fl, fy - 0.05f * H);
            const float st = rm ? 0.0f : sw * 0.06f * H;
            dl.line(fx - 0.07f * H, fy - 0.06f * H, fx - 0.07f * H + st, fy, lw * 1.8f);
            dl.line(fx + 0.07f * H, fy - 0.06f * H, fx + 0.07f * H - st, fy, lw * 1.8f);
            dl.line(fx + 0.08f * H, fy - 0.62f * H, fx + 0.16f * H, fy - 0.5f * H, lw * 2.2f);
            k.color(dl, k.acc(kAccent), 0.85f * a);
            for (int i = 0; i < 4; ++i) {
                const float yy = fy - (0.58f - 0.12f * static_cast<float>(i)) * H;
                const float t = (fy - 0.68f * H - yy) / (-0.63f * H);
                const float half = (0.11f + 0.12f * t) * H * 0.72f;
                const float cx = fx + fl * t;
                const float xy[6] = {cx - half, yy + 0.05f * H, cx, yy, cx + half, yy + 0.05f * H};
                dl.polyline(lw, 3, xy);
            }
            p = Pose{fx + 0.16f * H, fy - 0.5f * H, 0.38f};
            break;
        }
    }

    // head: the archetype cap glyph as a cut-out with an accent rim
    const glyph::Xform xf{fx - 0.5f * head_sz, head_cy - 0.5f * head_sz, head_sz, 0};
    k.color(dl, kSlotVoid, a);
    glyph::fill(dl, k.a->cap, xf);
    k.color(dl, k.acc(kAccentHot), 0.9f * a);
    glyph::stroke(dl, k.a->cap, xf, maxf(k.hair, head_sz * 0.05f));

    if (k.a->bar == kBarStrips) {   // the paper strip hangs over the face and flutters with the hop
        const float fl = rm ? 0.0f : std::cos(0.5f * f.phase) * 0.05f * H;
        const float x0 = fx + 0.02f * H, y0 = head_cy - 0.05f * H, w = 0.085f * H, len = 0.3f * H;
        k.color(dl, k.acc(kAccent2), 0.95f * a);
        quad(dl, x0, y0, x0 + w, y0, x0 + w + fl, y0 + len, x0 + fl, y0 + len);
        k.color(dl, k.acc(kAccent), 0.95f * a);
        for (int i = 0; i < 3; ++i) {
            const float t = (0.25f + 0.25f * static_cast<float>(i));
            const float mw = w * (i == 1 ? 0.4f : 0.7f);
            dl.rect(x0 + fl * t + 0.5f * (w - mw), y0 + t * len, mw, maxf(k.hair, 0.02f * H));
        }
    }
    return p;
}

void lantern(const Ctx& c, const Figure& f, const Pose& p, float H, float a, float* spark_xy, int* spark_n) {
    DrawList& dl = c.dl;
    const forms::Look& k = c.k;
    const float lw = maxf(k.hair, 0.016f * H);
    const float tx = p.hx + 0.36f * p.pole * H, ty = p.hy - p.pole * H;
    if (p.pole > 0.0f) {
        k.color(dl, kSlotVoid, a);
        dl.line(p.hx, p.hy, tx, ty, lw * 1.5f);
        k.color(dl, kSlotInkDim, 0.6f * a);
        dl.line(p.hx, p.hy, tx, ty, lw * 0.6f);
    }
    const float sway = c.fr.reduced_motion ? 0.0f : std::sin(f.phase * 0.5f + 1.3f) * 0.02f * H;
    const float lwid = 0.10f * H, lh = 0.13f * H;
    const float lx = tx - 0.5f * lwid + sway, ly = ty + 0.04f * H;
    k.color(dl, kSlotInkDim, 0.7f * a);
    dl.line(tx, ty, tx + sway, ly, k.hair);
    const float flick = 0.88f + 0.24f * f.seed;
    const float lit = clamp01(c.high * flick);
    dl.set_glow(c.glow * (0.3f + 0.7f * lit));
    k.color(dl, k.acc(kAccentHot), (0.3f + 0.7f * lit) * a);
    shapes::chamfer_fill(dl, Rect{lx, ly, lwid, lh}, 0.25f * lwid);
    dl.set_glow(0.0f);
    k.color(dl, kSlotVoid, a);
    dl.rect(lx + 0.2f * lwid, ly + 0.45f * lh, 0.6f * lwid, maxf(k.hair, 0.12f * lh));
    if (spark_xy && *spark_n < 4 * kMaxFigures) {
        spark_xy[2 * *spark_n] = lx + 0.5f * lwid;
        spark_xy[2 * *spark_n + 1] = ly;
        ++*spark_n;
    }
}

void build(DrawList& dl, const Frame& fr, const SceneCtx& c) {
    State& s = *static_cast<State*>(c.mem);
    static const Features kNone{};
    const Features& ft = fr.feat ? *fr.feat : kNone;
    forms::Look k = c.look;
    const Rect B = c.body;
    const float u = c.u;
    if (!(B.w > 8.0f && B.h > 8.0f) || !k.a) return;
    const float body_w_u = B.w / u;
    const kit::Music mu = kit::read(fr, c.dt, &s.prev_beat);
    advance(s, fr, ft, mu, body_w_u);
    const float kick = s.kk.step(mu) * (fr.reduced_motion ? 0.4f : 1.0f);
    const float kick_s = maxf(0.0f, kit::shock(s.kk)) * (fr.reduced_motion ? 0.4f : 1.0f);
    k.time = s.t;   // shared forms (rail sway) on the scene clock: frozen on pause

    const float enter = smooth01(c.cut_t);
    const float glow = 0.3f * k.r2 + 0.7f * k.surge;
    const float hz = B.y + 0.74f * B.h;
    const float hair = k.hair;

    // ---- the backlit screen (AWAKE and up). It opens taller with each state.
    const float open = clamp01(0.45f * k.r1 + 0.35f * k.r2 + 0.2f * k.surge) * enter;
    const float sx = B.x + 0.04f * B.w, sw = 0.92f * B.w;
    // a kick rattles the screen: its top edge and the rail hanging from it jump 5 units and settle.
    // MANIFEST opens it to the full height of the window above the horizon (9 units kept for the rattle).
    const float sh = maxf(0.0f, hz - B.y - 9.0f * u) * clamp01(1.25f * open);
    const float st = hz - sh - 5.0f * u * kit::shock(s.kk) * (fr.reduced_motion ? 0.4f : 1.0f) * open;
    const float hzb = hz - 0.13f * B.h;   // the far row's horizon
    if (open > 0.01f) {
        k.color(dl, kSlotInkDim, 0.10f * k.r1 * (1.0f - k.r2));
        dl.rect(sx, st, sw, sh);
        // a faint backlight: light fields (C-04 paper) must not turn the screen into a grey slab
        k.color(dl, k.acc(kAccentField), 0.10f * k.r2 * (1.0f - 0.5f * k.surge));
        dl.rect(sx, st, sw, sh);
        if (k.surge > 0.01f) {
            k.color(dl, k.acc(kAccentGlow), 0.14f * k.surge);
            dl.rect(sx, st, sw, sh);
        }
        const float rh = clampf(13.0f * u, 8.0f, 30.0f);
        // ---- sky: fixed stars and a moon that waxes over the bar (lit fraction = bar phase; new moon on
        // the downbeat, when the next marcher enters). Unlocked there is no bar: a dim full moon.
        if (k.r1 > 0.01f && sh > 60.0f * u) {
            const float sky0 = st + rh + 6.0f * u, sky1 = hzb - 0.55f * (hz - hzb) - 40.0f * u;
            const float mr = clampf(0.075f * sh, 6.0f * u, 26.0f * u);
            const float mx = sx + 0.86f * sw, my = sky0 + mr + 4.0f * u;
            float sxy[2 * 24];
            int ns = 0;
            for (int i = 0; i < 24 && sky1 > sky0; ++i) {
                const float x = sx + (0.03f + 0.94f * hash01(static_cast<unsigned>(i) * 2246822519u + 7u)) * sw;
                const float y = sky0 + hash01(static_cast<unsigned>(i) * 3266489917u + 11u) * (sky1 - sky0);
                if (std::fabs(x - mx) < 1.8f * mr && std::fabs(y - my) < 1.8f * mr) continue;
                sxy[2 * ns] = kit::snap(x, hair);
                sxy[2 * ns + 1] = kit::snap(y, hair);
                ++ns;
            }
            dl.set_glow(0.4f * glow);
            k.color(dl, k.r2 > 0.01f ? k.acc(kAccentInk) : kSlotInkDim, 0.55f * k.r1 * open);
            if (ns > 0) dl.dots(maxf(hair * 1.5f, 1.6f * u), ns, sxy);
            const float lit = s.locked ? s.bar_phase : 1.0f;
            const int rows = 14;
            const float rhh = 2.0f * mr / static_cast<float>(rows);
            for (int i = 0; i < rows; ++i) {   // scanline moon: dark disc, lit part from the right limb
                const float dy = -mr + (static_cast<float>(i) + 0.5f) * rhh;
                const float w = std::sqrt(maxf(0.0f, mr * mr - dy * dy));
                const float xt = mx + w * (1.0f - 2.0f * lit);
                const float y = kit::snap(my + dy - 0.5f * rhh, hair), hh = maxf(hair, rhh - hair);
                k.color(dl, kSlotInkDim, 0.22f * k.r1 * open);
                dl.rect(mx - w, y, w * 2.0f, hh);
                k.color(dl, k.r2 > 0.01f ? k.acc(kAccent) : kSlotInk, (s.locked ? 0.85f : 0.45f) * k.r1 * open);
                if (mx + w - xt > hair) dl.rect(xt, y, mx + w - xt, hh);
            }
            dl.set_glow(0.0f);
        }
        // the far row's ground: a thin second horizon inside the screen
        k.color(dl, kSlotInkDim, 0.35f * open);
        dl.line(sx, hzb, sx + sw, hzb, hair);
        k.color(dl, kSlotInkDim, 0.6f * open);
        dl.line(sx, st, sx, hz, hair);
        dl.line(sx + sw, st, sx + sw, hz, hair);
        dl.line(sx, st, sx + sw, st, hair);
        // the rail pattern hangs from the screen's top edge
        if (k.r1 > 0.01f) {
            forms::Look kr = k;
            kr.alpha *= k.r1 * open;
            forms::rail(dl, kr, Rect{sx, st + hair, sw, rh}, fr.bands, kBandCount, true);
        }
    }

    // ---- POSSESSED: the archetype emblem rises behind the screen as a giant shadow
    if (k.surge > 0.02f && open > 0.05f && k.a->emblem.matrix) {
        const float gs = minf(sh, sw * 0.5f);
        const float rise = fr.reduced_motion ? 0.0f : (1.0f - k.surge) * 0.25f * gs;
        const Rect gb{B.cx() - 0.5f * gs, hz - gs + rise, gs, gs};
        // A shadow is solid: the emblem's own silhouette (clean edge, no square cells past it) ...
        k.color(dl, kSlotVoid, 0.8f * k.surge);
        glyph::fill(dl, k.a->emblem, glyph::Xform{gb.x, gb.y, gs, 0});
        // ... then the shared emblem on it: lit dots inside the outline, a bright outline, flaring eyes
        forms::Look ke = k;
        ke.alpha = k.alpha * 0.55f * smooth01(clamp01(2.0f * k.surge));
        ke.time = s.t;   // eye flicker on the scene clock: frozen on pause
        const float hit = fr.feat ? unit(fr.feat->low_hit) : 0.0f;
        const float eye = 0.6f * k.alpha * smooth01(k.surge) * (0.55f + 0.45f * hit);
        const float es = gs / 0.8f;   // forms::emblem draws at 0.8 of its box
        forms::emblem(dl, ke, Rect{gb.cx() - 0.5f * es, gb.cy() - 0.5f * es, es, es}, fr.bands, kBandCount, eye);
        dl.set_glow(0.0f);
    }

    // ---- horizon: one line, a ruler beneath it (clinical), accent seeping in
    // a kick shakes the whole ground: horizon, ruler, layers and footfall marks drop 5 units and
    // bounce back (overshoot) while the marchers stamp (hop) above it
    {
        const float hg = hz + 5.0f * u * kit::shock(s.kk) * (fr.reduced_motion ? 0.4f : 1.0f);
        const float half = 0.5f * B.w * smooth01(minf(1.0f, c.cut_t * 1.6f));
        const float hw = kick > 0.08f ? maxf(2.0f * hair, kit::snap((1.0f + 4.0f * kick) * u, hair))
                                      : kit::kick_width(0.0f, hair, u);   // the horizon slams 1 -> 5 px on a kick
        k.color(dl, kSlotInkDim, 0.85f);
        dl.rect(B.cx() - half, kit::snap(hg - 0.5f * hw, hair), 2.0f * half, hw);
        if (k.r1 > 0.01f) {
            k.color(dl, k.acc(kick > 0.08f ? kAccentHot : kAccent), 0.8f * k.r1);
            dl.rect(B.cx() - half, kit::snap(hg - 0.5f * hw, hair), 2.0f * half, hw);
        }
        const float pitch = 12.0f * u;
        const int n = static_cast<int>(2.0f * half / pitch);
        if (n >= 2) {
            k.color(dl, kSlotInkDim, 0.5f);
            shapes::tick_scale(dl, B.cx() - half, hg, static_cast<float>(n) * pitch, false, n, 10, 2.5f * u, 6.0f * u, 1, hair);
        }
        // two ground layers, flat at rest; a kick stamps them down into a wide V under the parade (shock)
        k.color(dl, kSlotGrid, 0.9f);
        const float g1 = hg + 0.09f * B.h;
        if (kick_s > 0.02f) {
            const float vw = 0.28f * B.w;
            for (int layer = 0; layer < 2; ++layer) {
                const float gy = layer ? hg + 0.17f * B.h : g1;
                const float dip = (layer ? 0.035f : 0.06f) * B.h * kick_s;
                const float gxy[8] = {B.x, gy, B.cx() - vw, gy, B.cx(), gy + dip, B.cx() + vw, gy};
                const float gxy2[4] = {B.cx() + vw, gy, B.right(), gy};
                if (k.r1 > 0.01f) k.color(dl, k.acc(kAccentHot), 0.35f + 0.5f * kick);
                dl.polyline(maxf(hair, kit::snap((layer ? 1.0f : 2.0f) * u * kick, hair)), 4, gxy);
                dl.polyline(hair, 2, gxy2);
            }
        } else {
            dl.line(B.x, g1, B.right(), g1, hair);
            dl.line(B.x, hg + 0.17f * B.h, B.right(), hg + 0.17f * B.h, hair);
        }
        // the beat grid: one footfall mark per beat on the first layer, travelling with the parade;
        // a downbeat mark stands taller (the bar)
        float beat_xy[4 * kMarks], bar_xy[4 * kMarks];
        int nb = 0, nbar = 0;
        for (const Mark& m : s.mark) {
            if (!m.live) continue;
            const float x = kit::snap(B.x + m.x * u, hair);
            if (x < B.x + 1.0f || x > B.right() - 1.0f) continue;
            if (m.bar) {
                bar_xy[2 * nbar] = x;
                bar_xy[2 * nbar + 1] = g1 - 3.0f * u;
                ++nbar;
            } else {
                beat_xy[2 * nb] = x;
                beat_xy[2 * nb + 1] = g1 - 1.0f * u;
                ++nb;
            }
        }
        const int mslot = k.r1 > 0.01f ? k.acc(kAccent2) : kSlotInkDim;
        k.color(dl, mslot, 0.7f);
        for (int i = 0; i < nb; ++i)
            dl.line(beat_xy[2 * i], beat_xy[2 * i + 1] - 2.0f * u, beat_xy[2 * i], g1, hair);
        k.color(dl, k.r1 > 0.01f ? k.acc(kAccentHot) : kSlotInk, 0.9f);
        for (int i = 0; i < nbar; ++i)
            dl.line(bar_xy[2 * i], bar_xy[2 * i + 1] - 4.0f * u, bar_xy[2 * i], g1 + 2.0f * u, maxf(hair, 1.0f * u));
    }

    // ---- figures: the far row first (smaller, hazier, on its own horizon), then the front row.
    // Front height is capped so the tallest figure, its lantern, a kick hop and the POSSESSED lift stay inside.
    float spark[2 * 4 * kMaxFigures];
    int spark_n = 0;
    const float label_px = snap(1.0f * u, hair);
    const float h_cap = maxf(8.0f * u, (hz - B.y - 12.0f * u) / 1.45f);
    for (int row = 1; row >= 0; --row) {
    const float base = row ? hzb : hz;
    const float haze = row ? 0.5f * clamp01(4.0f * open) : 1.0f;   // the far row needs the screen's ground
    if (haze <= 0.01f) continue;
    for (const Figure& f : s.fig) {
        if (!f.live || f.row != row) continue;
        const float H = minf(f.h * u, row ? kBackScale * h_cap : h_cap);
        const float fx = B.x + f.x * u;
        // Figures emerge from and fade into the wings, so nothing is drawn outside the body.
        const float edge = clamp01(minf(fx - B.x - 0.35f * H, B.right() - fx - 0.5f * H) / (0.5f * H)) * enter;
        if (edge <= 0.01f) continue;
        const float a_marker = (1.0f - k.r2) * edge * haze;
        // kick: every figure stamps (hops, overshoots and lands)
        const float hop = kick_s * (9.0f * u + 0.12f * H) * (0.8f + 0.4f * f.seed) * haze;
        const Ctx cf{dl, fr, k, u, base - hop, glow, unit(ft.high), B.x};
        if (a_marker > 0.01f) {
            marker(cf, f, fx, H, a_marker, k.r1);
            if (k.r1 < 0.6f && row == 0) {
                Line id;
                id.t.append_uint(static_cast<unsigned>(f.id), 2);
                k.color(dl, kSlotHudDim, a_marker * (1.0f - k.r1));
                pixel_font::draw(dl, fx, hz + 9.0f * u, label_px, id.str(), kAlignCenter, 1.0f, fr.text_sink);
            }
        }
        if (k.r2 > 0.01f) {
            const float lift = fr.reduced_motion ? 0.0f : k.surge * (0.08f + 0.1f * f.seed) * H;
            const float fy = base - hop + bob(k.a->bar, f.phase, H, fr.reduced_motion) - lift;
            const Pose p = spirit(cf, f, fx, fy, H, k.r2 * edge * haze);
            lantern(cf, f, p, H, k.r2 * edge * haze, edge > 0.9f && row == 0 ? &spark[0] : nullptr, &spark_n);
        }
    }
    }

    // ---- POSSESSED: sparks / petals rise from every lantern
    if (k.surge > 0.03f && !fr.reduced_motion && spark_n > 0) {
        float xy[2 * 4 * kMaxFigures];
        const float spread = (0.4f + k.a->burst_spread) * 60.0f * u;
        for (int pass = 0; pass < 3; ++pass) {
            int n = 0;
            for (int i = 0; i < spark_n; ++i) {
                for (int j = 0; j < 4; ++j) {
                    if ((i + j) % 3 != pass || n >= 4 * kMaxFigures) continue;
                    const unsigned seed = static_cast<unsigned>(i * 13 + j * 7 + 3);
                    const float ph = std::fmod(s.t * 0.8f + hash01(seed), 1.0f);
                    const float side = hash01(seed + 77u) * 2.0f - 1.0f;
                    const float x = spark[2 * i] + side * ph * spread * 0.5f;
                    const float y = spark[2 * i + 1] - ph * spread;
                    if (x < B.x || x > B.right() || y < B.y) continue;
                    xy[2 * n] = x;
                    xy[2 * n + 1] = y;
                    ++n;
                }
            }
            if (n == 0) continue;
            dl.set_glow(glow);
            k.color(dl, k.acc(pass == 0 ? kAccent : (pass == 1 ? kAccent2 : kAccent3)), 0.9f * k.surge);
            dl.dots(maxf(hair * 2.0f, 2.2f * u), n, xy);
        }
        dl.set_glow(0.0f);
    }

    // ---- readouts
    const float px = c.px > 0.0f ? c.px : snap(1.5f * u, hair);
    const float ry = B.bottom() - 7.0f * px - 6.0f * u;
    Line l;
    l.t.append("MARCHERS ");
    l.t.append_uint(static_cast<unsigned>(s.serial % 1000), 2);
    l.t.append("  PACE ");
    l.t.append_fixed1(s.pace);
    k.color(dl, kSlotHud, 1.0f);
    pixel_font::draw(dl, B.x + 8.0f * u, ry, px, l.str(), kAlignLeft, 1.0f, fr.text_sink);
    Line r;
    r.t.append(s.locked ? "STEP ON BEAT  " : "STEP FREE  ");
    r.t.append("LANTERN ");
    r.t.append_uint(static_cast<unsigned>(unit(ft.high) * 100.0f + 0.5f), 2);
    r.t.append("%");
    k.color(dl, kSlotHudDim, 1.0f);
    pixel_font::draw(dl, B.right() - 8.0f * u, ry, px, r.str(), kAlignRight, 1.0f, fr.text_sink);
}

}  // namespace

const Scene kSceneProcession = {"S-03", "PROCESSION", "MARCHERS", &reset, &build};

}  // namespace grwave
