// Phase 2d S3: the second half of the song map (segmentation, labels, plan, POSSESSED regions, safety ceiling) on
// synthetic tracks generated here (kick, tones, noise from a small xorshift, so the numbers differ slightly from the
// research prototype's numpy ones: the checks state design-level expectations, not exact values).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "analysis/songmap.h"
#include "analysis/songmap_internal.h"
#include "test.h"

using namespace grwave;
using namespace grwave_test;

namespace {

constexpr int kSr = 44100;
constexpr double kPi2 = 6.283185307179586;
constexpr double kBpm = 128.0;
constexpr double kBeat = 60.0 / kBpm;
constexpr double kBar = 4.0 * kBeat;

using Sig = std::vector<float>;

struct Rng {   // xorshift32, roughly unit-variance noise from the sum of four uniforms
    std::uint32_t s = 2463534242u;
    double uni() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (s >> 8) * (1.0 / 16777216.0);
    }
    double gauss() { return (uni() + uni() + uni() + uni() - 2.0) * 1.7320508; }
};

double tone_at(double freq, int harm, double t) {
    double v = 0.0;
    for (int h = 1; h <= harm; ++h) v += std::sin(kPi2 * freq * h * t) / h;
    return v;
}

struct BarOpts {
    bool kick_on = true, bass = true, pad = true, lead = false, hats = false, roll = false, riser = false;
    double gain = 1.0;
};

// n_bars of the 128 BPM pattern of the prototype's synth.py bars(): chords every two bars, a kick and a bass note
// per beat, optional lead, hats, a snare-roll that gets denser, and a noise riser.
void add_bars(Sig& out, Rng& rng, int n_bars, const BarOpts& o) {
    const int n = static_cast<int>(n_bars * kBar * kSr);
    std::vector<double> x(n, 0.0);
    const int beat_n = static_cast<int>(kBeat * kSr);
    static const double chords[4][3] = {{220.0, 261.6, 329.6}, {174.6, 220.0, 261.6}, {196.0, 246.9, 293.7}, {164.8, 207.7, 246.9}};
    for (int b = 0; b < n_bars; ++b) {
        const int s = static_cast<int>(b * kBar * kSr);
        const int e = std::min(n, static_cast<int>((b + 1) * kBar * kSr));
        const double* ch = chords[(b / 2) % 4];
        for (int i = s; i < e; ++i) {
            const double t = static_cast<double>(i - s) / kSr;
            if (o.pad) x[i] += 0.05 * (tone_at(ch[0], 3, t) + tone_at(ch[1], 3, t) + tone_at(ch[2], 3, t));
            if (o.lead) x[i] += 0.06 * (tone_at(2 * ch[0], 5, t) + tone_at(2 * ch[1], 5, t) + tone_at(2 * ch[2], 5, t));
        }
        for (int k = 0; k < 4; ++k) {
            const int bs = s + k * beat_n;
            const int m = std::min(beat_n, n - bs);
            if (o.kick_on && bs < n) {
                double ph = 0.0;
                for (int i = 0; i < m; ++i) {
                    const double t = static_cast<double>(i) / kSr;
                    ph += (50.0 + 90.0 * std::exp(-t * 30.0)) / kSr;
                    x[bs + i] += 0.6 * std::sin(kPi2 * ph) * std::exp(-t * 9.0);
                }
            }
            if (o.bass && bs < n)
                for (int i = 0; i < m; ++i) {
                    const double t = static_cast<double>(i) / kSr;
                    x[bs + i] += 0.15 * tone_at(ch[0] / 4, 2, t) * std::exp(-t * 3.0);
                }
            if (o.hats) {
                const int hs = bs + beat_n / 2;
                for (int i = 0; i < 2000 && hs + i < n; ++i) x[hs + i] += 0.08 * rng.gauss() * std::exp(-i / 300.0);
            }
        }
        if (o.roll) {
            const double prog = static_cast<double>(b) / std::max(1, n_bars - 1);
            const int div = prog < 0.25 ? 4 : prog < 0.5 ? 8 : prog < 0.75 ? 16 : 32;
            const int step = static_cast<int>(kBar * kSr / div);
            for (int j = 0; j < div; ++j) {
                const int hs = s + j * step;
                for (int i = 0; i < 1500 && hs + i < n; ++i)
                    x[hs + i] += (0.05 + 0.15 * prog) * rng.gauss() * std::exp(-i / 400.0);
            }
        }
    }
    if (o.riser) {   // noise through a one-pole high-pass whose cutoff sweeps 200 -> 8000 Hz, level 0.02 -> 0.25
        double px = 0.0, py = 0.0;
        for (int i = 0; i < n; ++i) {
            const double u = static_cast<double>(i) / std::max(1, n - 1);
            const double a = std::exp(-kPi2 * (200.0 + 7800.0 * u) / kSr);
            const double xi = rng.gauss();
            py = a * (py + xi - px);
            px = xi;
            x[i] += (0.02 + 0.23 * u) * py;
        }
    }
    for (int i = 0; i < n; ++i) out.push_back(static_cast<float>(x[i] * o.gain));
}

