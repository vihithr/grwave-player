// Phase 2e T1 (SongMap v2.1, A.1): plan_states keeps a short track's climax, never overlaps or double counts regions,
// and keeps sections / regions / the climax counter in sync. Synthetic tracks only (small kick + pad + lead generator).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "analysis/songmap.h"
#include "analysis/songmap_internal.h"
#include "dynamics/activation.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

constexpr int kSr = 44100;
constexpr double kPi2 = 6.283185307179586;

using Sig = std::vector<float>;

struct Noise {   // xorshift32 uniform noise
    std::uint32_t s = 2463534242u;
    double next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (s >> 8) * (1.0 / 16777216.0) - 0.5;
    }
};

// n_bars of 4/4 at `bpm`: a pad, a kick on every beat and a bass note; `loud` adds a lead and off-beat hats.
void add_bars(Sig& out, Noise& nz, double bpm, int n_bars, double gain, bool loud) {
    const double beat = 60.0 / bpm;
    const int beat_n = static_cast<int>(beat * kSr);
    const int n = beat_n * 4 * n_bars;
    std::vector<double> x(n, 0.0);
    static const double chords[4][3] = {{220.0, 261.6, 329.6}, {174.6, 220.0, 261.6}, {196.0, 246.9, 293.7}, {164.8, 207.7, 246.9}};
    for (int b = 0; b < n_bars; ++b) {
        const double* ch = chords[(b / 2) % 4];
        for (int i = b * 4 * beat_n; i < (b + 1) * 4 * beat_n; ++i) {
            const double t = static_cast<double>(i) / kSr;
            for (int c = 0; c < 3; ++c) {
                x[i] += 0.05 * std::sin(kPi2 * ch[c] * t);
                if (loud) x[i] += 0.06 * (std::sin(kPi2 * 2 * ch[c] * t) + 0.5 * std::sin(kPi2 * 4 * ch[c] * t));
            }
        }
    }
    for (int k = 0; k < 4 * n_bars; ++k) {
        const int bs = k * beat_n;
        double ph = 0.0;
        for (int i = 0; i < beat_n; ++i) {
            const double t = static_cast<double>(i) / kSr;
            ph += (50.0 + 90.0 * std::exp(-t * 30.0)) / kSr;
            x[bs + i] += 0.6 * std::sin(kPi2 * ph) * std::exp(-t * 9.0) + 0.15 * std::sin(kPi2 * 55.0 * t) * std::exp(-t * 3.0);
        }
        if (loud)
            for (int i = 0; i < 2000 && bs + beat_n / 2 + i < n; ++i)
                x[bs + beat_n / 2 + i] += 0.16 * nz.next() * std::exp(-i / 300.0);
    }
    for (int i = 0; i < n; ++i) out.push_back(static_cast<float>(x[i] * gain));
}

bool analyze(SongMapBuilder& b, const Sig& x, int rate = kSr) {
    if (b.begin(rate, static_cast<float>(x.size()) / rate) < 0) return false;
    const int n = static_cast<int>(x.size());
    for (int pos = 0; pos < n;) {
        const int m = std::min(kSongMapChunk, n - pos);
        std::memcpy(b.buffer(0), x.data() + pos, sizeof(float) * m);
        std::memcpy(b.buffer(1), x.data() + pos, sizeof(float) * m);
        b.feed(m);
        pos += m;
    }
    int rc = 1;
    for (int guard = 0; rc > 0 && guard < 100000; ++guard) rc = b.step(8);
    return rc == 0 && b.result().valid;
}

}  // namespace

