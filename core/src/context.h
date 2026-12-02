// Private definition of grwave_ctx. Not part of the public ABI; tests may include it.
#pragma once

#include <vector>

#include "analysis/bands.h"
#include "analysis/levels.h"
#include "analysis/params.h"
#include "analysis/scope.h"
#include "dynamics/afterimage.h"
#include "dynamics/ballistics.h"
#include "render/drawlist.h"

struct grwave_ctx {
    grwave_ctx(int sample_rate, int window_size);

    int sample_rate;
    int window;
    grwave::Params params;
    std::vector<float> input[2];
    grwave::BandAnalyzer analyzer;
    grwave::Ballistics ballistics;
    grwave::Scope scope;
    grwave::Afterimage afterimage;
    grwave::DrawList drawlist;
    float targets[grwave::kBandCount] = {};
    grwave::RawLevels raw{};

    float view_w = 0.0f;
    float view_h = 0.0f;
    float dpr = 1.0f;
    int layout = 0;

    char title[grwave::kTitleCapacity] = {};
    int title_len = 0;
    float position_s = 0.0f;
    float duration_s = 0.0f;
    float time_s = 0.0f;
};
