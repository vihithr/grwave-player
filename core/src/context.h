// Private definition of grwave_ctx. Not part of the public ABI; tests may include it.
#pragma once

#include <cstdint>
#include <vector>

#include "analysis/bands.h"
#include "analysis/features.h"
#include "analysis/levels.h"
#include "analysis/params.h"
#include "analysis/scope.h"
#include "analysis/songmap.h"
#include "costumes/contest.h"
#include "dynamics/activation.h"
#include "dynamics/afterimage.h"
#include "dynamics/ballistics.h"
#include "layouts/face.h"
#include "render/drawlist.h"
#include "render/text_format.h"
#include "scenes/scene.h"
#include "show/director.h"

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
        const grwave::ShowOut& w = show.out();
        show_abi[0] = static_cast<float>(w.scene); show_abi[1] = static_cast<float>(w.prev); show_abi[2] = w.cut_t;
        show_abi[3] = w.show ? 1.0f : 0.0f; show_abi[4] = w.scene_elapsed_s; show_abi[5] = static_cast<float>(w.phase);
        show_abi[6] = w.phase_t; show_abi[7] = static_cast<float>(w.cuts);
        show_abi[8] = static_cast<float>(w.boundary_cuts);
    }
    float targets[grwave::kBandCount] = {};
    grwave::RawLevels raw{};
    grwave::Features feat{};
    grwave::FeatureExtractor features;
    grwave::ShowDirector show;
    float show_abi[9] = {0, 0, 1, 0, 0, 0, 0, 0, 0};   // grwave_show_state()
    // Per-scene scratch (SceneCtx::mem): allocated with the context, 16-byte aligned by scene_mem().
    unsigned char scene_mem_raw[grwave::kSceneMemBytes + 16] = {};
    void* scene_mem() {
        const auto p = reinterpret_cast<std::uintptr_t>(scene_mem_raw);
        return scene_mem_raw + ((16u - (p & 15u)) & 15u);
    }
    // Zero the scratch and let the active scene initialise it.
    void reset_scene() {
        unsigned char* m = static_cast<unsigned char*>(scene_mem());
        for (int i = 0; i < grwave::kSceneMemBytes; ++i) m[i] = 0;
        const grwave::Scene& s = grwave::scene_at(show.out().scene);
        if (s.reset) s.reset(m);
    }

    float view_w = 0.0f;
    float view_h = 0.0f;
    float dpr = 1.0f;
    int layout = 0;

    char title[grwave::kTitleCapacity] = {};
    int title_len = 0;
    float position_s = 0.0f;
    float duration_s = 0.0f;
    float time_s = 0.0f;

    // Track that just ended, kept for the SIGNAL LOST outro (the host already sends the next track's info).
    char lost_title[grwave::kTitleCapacity] = {};
    int lost_title_len = 0;
    float lost_duration_s = 0.0f;

    // ---- Phase 2c P-A: the player face (ABI v4). Overview and playlist survive grwave_reset().
    grwave::face::State face;
    float overview[2 * grwave::face::kOverviewMaxPoints] = {};
    int overview_points = 0;
    float ov_lo_db = -36.0f, ov_hi_db = 0.0f;
    char playlist[grwave::face::kPlaylistBytes + 1] = {};
    grwave::face::Item pl_items[grwave::face::kPlaylistMaxItems] = {};
    int pl_count = 0;
    int pl_current = -1;
    int pl_page = 0;
    int lost_current = -1;        // playlist index of the track SIGNAL LOST names
    float hit_abi[3] = {0, -1, 0};
    float debug_abi[20] = {};   // grwave_debug_features()

    // ---- Phase 2d (ABI v5): the song map. The builder (and its finished map) survives grwave_reset();
    // it holds ~16 KB of plain data and allocates its work buffers only inside begin().
    grwave::SongMapBuilder songmap;
    float songmap_info[9] = {};
    float songmap_sections[5 * grwave::kSongMapMaxSections] = {};

    grwave::face::Data face_data() const {
        grwave::face::Data d;
        d.overview = overview;
        d.overview_points = overview_points;
        d.text = playlist;
        d.items = pl_items;
        d.count = pl_count;
        d.current = show.out().phase == grwave::kPhaseLost ? lost_current : pl_current;
        d.page = pl_page;
        d.ov_lo_db = ov_lo_db;
        d.ov_hi_db = ov_hi_db;
        return d;
    }
};