// 26.4 s at 100 BPM: 5 quiet bars, then a clear drop for the last 6 bars (the old plan deleted the lone region once
// its 8-bar minimum hold broke the 35 % ceiling).
GW_TEST(songmap_short_track_climax_preserved) {
    Noise nz;
    Sig x;
    add_bars(x, nz, 100.0, 5, 0.4, false);
    add_bars(x, nz, 100.0, 6, 0.9, true);
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    GW_CHECK_MSG(m.n_regions == 1, "%d regions", m.n_regions);
    GW_CHECK_MSG(m.share > 0.0f, "share %.3f", m.share);   // the lone region stays whole (no length limit)
    if (m.n_regions == 1) {
        GW_CHECK(m.regions[0].bar1 > m.regions[0].bar0 + 1);
        GW_CHECK(m.climax_count == 1);
        GW_CHECK(m.next_climax_bar(0) == m.regions[0].bar0);
    }
}

// Five loud 8-bar sections after quiet ones: the ceiling cuts regions. Whatever is left, the regions are ordered with
// a real gap, the counter equals the regions and every CLIMAX section has a region.
GW_TEST(songmap_regions_sections_sync) {
    Noise nz;
    Sig x;
    for (int k = 0; k < 5; ++k) {
        add_bars(x, nz, 128.0, 8, 0.4, false);
        add_bars(x, nz, 128.0, 8, 0.9, true);
    }
    SongMapParams wide;
    wide.ceiling = 1.0f;
    SongMapBuilder free_run;
    free_run.set_params(wide);
    GW_CHECK(analyze(free_run, x));
    GW_CHECK_MSG(free_run.result().share > 0.35f, "unconstrained share %.3f", free_run.result().share);

    SongMapBuilder b;
    SongMapParams narrow;
    narrow.ceiling = 0.35f;   // force the ceiling to act
    b.set_params(narrow);
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    GW_CHECK_MSG(m.share <= 0.35f + 1e-3f && m.n_regions >= 1, "share %.3f, %d regions", m.share, m.n_regions);
    const SongMapParams defaults;
    for (int i = 0; i + 1 < m.n_regions; ++i)
        GW_CHECK_MSG(m.regions[i].bar1 + defaults.merge_gap_bars < m.regions[i + 1].bar0, "regions %d and %d: [%d,%d) [%d,%d)", i,
                     i + 1, m.regions[i].bar0, m.regions[i].bar1, m.regions[i + 1].bar0, m.regions[i + 1].bar1);
    GW_CHECK(m.climax_count == m.n_regions);
    for (int k = 0; k < m.n_sections; ++k) {
        if (m.sections[k].label != kSecClimax) continue;
        bool hit = false;
        for (int r = 0; r < m.n_regions; ++r) hit = hit || (m.regions[r].bar0 < m.sections[k].bar1 && m.regions[r].bar1 > m.sections[k].bar0);
        GW_CHECK_MSG(hit, "CLIMAX section %d has no region", k);
    }
    GW_CHECK(m.next_climax_bar(0) == m.regions[0].bar0);
}

// ---- T2 (A.2): low sample rate high band, seek tolerance of main-thread stalls --------------------------------------

// 8 kHz input: the analysis rate is 8 kHz, so the old fixed 4..10 kHz band collapsed to zero width. A 3.2 kHz tone
// burst on every beat (inside the guarded band, 2.8..3.84 kHz) must show up in the `high` frame feature.
GW_TEST(songmap_low_sr_8khz) {
    const int sr = 8000;
    const double bpm = 120.0;
    const int beat_n = static_cast<int>(60.0 / bpm * sr);
    Sig x;
    for (int k = 0; k < 40; ++k) {
        for (int i = 0; i < beat_n; ++i) {
            const double t = static_cast<double>(i) / sr;
            const double kick = 0.5 * std::sin(kPi2 * 60.0 * t) * std::exp(-t * 12.0);
            const double burst = i < beat_n / 4 ? 0.25 * std::sin(kPi2 * 3200.0 * t) * std::exp(-t * 15.0) : 0.0;
            x.push_back(static_cast<float>(kick + burst));
        }
    }
    SongMapBuilder b;
    analyze(b, x, sr);   // must finish without a crash; the map itself may or may not lock on such a short toy track
    const sm::SongMapWork* w = b.work();
    GW_CHECK(w != nullptr);
    if (!w) return;
    GW_CHECK_MSG(w->fr.n > 100, "%d frames", w->fr.n);
    float hmax = 0.0f;
    for (int i = 0; i < w->fr.n; ++i) hmax = std::max(hmax, w->fr.high[i]);
    GW_CHECK_MSG(hmax > 0.0f, "high feature is zero at 8 kHz");
}

