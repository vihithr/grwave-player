#include "show/director.h"

#include "render/geom.h"

namespace grwave {

void ShowDirector::set_show(bool on) {
    if (on != out_.show) out_.scene_elapsed_s = 0.0f;
    out_.show = on;
}

void ShowDirector::cut_to(int i) {
    out_.prev = out_.scene;
    out_.scene = i;
    out_.scene_elapsed_s = 0.0f;
    out_.cut_t = 0.0f;
    out_.card_t = 0.0f;
    cut_clock_ = 0.0f;
    card_clock_ = 0.0f;
    ++out_.cuts;
}

bool ShowDirector::set_scene(int i, int count) {
    if (count <= 0) return false;
    if (i < 0 || i >= count) i = 0;
    if (i == out_.scene) {
        out_.scene_elapsed_s = 0.0f;
        return false;
    }
    cut_to(i);
    return true;
}

bool ShowDirector::is_natural_end(float position_s, float duration_s) const {
    // Only a reset that follows real playback counts (a stop long after a pause does not).
    return duration_s > 1.0f && position_s >= duration_s - ShowParams{}.end_window_s && since_play_ < 0.5f;
}

void ShowDirector::reset_track(bool ended, float track_s) {
    out_.scene_elapsed_s = 0.0f;
    out_.cut_t = 1.0f;
    if (ended && out_.phase != kPhaseLost) {
        out_.phase = kPhaseLost;
        out_.phase_t = 0.0f;
        out_.phase_len = ShowParams{}.lost_s;
        out_.lost_track_s = track_s;
    }
    since_play_ = 1e9f;
}

int ShowDirector::next_scene(int count) const {
    for (int k = 1; k < count; ++k) {
        const int i = (out_.scene + k) % count;
        if (!scene_is_pending(i)) return i;
    }
    return out_.scene;
}

bool ShowDirector::step(float dt, int state, const Features& f, const ActivationOut& a, const StageOut& st, int count,
                        bool reduced, const ShowParams& p) {
    if (!(dt >= 0.0f)) dt = 0.0f;
    const bool playing = state == 1;
    since_play_ = playing ? 0.0f : since_play_ + dt;
    out_.phase_t += dt;
    bool cut = false;

    switch (out_.phase) {
        case kPhaseIdle:
            if (playing) {
                out_.phase = booted_ ? kPhaseLive : kPhaseBoot;
                out_.relock = false;
                out_.phase_t = 0.0f;
                out_.phase_len = p.boot_s;
            }
            break;
        case kPhaseBoot:
            if (out_.phase_t >= out_.phase_len) {
                booted_ = true;
                out_.phase = kPhaseLive;
                out_.phase_t = 0.0f;
                out_.cut_t = 0.0f;   // the scene enters after the boot
                cut_clock_ = 0.0f;
            }
            break;
        case kPhaseLive:
            if (state == 0) {
                out_.phase = kPhaseIdle;
                out_.phase_t = 0.0f;
            }
            break;
        case kPhaseLost:
            if (playing && out_.phase_t >= p.lost_min_s) {
                out_.phase = kPhaseBoot;
                out_.relock = true;
                out_.phase_t = 0.0f;
                out_.phase_len = p.relock_s;
            } else if (!playing && out_.phase_t >= out_.phase_len) {
                out_.phase = kPhaseIdle;
                out_.phase_t = 0.0f;
            }
            break;
        default:
            out_.phase = kPhaseIdle;
    }

    // ---- Show mode: cut on a phrase boundary once the scene had its time, or on time after the grace
    if (out_.phase == kPhaseLive && playing) {
        out_.scene_elapsed_s += dt;
        if (out_.show && count > 1 && out_.scene_elapsed_s >= p.min_scene_s) {
            const bool contest_busy =
                st.transition_t < 1.0f || (st.mode == 1 && st.turn_elapsed_s < p.contest_gap_s);
            const bool boundary = (f.beat && a.onset >= p.boundary_onset) || f.flux >= p.boundary_flux ||
                                  f.quiet_s >= p.boundary_quiet_s;
            const bool overdue = out_.scene_elapsed_s >= p.min_scene_s + p.grace_s;
            if ((boundary && !contest_busy) || overdue) {
                const int n = next_scene(count);
                if (n != out_.scene) {
                    cut_to(n);
                    if (boundary && !contest_busy) ++out_.boundary_cuts;
                    cut = true;
                } else {
                    out_.scene_elapsed_s = 0.0f;
                }
            }
        }
    }

    cut_clock_ += dt;
    card_clock_ += dt;
    out_.cut_t = out_.cut_t >= 1.0f ? 1.0f : clamp01(cut_clock_ / (reduced ? 0.25f : p.cut_s));
    out_.card_t = clamp01(card_clock_ / p.card_s);

    // ---- framing from the activation reveal (continuous, never a jump)
    const float r1 = unit(a.reveal_awake), r2 = unit(a.reveal_manifest);
    out_.open = clamp01(0.3f * r1 + 0.7f * r2);
    out_.bleed = reduced ? 0.0f : unit(a.surge);
    return cut;
}

}  // namespace grwave