Sig bars_sig(Rng& rng, int n_bars, BarOpts o) {
    Sig s;
    add_bars(s, rng, n_bars, o);
    return s;
}

BarOpts opts(double gain, bool kick = true, bool bass = true, bool lead = false, bool hats = false, bool roll = false,
             bool riser = false) {
    BarOpts o;
    o.gain = gain; o.kick_on = kick; o.bass = bass; o.lead = lead; o.hats = hats; o.roll = roll; o.riser = riser;
    return o;
}

void append(Sig& a, const Sig& b) { a.insert(a.end(), b.begin(), b.end()); }

// 16 bars, 8 bars of breakdown, 8 bars of roll + riser, 16 bars of drop, 8 bars of outro: climax at bar 32 (60 s).
Sig riser_drop() {
    Rng r;
    Sig s;
    append(s, bars_sig(r, 16, opts(0.6)));
    append(s, bars_sig(r, 8, opts(0.6, false, false)));
    append(s, bars_sig(r, 8, opts(0.6, false, false, false, false, true, true)));
    append(s, bars_sig(r, 16, opts(0.9, true, true, true, true)));
    append(s, bars_sig(r, 8, opts(0.5)));
    return s;
}

Sig flat_sig() {
    Rng r;
    return bars_sig(r, 64, opts(0.7));
}

Sig two_climaxes_sig() {
    Rng r;
    Sig s;
    append(s, bars_sig(r, 16, opts(0.6)));
    append(s, bars_sig(r, 16, opts(0.9, true, true, true, true)));
    append(s, bars_sig(r, 8, opts(0.5, false, false)));
    append(s, bars_sig(r, 8, opts(0.6, false, false, false, false, true, true)));
    append(s, bars_sig(r, 16, opts(0.9, true, true, true, true)));
    append(s, bars_sig(r, 8, opts(0.5)));
    return s;
}

// One 4 dB louder section (bars 40..56) in a flat, compressed-looking track: no build, no drop.
Sig one_peak_sig() {
    Rng r;
    Sig s;
    append(s, bars_sig(r, 40, opts(0.5)));
    append(s, bars_sig(r, 16, opts(0.8, true, true, true, true)));
    append(s, bars_sig(r, 16, opts(0.5)));
    append(s, bars_sig(r, 8, opts(0.3)));
    return s;
}

// Classical crescendo: eight voices come in one per 14 s, the level rises 28 dB, brightening, a decay at the end.
Sig crescendo_sig() {
    const double dur = 150.0;
    const int n = static_cast<int>(dur * kSr);
    Sig x(n, 0.0f);
    static const double voices[8] = {130.8, 196.0, 261.6, 329.6, 392.0, 523.3, 659.3, 784.0};
    double ph1[8] = {}, ph3[8] = {};
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kSr;
        const double env = t < 135.0 ? std::pow(10.0, (-34.0 + 28.0 * std::pow(t / 135.0, 1.5)) / 20.0)
                                     : std::pow(10.0, -6.0 / 20.0) * std::exp(-(t - 135.0) / 3.0);
        double v = 0.0;
        for (int k = 0; k < 8; ++k) {
            const double on = std::min(1.0, std::max(0.0, (t - k * 14.0) / 4.0));
            const double vib = 1.0 + 0.004 * std::sin(kPi2 * (5.0 + 0.3 * k) * t);
            ph1[k] += voices[k] * vib / kSr;
            ph3[k] += 3.0 * voices[k] * vib / kSr;
            if (on > 0.0)
                v += on * std::sin(kPi2 * ph1[k]) * (1.0 + 0.3 * (t / dur) * k / 8.0) +
                     on * 0.4 * (t / dur) * std::sin(kPi2 * ph3[k]);
        }
        x[i] = static_cast<float>(0.25 * v * env);
    }
    return x;
}