namespace {

// 16 bars of 2 s (120 BPM): AWAKE, bars 8-11 POSSESSED, AWAKE again.
SongMap stall_map() {
    SongMap m;
    m.valid = true;
    m.duration_s = 32.0f;
    m.sample_rate = 44100;
    m.bpm = 120.0f;
    m.conf = 0.5f;
    m.locked = true;
    m.n_bars = 16;
    for (int i = 0; i <= 16; ++i) m.bar_t[i] = 2.0f * static_cast<float>(i);
    for (int i = 0; i < 16; ++i) m.bar_state[i] = static_cast<std::uint8_t>(i >= 8 && i < 12 ? 3 : 1);
    m.n_sections = 1;
    m.sections[0].bar0 = 0;
    m.sections[0].bar1 = 16;
    m.sections[0].t0 = 0.0f;
    m.sections[0].t1 = 32.0f;
    m.n_regions = 1;
    m.climax_count = 1;
    m.regions[0].bar0 = 8;
    m.regions[0].bar1 = 12;
    return m;
}

struct StallRig {
    Activation a;
    ActivationParams p;
    SongMapParams sm;
    float pos = 0.0f;
    int flashes = 0;
    float prev_flash = 0.0f;

    void step(float dt) {
        float bands[kBandCount];
        for (float& v : bands) v = 0.6f;
        const float lv[4] = {0.6f, 0.6f, 0.6f, 0.6f};
        a.step(bands, lv, dt, true, false, p, 0.5f, pos, 32.0f, &sm);
        if (a.out().flash > 0.0f && prev_flash <= 0.0f) ++flashes;
        prev_flash = a.out().flash;
        pos += dt;
    }
    void run_until(float t, float dt) {
        while (pos < t) step(dt);
    }
};

}  // namespace

// A 0.8 s jump of the playhead is a stalled main thread, not a seek: the plan state advances at the bar edge, the surge
// falls on its normal two-bar curve (no snap) and no flash fires. A 3 s jump is a seek: the surge snaps down in 0.15 s.
GW_TEST(activation_stall_is_not_a_seek) {
    const SongMap m = stall_map();
    const float dt = 1.0f / 60.0f;
    StallRig stall;
    stall.a.set_songmap(&m);
    stall.run_until(23.6f, dt);   // bar 11, the last POSSESSED bar
    GW_CHECK(stall.a.out().state == kPossessed && stall.a.out().surge > 0.99f);
    const int flashes = stall.flashes;
    stall.pos += 0.8f;            // stall: lands in bar 12 (AWAKE)
    for (int i = 0; i < 6; ++i) stall.step(dt);
    GW_CHECK_MSG(stall.a.out().state == kAwake, "state %d after a stall", stall.a.out().state);
    GW_CHECK_MSG(stall.a.out().surge > 0.9f, "surge %f snapped after a stall", stall.a.out().surge);
    GW_CHECK(stall.flashes == flashes);

    StallRig seek;
    seek.a.set_songmap(&m);
    seek.run_until(23.6f, dt);
    seek.pos += 3.0f;             // seek: bar 13
    for (int i = 0; i < 6; ++i) seek.step(dt);
    GW_CHECK_MSG(seek.a.out().state == kAwake, "state %d after a seek", seek.a.out().state);
    GW_CHECK_MSG(seek.a.out().surge < 0.5f, "surge %f did not snap after a seek", seek.a.out().surge);
    GW_CHECK(seek.flashes == flashes);
}

// ---- T3 (B.3): jump-gated smoothing keeps the drop's first bar ------------------------------------------------------

