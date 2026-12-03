// Phase 2d S4: the plan-driven activation (Activation::set_songmap) tested with hand-made song maps.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "analysis/songmap.h"
#include "dynamics/activation.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

// 16 bars of 2 s (120 BPM, locked), 32 s:
//   bars 0-3 INTRO dormant, 4-5 BUILD awake, 6-7 BUILD manifest (anticipation ramps), 8-11 CLIMAX possessed
//   (bar 10 dips in the plan intensity but stays POSSESSED), 12-15 OUTRO awake.
SongMap main_map() {
    SongMap m;
    m.valid = true;
    m.duration_s = 32.0f;
    m.sample_rate = 44100;
    m.bpm = 120.0f;
    m.conf = 0.5f;
    m.locked = true;
    m.n_bars = 16;
    for (int i = 0; i <= 16; ++i) m.bar_t[i] = 2.0f * static_cast<float>(i);
    for (int i = 0; i < 16; ++i) {
        const int st = i < 4 ? 0 : (i < 6 ? 1 : (i < 8 ? 2 : (i < 12 ? 3 : 1)));
        m.bar_state[i] = static_cast<std::uint8_t>(st);
        m.bar_i[i] = st == 3 ? 1.5f : (st == 2 ? 0.5f : (st == 1 ? 0.0f : -1.0f));
    }
    m.bar_i[10] = -2.0f;   // the plan dips inside the region
    m.bar_anticip[6] = 0.5f;
    m.bar_anticip[7] = 1.0f;
    m.n_sections = 4;
    const int lab[4] = {kSecIntro, kSecBuild, kSecClimax, kSecOutro};
    for (int s = 0; s < 4; ++s) {
        m.sections[s].bar0 = 4 * s;
        m.sections[s].bar1 = 4 * s + 4;
        m.sections[s].t0 = 8.0f * static_cast<float>(s);
        m.sections[s].t1 = 8.0f * static_cast<float>(s + 1);
        m.sections[s].label = lab[s];
    }
    m.climax_count = 1;
    m.n_regions = 1;
    m.regions[0].bar0 = 8;
    m.regions[0].bar1 = 12;
    return m;
}

struct Rig {
    Activation a;
    ActivationParams p;
    SongMapParams sm;
    float pos = 0.0f;
    float dur = 32.0f;
    float loud = 0.6f;
    float bands[kBandCount] = {};
    float lv[4] = {};
    bool playing = true;
    bool reduced = false;
    int flashes = 0;
    float prev_flash = 0.0f;
    int max_state = 0;

    void step(float dt) {
        for (float& b : bands) b = loud;
        lv[0] = lv[1] = loud;
        lv[2] = lv[3] = loud;
        a.step(bands, lv, dt, playing, reduced, p, 0.5f, pos, dur, &sm);
        const ActivationOut& o = a.out();
        if (o.flash > 0.0f && prev_flash <= 0.0f) ++flashes;
        prev_flash = o.flash;
        if (o.state > max_state) max_state = o.state;
        if (playing) pos += dt;
    }
    void run_until(float t, float dt) {
        while (pos < t) step(dt);
    }
};

bool same(const ActivationOut& x, const ActivationOut& y) {
    return std::memcmp(&x, &y, sizeof(ActivationOut)) == 0;
}

}  // namespace

