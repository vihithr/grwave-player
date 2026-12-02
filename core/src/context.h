// Private definition of grwave_ctx. Not part of the public ABI; tests may include it.
#pragma once

#include <vector>

#include "analysis/bands.h"
#include "analysis/levels.h"
#include "analysis/params.h"
#include "analysis/scope.h"
#include "costumes/contest.h"
#include "dynamics/activation.h"
#include "dynamics/afterimage.h"
#include "dynamics/ballistics.h"
#include "render/drawlist.h"
#include "render/text_format.h"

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
    grwave::Activation activation;
    grwave::ContestDirector contest;
    float act_abi[8] = {};     // grwave_activation()
    float stage_abi[5] = {0, 0, 1, 0, 0};   // grwave_stage()
    grwave::TextBuf* text_sink = nullptr;   // tests: collects pixel-font strings

    void publish_outputs() {
        const grwave::ActivationOut& a = activation.out();
        const grwave::StageOut& s = contest.out();
        const float reveal = a.state >= 3 ? 1.0f : (a.state == 2 ? a.reveal_manifest : (a.state == 1 ? a.reveal_awake : 0.0f));
        act_abi[0] = static_cast<float>(a.state); act_abi[1] = reveal; act_abi[2] = a.surge; act_abi[3] = a.drive;
        act_abi[4] = a.energy; act_abi[5] = a.onset; act_abi[6] = a.hi_density; act_abi[7] = a.width;
        stage_abi[0] = static_cast<float>(s.archetype); stage_abi[1] = static_cast<float>(s.prev);
        stage_abi[2] = s.transition_t; stage_abi[3] = static_cast<float>(s.mode); stage_abi[4] = s.turn_elapsed_s;
    }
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