// Steady 100 BPM for 20 s, 60 s of accelerando to 190 BPM with a slow level rise, then held. Kick on every beat, hat
// on every off-beat, a two-chord pad that changes every four beats.
Sig accelerando_sig() {
    Rng rng;
    const double dur = 125.0;
    const int n = static_cast<int>(dur * kSr);
    std::vector<double> x(n, 0.0);
    auto lerp = [](double t, double t0, double t1, double a, double b) {
        return t <= t0 ? a : t >= t1 ? b : a + (b - a) * (t - t0) / (t1 - t0);
    };
    double ph = 0.0;
    double next_k = 1.0, next_h = 0.5;   // the next beat and off-beat positions in beats
    static const double chords[2][3] = {{220.0, 261.6, 329.6}, {174.6, 220.0, 261.6}};
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kSr;
        const double bpm = t < 20.0 ? 100.0 : lerp(t, 20.0, 80.0, 100.0, 190.0);
        ph += bpm / 60.0 / kSr;
        const double* ch = chords[static_cast<int>(ph / 4.0) % 2];
        x[i] += 0.05 * (tone_at(ch[0], 3, t) + tone_at(ch[1], 3, t) + tone_at(ch[2], 3, t));
        if (ph >= next_k) {
            next_k += 1.0;
            const int m = std::min(static_cast<int>(0.25 * kSr), n - i);
            double kp = 0.0;
            for (int j = 0; j < m; ++j) {
                const double tj = static_cast<double>(j) / kSr;
                kp += (50.0 + 90.0 * std::exp(-tj * 30.0)) / kSr;
                x[i + j] += 0.6 * std::sin(kPi2 * kp) * std::exp(-tj * 9.0);
            }
        }
        if (ph >= next_h) {
            next_h += 1.0;
            for (int j = 0; j < 2000 && i + j < n; ++j) x[i + j] += 0.08 * rng.gauss() * std::exp(-j / 300.0);
        }
    }
    Sig out(n);
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kSr;
        double g = lerp(t, 20.0, 80.0, 0.45, 0.62);
        if (i >= n - 5 * kSr) g *= static_cast<double>(n - i) / (5.0 * kSr);
        out[i] = static_cast<float>(x[i] * g);
    }
    return out;
}

bool analyze(SongMapBuilder& b, const Sig& x, int chunk = kSongMapChunk) {
    if (b.begin(kSr, static_cast<float>(x.size()) / kSr) < 0) return false;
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
    return rc == 0 && b.result().valid;
}

int count_label(const SongMap& m, int label) {
    int c = 0;
    for (int i = 0; i < m.n_sections; ++i) c += m.sections[i].label == label;
    return c;
}

// Structural invariants every map must keep.
void check_invariants(const SongMap& m) {
    GW_CHECK(m.valid && m.n_bars > 0 && m.n_sections > 0);
    int at = 0;
    for (int i = 0; i < m.n_sections; ++i) {   // sections cover all bars exactly, in order
        GW_CHECK(m.sections[i].bar0 == at && m.sections[i].bar1 > at);
        GW_CHECK(m.sections[i].t0 == m.bar_t[at] && m.sections[i].t1 == m.bar_t[m.sections[i].bar1]);
        GW_CHECK_MSG(m.sections[i].bar1 - m.sections[i].bar0 <= 16, "section %d spans %d bars", i,
                     m.sections[i].bar1 - m.sections[i].bar0);
        at = m.sections[i].bar1;
    }
    GW_CHECK(at == m.n_bars);
    // regions never overlap and bar_state is POSSESSED exactly inside them (silent bars are dormant)
    int prev_end = 0;
    for (int r = 0; r < m.n_regions; ++r) {
        GW_CHECK(m.regions[r].bar0 >= prev_end && m.regions[r].bar1 > m.regions[r].bar0 && m.regions[r].bar1 <= m.n_bars);
        prev_end = m.regions[r].bar1;
    }
    for (int i = 0; i < m.n_bars; ++i) {
        bool in = false;
        for (int r = 0; r < m.n_regions; ++r) in = in || (i >= m.regions[r].bar0 && i < m.regions[r].bar1);
        GW_CHECK(in == (m.bar_state[i] == 3 && !m.silent_bar[i]));
        GW_CHECK(m.bar_state[i] <= 3);
    }
    // the ceiling drops whole weak regions; the strongest one stays whole, whatever its length
    GW_CHECK(m.share >= 0.0f && (m.share <= SongMapParams{}.ceiling + 1e-3f || m.n_regions == 1));
}

