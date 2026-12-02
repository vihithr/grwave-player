// Shared helpers for the stage-window scenes (Phase 2c "musical answers", design.md Revision 1).
// Every scene reads the music the same way: transport (playing / jumped), the tempo grid once it is
// locked (bpm_conf >= 0.5), and the low envelope bus (low_hit kicks, low_hold tension).
// Fields that are still 0 (feature extractor not landed) degrade to the Phase 2b behaviour.
#pragma once

#include <cmath>

#include "costumes/forms.h"
#include "layouts/frame.h"
#include "render/text_format.h"

namespace grwave {
namespace kit {

constexpr float kLockConf = 0.5f;   // tempo grid is trusted from this confidence
constexpr float kHitOn = 0.08f;     // low_hit above this = a geometric kick (prior-study §3.3)

struct Music {
    bool playing = false;   // host state == playing: scene clocks, trails and histories advance
    bool jumped = false;    // seek / discontinuity this frame: drop trails and histories, keep clocks
    bool locked = false;    // tempo grid trusted
    float bpm = 0.0f;
    float beat_phase = 0.0f;   // 0..1 within the beat (0 = on the beat)
    float bar_phase = 0.0f;    // 0..1 within the bar (0 = on the downbeat)
    int beat_in_bar = 0;
    int bar = 0;
    bool downbeat = false;
    bool beat = false;      // a beat landed this frame (grid beat when locked, else the onset trigger)
    float hit = 0.0f;       // low_hit 0..1
    float hold = 0.0f;      // low_hold 0..1
    float dt = 0.0f;        // scene dt: 0 while not playing (everything that integrates freezes)
};

// prev_beat: the scene's own memory of the last grid beat index (bar * 4 + beat_in_bar), so a beat is
// reported once per beat even when the extractor's beat flag is not used.
inline Music read(const Frame& f, float dt, int* prev_beat) {
    static const Features kNone{};
    const Features& ft = f.feat ? *f.feat : kNone;
    Music m;
    m.playing = f.state == 1;
    m.jumped = ft.jumped;
    m.dt = m.playing && dt > 0.0f ? dt : 0.0f;
    m.hit = unit(ft.low_hit);
    m.hold = unit(ft.low_hold);
    m.locked = ft.bpm > 1.0f && ft.bpm_conf >= kLockConf;
    if (m.locked) {
        m.bpm = ft.bpm;
        m.beat_phase = unit(ft.beat_phase);
        m.beat_in_bar = ft.beat_in_bar & 3;
        m.bar = ft.bar;
        m.bar_phase = (static_cast<float>(m.beat_in_bar) + m.beat_phase) * 0.25f;
        m.downbeat = ft.downbeat;
        const int idx = ft.bar * 4 + m.beat_in_bar;
        m.beat = m.playing && prev_beat && idx != *prev_beat;
        if (prev_beat) *prev_beat = idx;
        if (m.downbeat) m.beat = m.playing;
    } else {
        m.beat = m.playing && ft.beat;
        if (prev_beat) *prev_beat = -1;
    }
    return m;
}

// Seconds per beat when locked, else a neutral 0.5 s.
inline float beat_s(const Music& m) { return m.locked ? 60.0f / m.bpm : 0.5f; }

// Snaps v to the device-pixel grid (hair = one device pixel in CSS px).
inline float snap(float v, float hair) { return std::floor(v / hair + 0.5f) * hair; }

// 1 device px at rest, stepping to 3 on a low hit (prior FIELD baseline rule).
inline float kick_width(float hit, float hair, float u) {
    const float base = maxf(hair, snap(1.0f * u, hair));
    return hit > kHitOn ? maxf(base * 2.0f, snap(3.0f * u * minf(1.0f, 0.5f + hit), hair)) : base;
}

// A kick as one discrete event (P-C3): low_hit is already normalised per track by the extractor, so a
// kick fires on its rising edge through kKickOn and re-arms only after the hit has fallen to 60 % of its
// peak since the last fire; a re-armed kick then has to rise kKickRise out of its valley (a dense master
// that never drops to zero still fires once per kick, and a continuously high hit does not flicker). The pulse jumps to the full amount and decays with
// kKickTau; scenes turn it into geometry (scale, offset, thickness). Frozen while not playing (dt 0),
// cleared on a seek. Zero-initialised memory is a valid, quiet state.
// Measured on a very compressed EDM master: low_hit kicks peak at 0.2 .. 0.4 and rise 0.15 .. 0.3 out of
// a 0.05 .. 0.1 valley, so the trigger is the rise, with a low floor.
constexpr float kKickOn = 0.15f;
constexpr float kKickTau = 0.15f;   // s
constexpr float kKickGap = 0.12f;   // s, at most ~8 kicks per second
constexpr float kKickRise = 0.10f;  // a kick fires only after rising this far out of its valley

struct Kick {
    float amp;     // strength of the last fire 0..1
    float age;     // seconds since it fired
    float top;     // latched: highest low_hit since it fired; re-armed: lowest since (the valley)
    int latched;   // 1 until the hit falls back
    int fired;     // 1 on the frame it fired

    float step(const Music& m) {
        fired = 0;
        if (m.jumped) {
            amp = age = top = 0.0f;
            latched = 0;
        }
        if (m.dt > 0.0f) {
            age += m.dt;
            if (latched) {
                top = maxf(top, m.hit);
                if (m.hit < 0.6f * top) {
                    latched = 0;
                    top = m.hit;   // from here `top` is the valley the next kick has to rise out of
                }
            } else {
                top = minf(top, m.hit);
            }
            if (!latched && m.hit > kKickOn && m.hit > top + kKickRise && (amp <= 0.0f || age > kKickGap)) {
                amp = minf(1.0f, 0.6f + 1.0f * m.hit);   // 0.8 .. 1.0 for real kicks: a kick is an event
                age = 0.0f;
                top = m.hit;
                latched = 1;
                fired = 1;
            }
        }
        return value();
    }
    float value() const { return amp > 0.0f ? amp * std::exp(-age / kKickTau) : 0.0f; }
};

// A shock that overshoots and settles (0 -> 1 -> ~-0.15 -> 0) for positions; v = Kick::value() / amp.
inline float shock(const Kick& k) {
    if (!(k.amp > 0.0f)) return 0.0f;
    const float t = k.age / kKickTau;
    return k.amp * std::exp(-t) * std::cos(1.1f * t);
}

struct Line {
    char buf[96];
    TextBuf t{buf, 95, 0};
    const char* str() {
        buf[t.len] = '\0';
        return buf;
    }
};

}  // namespace kit
}  // namespace grwave
