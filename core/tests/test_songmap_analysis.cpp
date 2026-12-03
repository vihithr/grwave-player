// Phase 2d S2: the first half of the song map analysis on synthetic signals: tempo, DP beat phase, chroma, robust
// z-score floors, chunk-size invariance, allocation after begin(), and the rate trend (accelerando).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "analysis/songmap.h"
#include "analysis/songmap_internal.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

constexpr double kTwoPi = 6.283185307179586;

struct Clicks {
    std::vector<float> x;
    std::vector<double> t;   // click times, seconds
};

// Click track: a decaying 1.8 kHz burst per beat, a 120 Hz thump on every fourth. The tempo moves linearly from bpm0 to
// bpm1 over the track. `wobble_db` alternates the gain by +-wobble_db / 2 every second.
Clicks make_clicks(double bpm0, double bpm1, double dur, int sr, double wobble_db = 0.0, double tone = 0.0,
                   double click_gain = 1.0) {
    Clicks c;
    const int n = static_cast<int>(dur * sr);
    c.x.assign(n, 0.0f);
    // `tone` adds a steady 440 Hz tone, `click_gain` scales the clicks (the wobble test wants the tone to carry the level).
    for (int i = 0; i < n && tone > 0.0; ++i) c.x[i] = static_cast<float>(tone * std::sin(kTwoPi * 440.0 * i / sr));
    double t = 0.25;
    int k = 0;
    while (t < dur - 0.1) {
        c.t.push_back(t);
        const int i0 = static_cast<int>(t * sr);
        const double f = (k % 4 == 0) ? 120.0 : 1800.0;
        const double amp = click_gain * ((k % 4 == 0) ? 0.8 : 0.5);
        for (int i = 0; i < 2000 && i0 + i < n; ++i) {
            const double s = static_cast<double>(i) / sr;
            c.x[i0 + i] += static_cast<float>(amp * std::sin(kTwoPi * f * s) * std::exp(-60.0 * s));
        }
        const double bpm = bpm0 + (bpm1 - bpm0) * t / dur;
        t += 60.0 / bpm;
        ++k;
    }
    if (wobble_db != 0.0) {
        for (int i = 0; i < n; ++i) {
            const int sec = i / sr;
            const double g = (sec & 1) ? 0.5 * wobble_db : -0.5 * wobble_db;
            c.x[i] *= static_cast<float>(std::pow(10.0, g / 20.0));
        }
    }
    return c;
}

// Feeds `x` (both channels) in chunks of `chunk` frames and steps to the end. Returns the last step() result.
int run(SongMapBuilder& b, const std::vector<float>& x, int rate, int chunk) {
    if (b.begin(rate, static_cast<float>(x.size()) / static_cast<float>(rate)) < 0) return -100;
    const int n = static_cast<int>(x.size());
    for (int pos = 0; pos < n;) {
        const int m = std::min(chunk, n - pos);
        std::memcpy(b.buffer(0), x.data() + pos, sizeof(float) * m);
        std::memcpy(b.buffer(1), x.data() + pos, sizeof(float) * m);
        b.feed(m);
        pos += m;
    }
    int rc = 1;
    for (int guard = 0; rc > 0 && guard < 100000; ++guard) rc = b.step(8);
    return rc;
}

bool same_bits(const std::vector<float>& a, const std::vector<float>& b, int n) {
    return std::memcmp(a.data(), b.data(), sizeof(float) * n) == 0;
}

}  // namespace

