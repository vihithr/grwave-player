// Contest Director (Phase 2 design §4): picks the archetype, manually or by rotation.
// It reads only the shared onset / energy signals. It never reads or writes Activation.
#pragma once

#include "analysis/params.h"
#include "costumes/archetype.h"

namespace grwave {

struct StageOut {
    int archetype = 0;
    int prev = 0;
    float transition_t = 1.0f;   // 0..1, 1 = settled
    int mode = 0;                // 0 manual, 1 contest
    float turn_elapsed_s = 0.0f;
};

class ContestDirector {
public:
    void set_mode(bool contest);
    void set_period(float seconds);
    // Manual pick. A different archetype starts a wipe; in contest mode the turn restarts from it.
    void pick(int id, bool reduced_motion = false);
    // Clears turn timing and quiet detection; keeps the pick and the mode.
    void reset();

    // playing: the turn clock only runs while audio plays, so a paused demo never rotates.
    void step(float dt, float onset, float energy, bool playing, bool reduced_motion, const ContestParams& p);

    const StageOut& out() const { return out_; }
    float period() const { return period_; }

private:
    void begin_switch(int to, bool reduced, const ContestParams& p);

    StageOut out_;
    float period_ = 32.0f;
    float transition_len_ = 0.35f;
    float quiet_t_ = 0.0f;
};

}  // namespace grwave