bool same_map(const SongMap& a, const SongMap& b) {
    if (a.n_bars != b.n_bars || a.n_sections != b.n_sections || a.n_regions != b.n_regions) return false;
    for (int i = 0; i < a.n_bars; ++i)
        if (a.bar_state[i] != b.bar_state[i] || a.bar_anticip[i] != b.bar_anticip[i] || a.bar_i[i] != b.bar_i[i]) return false;
    for (int i = 0; i < a.n_sections; ++i)
        if (a.sections[i].bar0 != b.sections[i].bar0 || a.sections[i].bar1 != b.sections[i].bar1 ||
            a.sections[i].label != b.sections[i].label)
            return false;
    for (int i = 0; i < a.n_regions; ++i)
        if (a.regions[i].bar0 != b.regions[i].bar0 || a.regions[i].bar1 != b.regions[i].bar1) return false;
    return a.share == b.share && a.bpm == b.bpm;
}

}  // namespace

GW_TEST(songmap_sections_riser_drop_and_flat_track) {
    const Sig x = riser_drop();
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    check_invariants(m);
    GW_CHECK_MSG(std::fabs(m.bpm - 128.0) / 128.0 < 0.015, "bpm %.2f", m.bpm);
    GW_CHECK(m.locked);
    GW_CHECK(count_label(m, kSecClimax) == 1 && m.climax_count == 1);
    int ci = -1;
    for (int i = 0; i < m.n_sections; ++i)
        if (m.sections[i].label == kSecClimax) ci = i;
    GW_CHECK(ci > 0);
    if (ci > 0) {
        const SongMapSection& c = m.sections[ci];
        GW_CHECK_MSG(std::fabs(c.t0 - 60.0f) < kBar, "climax starts at %.2f s", c.t0);
        GW_CHECK(m.sections[ci - 1].label == kSecBuild && m.sections[ci - 1].bar1 == c.bar0);   // the build ends at the drop
        GW_CHECK(m.n_regions == 1);
        if (m.n_regions == 1) {
            GW_CHECK_MSG(std::abs(m.regions[0].bar0 - c.bar0) <= 1, "region at bar %d, climax at %d", m.regions[0].bar0, c.bar0);
            GW_CHECK(m.regions[0].bar1 - m.regions[0].bar0 >= 8);
        }
    }
    GW_CHECK(m.share > 0.0f && m.share <= 0.35f);

    // Flat track: every track still gets one possession (owner decision 2026-12-05), the most likely section;
    // apart from that one run (MANIFEST in, POSSESSED, MANIFEST out) nothing but the intro / outro changes.
    SongMapBuilder f;
    GW_CHECK(analyze(f, flat_sig()));
    const SongMap& fm = f.result();
    check_invariants(fm);
    GW_CHECK(count_label(fm, kSecClimax) == 1 && fm.n_regions == 1 && fm.share > 0.0f);
    int changes = 0;
    for (int i = 6; i + 1 < fm.n_bars; ++i) changes += fm.bar_state[i] != fm.bar_state[i + 1];
    GW_CHECK_MSG(changes <= 4, "%d state changes after the intro", changes);
}

GW_TEST(songmap_sections_two_climaxes_and_crescendo) {
    SongMapBuilder b;
    GW_CHECK(analyze(b, two_climaxes_sig()));
    const SongMap& m = b.result();
    check_invariants(m);
    GW_CHECK_MSG(count_label(m, kSecClimax) == 2, "%d climaxes", count_label(m, kSecClimax));
    GW_CHECK_MSG(m.n_regions == 2, "%d regions", m.n_regions);
    GW_CHECK(m.share <= SongMapParams{}.ceiling);

    // Crescendo route: the loudest section at the end, no step in front of it. Locked or not, the climax sits in the
    // last 30 s of the 150 s track.
    SongMapBuilder c;
    GW_CHECK(analyze(c, crescendo_sig()));
    const SongMap& cm = c.result();
    check_invariants(cm);
    bool late = false;
    for (int i = 0; i < cm.n_sections; ++i)
        if (cm.sections[i].label == kSecClimax && cm.sections[i].t0 >= 120.0f - 2.0f) late = true;   // one bar of grid slack
    GW_CHECK(late);
    GW_CHECK(cm.n_regions >= 1);
}