// A quiet break and then a hard drop: the smoothed intensity of the first drop bar stays at its raw value (the fixed
// [0.25 0.5 0.25] filter pulled it toward the break) and the first POSSESSED region starts exactly on that bar.
GW_TEST(songmap_drop_bar0_not_diluted) {
    Noise nz;
    Sig x;
    add_bars(x, nz, 120.0, 12, 0.3, false);
    add_bars(x, nz, 120.0, 16, 0.9, true);
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    const sm::BarStore& B = b.work()->bars;
    GW_CHECK(m.n_regions >= 1);
    int drop = 1;   // the largest upward step of the raw intensity
    for (int i = 1; i < m.n_bars; ++i)
        if (B.I[i] - B.I[i - 1] > B.I[drop] - B.I[drop - 1]) drop = i;
    GW_CHECK_MSG(B.I[drop] - B.I[drop - 1] > 1.0f, "step %.2f at bar %d", B.I[drop] - B.I[drop - 1], drop);
    GW_CHECK_MSG(std::fabs(B.Is[drop] - B.I[drop]) < 0.15f, "I %.3f Is %.3f at the drop bar %d", B.I[drop], B.Is[drop], drop);
    if (m.n_regions >= 1) GW_CHECK_MSG(m.regions[0].bar0 == drop, "region starts at bar %d, the drop is bar %d", m.regions[0].bar0, drop);
}

// ---- T4: runtime easing around a POSSESSED region ------------------------------------------------------------------

namespace {

// 16 bars of 2 s (120 BPM). Bars 8-11 POSSESSED, anticipation on bars 6-7. With `brk`, the bars after the region
// (12-15) are a BREAK section.
SongMap drop_map(bool brk) {
    SongMap m = stall_map();
    m.bar_anticip[6] = m.bar_anticip[7] = 0.8f;
    if (brk) {
        m.n_sections = 2;
        m.sections[0].bar1 = 12;
        m.sections[0].t1 = 24.0f;
        m.sections[1].bar0 = 12;
        m.sections[1].bar1 = 16;
        m.sections[1].t0 = 24.0f;
        m.sections[1].t1 = 32.0f;
        m.sections[1].label = kSecBreak;
    }
    return m;
}

struct DropRig {
    Activation a;
    ActivationParams p;
    SongMapParams sm;
    bool reduced = false;
    float pos = 0.0f;
    float prev = 0.0f;
    float max_step = 0.0f, max_flash = 0.0f, max_surge = 0.0f;

    void step(float dt) {
        float bands[kBandCount];
        for (float& v : bands) v = 0.6f;
        const float lv[4] = {0.6f, 0.6f, 0.6f, 0.6f};
        a.step(bands, lv, dt, true, reduced, p, 0.5f, pos, 32.0f, &sm);
        pos += dt;
    }
    // Runs to time t; records the largest per-frame surge step and flash seen from `from` on.
    void run(float t, float from = 0.0f) {
        const float dt = 1.0f / 60.0f;
        while (pos < t) {
            step(dt);
            const float s = a.out().surge;
            if (pos >= from) {
                max_step = std::max(max_step, std::fabs(s - prev));
                max_flash = std::max(max_flash, a.out().flash);
                max_surge = std::max(max_surge, s);
            }
            prev = s;
        }
    }
};

}  // namespace