GW_TEST(songmap_analysis_tempo_beat_phase_and_chroma) {
    // Tempo of a click track (the search window is 78..185 BPM with a 125 BPM prior, so 174 BPM may come out as 87).
    const double bpms[3] = {90.0, 128.0, 174.0};
    for (int i = 0; i < 3; ++i) {
        const Clicks c = make_clicks(bpms[i], bpms[i], 30.0, 44100);
        SongMapBuilder b;
        GW_CHECK(run(b, c.x, 44100, kSongMapChunk) == 0);
        const sm::SongMapWork* w = b.work();
        const double e1 = std::fabs(w->bpm - bpms[i]) / bpms[i];
        const double e2 = std::fabs(w->bpm - 0.5 * bpms[i]) / (0.5 * bpms[i]);
        GW_CHECK_MSG(e1 < 0.01 || (i == 2 && e2 < 0.01), "bpm %.2f for %.0f", w->bpm, bpms[i]);
        GW_CHECK(w->conf > 0.3);
        GW_CHECK(b.result().n_bars > 3 && b.result().bar_t[0] == 0.0f);
        if (i == 2) continue;
        // DP beat phase: the beats sit on the click grid to within one frame (after the constant analysis latency).
        std::vector<double> d;
        for (int k = 0; k < w->n_beats; ++k) {
            double best = 1e9;
            for (double t : c.t) {
                const double v = w->beats[k] - t * w->fps;
                if (std::fabs(v) < std::fabs(best)) best = v;
            }
            d.push_back(best);
        }
        std::vector<double> s = d;
        std::sort(s.begin(), s.end());
        const double med = s[s.size() / 2];
        int ok = 0;
        for (double v : d)
            if (std::fabs(v - med) < 1.0) ++ok;
        GW_CHECK_MSG(ok >= 0.9 * static_cast<double>(d.size()), "%d of %d beats within one frame", ok, static_cast<int>(d.size()));
        GW_CHECK(std::abs(w->n_beats - static_cast<int>(c.t.size())) <= 2);
    }
    // Chroma of a 440 Hz tone peaks at pitch class A (9), at 44.1 kHz (decimated) and 22.05 kHz.
    const int rates[2] = {44100, 22050};
    for (int r = 0; r < 2; ++r) {
        std::vector<float> tone(rates[r] * 8);
        for (size_t i = 0; i < tone.size(); ++i) tone[i] = static_cast<float>(0.5 * std::sin(kTwoPi * 440.0 * i / rates[r]));
        SongMapBuilder b;
        run(b, tone, rates[r], 4096);
        const sm::FrameStore& f = b.work()->fr;
        GW_CHECK(f.n > 50);
        const float* ch = &f.chroma[static_cast<size_t>(20) * sm::kChroma];
        int arg = 0;
        for (int k = 1; k < sm::kChroma; ++k)
            if (ch[k] > ch[arg]) arg = k;
        GW_CHECK(arg == 9);
        float rest = 0.0f;
        for (int k = 0; k < sm::kChroma; ++k)
            if (k != 9) rest = std::max(rest, ch[k]);
        GW_CHECK(rest < 0.2f * ch[9]);
    }
}