GW_TEST(songmap_sections_one_peak_guarantee_and_accelerando) {
    const Sig x = one_peak_sig();
    SongMapBuilder b;
    GW_CHECK(analyze(b, x));
    const SongMap& m = b.result();
    check_invariants(m);
    GW_CHECK_MSG(m.n_regions == 1, "%d regions", m.n_regions);
    if (m.n_regions == 1) {
        const int peak_bar = m.bar_at(40 * static_cast<float>(kBar));   // the loud section starts at 75 s
        GW_CHECK_MSG(std::abs(m.regions[0].bar0 - peak_bar) <= 1, "region at bar %d, peak at %d", m.regions[0].bar0, peak_bar);
    }
    // The same track with the peak rule off (see the report for which route then fires on this signal).
    SongMapParams p;
    p.peak_on = false;
    SongMapBuilder off;
    off.set_params(p);
    GW_CHECK(analyze(off, x));
    check_invariants(off.result());

    // Accelerando: a BUILD over the accelerating minutes (20..80 s) with the CLIMAX right behind it.
    SongMapBuilder a;
    GW_CHECK(analyze(a, accelerando_sig()));
    const SongMap& am = a.result();
    check_invariants(am);
    bool build_over_accel = false, climax_after = false;
    for (int i = 0; i < am.n_sections; ++i) {
        const SongMapSection& s = am.sections[i];
        if (s.label == kSecBuild && s.t1 > 20.0f && s.t0 < 80.0f) {
            build_over_accel = true;
            for (int j = i + 1; j < am.n_sections; ++j)
                if (am.sections[j].label == kSecClimax) climax_after = true;
        }
    }
    GW_CHECK(build_over_accel && climax_after);
}

GW_TEST(songmap_sections_ceiling_determinism_and_chunk_invariance) {
    // Four loud halves of 8 bars after quiet halves: unconstrained, the climaxes would take about half of the track.
    Rng r;
    Sig x;
    for (int k = 0; k < 5; ++k) {
        append(x, bars_sig(r, 8, opts(0.4, true, true, false, false)));
        append(x, bars_sig(r, 8, opts(0.9, true, true, true, true)));
    }
    SongMapParams wide;
    wide.ceiling = 1.0f;
    SongMapBuilder free_run;
    free_run.set_params(wide);
    GW_CHECK(analyze(free_run, x));
    SongMapBuilder capped;
    GW_CHECK(analyze(capped, x));
    check_invariants(capped.result());
    SongMapBuilder cut;
    SongMapParams narrow;
    narrow.ceiling = 0.35f;   // the mechanism: whole weak regions are dropped, none is shortened
    cut.set_params(narrow);
    GW_CHECK(analyze(cut, x));
    GW_CHECK_MSG(free_run.result().share > 0.35f, "unconstrained share %.3f", free_run.result().share);
    GW_CHECK_MSG(cut.result().share <= 0.35f && cut.result().n_regions >= 1, "capped share %.3f", cut.result().share);
    // a kept region is as long as in the unconstrained map (no possession is cut short)
    for (int i = 0; i < cut.result().n_regions; ++i) {
        const SongMapRegion& cr = cut.result().regions[i];
        bool same = false;
        for (int j = 0; j < free_run.result().n_regions; ++j)
            same = same || (free_run.result().regions[j].bar0 == cr.bar0 && free_run.result().regions[j].bar1 == cr.bar1);
        GW_CHECK_MSG(same, "region %d..%d was shortened", cr.bar0, cr.bar1);
    }

    // Determinism and chunk-size invariance of the final map.
    SongMapBuilder again;
    GW_CHECK(analyze(again, x));
    GW_CHECK(same_map(capped.result(), again.result()));
    SongMapBuilder small;
    GW_CHECK(analyze(small, x, 777));
    GW_CHECK(same_map(capped.result(), small.result()));
    // The whole map step by step with one unit per call gives the same map (resumable stages).
    SongMapBuilder slow;
    GW_CHECK(slow.begin(kSr, static_cast<float>(x.size()) / kSr) == 0);
    for (size_t pos = 0; pos < x.size();) {
        const int m = static_cast<int>(std::min<size_t>(kSongMapChunk, x.size() - pos));
        std::memcpy(slow.buffer(0), x.data() + pos, sizeof(float) * m);
        std::memcpy(slow.buffer(1), x.data() + pos, sizeof(float) * m);
        slow.feed(m);
        pos += m;
    }
    int rc = 1;
    for (int guard = 0; rc > 0 && guard < 1000000; ++guard) rc = slow.step(1);
    GW_CHECK(rc == 0 && same_map(capped.result(), slow.result()));

    // A track with too little music stays invalid and finishes.
    Rng r2;
    SongMapBuilder shorty;
    GW_CHECK(!analyze(shorty, bars_sig(r2, 4, opts(0.6))));
    GW_CHECK(shorty.state() == kSongMapDone && !shorty.result().valid);
}