GW_TEST(activation_prerise_before_drop) {
    const SongMap m = drop_map(false);
    DropRig r;
    r.a.set_songmap(&m);
    r.run(11.5f);   // more than 2 bars before the entry at 16 s
    GW_CHECK_MSG(r.a.out().surge == 0.0f, "surge %f before the build-up window", r.a.out().surge);
    r.run(14.0f, 11.5f);   // one bar before the entry
    GW_CHECK_MSG(r.a.out().surge > 0.1f && r.a.out().surge <= 0.2501f, "surge %f one bar before the drop", r.a.out().surge);
    r.run(15.98f, 14.0f);
    GW_CHECK_MSG(r.max_surge <= 0.2501f, "build-up reached %f", r.max_surge);
    GW_CHECK_MSG(r.max_flash == 0.0f, "flash %f before the downbeat", r.max_flash);
    GW_CHECK_MSG(r.max_step <= 0.05f, "build-up step %f", r.max_step);
    r.run(16.1f, 15.98f);
    GW_CHECK_MSG(r.max_flash > 0.5f, "no flash on the downbeat");
    r.run(18.0f, 16.1f);
    GW_CHECK_MSG(r.a.out().surge > 0.99f, "surge %f after the rise", r.a.out().surge);
    GW_CHECK_MSG(r.max_step <= 0.0501f, "rise step %f", r.max_step);

    DropRig rm;   // reduced motion: no build-up, no flash, no surge
    rm.reduced = true;
    rm.a.set_songmap(&m);
    rm.run(20.0f);
    GW_CHECK(rm.max_surge == 0.0f && rm.max_flash == 0.0f);
}

GW_TEST(activation_release_is_eased) {
    const SongMap m = drop_map(false);
    DropRig r;
    r.a.set_songmap(&m);
    r.run(23.9f, 18.0f);
    GW_CHECK(r.a.out().surge > 0.99f);
    r.max_step = 0.0f;
    r.run(25.0f, 23.9f);
    GW_CHECK_MSG(r.a.out().reveal_manifest > 0.45f, "reveal fell too fast: %f", r.a.out().reveal_manifest);   // fall tau 2 s (old 1 s: 0.29)
    r.run(26.0f, 25.0f);   // one bar after the region ended
    GW_CHECK_MSG(r.a.out().surge > 0.3f, "surge %f one bar after the region", r.a.out().surge);
    r.run(29.0f, 26.0f);   // 2.5 bars
    GW_CHECK_MSG(r.a.out().surge < 0.05f, "surge %f after 2.5 bars", r.a.out().surge);
    GW_CHECK_MSG(r.max_step <= 0.05f, "release step %f", r.max_step);
}

GW_TEST(activation_release_quick_into_break) {
    const SongMap m = drop_map(true);
    DropRig r;
    r.a.set_songmap(&m);
    r.run(23.9f, 18.0f);
    r.max_step = 0.0f;
    r.run(24.0f + 1.2f * 2.0f, 23.9f);
    GW_CHECK_MSG(r.a.out().surge < 0.1f, "surge %f 1.2 bars into the break", r.a.out().surge);
    r.run(30.0f, 26.4f);
    GW_CHECK_MSG(r.max_step <= 0.05f, "release step %f", r.max_step);
}

GW_TEST(activation_seek_and_reset_still_snap) {
    const SongMap m = drop_map(false);
    DropRig r;
    r.a.set_songmap(&m);
    r.run(20.0f);
    GW_CHECK(r.a.out().surge > 0.99f);
    r.pos = 28.3f;   // seek out of the region
    r.run(28.6f);
    GW_CHECK_MSG(r.a.out().surge < 0.05f, "surge %f 0.3 s after a seek", r.a.out().surge);
    DropRig s;
    s.a.set_songmap(&m);
    s.run(20.0f);
    s.a.reset();
    GW_CHECK(s.a.out().surge == 0.0f && s.a.out().reveal_awake == 0.0f && s.a.out().reveal_manifest == 0.0f);
}

// ---- T4b: POSSESSED is always entered from MANIFEST -------------------------------------------------------------

