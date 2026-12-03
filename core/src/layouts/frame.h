// Everything a layout may read. Layouts never touch audio buffers directly.
#pragma once

#include "analysis/bands.h"
#include "analysis/features.h"
#include "analysis/scope.h"
#include "costumes/contest.h"
#include "dynamics/activation.h"
#include "dynamics/afterimage.h"
#include "render/geom.h"
#include "render/text_format.h"

namespace grwave {

struct Frame {
    const float* bands;      // kBandCount, 0..1
    const float* peaks;      // kBandCount, 0..1
    const float* levels;     // rmsL, rmsR, peakL, peakR, 0..1
    const ScopeTraces* scope;
    const Ghost* ghosts;     // kGhostSlots
    float ghost_life_s;
    float level_db_floor;    // dB at level 0
    float db_floor;          // dB at band 0
    float band_lo_hz;        // lower edge of band 0
    float band_hi_hz;        // upper edge of the last band
    int sample_rate;
    int scope_span_samples;  // samples covered by one scope trace
    float time_s;            // ambient clock
    float energy;            // 0..1, mean RMS level
    bool signal;             // RMS above the SIGNAL lamp threshold
    bool reduced_motion;
    int state;               // 0 stopped, 1 playing, 2 paused
    const char* title;       // UTF-8
    int title_len;           // bytes
    float position_s;
    float duration_s;
    float dpr;

    const ActivationOut* act;   // shared activation result for this frame
    const StageOut* stage;      // Contest Director output for this frame
    float contest_period_s;
    TextBuf* text_sink;         // tests: receives every pixel-font string drawn (nullable)

    // Phase 2b. Never null once S-A wires it; scenes may assume it is set.
    const Features* feat;

    // Phase 2d: the finished song map (nullable; only set while valid). Read-only, owned by the context.
    const SongMap* songmap;
};

}  // namespace grwave