GW_TEST(songmap_analysis_chunk_invariance_and_no_allocation) {
    const Clicks c = make_clicks(120.0, 120.0, 20.0, 44100);
    const int chunks[3] = {1, 777, kSongMapChunk};
    static SongMapBuilder b0, b1, b2;
    SongMapBuilder* bs[3] = {&b0, &b1, &b2};
    for (int i = 0; i < 3; ++i) GW_CHECK(run(*bs[i], c.x, 44100, chunks[i]) == 0);
    const sm::SongMapWork& a = *b0.work();
    for (int i = 1; i < 3; ++i) {
        const sm::SongMapWork& w = *bs[i]->work();
        GW_CHECK(w.fr.n == a.fr.n && w.fr.n > 100);
        const int n = a.fr.n;
        GW_CHECK(same_bits(w.fr.pow, a.fr.pow, n) && same_bits(w.fr.side, a.fr.side, n));
        GW_CHECK(same_bits(w.fr.low, a.fr.low, n) && same_bits(w.fr.high, a.fr.high, n));
        GW_CHECK(same_bits(w.fr.cent, a.fr.cent, n) && same_bits(w.fr.flux, a.fr.flux, n));
        GW_CHECK(same_bits(w.fr.lflux, a.fr.lflux, n) && same_bits(w.fr.peaks, a.fr.peaks, n));
        GW_CHECK(same_bits(w.fr.height, a.fr.height, n) && same_bits(w.fr.chroma, a.fr.chroma, n * sm::kChroma));
        GW_CHECK(w.bpm == a.bpm && w.n_beats == a.n_beats && w.bars.n == a.bars.n);
        GW_CHECK(std::memcmp(w.bars.edges, a.bars.edges, sizeof(double) * (a.bars.n + 1)) == 0);
        GW_CHECK(std::memcmp(w.bars.I, a.bars.I, sizeof(float) * a.bars.n) == 0);
    }
    // No heap allocation between begin() and the end of the analysis.
    SongMapBuilder b;
    GW_CHECK(b.begin(44100, static_cast<float>(c.x.size()) / 44100.0f) == 0);
    const long long before = allocation_count();
    for (size_t pos = 0; pos < c.x.size(); pos += kSongMapChunk) {
        const int m = static_cast<int>(std::min<size_t>(kSongMapChunk, c.x.size() - pos));
        std::memcpy(b.buffer(0), c.x.data() + pos, sizeof(float) * m);
        std::memcpy(b.buffer(1), c.x.data() + pos, sizeof(float) * m);
        b.feed(m);
    }
    int rc = 1;
    while (rc > 0) rc = b.step(4);
    GW_CHECK(rc == 0);
    GW_CHECK(allocation_count() == before);
}

GW_TEST(songmap_analysis_robust_z_floors_and_rate_trend) {
    // A 0.5 dB loudness wobble stays inside the sigma floor: |z_loud| < 0.3 on every bar.
    {
        const Clicks c = make_clicks(128.0, 128.0, 40.0, 44100, 0.5, 0.3, 0.05);
        SongMapBuilder b;
        GW_CHECK(run(b, c.x, 44100, kSongMapChunk) == 0);
        const sm::BarStore& bs = b.work()->bars;
        GW_CHECK(bs.n > 10);
        float worst = 0.0f;
        for (int i = 0; i < bs.n; ++i) worst = std::max(worst, std::fabs(bs.z[sm::kZLoud][i]));
        GW_CHECK_MSG(worst < 0.3f, "worst |z_loud| %.3f", static_cast<double>(worst));
    }
    // Rate trend: a click track that speeds up rises, a steady one stays near zero.
    {
        const Clicks acc = make_clicks(90.0, 160.0, 90.0, 44100);
        const Clicks flat = make_clicks(120.0, 120.0, 90.0, 44100);
        SongMapBuilder b1, b2;
        GW_CHECK(run(b1, acc.x, 44100, kSongMapChunk) == 0);
        GW_CHECK(run(b2, flat.x, 44100, kSongMapChunk) == 0);
        const sm::SongMapWork& wa = *b1.work();
        const sm::SongMapWork& wf = *b2.work();
        GW_CHECK(wa.n_rt > 10 && wf.n_rt > 10);
        double sa = 0.0, sf = 0.0;
        for (int i = 0; i < wa.n_rt; ++i) sa += wa.rt_d[i];
        for (int i = 0; i < wf.n_rt; ++i) sf += std::fabs(wf.rt_d[i]);
        sa /= wa.n_rt;
        sf /= wf.n_rt;
        GW_CHECK_MSG(sa > 0.05, "accelerando mean d %.4f", sa);
        GW_CHECK_MSG(sf < 0.02, "steady mean |d| %.4f", sf);
        float amax = 0.0f, fmax = 0.0f;
        for (int i = 0; i < wa.bars.n; ++i) amax = std::max(amax, wa.bars.acc[i]);
        for (int i = 0; i < wf.bars.n; ++i) fmax = std::max(fmax, wf.bars.acc[i]);
        GW_CHECK_MSG(amax > 0.5f && fmax < 0.05f, "acc max %.3f vs steady %.3f", static_cast<double>(amax), static_cast<double>(fmax));
    }
}
