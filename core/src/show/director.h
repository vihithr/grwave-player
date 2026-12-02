// Show Director (Phase 2b design): shapes the session into a performance.
//   boot (CALIBRATING ... SIGNAL LOCKED) on first play -> live scenes -> SIGNAL LOST at track end;
//   per-state stage framing (open / bleed); scene cuts, manual or Show mode on phrase boundaries.
// It reads Features, Activation and the Contest Director output; it never writes any of them.
#pragma once

#include "analysis/features.h"
#include "analysis/params.h"
#include "costumes/contest.h"
#include "dynamics/activation.h"

namespace grwave {

// Registry helper (scenes/registry.cpp): true while a scene is still the weak placeholder.
bool scene_is_pending(int i);

enum ShowPhase { kPhaseIdle = 0, kPhaseBoot = 1, kPhaseLive = 2, kPhaseLost = 3 };

struct ShowOut {
    int scene = 0;
    int prev = 0;
    float cut_t = 1.0f;             // 0..1, 1 = settled
    float card_t = 1.0f;            // 0..1 title card progress, 1 = gone
    bool show = false;              // Show mode on
    float scene_elapsed_s = 0.0f;
    int phase = kPhaseIdle;
    float phase_t = 0.0f;           // seconds in the current phase
    float phase_len = 0.0f;         // boot / relock / lost length
    bool relock = false;            // the boot phase is the short re-lock
    float open = 0.0f;              // stage framing 0 (DORMANT inset) .. 1 (MANIFEST open)
    float bleed = 0.0f;             // 0..1 POSSESSED full bleed
    int cuts = 0;                   // scene cuts since create (tests / debug)
    int boundary_cuts = 0;
    float lost_track_s = 0.0f;      // length of the track that just ended (SIGNAL LOST readout)          // Show mode cuts that landed on a detected phrase boundary
};

class ShowDirector {
public:
    void set_show(bool on);
    // Manual pick; restarts the Show turn. Returns true when the scene changed (caller resets mem).
    bool set_scene(int i, int count);
    // grwave_reset(): ended = the reset came at the natural end of a track (shows SIGNAL LOST).
    void reset_track(bool ended, float track_s = 0.0f);
    // Natural end test used by grwave_reset (position / duration from the last track info).
    bool is_natural_end(float position_s, float duration_s) const;

    // state: 0 stopped, 1 playing, 2 paused. Returns true when a cut happened this frame.
    bool step(float dt, int state, const Features& f, const ActivationOut& a, const StageOut& st, int count,
              bool reduced_motion, const ShowParams& p);

    const ShowOut& out() const { return out_; }

private:
    void cut_to(int i);
    int next_scene(int count) const;

    ShowOut out_;
    bool booted_ = false;
    float since_play_ = 1e9f;       // seconds since the last playing frame
    float card_clock_ = 1e9f;
    float cut_clock_ = 1e9f;
};

}  // namespace grwave