GW_TEST(activation_v2_plan_states_anticipation_and_countdown) {
    const SongMap m = main_map();
    Rig r;
    r.a.set_songmap(&m);
    const float dt = 1.0f / 60.0f;
    r.run_until(1.0f, dt);
    GW_CHECK(r.a.out().state == kDormant);
    GW_CHECK(r.a.out().bars_to_climax == 8);
    GW_CHECK(r.a.out().section == kSecIntro);
    GW_CHECK(r.a.out().map_conf == 1.0f);
    GW_CHECK(r.a.out().bpm_map == 120.0f);
    GW_CHECK(r.a.out().climax_count == 1 && r.a.out().climax_index == 0);
    GW_CHECK(r.a.out().hold_bars_left == -1);
    r.run_until(8.1f, dt);
    GW_CHECK(r.a.out().state == kAwake);
    GW_CHECK(r.a.out().bars_to_climax == 4);
    GW_CHECK(r.a.out().section == kSecBuild);
    GW_CHECK(r.a.out().section_t > 0.0f && r.a.out().section_t < 0.1f);
    // The reveal starts reveal_lead_beats (0.25 s) before the edge at 12 s, the state changes on the edge.
    r.run_until(11.9f, dt);
    GW_CHECK(r.a.out().state == kAwake);
    GW_CHECK_MSG(r.a.out().reveal_manifest > 0.05f, "lead reveal=%f", r.a.out().reveal_manifest);
    r.run_until(12.05f, dt);
    GW_CHECK(r.a.out().state == kManifest);
    // Anticipation of the last build bar rises to 1; the countdown reads 1 bar before the climax.
    r.run_until(15.9f, dt);
    GW_CHECK_MSG(r.a.out().anticip > 0.95f, "anticip=%f", r.a.out().anticip);
    GW_CHECK(r.a.out().bars_to_climax == 1);
    r.run_until(16.1f, dt);
    GW_CHECK(r.a.out().state == kPossessed);
    GW_CHECK(r.a.out().bars_to_climax == 0);
    GW_CHECK(r.a.out().climax_index == 1);
    GW_CHECK(r.a.out().hold_bars_left == 4);
    r.run_until(19.0f, dt);
    GW_CHECK(r.a.out().hold_bars_left == 3);
    GW_CHECK(r.a.out().bars_to_climax == -1);
    GW_CHECK(r.a.out().surge > 0.99f);
    r.run_until(24.1f, dt);
    GW_CHECK(r.a.out().state == kAwake);
    GW_CHECK(r.a.out().hold_bars_left == -1);
    GW_CHECK(r.a.out().climax_index == 1);
    GW_CHECK(r.a.out().section == kSecOutro);
}

GW_TEST(activation_v2_possessed_flash_hold_and_seek) {
    const SongMap m = main_map();
    const float dt = 1.0f / 60.0f;
    {   // exactly one flash, on the downbeat; the state is held through the plan dip with quiet live input
        Rig r;
        r.a.set_songmap(&m);
        float first = -1.0f;
        bool held = true;
        while (r.pos < 25.0f) {
            r.loud = (r.pos > 19.5f && r.pos < 22.5f) ? 0.0f : 0.6f;   // the live drive dips with the plan
            r.step(dt);
            if (first < 0.0f && r.a.out().state == kPossessed) first = r.pos;
            if (r.pos > 16.1f && r.pos < 23.9f && r.a.out().state != kPossessed) held = false;
        }
        GW_CHECK_MSG(first > 16.0f - 0.02f && first < 16.0f + 0.04f, "first possessed at %f", first);
        GW_CHECK(r.flashes == 1);
        GW_CHECK(held);
    }
    {   // a seek into the climax: instant lookup, no flash, reveal snaps within 0.15 s
        Rig r;
        r.a.set_songmap(&m);
        r.run_until(5.0f, dt);
        r.pos = 20.3f;
        r.step(dt);
        GW_CHECK(r.a.out().state == kPossessed);
        for (int i = 0; i < 15; ++i) r.step(dt);
        GW_CHECK_MSG(r.a.out().reveal_manifest > 0.9f, "snap reveal=%f", r.a.out().reveal_manifest);
        GW_CHECK(r.a.out().surge > 0.9f);
        r.run_until(23.0f, dt);
        GW_CHECK(r.flashes == 0);
        // and out of it, backwards
        r.pos = 5.0f;
        r.step(dt);
        GW_CHECK(r.a.out().state == kDormant);
        GW_CHECK(r.flashes == 0);
    }
    {   // a seek landing within 1/4 beat after the climax downbeat flashes; later in the bar it does not
        Rig r;
        r.a.set_songmap(&m);
        r.run_until(1.0f, dt);
        r.pos = 16.1f;
        r.step(dt);
        GW_CHECK(r.flashes == 1);
        Rig q;
        q.a.set_songmap(&m);
        q.run_until(1.0f, dt);
        q.pos = 16.5f;
        q.step(dt);
        GW_CHECK(q.flashes == 0);
    }
    {   // a map arriving mid-play: the old machine's state holds until the next bar edge, nothing snaps
        Rig r;
        r.loud = 0.0f;
        r.run_until(5.0f, dt);   // live machine, silence: DORMANT
        r.a.set_songmap(&m);
        r.pos = 9.0f;            // inside bar 4 (AWAKE in the plan); takeover is not a seek
        r.step(dt);
        GW_CHECK(r.a.out().state == kDormant);
        GW_CHECK(r.a.out().reveal_awake < 0.01f);
        r.run_until(10.1f, dt);
        GW_CHECK(r.a.out().state == kAwake);   // bar edge at 10 s
    }
}

