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
