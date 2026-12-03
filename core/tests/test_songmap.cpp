// Phase 2d S1: song map contracts: the POD helpers, the builder state machine (stub analysis) and the ABI v5 wrappers.
#include <cstring>

#include "context.h"
#include "grwave/grwave.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

SongMap hand_map() {
    SongMap m;
    m.valid = true;
    m.n_bars = 4;
    for (int i = 0; i <= 4; ++i) m.bar_t[i] = 2.0f * static_cast<float>(i);   // 2 s bars
    m.n_sections = 3;
    m.sections[0].t0 = 0.0f; m.sections[0].t1 = 2.0f; m.sections[0].label = kSecIntro; m.sections[0].bar0 = 0; m.sections[0].bar1 = 1;
    m.sections[1].t0 = 2.0f; m.sections[1].t1 = 6.0f; m.sections[1].label = kSecClimax; m.sections[1].bar0 = 1; m.sections[1].bar1 = 3;
    m.sections[2].t0 = 6.0f; m.sections[2].t1 = 8.0f; m.sections[2].label = kSecOutro; m.sections[2].bar0 = 3; m.sections[2].bar1 = 4;
    m.climax_count = 1;
    return m;
}

}  // namespace

GW_TEST(songmap_pod_helpers_bar_section_and_climax_lookup) {
    const SongMap m = hand_map();
    GW_CHECK(m.bar_at(0.0f) == 0);
    GW_CHECK(m.bar_at(1.99f) == 0);
    GW_CHECK(m.bar_at(2.0f) == 1);
    GW_CHECK(m.bar_at(7.9f) == 3);
    GW_CHECK(m.bar_at(-1.0f) == 0);     // clamped
    GW_CHECK(m.bar_at(100.0f) == 3);
    GW_CHECK(m.section_at(1.0f) == 0);
    GW_CHECK(m.section_at(2.0f) == 1);
    GW_CHECK(m.section_at(7.0f) == 2);
    GW_CHECK(m.next_climax_bar(0) == 1);
    GW_CHECK(m.next_climax_bar(1) == 0);
    GW_CHECK(m.next_climax_bar(2) == -1);
    const SongMap empty;
    GW_CHECK(empty.bar_at(1.0f) == -1 && empty.section_at(1.0f) == -1 && empty.next_climax_bar(0) == -1);
    GW_CHECK(sizeof(SongMap) < 60 * 1024);
}

GW_TEST(songmap_builder_state_machine_with_the_stub) {
    SongMapBuilder b;
    GW_CHECK(b.state() == kSongMapIdle);
    GW_CHECK(b.buffer(0) == nullptr);
    GW_CHECK(b.step(10) < 0);
    GW_CHECK(b.begin(44100, 7200.0f) < 0);            // longer than the capacity
    GW_CHECK(b.begin(44100, 0.0f) < 0);
    GW_CHECK(b.begin(100, 10.0f) < 0);
    GW_CHECK(b.state() == kSongMapIdle);
    GW_CHECK(b.begin(44100, 10.0f) == 0);
    GW_CHECK(b.state() == kSongMapFeeding);
    float* l = b.buffer(0);
    float* r = b.buffer(1);
    GW_CHECK(l && r && l != r && b.buffer(2) == nullptr);
    b.feed(kSongMapChunk);
    b.feed(1000);
    GW_CHECK(b.frames_fed() == kSongMapChunk + 1000);
    GW_CHECK(b.buffer(0) == l && b.buffer(1) == r);   // stable pointers
    GW_CHECK(b.step(100) == 0);
    GW_CHECK(b.state() == kSongMapDone);
    GW_CHECK(!b.result().valid);                      // stub: no analysis yet
    b.clear();
    GW_CHECK(b.state() == kSongMapIdle && b.buffer(0) == nullptr);
}

GW_TEST(songmap_abi_round_trip_and_survives_reset) {
    GW_CHECK(GRWAVE_ABI_VERSION == 5);
    grwave_ctx* ctx = grwave_create(48000, 2048);
    GW_CHECK(ctx != nullptr);
    GW_CHECK(grwave_songmap_begin(nullptr, 44100, 10.0f) < 0);
    GW_CHECK(grwave_songmap_begin(ctx, 44100, 1.0e6f) < 0);
    GW_CHECK(grwave_songmap_begin(ctx, 44100, 10.0f) == 0);
    float* l = grwave_songmap_buffer(ctx, 0);
    GW_CHECK(l != nullptr && grwave_songmap_buffer(ctx, 1) != nullptr && grwave_songmap_buffer(ctx, 3) == nullptr);
    std::memset(l, 0, sizeof(float) * GRWAVE_SONGMAP_CHUNK);
    grwave_songmap_feed(ctx, GRWAVE_SONGMAP_CHUNK);
    const float* info = grwave_songmap_info(ctx);
    GW_CHECK(info != nullptr && info[0] == static_cast<float>(kSongMapFeeding));
    GW_CHECK(grwave_songmap_step(ctx, 100) == 0);
    GW_CHECK(grwave_songmap_info(ctx)[0] == static_cast<float>(kSongMapDone));
    GW_CHECK(grwave_songmap_sections(ctx) != nullptr);
    // Install a hand-made map through the context to check the info / sections layout and reset survival.
    SongMap& m = const_cast<SongMap&>(ctx->songmap.result());
    m = hand_map();
    m.bpm = 120.0f; m.conf = 0.5f; m.locked = true; m.share = 0.1f; m.duration_s = 8.0f;
    info = grwave_songmap_info(ctx);
    GW_CHECK(info[1] == 120.0f && info[2] == 0.5f && info[3] == 1.0f && info[4] == 4.0f);
    GW_CHECK(info[5] == 3.0f && info[6] == 1.0f && info[7] == 0.1f && info[8] == 8.0f);
    const float* sec = grwave_songmap_sections(ctx);
    GW_CHECK(sec[5 + 0] == 2.0f && sec[5 + 1] == 6.0f && sec[5 + 2] == static_cast<float>(kSecClimax) && sec[5 + 4] == 2.0f);
    grwave_reset(ctx);
    info = grwave_songmap_info(ctx);
    GW_CHECK(info[4] == 4.0f && info[5] == 3.0f);      // the map survives reset
    grwave_set_track_info(ctx, "x", 0.0f, 8.0f);
    GW_CHECK(grwave_songmap_info(ctx)[4] == 4.0f);
    grwave_songmap_clear(ctx);
    info = grwave_songmap_info(ctx);
    GW_CHECK(info[0] == 0.0f && info[4] == 0.0f);
    grwave_destroy(ctx);
}