GW_TEST(activation_v2_without_a_usable_map_equals_the_live_machine) {
    const SongMap good = main_map();
    SongMap invalid = main_map();
    invalid.valid = false;
    Activation plain, with_null, with_invalid, mismatch;
    with_null.set_songmap(nullptr);
    with_invalid.set_songmap(&invalid);
    mismatch.set_songmap(&good);   // host duration 100 s against the map's 32 s
    ActivationParams p;
    unsigned s = 12345u;
    float bands[kBandCount];
    float lv[4];
    float pos = 0.0f;
    bool all_same = true;
    for (int i = 0; i < 6000; ++i) {
        const float dt = 1.0f / 60.0f;
        s = s * 1664525u + 1013904223u;
        const float base = 0.15f + 0.7f * (0.5f + 0.5f * std::sin(0.002f * static_cast<float>(i)));
        for (int b = 0; b < kBandCount; ++b) {
            s = s * 1664525u + 1013904223u;
            bands[b] = base * (0.5f + 0.5f * static_cast<float>(s >> 8) / 16777216.0f);
        }
        lv[0] = lv[1] = lv[2] = lv[3] = base;
        plain.step(bands, lv, dt, true, false, p, 0.5f, pos, 100.0f);
        with_null.step(bands, lv, dt, true, false, p, 0.5f, pos, 100.0f);
        with_invalid.step(bands, lv, dt, true, false, p, 0.5f, pos, 100.0f);
        mismatch.step(bands, lv, dt, true, false, p, 0.5f, pos, 100.0f);
        pos += dt;
        if (!same(plain.out(), with_null.out()) || !same(plain.out(), with_invalid.out()) || !same(plain.out(), mismatch.out()))
            all_same = false;
    }
    GW_CHECK(all_same);
    GW_CHECK(mismatch.out().map_conf == 0.0f && mismatch.out().section == -1);
    // Position unknown (< 0) also leaves the live machine alone.
    Activation unknown;
    unknown.set_songmap(&good);
    unknown.step(bands, lv, 0.016f, true, false, p, 0.5f, -1.0f, 32.0f);
    GW_CHECK(unknown.out().map_conf == 0.0f);
}

GW_TEST(activation_v2_reduced_motion_pause_reset_and_flash_rate) {
    const SongMap m = main_map();
    const float dt = 1.0f / 60.0f;
    {   // reduced motion: never POSSESSED, no flash, no surge; annotations still published
        Rig r;
        r.reduced = true;
        r.a.set_songmap(&m);
        float surge = 0.0f;
        while (r.pos < 30.0f) {
            r.step(dt);
            if (r.a.out().surge > surge) surge = r.a.out().surge;
        }
        GW_CHECK(r.max_state == kManifest);
        GW_CHECK(r.flashes == 0);
        GW_CHECK(surge == 0.0f);
        GW_CHECK(r.a.out().section == kSecOutro && r.a.out().map_conf > 0.0f);
    }
    {   // pause releases to DORMANT without a flash; reset snaps to DORMANT and keeps the map
        Rig r;
        r.a.set_songmap(&m);
        r.run_until(18.0f, dt);
        GW_CHECK(r.a.out().state == kPossessed);
        const int flashes = r.flashes;
        r.playing = false;
        for (int i = 0; i < 300; ++i) r.step(dt);   // 5 s
        GW_CHECK(r.a.out().state == kDormant);
        GW_CHECK(r.a.out().drive == 0.0f);
        GW_CHECK(r.a.out().surge < 0.01f);
        GW_CHECK(r.flashes == flashes);
        r.playing = true;
        r.a.reset();
        GW_CHECK(r.a.out().state == kDormant && r.a.out().reveal_awake == 0.0f && r.a.out().surge == 0.0f);
        r.pos = 18.0f;
        for (int i = 0; i < 20; ++i) r.step(dt);
        GW_CHECK(r.a.out().state == kDormant);          // held from the (reset) live machine until the bar edge
        GW_CHECK(r.a.out().map_conf == 1.0f);           // the map pointer survived reset()
        r.run_until(20.1f, dt);
        GW_CHECK(r.a.out().state == kPossessed);
    }
    {   // two climaxes one bar apart (0.1 s bars): flashes stay rate limited (<= 3 per second)
        SongMap q;
        q.valid = true;
        q.duration_s = 6.0f;
        q.bpm = 0.0f;
        q.locked = false;
        q.n_bars = 60;
        for (int i = 0; i <= 60; ++i) q.bar_t[i] = 0.1f * static_cast<float>(i);
        for (int i = 0; i < 60; ++i) q.bar_state[i] = (i % 2 == 0) ? kPossessed : kManifest;
        Rig r;
        r.dur = 6.0f;
        r.a.set_songmap(&q);
        int starts[64];
        int n = 0;
        float prev = 0.0f;
        for (int i = 0; i < 360; ++i) {
            r.step(dt);
            if (r.a.out().flash > 0.0f && prev <= 0.0f && n < 64) starts[n++] = i;
            prev = r.a.out().flash;
        }
        GW_CHECK(n >= 5);
        bool ok = true;
        for (int i = 0; i + 3 < n; ++i)
            if (starts[i + 3] - starts[i] < 60) ok = false;
        GW_CHECK(ok);
        GW_CHECK(r.a.out().map_conf == 0.5f);   // unlocked map
    }
}

