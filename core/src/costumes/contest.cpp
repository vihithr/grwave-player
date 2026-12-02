#include "costumes/contest.h"

#include "render/geom.h"

namespace grwave {

namespace {
int clamp_id(int id) { return id < 0 ? 0 : (id >= kArchetypeCount ? kArchetypeCount - 1 : id); }
}  // namespace

void ContestDirector::set_mode(bool contest) {
    const int m = contest ? 1 : 0;
    if (out_.mode == m) return;
    out_.mode = m;
    out_.turn_elapsed_s = 0.0f;
    quiet_t_ = 0.0f;
}

void ContestDirector::set_period(float seconds) {
    if (!(seconds == seconds)) return;
    period_ = clampf(seconds, 2.0f, 600.0f);
}

void ContestDirector::begin_switch(int to, bool reduced, const ContestParams& p) {
    out_.prev = out_.archetype;
    out_.archetype = to;
    out_.transition_t = 0.0f;
    transition_len_ = reduced ? p.transition_reduced_s : p.transition_s;
    out_.turn_elapsed_s = 0.0f;
    quiet_t_ = 0.0f;
}

void ContestDirector::pick(int id, bool reduced_motion) {
    id = clamp_id(id);
    out_.turn_elapsed_s = 0.0f;
    quiet_t_ = 0.0f;
    if (id == out_.archetype) return;
    out_.prev = out_.archetype;
    out_.archetype = id;
    out_.transition_t = 0.0f;
    transition_len_ = reduced_motion ? ContestParams{}.transition_reduced_s : ContestParams{}.transition_s;
}

void ContestDirector::reset() {
    out_.turn_elapsed_s = 0.0f;
    quiet_t_ = 0.0f;
    out_.transition_t = 1.0f;
    out_.prev = out_.archetype;
}

void ContestDirector::step(float dt, float onset, float energy, bool playing, bool reduced_motion,
                           const ContestParams& p) {
    if (!(dt >= 0.0f)) dt = 0.0f;
    if (dt > kMaxDt) dt = kMaxDt;
    if (out_.transition_t < 1.0f) {
        out_.transition_t = minf(1.0f, out_.transition_t + dt / maxf(transition_len_, 1e-3f));
        if (out_.transition_t >= 1.0f) out_.prev = out_.archetype;
    }
    if (!playing) {
        quiet_t_ = 0.0f;
        return;
    }
    out_.turn_elapsed_s += dt;
    if (out_.mode != 1 || out_.transition_t < 1.0f) return;

    if (energy < p.quiet_energy) quiet_t_ += dt;
    else quiet_t_ = 0.0f;
    if (out_.turn_elapsed_s < period_) return;
    const bool boundary = onset > p.onset_switch || quiet_t_ >= p.quiet_s;
    if (boundary || out_.turn_elapsed_s >= period_ + p.grace_s)
        begin_switch((out_.archetype + 1) % kArchetypeCount, reduced_motion, p);
}

}  // namespace grwave
