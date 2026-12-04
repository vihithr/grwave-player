// Song map, stage 2: rhythm. Onset envelope, global tempo (autocorrelation), DP beat tracker, downbeat phase and
// bar edges, the accelerando (rate trend) and its per-bar value. Ported from the research prototype; new work.
#include <algorithm>
#include <cmath>

#include "analysis/songmap_internal.h"

namespace grwave {
namespace sm {

namespace {
constexpr int kOnsetChunk = 8192;    // frames per quantum for the cheap passes
constexpr int kAcfLags = 16;         // autocorrelation lags per quantum
constexpr int kDpChunk = 2000;       // frames per DP quantum
constexpr int kRtStarts = 2;         // rate-trend window pairs per quantum

// numpy 'same' convolution with a uniform kernel of w taps covers [i - w/2, i + (w - 1) - w/2], zero padded;
// `cs` holds prefix sums (cs[k] = sum of the first k values).
double window_sum(const std::vector<double>& cs, int n, int w, int i) {
    const int lo = std::max(0, i - w / 2);
    const int hi = std::min(n - 1, i + (w - 1) - w / 2);
    return cs[hi + 1] - cs[lo];
}
}  // namespace

// ---- onset envelope: flux minus its one-second moving mean, rectified ------------------------------------------
bool onset_step(SongMapWork& w) {
    const int n = w.fr.n;
    const int win = std::max(1, static_cast<int>(std::nearbyint(w.fps)));
    if (w.cursor2 == 0) {
        if (w.cursor == 0) w.cs1[0] = 0.0;
        const int e = std::min(n, w.cursor + kOnsetChunk);
        for (int i = w.cursor; i < e; ++i) w.cs1[i + 1] = w.cs1[i] + w.fr.flux[i];
        w.cursor = e;
        if (e < n) return false;
        w.cursor = 0;
        w.cursor2 = 1;
        return n == 0;
    }
    const int e = std::min(n, w.cursor + kOnsetChunk);
    for (int i = w.cursor; i < e; ++i) {
        const double mean = window_sum(w.cs1, n, win, i) / win;
        w.onset[i] = std::max(0.0, static_cast<double>(w.fr.flux[i]) - mean);
    }
    w.cursor = e;
    return e >= n;
}

// ---- tempo -----------------------------------------------------------------------------------------------------
// shortcut: the autocorrelation is a direct sum over the few lags the tempo search reads (about 2 * lag_hi), not an
// FFT; fine while the search range stays 78..185 BPM, switch to an FFT if the range is widened a lot.
bool tempo_acf_step(SongMapWork& w) {
    const int n = w.fr.n;
    double* x = w.cs2.data();
    if (w.cursor == 0) {
        double mean = 0.0;
        for (int i = 0; i < n; ++i) mean += w.onset[i];
        mean /= n;
        for (int i = 0; i < n; ++i) x[i] = w.onset[i] - mean;
    }
    const int e = std::min(w.acf_n, w.cursor + kAcfLags);
    for (int k = w.cursor; k < e; ++k) {
        double s = 0.0;
        for (int i = 0; i + k < n; ++i) s += x[i] * x[i + k];
        w.acf[k] = s;
    }
    w.cursor = e;
    return e >= w.acf_n;
}

void tempo_pick(SongMapWork& w) {
    const SongMapParams& p = w.p;
    const double r0 = w.acf[0] + 1e-12;
    for (int k = 0; k < w.acf_n; ++k) w.acf[k] /= r0;
    const int n = w.fr.n;
    double best = -1e300;
    int bj = 0;
    double sc_prev = 0.0, sc_best = 0.0, sc_next = 0.0;
    const int nl = w.lag_hi - w.lag_lo + 1;
    // score(l) * prior(l) argmax, first maximum wins
    auto score = [&](int l) {
        double s = w.acf[l];
        if (2 * l < n && 2 * l < w.acf_n) s += 0.5 * w.acf[2 * l];
        if (l >= 2) s += 0.25 * w.acf[l / 2];
        return s;
    };
    for (int j = 0; j < nl; ++j) {
        const int l = w.lag_lo + j;
        const double bpm = 60.0 * w.fps / l;
        const double lg = std::log2(bpm / p.tempo_prior_bpm) / p.tempo_prior_oct;
        const double v = score(l) * std::exp(-0.5 * lg * lg);
        if (v > best) {
            best = v;
            bj = j;
        }
    }
    double lag = w.lag_lo + bj;
    if (bj > 0 && bj < nl - 1) {
        sc_prev = score(w.lag_lo + bj - 1);
        sc_best = score(w.lag_lo + bj);
        sc_next = score(w.lag_lo + bj + 1);
        const double den = sc_prev - 2.0 * sc_best + sc_next;
        if (std::fabs(den) > 1e-12) lag += 0.5 * (sc_prev - sc_next) / den;
    }
    w.lag = lag;
    w.bpm = 60.0 * w.fps / lag;
    const int ri = std::min(w.acf_n - 1, std::max(0, static_cast<int>(std::nearbyint(lag))));
    w.conf = w.acf[ri];
}

// ---- beats: Ellis-style dynamic programming --------------------------------------------------------------------
bool beats_dp_step(SongMapWork& w) {
    const int n = w.fr.n;
    const double* o = w.onset.data();
    if (w.cursor == 0) {
        double mean = 0.0, var = 0.0;
        for (int i = 0; i < n; ++i) mean += o[i];
        mean /= n;
        for (int i = 0; i < n; ++i) var += (o[i] - mean) * (o[i] - mean);
        w.dp_inv_std = 1.0 / (std::sqrt(var / n) + 1e-12);
        w.dp_lo = std::max(1, static_cast<int>(std::nearbyint(w.lag / 2.0)));
        w.dp_hi = std::max(w.dp_lo, static_cast<int>(std::nearbyint(2.0 * w.lag)));
        for (int off = w.dp_lo; off <= w.dp_hi; ++off) {
            const double l = std::log(off / w.lag);
            w.dp_pen[off - w.dp_lo] = -w.p.dp_alpha * l * l;
        }
    }
    const int e = std::min(n, w.cursor + kDpChunk);
    for (int t = w.cursor; t < e; ++t) {
        const double on = o[t] * w.dp_inv_std;
        w.dp_c[t] = on;
        w.dp_p[t] = -1;
        if (t < w.dp_lo) continue;
        const int top = std::min(w.dp_hi, t);
        double best = -1e300;
        int bo = -1;
        for (int off = w.dp_lo; off <= top; ++off) {
            const double cand = w.dp_c[t - off] + w.dp_pen[off - w.dp_lo];
            if (cand > best) {
                best = cand;
                bo = off;
            }
        }
        if (bo >= 0 && best > 0.0) {
            w.dp_c[t] = on + best;
            w.dp_p[t] = t - bo;
        }
    }
    w.cursor = e;
    return e >= n;
}

// Backtrace, downbeat phase (low-band onsets plus chroma change on the bar's first beat) and the bar edges.
int bars_from_beats_step(SongMapWork& w) {
    const int n = w.fr.n;
    const double fps = w.fps;
    // backtrace from the best frame of the last beat period
    const int tail = std::max(1, std::min(n, static_cast<int>(std::nearbyint(w.lag))));
    int t = n - tail;
    for (int i = n - tail + 1; i < n; ++i)
        if (w.dp_c[i] > w.dp_c[t]) t = i;
    int nb = 0;
    while (t >= 0 && nb < static_cast<int>(w.beats.size())) {
        w.beats[nb++] = t;
        t = w.dp_p[t];
    }
    std::reverse(w.beats.begin(), w.beats.begin() + nb);
    w.n_beats = nb;

    // per-beat accent (low-band flux around the beat) and chroma change since the previous beat
    double* acc = w.cs1.data();
    double* chg = w.cs2.data();
    const int period = static_cast<int>(w.lag);
    const int half_w = std::max(1, static_cast<int>(std::nearbyint(0.05 * w.fps)));   // accent window: +-50 ms
    double prev[kChroma] = {}, prev_norm = 0.0;
    for (int i = 0; i < nb; ++i) {
        const int b = w.beats[i];
        double a = 0.0;
        for (int k = std::max(0, b - half_w); k <= std::min(n - 1, b + half_w); ++k) a += w.fr.lflux[k];
        acc[i] = a;
        const int en = std::max(i + 1 < nb ? w.beats[i + 1] : std::min(n, b + period), b + 1);
        double cur[kChroma] = {};
        for (int k = b; k < std::min(en, n); ++k)
            for (int c = 0; c < kChroma; ++c) cur[c] += w.fr.chroma[static_cast<size_t>(k) * kChroma + c];
        double nrm = 0.0;
        for (int c = 0; c < kChroma; ++c) nrm += cur[c] * cur[c];
        nrm = std::sqrt(nrm) + 1e-12;
        double cosv = 1.0;
        if (i > 0) {
            double dot = 0.0;
            for (int c = 0; c < kChroma; ++c) dot += cur[c] * prev[c];
            cosv = dot / (nrm * prev_norm);
        }
        chg[i] = 1.0 - cosv;
        for (int c = 0; c < kChroma; ++c) prev[c] = cur[c];
        prev_norm = nrm;
    }
    auto mean_std = [nb](const double* v, double& m, double& sd) {
        m = 0.0;
        for (int i = 0; i < nb; ++i) m += v[i];
        m /= nb;
        double s = 0.0;
        for (int i = 0; i < nb; ++i) s += (v[i] - m) * (v[i] - m);
        sd = std::sqrt(s / nb);
    };
    double ma, sa, mc, sc;
    mean_std(acc, ma, sa);
    mean_std(chg, mc, sc);
    for (int i = 0; i < nb; ++i) w.dp_c[i] = (acc[i] - ma) / (sa + 1e-12) + 0.7 * (chg[i] - mc) / (sc + 1e-12);
    int phase = 0;
    double best = -1e300;
    for (int ph = 0; ph < 4; ++ph) {
        double s = 0.0;
        int cnt = 0;
        for (int i = ph; i < nb; i += 4, ++cnt) s += w.dp_c[i];
        const double m = cnt ? s / cnt : -9.0;
        if (m > best) {
            best = m;
            phase = ph;
        }
    }
    w.phase = phase;

    // bar edges from every fourth beat
    double* ed = w.bars.edges;
    constexpr int kCap = kSongMapMaxBars + 1;
    int ne = 0;
    const int m = nb > phase ? (nb - phase + 3) / 4 : 0;
    const int off = (m > 0 && w.beats[phase] / fps > 0.3) ? 1 : 0;   // a first downbeat after 0.3 s gets an edge at 0
    if (off + m + 2 > kCap) return -3;
    for (int i = 0; i < m; ++i) ed[off + i] = w.beats[phase + 4 * i] / fps;
    ed[0] = 0.0;                    // otherwise the first downbeat itself moves to 0
    ne = std::max(1, off + m);
    int keep = 0;
    for (int i = 0; i < ne; ++i)
        if (ed[i] < w.dur_s) ed[keep++] = ed[i];
    ne = std::max(keep, 1);
    const double bar_s = 4.0 * w.lag / fps;
    while (ed[ne - 1] + bar_s < w.dur_s - 0.25 * bar_s) {
        if (ne >= kCap - 1) return -3;
        ed[ne] = ed[ne - 1] + bar_s;
        ++ne;
    }
    if (w.dur_s - ed[ne - 1] > 0.25 * bar_s || ne == 1) {
        if (ne >= kCap) return -3;
        ed[ne++] = w.dur_s;
    } else {
        ed[ne - 1] = w.dur_s;
    }
    w.bars.n = ne - 1;
    return 0;
}

// ---- rate trend (accelerando) ----------------------------------------------------------------------------------
// One quantum = kRtStarts window pairs. Each pair is two Hann-windowed onset segments `rt_sep` apart: both go through
// one complex FFT (a in re, b in im), are resampled on a log-frequency grid, smoothed, normalised and
// cross-correlated; the lag of the peak is the change of the event rate in octaves.
bool rate_trend_step(SongMapWork& w) {
    const SongMapParams& p = w.p;
    const int n = w.fr.n;
    if (w.cursor == 0) {
        const int span = n - w.rt_w - w.rt_sep + 1;
        w.rt_starts = (span > 0 && w.rt_w >= 2 && w.rt_w <= kRtFft) ? (span + w.rt_hop - 1) / w.rt_hop : 0;
        w.n_rt = 0;
    }
    const int nb = w.rt_nb;
    const int ms = std::min(p.rt_maxshift, 31);
    const int e = std::min(w.rt_starts, w.cursor + kRtStarts);
    for (int si = w.cursor; si < e; ++si) {
        const int s = si * w.rt_hop;
        double ma = 0.0, mb = 0.0;
        for (int i = 0; i < w.rt_w; ++i) {
            ma += w.onset[s + i];
            mb += w.onset[s + w.rt_sep + i];
        }
        ma /= w.rt_w;
        mb /= w.rt_w;
        std::fill(w.rt_re.begin(), w.rt_re.end(), 0.0f);
        std::fill(w.rt_im.begin(), w.rt_im.end(), 0.0f);
        for (int i = 0; i < w.rt_w; ++i) {
            w.rt_re[i] = static_cast<float>((w.onset[s + i] - ma) * w.rt_win[i]);
            w.rt_im[i] = static_cast<float>((w.onset[s + w.rt_sep + i] - mb) * w.rt_win[i]);
        }
        w.rt_fft.forward(w.rt_re.data(), w.rt_im.data());
        // magnitude spectra of both segments on the log grid
        float* spec[2] = {w.rt_sa.data(), w.rt_sb.data()};
        float* mag[2] = {w.rt_tmp.data(), w.rt_tmp.data() + (kRtFft / 2 + 1)};
        for (int k = 0; k <= kRtFft / 2; ++k) {
            const int j = (kRtFft - k) & (kRtFft - 1);
            const float ar = 0.5f * (w.rt_re[k] + w.rt_re[j]), ai = 0.5f * (w.rt_im[k] - w.rt_im[j]);
            const float br = 0.5f * (w.rt_im[k] + w.rt_im[j]), bi = -0.5f * (w.rt_re[k] - w.rt_re[j]);
            mag[0][k] = std::sqrt(ar * ar + ai * ai);
            mag[1][k] = std::sqrt(br * br + bi * bi);
        }
        for (int q = 0; q < 2; ++q) {
            // resample (np.interp), then a 7-tap gaussian ('same'), mean removal and unit norm
            float* y = w.rt_tmp.data() + 2 * (kRtFft / 2 + 1);   // nb values
            for (int k = 0; k < nb; ++k) {
                const int i0 = w.rt_fg_idx[k];
                y[k] = i0 >= kRtFft / 2 ? mag[q][kRtFft / 2]
                                        : mag[q][i0] + w.rt_fg_frac[k] * (mag[q][i0 + 1] - mag[q][i0]);
            }
            double mean = 0.0;
            for (int k = 0; k < nb; ++k) {
                double v = 0.0;
                for (int d = -3; d <= 3; ++d)
                    if (k + d >= 0 && k + d < nb) v += w.rt_ker_a[d + 3] * y[k + d];
                spec[q][k] = static_cast<float>(v);
                mean += v;
            }
            mean /= nb;
            double nrm = 0.0;
            for (int k = 0; k < nb; ++k) {
                spec[q][k] = static_cast<float>(spec[q][k] - mean);
                nrm += static_cast<double>(spec[q][k]) * spec[q][k];
            }
            const double inv = 1.0 / (std::sqrt(nrm) + 1e-12);
            for (int k = 0; k < nb; ++k) spec[q][k] = static_cast<float>(spec[q][k] * inv);
        }
        // cross-correlate: c[k] for shifts -ms..ms
        double c[64] = {};
        const int nc = 2 * ms + 1;
        int jb = 0;
        for (int k = -ms; k <= ms; ++k) {
            double v = 0.0;
            if (k >= 0) {
                for (int i = 0; i + k < nb; ++i) v += static_cast<double>(spec[0][i]) * spec[1][i + k];
            } else {
                for (int i = -k; i < nb; ++i) v += static_cast<double>(spec[0][i]) * spec[1][i + k];
            }
            c[k + ms] = v;
            if (v > c[jb]) jb = k + ms;
        }
        double d = 0.0;
        if (jb > 0 && jb < nc - 1) {
            const double den = c[jb - 1] - 2.0 * c[jb] + c[jb + 1];
            if (std::fabs(den) > 1e-9) d = 0.5 * (c[jb - 1] - c[jb + 1]) / den;
        }
        w.rt_t[w.n_rt] = (s + w.rt_sep / 2.0 + w.rt_w / 2.0) / w.fps;
        w.rt_d[w.n_rt] = (jb - ms + d) / p.rt_bpo;
        w.rt_c[w.n_rt] = c[jb];
        ++w.n_rt;
    }
    w.cursor = e;
    return e >= w.rt_starts;
}

// Per bar: the correlation-weighted mean rate of rise within +-rt_span_s, mapped to 0..2 (needs the whole span inside
// the track); runs shorter than rt_min_run_s are texture changes, not a tempo trend.
void accel_per_bar(SongMapWork& w) {
    const SongMapParams& p = w.p;
    BarStore& b = w.bars;
    for (int i = 0; i < b.n; ++i) b.acc[i] = 0.0f;
    if (w.n_rt < 2) return;
    const double need = 0.5 * (2.0 * p.rt_span_s / p.rt_hop_s);
    for (int i = 0; i < b.n; ++i) {
        const double tc = 0.5 * (b.edges[i] + b.edges[i + 1]);
        int cnt = 0;
        double ws = 0.0, rs = 0.0, ps = 0.0;
        for (int k = 0; k < w.n_rt; ++k) {
            if (std::fabs(w.rt_t[k] - tc) > p.rt_span_s) continue;
            const double c = std::min(1.0, std::max(0.0, w.rt_c[k]));
            const double wg = c * c;
            ++cnt;
            ws += wg;
            rs += w.rt_d[k] * wg;
            if (w.rt_d[k] >= p.rt_pos) ps += wg;
        }
        if (cnt < need || ws < 1e-6) continue;
        const double rate = rs / ws;
        const double frac = ps / ws;
        const double cons = std::min(1.0, std::max(0.0, (frac - 0.5) / 0.3));
        b.acc[i] = static_cast<float>(cons * std::min(2.0, std::max(0.0, (rate - p.rt_dead) / p.rt_scale)));
    }
    int i = 0;
    while (i < b.n) {
        if (b.acc[i] > 0.15f) {
            int j = i;
            while (j < b.n && b.acc[j] > 0.15f) ++j;
            if (b.edges[j] - b.edges[i] < p.rt_min_run_s)
                for (int k = i; k < j; ++k) b.acc[k] = 0.0f;
            i = j;
        } else {
            ++i;
        }
    }
}

}  // namespace sm
}  // namespace grwave
