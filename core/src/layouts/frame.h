// Everything a layout may read. Layouts never touch audio buffers directly.
#pragma once

#include "analysis/bands.h"
#include "analysis/scope.h"
#include "dynamics/afterimage.h"

namespace grwave {

struct Rect {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    Rect inset(float dx, float dy) const { return Rect{x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
};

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
};

}  // namespace grwave