// A quiet verse straight into a hard drop (no build-up): the bars before every region are MANIFEST for at least
// manifest_lead_bars and manifest_lead_s, so the plan never steps AWAKE -> POSSESSED.
GW_TEST(songmap_manifest_before_possessed) {
    Noise nz;
    Sig x;
    add_bars(x, nz, 120.0, 12, 0.3, false);
    add_bars(x, nz, 120.0, 16, 0.9, true);
    add_bars(x, nz, 120.0, 8, 0.3, false);
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    const SongMapParams p;
    GW_CHECK(m.n_regions >= 1);
    for (int r = 0; r < m.n_regions; ++r) {
        const int a0 = m.regions[r].bar0;
        float t = 0.0f;
        int n = 0;
        for (int i = a0 - 1; i >= 0 && m.bar_state[i] == kManifest; --i, ++n) t += m.bar_t[i + 1] - m.bar_t[i];
        GW_CHECK_MSG(a0 == 0 || n >= p.manifest_lead_bars, "region %d at bar %d: %d MANIFEST bars before it", r, a0, n);
        GW_CHECK_MSG(a0 == 0 || n >= 4 || t >= p.manifest_lead_s - 1e-3f, "region %d: run-in %.2f s", r, t);
        const int b1 = m.regions[r].bar1;
        // the tail is MANIFEST unless the region falls into a quiet bar (the costume then leaves with the music)
        const bool quiet = b1 < m.n_bars && m.bar_i[b1 - 1] - m.bar_i[b1] >= p.quiet_drop;
        if (b1 < m.n_bars && !quiet)
            GW_CHECK_MSG(m.bar_state[b1] >= kManifest, "bar %d after region %d is state %d", b1, r, m.bar_state[b1]);
    }
}

// ---- review fixes 2026-12-04 ---------------------------------------------------------------------------------------

// A drop with no BUILD marked (anticipation 0 everywhere): the surge still pre-rises over the last 2 bars, to at
// most 60 % of surge_pre_max, with no flash and no step.
GW_TEST(activation_prerise_without_build) {
    SongMap m = drop_map(false);
    m.bar_anticip[6] = m.bar_anticip[7] = 0.0f;
    DropRig r;
    r.a.set_songmap(&m);
    r.run(11.5f);
    GW_CHECK_MSG(r.a.out().surge == 0.0f, "surge %f before the window", r.a.out().surge);
    r.run(15.9f, 11.5f);
    GW_CHECK_MSG(r.a.out().surge > 0.05f, "no pre-rise without a build: %f", r.a.out().surge);
    GW_CHECK_MSG(r.max_surge <= 0.6f * r.sm.surge_pre_max + 1e-3f, "fallback pre-rise %f", r.max_surge);
    GW_CHECK_MSG(r.max_flash == 0.0f && r.max_step <= 0.05f, "flash %f step %f", r.max_flash, r.max_step);
}

// A seek from the end of the build-up back to the quiet start drops the pre-rise at once.
GW_TEST(activation_seek_clears_prerise) {
    const SongMap m = drop_map(false);
    DropRig r;
    r.a.set_songmap(&m);
    r.run(15.5f);
    GW_CHECK(r.a.out().surge > 0.1f);
    r.pos = 2.0f;   // seek back
    r.step(1.0f / 60.0f);
    GW_CHECK_MSG(r.a.out().surge == 0.0f, "surge %f right after the seek", r.a.out().surge);
}

// A loud section that stops dead into a quiet one: the bar after the region is not held at MANIFEST.
GW_TEST(songmap_no_manifest_tail_into_quiet) {
    Noise nz;
    Sig x;
    add_bars(x, nz, 120.0, 12, 0.3, false);
    add_bars(x, nz, 120.0, 12, 0.9, true);
    add_bars(x, nz, 120.0, 12, 0.05, false);
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    const SongMapParams p;
    GW_CHECK(m.n_regions >= 1);
    for (int r = 0; r < m.n_regions; ++r) {
        const int b1 = m.regions[r].bar1;
        if (b1 >= m.n_bars || m.silent_bar[b1]) continue;
        if (m.bar_i[b1 - 1] - m.bar_i[b1] >= p.quiet_drop)
            GW_CHECK_MSG(m.bar_state[b1] < kManifest, "quiet bar %d after region %d held at state %d", b1, r, m.bar_state[b1]);
    }
}
