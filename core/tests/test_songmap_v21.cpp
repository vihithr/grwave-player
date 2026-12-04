// Phase 2e T1 (SongMap v2.1, A.1): plan_states keeps a short track's climax, never overlaps or double counts regions,
// and keeps sections / regions / the climax counter in sync. Synthetic tracks only (small kick + pad + lead generator).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "analysis/songmap.h"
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

bool analyze(SongMapBuilder& b, const Sig& x) {
    if (b.begin(kSr, static_cast<float>(x.size()) / kSr) < 0) return false;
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
    GW_CHECK_MSG(m.share > 0.0f && m.share <= 0.35f + 1e-3f, "share %.3f", m.share);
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
