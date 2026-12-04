// Song map, stage 3: per-bar features, robust z-scores and the intensity. Ported from the research prototype
// (bar_features, zf, intensity); new work.
#include <algorithm>
#include <cmath>

#include "analysis/songmap_internal.h"

namespace grwave {
namespace sm {

namespace {
constexpr int kPeakChunk = 8192;   // frames per quantum for the onset peak picking
constexpr int kBarChunk = 8;       // bars per quantum

double db(double x) { return 10.0 * std::log10(std::max(x, 1e-12)); }

// Median of v[0..n) using `tmp` (sorted in place). numpy convention: the mean of the two middle values when n is even.
double median_of(double* tmp, int n) {
    std::sort(tmp, tmp + n);
    return (n & 1) ? tmp[n / 2] : 0.5 * (tmp[n / 2 - 1] + tmp[n / 2]);
}

// Robust z: median and 1.4826 * MAD of the audible bars, sigma floored in physical units, clipped to +-3.
void robust_z(SongMapWork& w, const double* x, double floor, float* out) {
    const BarStore& b = w.bars;
    double* tmp = w.scratch.data();
    int m = 0;
    for (int i = 0; i < b.n; ++i)
        if (!b.silent[i]) tmp[m++] = x[i];
    if (m == 0) {
        for (int i = 0; i < b.n; ++i) out[i] = 0.0f;
        return;
    }
    const double med = median_of(tmp, m);
    m = 0;
    for (int i = 0; i < b.n; ++i)
        if (!b.silent[i]) tmp[m++] = std::fabs(x[i] - med);
    const double sig = std::max(1.4826 * median_of(tmp, m), floor);
    for (int i = 0; i < b.n; ++i) out[i] = static_cast<float>(std::min(3.0, std::max(-3.0, (x[i] - med) / sig)));
}
}  // namespace

// ---- onset peaks: local maxima of the onset envelope above its 2 s running mean + 0.5 sd -------------------------
bool onset_peaks_step(SongMapWork& w) {
    const int n = w.fr.n;
    const int win = std::max(1, static_cast<int>(2.0 * w.fps));
    if (w.cursor2 == 0) {
        if (w.cursor == 0) w.cs1[0] = w.cs2[0] = 0.0;
        const int e = std::min(n, w.cursor + kPeakChunk);
        for (int i = w.cursor; i < e; ++i) {
            w.cs1[i + 1] = w.cs1[i] + w.onset[i];
            w.cs2[i + 1] = w.cs2[i] + w.onset[i] * w.onset[i];
        }
        w.cursor = e;
        if (e < n) return false;
        w.cursor = 0;
        w.cursor2 = 1;
        return false;
    }
    const int e = std::min(n, w.cursor + kPeakChunk);
    for (int i = w.cursor; i < e; ++i) {
        bool pk = false;
        if (i >= 1 && i < n - 1) {
            const double* o = w.onset.data();
            if (o[i] > o[i - 1] && o[i] >= o[i + 1]) {
                const double mu = w.window_mean(w.cs1, win, i);
                const double var = std::max(w.window_mean(w.cs2, win, i) - mu * mu, 0.0);
                pk = o[i] > mu + 0.5 * std::sqrt(var);
            }
        }
        w.onset_peak[i] = pk ? 1 : 0;
    }
    w.cursor = e;
    return e >= n;
}

// ---- per-bar features ------------------------------------------------------------------------------------------
bool bar_features_step(SongMapWork& w) {
    BarStore& b = w.bars;
    const FrameStore& f = w.fr;
    const int n = f.n;
    const int e = std::min(b.n, w.cursor + kBarChunk);
    for (int i = w.cursor; i < e; ++i) {
        int hi = std::max(static_cast<int>(b.edges[i + 1] * w.fps), static_cast<int>(b.edges[i] * w.fps) + 1);
        hi = std::min(hi, n);
        const int lo = std::min(static_cast<int>(b.edges[i] * w.fps), hi - 1);
        const int cnt = hi - lo;
        double pw = 0.0, lw = 0.0, hg = 0.0, sd = 0.0, pk = 0.0, cw = 0.0, cs = 0.0;
        double ch[kChroma] = {};
        int ons = 0;
        for (int k = lo; k < hi; ++k) {
            pw += f.pow[k];
            lw += f.low[k];
            hg += f.high[k];
            sd += f.side[k];
            pk += f.peaks[k];
            const double wt = static_cast<double>(f.pow[k]) + 1e-12;
            cw += wt;
            cs += f.cent[k] * wt;
            ons += w.onset_peak[k];
            for (int c = 0; c < kChroma; ++c) ch[c] += f.chroma[static_cast<size_t>(k) * kChroma + c];
        }
        pw /= cnt; lw /= cnt; hg /= cnt; sd /= cnt; pk /= cnt;
        const double loud = db(pw);
        const double lowdb = db(lw);
        b.loud[i] = static_cast<float>(loud);
        b.low[i] = static_cast<float>(lowdb);
        b.lowshare[i] = static_cast<float>(lowdb - loud);
        b.high[i] = static_cast<float>(db(hg) - loud);
        b.cent[i] = static_cast<float>(std::log2(std::max(1.0, cs / cw)));
        b.dur[i] = static_cast<float>(b.edges[i + 1] - b.edges[i]);
        b.ons[i] = static_cast<float>(ons / std::max(static_cast<double>(b.dur[i]), 1e-3));
        b.width[i] = static_cast<float>(sd / (sd + pw + 1e-12));
        b.peaks[i] = static_cast<float>(pk);
        b.silent[i] = loud < w.p.silence_db;
        for (int c = 0; c < kChroma; ++c) b.chroma_n[i][c] = static_cast<float>(ch[c]);   // raw sums until the last quantum
    }
    w.cursor = e;
    if (e < b.n) return false;

    // chroma-derived features need the neighbouring bar and the global key vector
    double g[kChroma] = {};
    for (int i = 0; i < b.n; ++i)
        for (int c = 0; c < kChroma; ++c) g[c] += b.chroma_n[i][c];
    double gn = 0.0;
    for (int c = 0; c < kChroma; ++c) gn += g[c] * g[c];
    gn = std::sqrt(gn) + 1e-12;
    double prev[kChroma] = {};
    for (int i = 0; i < b.n; ++i) {
        double raw[kChroma], mx = 0.0, sum = 0.0, nrm = 0.0;
        for (int c = 0; c < kChroma; ++c) {
            raw[c] = b.chroma_n[i][c];
            mx = std::max(mx, raw[c]);
            sum += raw[c];
            nrm += raw[c] * raw[c];
        }
        mx += 1e-12;
        nrm = std::sqrt(nrm) + 1e-12;
        int active = 0;
        double ent = 0.0, dot_prev = 0.0, dot_g = 0.0;
        for (int c = 0; c < kChroma; ++c) {
            const double pr = raw[c] / (sum + 1e-12);
            ent -= pr * std::log(pr + 1e-12);
            const double cu = raw[c] / nrm;
            dot_prev += cu * prev[c];
            dot_g += cu * (g[c] / gn);
            if (raw[c] / mx >= 0.4) ++active;
        }
        b.pc_active[i] = static_cast<float>(active);
        b.entropy[i] = static_cast<float>(ent / std::log(12.0));
        b.hchange[i] = i == 0 ? 0.0f : static_cast<float>(1.0 - dot_prev);
        b.keydist[i] = static_cast<float>(1.0 - dot_g);
        for (int c = 0; c < kChroma; ++c) {
            prev[c] = raw[c] / nrm;
            b.chroma_n[i][c] = static_cast<float>(raw[c] / mx);
        }
    }
    return true;
}

// ---- intensity -------------------------------------------------------------------------------------------------
void intensity_step(SongMapWork& w) {
    const SongMapParams& p = w.p;
    BarStore& b = w.bars;
    const int n = b.n;
    double x[kSongMapMaxBars];
    const float* src[7] = {b.loud, b.low, b.high, b.cent, b.ons, b.width, b.peaks};   // order of SongMapParams::floor
    const float wt[7] = {p.w_loud, p.w_low, p.w_high, p.w_cent, p.w_ons, p.w_width, p.w_peaks};
    for (int k = 0; k < 7; ++k) {
        for (int i = 0; i < n; ++i) x[i] = src[k][i];
        robust_z(w, x, p.floor[k], b.z[k]);
    }
    for (int i = 0; i < n; ++i) x[i] = b.lowshare[i];
    robust_z(w, x, 2.5, b.z[kZLowshare]);
    for (int i = 0; i < n; ++i) x[i] = 0.5 * b.hchange[i] + 0.5 * b.keydist[i];
    robust_z(w, x, 0.03, b.z[kZTension]);
    for (int i = 0; i < n; ++i) {
        double v = p.w_acc * b.acc[i];
        for (int k = 0; k < 7; ++k) v += wt[k] * b.z[k][i];
        b.I[i] = b.silent[i] ? -3.0f : static_cast<float>(v);
    }
    // Jump-gated bilateral smoothing: a neighbour weighs smooth_nb * exp(-d^2 / (2 smooth_sigma^2)) where d is its
    // intensity step, so inside a section it is the old [0.25 0.5 0.25] and across a drop (d >= 1) it fades out and the
    // drop's first bar is not diluted by the break before it.
    const double inv2s2 = 1.0 / (2.0 * p.smooth_sigma * p.smooth_sigma);
    for (int i = 0; i < n; ++i) {
        double wsum = 0.5, sum = 0.5 * b.I[i];
        for (int j = i - 1; j <= i + 1; j += 2) {
            if (j < 0 || j >= n) continue;
            const double d = static_cast<double>(b.I[i]) - b.I[j];
            const double wj = p.smooth_nb * std::exp(-d * d * inv2s2);
            sum += wj * b.I[j];
            wsum += wj;
        }
        b.Is[i] = static_cast<float>(sum / wsum);
    }
}

}  // namespace sm
}  // namespace grwave