GW_TEST(activation_v2_frame_rate_independent_nan_safe_and_fast) {
    const SongMap m = main_map();
    // Timeline of state changes at 60 and 144 fps agrees within one frame.
    float t60[8] = {}, t144[8] = {};
    for (int k = 0; k < 2; ++k) {
        Rig r;
        r.a.set_songmap(&m);
        const float dt = k == 0 ? 1.0f / 60.0f : 1.0f / 144.0f;
        float* t = k == 0 ? t60 : t144;
        int last = r.a.out().state;
        int n = 0;
        while (r.pos < 31.0f) {
            r.step(dt);
            if (r.a.out().state != last && n < 8) { t[n++] = r.pos; last = r.a.out().state; }
        }
        GW_CHECK(n == 4);
    }
    // (the recorded time is quantised by each rate's own frame: one 60 fps frame + one 144 fps frame + float drift)
    for (int i = 0; i < 4; ++i) GW_CHECK_MSG(std::fabs(t60[i] - t144[i]) <= 0.03f, "t60=%f t144=%f", t60[i], t144[i]);

    // NaN safety: bad dt, bands, levels, positions and map values never produce a non-finite output.
    SongMap bad = main_map();
    bad.bar_i[9] = std::nanf("");
    bad.bar_anticip[9] = std::nanf("");
    Rig r;
    r.a.set_songmap(&bad);
    r.run_until(17.0f, 1.0f / 60.0f);
    const float nan = std::nanf("");
    float nb[kBandCount];
    for (float& b : nb) b = nan;
    float nl[4] = {nan, nan, nan, nan};
    const float poss[3] = {nan, -5.0f, 1e9f};
    for (int i = 0; i < 3; ++i) {
        r.a.step(nb, nl, nan, true, false, r.p, nan, poss[i], 32.0f, &r.sm);
        r.a.step(nullptr, nullptr, 0.016f, true, false, r.p, 0.5f, 18.0f + static_cast<float>(i), nan, &r.sm);
    }
    r.pos = 18.5f;
    for (int i = 0; i < 30; ++i) r.step(1.0f / 60.0f);
    const ActivationOut& o = r.a.out();
    const float vals[] = {o.reveal_awake, o.reveal_manifest, o.surge, o.flash, o.drive, o.section_t, o.anticip, o.map_conf, o.bpm_map};
    bool finite = true;
    for (float v : vals) if (!std::isfinite(v)) finite = false;
    GW_CHECK(finite);

    // Timing of Activation::step with a map (must be far below 0.05 ms).
    Rig q;
    q.a.set_songmap(&m);
    q.loud = 0.4f;
    const int n = 200000;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) {
        q.pos = std::fmod(static_cast<float>(i) * (1.0f / 60.0f), 31.0f);
        q.step(1.0f / 60.0f);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro>(t1 - t0).count() / n;
    std::printf("    activation step with a song map: %.3f us / frame\n", us);
    GW_CHECK_MSG(us < 50.0, "step took %f us", us);
}
