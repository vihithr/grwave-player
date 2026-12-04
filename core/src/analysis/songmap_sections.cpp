// Song map, stage 4: segmentation, section labels, the activation plan and the POSSESSED regions.
// Port of novelty / segment / label_sections / plan_states of the research prototype (songmap.py), rule for rule.
// The novelty curve is banded (only |i - j| < 2K of the self-similarity matrix is ever read) and is computed in slices
// of bars; labels and plan are cheap and run in one quantum. Working arrays are fixed-size locals or live in
// SongMapWork (sized in init()); nothing is allocated here.
#include "analysis/songmap_internal.h"

#include <algorithm>
#include <cmath>

namespace grwave {
namespace sm {

namespace {

constexpr int kSegDim = kChroma + 7;    // chroma + the seven timbre z-scores
constexpr int kWorkSecs = 320;          // working section capacity (before the cut to kSongMapMaxSections)
constexpr int kNone = -1;               // label not decided yet
constexpr int kNovSlice = 32;           // bars of novelty per quantum

enum { kDormant = 0, kAwake = 1, kManifest = 2, kPossessed = 3 };

inline int mod4(int x) { return ((x % 4) + 4) % 4; }

// numpy median (mean of the two middle values for an even count); sorts `a` in place.
double median_of(double* a, int n) {
    if (n <= 0) return 0.0;
    std::sort(a, a + n);
    return (n & 1) ? a[n / 2] : 0.5 * (a[n / 2 - 1] + a[n / 2]);
}

struct Secs {
    int n = 0;
    int a[kWorkSecs] = {}, b[kWorkSecs] = {}, lab[kWorkSecs] = {};
    double S[kWorkSecs] = {};
};

void section_means(const SongMapWork& w, Secs& s) {
    const float* Is = w.bars.Is;
    for (int k = 0; k < s.n; ++k) {
        double sum = 0.0;
        for (int i = s.a[k]; i < s.b[k]; ++i) sum += Is[i];
        s.S[k] = sum / (s.b[k] - s.a[k]);
    }
}

double mean_range(const float* x, int a, int b) {   // numpy mean of x[a:b]
    double sum = 0.0;
    for (int i = a; i < b; ++i) sum += x[i];
    return b > a ? sum / (b - a) : 0.0;
}

// Least-squares slope of y against its index (the prototype's slope()).
double slope_of(const double* y, int n) {
    if (n < 2) return 0.0;
    double ym = 0.0;
    for (int i = 0; i < n; ++i) ym += y[i];
    ym /= n;
    double num = 0.0, den = 0.0;
    const double c = (n - 1) / 2.0;
    for (int i = 0; i < n; ++i) {
        const double x = i - c;
        num += x * (y[i] - ym);
        den += x * x;
    }
    return num / den;
}

double slope_of(const float* y, int n) {
    double t[kSongMapMaxBars];
    for (int i = 0; i < n; ++i) t[i] = y[i];
    return slope_of(t, n);
}

// ---- novelty -------------------------------------------------------------------------------------------------
// Rows of the feature matrix V: normalised chroma + timbre z / 3, column-mean removed, rows normalised again.
void prepare_features(SongMapWork& w) {
    const BarStore& b = w.bars;
    const int n = b.n;
    double* V = w.seg_v.data();
    const int zk[7] = {kZLoud, kZLow, kZHigh, kZCent, kZOns, kZWidth, kZPeaks};
    for (int i = 0; i < n; ++i) {
        double* v = V + i * kSegDim;
        double nrm = 0.0;
        for (int c = 0; c < kChroma; ++c) nrm += static_cast<double>(b.chroma_n[i][c]) * b.chroma_n[i][c];
        nrm = std::sqrt(nrm) + 1e-12;
        for (int c = 0; c < kChroma; ++c) v[c] = b.chroma_n[i][c] / nrm;
        for (int k = 0; k < 7; ++k) v[kChroma + k] = b.z[zk[k]][i] / 3.0;
    }
    double mean[kSegDim] = {};
    for (int i = 0; i < n; ++i)
        for (int d = 0; d < kSegDim; ++d) mean[d] += V[i * kSegDim + d];
    for (int d = 0; d < kSegDim; ++d) mean[d] /= n;
    for (int i = 0; i < n; ++i) {
        double* v = V + i * kSegDim;
        double nrm = 0.0;
        for (int d = 0; d < kSegDim; ++d) {
            v[d] -= mean[d];
            nrm += v[d] * v[d];
        }
        nrm = std::sqrt(nrm) + 1e-12;
        for (int d = 0; d < kSegDim; ++d) v[d] /= nrm;
    }
    // mean of S = V V^T is |sum of the rows|^2 / n^2 (the padding value of the checkerboard kernel)
    double sum[kSegDim] = {};
    for (int i = 0; i < n; ++i)
        for (int d = 0; d < kSegDim; ++d) sum[d] += V[i * kSegDim + d];
    double sq = 0.0;
    for (int d = 0; d < kSegDim; ++d) sq += sum[d] * sum[d];
    w.seg_smean = sq / (static_cast<double>(n) * n);
}

// Checkerboard novelty of bars [b0, b1) for half-size K (Gaussian-tapered kernel, +1 on the diagonal blocks, -1 off
// them), reading S = V V^T only inside the band; outside the matrix S is its mean (the prototype's padding).
void novelty_slice(SongMapWork& w, int K, int b0, int b1, double* out) {
    const int n = w.bars.n;
    const double* V = w.seg_v.data();
    double gs[16];   // kernel taper x sign, K <= 8
    for (int a = 0; a < 2 * K; ++a) {
        const double t = (a - K + 0.5) / (K / 2.0);
        gs[a] = std::exp(-0.5 * t * t) * (a < K ? -1.0 : 1.0);
    }
    for (int b = b0; b < b1; ++b) {
        double acc = 0.0;
        for (int a = 0; a < 2 * K; ++a) {
            const int i = b - K + a;
            for (int c = 0; c < 2 * K; ++c) {
                const int j = b - K + c;
                double s;
                if (i < 0 || i >= n || j < 0 || j >= n) {
                    s = w.seg_smean;
                } else {
                    s = 0.0;
                    const double* vi = V + i * kSegDim;
                    const double* vj = V + j * kSegDim;
                    for (int d = 0; d < kSegDim; ++d) s += vi[d] * vj[d];
                }
                acc += s * gs[a] * gs[c];
            }
        }
        out[b] = acc > 0.0 ? acc : 0.0;
    }
}

// ---- segmentation --------------------------------------------------------------------------------------------
// Boundaries from the combined novelty (self-similarity + step of Is), snapped to the phrase grid, at least
// min_section_bars apart, over-long sections split at their strongest phrase-aligned novelty. Returns the phrase
// offset (bar residue mod 4 that carries the most novelty).
int segment_bars(SongMapWork& w, Secs& s) {
    const SongMapParams& p = w.p;
    const int nb = w.bars.n;
    const float* Is = w.bars.Is;
    s.n = 0;
    if (nb < 2 * p.min_section_bars) {
        s.n = 1;
        s.a[0] = 0;
        s.b[0] = nb;
        return 0;
    }
    double nov[kSongMapMaxBars] = {};
    const double wk[2] = {1.0, 0.5};
    for (int q = 0; q < 2; ++q) {
        const double* nq = w.seg_nov.data() + q * kSongMapMaxBars;
        double mx = 0.0;
        for (int i = 0; i < nb; ++i) mx = std::max(mx, nq[i]);
        for (int i = 0; i < nb; ++i) nov[i] += wk[q] * nq[i] / (mx + 1e-12);
    }
    double step[kSongMapMaxBars] = {};
    for (int b = 4; b < nb - 3; ++b) {
        double m1 = 0.0, m0 = 0.0;
        for (int i = 0; i < 4; ++i) {
            m1 += Is[b + i];
            m0 += Is[b - 4 + i];
        }
        step[b] = std::fabs(m1 / 4.0 - m0 / 4.0);
    }
    double nmax = 0.0, smax = 0.0;
    for (int i = 0; i < nb; ++i) {
        nmax = std::max(nmax, nov[i]);
        smax = std::max(smax, step[i]);
    }
    for (int i = 0; i < nb; ++i) nov[i] = 0.6 * nov[i] / (nmax + 1e-12) + 0.4 * step[i] / (smax + 1e-12);
    w.seg_ph = 0;
    double best = -1.0;
    for (int r = 0; r < 4; ++r) {
        double sum = 0.0;
        for (int i = r; i < nb; i += 4) sum += nov[i];
        if (sum > best) {
            best = sum;
            w.seg_ph = r;
        }
    }
    const int ph = w.seg_ph;
    double mean = 0.0, var = 0.0;
    for (int i = 0; i < nb; ++i) mean += nov[i];
    mean /= nb;
    for (int i = 0; i < nb; ++i) var += (nov[i] - mean) * (nov[i] - mean);
    const double thr = mean + 0.3 * std::sqrt(var / nb);
    int snapped[kSongMapMaxBars];
    int ns = 0;
    for (int b = 2; b < nb - 2; ++b) {
        if (nov[b] < thr) continue;
        double lm = nov[std::max(0, b - 3)];
        for (int i = std::max(0, b - 3); i < std::min(nb, b + 4); ++i) lm = std::max(lm, nov[i]);
        if (nov[b] != lm) continue;
        int pick = b;
        if (mod4(b - ph) != 0) {
            const int ds[4] = {1, -1, 2, -2};
            for (int d : ds) {
                const int c = b + d;
                if (c > 0 && c < nb && mod4(c - ph) == 0 && nov[c] >= (std::abs(d) == 1 ? 0.5 : 0.8) * nov[b]) {
                    pick = c;
                    break;
                }
            }
        }
        snapped[ns++] = pick;
    }
    std::sort(snapped, snapped + ns);
    ns = static_cast<int>(std::unique(snapped, snapped + ns) - snapped);
    // minimum length (keep the stronger boundary)
    int bounds[kWorkSecs + 2];
    int nbd = 0;
    bounds[nbd++] = 0;
    for (int i = 0; i < ns; ++i) {
        const int b = snapped[i];
        if (b - bounds[nbd - 1] < p.min_section_bars) {
            if (nbd > 1 && nov[b] > nov[bounds[nbd - 1]] && b - bounds[nbd - 2] >= p.min_section_bars) bounds[nbd - 1] = b;
            continue;
        }
        if (nbd >= kWorkSecs) break;   // shortcut: capacity of the working list, only reachable on > 1000 bars
        bounds[nbd++] = b;
    }
    if (nb - bounds[nbd - 1] < p.min_section_bars && nbd > 1) --nbd;
    bounds[nbd++] = nb;
    // a section is <= max_section_bars: split at the strongest phrase-aligned novelty
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i + 1 < nbd; ++i) {
            const int a = bounds[i], b = bounds[i + 1];
            if (b - a <= p.max_section_bars || nbd >= kWorkSecs) continue;
            int bc = -1;
            for (int c = a + 4; c < b - 3; ++c)
                if (mod4(c - ph) == 0 && (bc < 0 || nov[c] > nov[bc])) bc = c;
            if (bc < 0)
                for (int c = a + 4; c < b - 3; ++c)
                    if (bc < 0 || nov[c] > nov[bc]) bc = c;
            for (int j = nbd; j > i + 1; --j) bounds[j] = bounds[j - 1];
            bounds[i + 1] = bc;
            ++nbd;
            changed = true;
            break;
        }
    }
    s.n = nbd - 1;
    for (int i = 0; i < s.n; ++i) {
        s.a[i] = bounds[i];
        s.b[i] = bounds[i + 1];
    }
    return ph;
}

// ---- labels --------------------------------------------------------------------------------------------------
struct LabelOut {
    double thr = 0.35;      // climax threshold on the section score
    int n_soft = 0;
    int soft[4] = {};       // start bars of the sections whose climax is held for the minimum only
    double mu_s = 0.0, sd_s = 0.0;   // audible-duration-weighted section statistics (plan_states reuses them)
};

void label_sections(SongMapWork& w, Secs& s, LabelOut& out) {
    const SongMapParams& p = w.p;
    const BarStore& B = w.bars;
    const float* Is = B.Is;
    const double* edges = B.edges;
    const int nb = B.n;
    int n = s.n;
    section_means(w, s);
    for (int k = 0; k < n; ++k) s.lab[k] = kNone;
    double dur[kWorkSecs];
    double smax = s.S[0], smin = s.S[0];
    double wsum = 0.0, wmean = 0.0;
    bool aud[kWorkSecs];
    for (int k = 0; k < n; ++k) {
        dur[k] = edges[s.b[k]] - edges[s.a[k]];
        smax = std::max(smax, s.S[k]);
        smin = std::min(smin, s.S[k]);
        aud[k] = false;
        for (int i = s.a[k]; i < s.b[k]; ++i)
            if (!B.silent[i]) { aud[k] = true; break; }
        const double wt = aud[k] ? dur[k] : 0.0;
        wsum += wt;
        wmean += s.S[k] * wt;
    }
    // section statistics (duration-weighted over audible sections): a climax is an outlier of these
    const double mu_s = wmean / std::max(wsum, 1e-9);
    double wvar = 0.0;
    for (int k = 0; k < n; ++k) wvar += (aud[k] ? dur[k] : 0.0) * (s.S[k] - mu_s) * (s.S[k] - mu_s);
    const double sd_s = std::sqrt(wvar / std::max(wsum, 1e-9));
    const double thr = std::max(static_cast<double>(p.climax_z), mu_s + p.climax_sd * sd_s);
    out.thr = thr;
    out.mu_s = mu_s;
    out.sd_s = sd_s;
    out.n_soft = 0;
    const double m = p.margin;   // every rule fires only with a margin over its threshold (a borderline decision is
                                 // a coin flip between two masters of the same song)
    bool any_climax = false;
    for (int k = 0; k < n; ++k) {
        double prev_min = smin;
        if (k > 0) {
            prev_min = s.S[std::max(0, k - 2)];
            for (int j = std::max(0, k - 2); j < k; ++j) prev_min = std::min(prev_min, s.S[j]);
        }
        const double contrast = s.S[k] - prev_min;
        const bool localmax = (k == 0 || s.S[k] >= s.S[k - 1]) && (k == n - 1 || s.S[k] >= s.S[k + 1]);
        // crescendo route: the track's top section, a clear outlier of the section scores, needs no step
        const bool outlier = s.S[k] >= smax - m && s.S[k] >= mu_s + p.climax_outlier_sd * sd_s + m && sd_s >= p.flat_sd + m;
        // drop route: a mid-track return to the track's top level after a clear dip (break / filter-down)
        const bool ret = k >= 2 && s.S[k] - s.S[k - 1] >= p.climax_contrast + m && s.S[k] >= smax - p.climax_near &&
                         s.S[k] >= std::max(mu_s, static_cast<double>(p.climax_z)) + m && sd_s >= p.flat_sd + m &&
                         dur[k] >= p.climax_min_s;
        if (ret || (s.S[k] >= thr + m && (localmax || s.S[k] >= smax - p.climax_near) &&
                    (contrast >= p.climax_contrast + m || outlier) && dur[k] >= p.climax_min_s && k > 0 &&
                    sd_s >= p.flat_sd + m)) {
            s.lab[k] = kSecClimax;
            any_climax = true;
        }
    }
    // soft route (top-heavy tracks: most bars sit at the peak, so no section is an upward outlier, but the track has
    // real dips): the top section that follows a deep dip gets a climax held only for the minimum
    if (!any_climax && sd_s >= p.soft_sd + p.margin) {
        int pick = -1;
        for (int k = 1; k < n; ++k) {
            double pm = s.S[std::max(0, k - 2)];
            for (int j = std::max(0, k - 2); j < k; ++j) pm = std::min(pm, s.S[j]);
            if (s.S[k] >= smax - 0.15 && dur[k] >= p.climax_min_s && s.S[k] - pm >= p.soft_contrast + p.margin &&
                (pick < 0 || s.S[k] > s.S[pick]))   // the stronger candidate wins, the earlier on a tie
                pick = k;
        }
        if (pick >= 0) {
            s.lab[pick] = kSecClimax;
            any_climax = true;
            out.soft[out.n_soft++] = s.a[pick];
        }
    }
    // peak guarantee: the track's strongest section is possessed once when it stands clearly above the typical level,
    // both in the intensity score (sigma of the audible bars) and in plain loudness (dB). A flat track fails both
    // tests; a compressed recording with one real peak passes.
    if (p.peak_on && n > 1 && !any_climax) {
        int na = 0;
        for (int i = 0; i < nb; ++i)
            if (!B.silent[i]) w.scratch[na++] = Is[i];
        if (na > 0) {
            const double med = median_of(w.scratch.data(), na);
            for (int i = 0, j = 0; i < nb; ++i)
                if (!B.silent[i]) w.scratch[j++] = std::fabs(Is[i] - med);
            const double sg = std::max(1.4826 * median_of(w.scratch.data(), na), static_cast<double>(p.peak_sd_floor));
            na = 0;
            for (int i = 0; i < nb; ++i)
                if (!B.silent[i]) w.scratch[na++] = B.loud[i];
            const double med_db = median_of(w.scratch.data(), na);
            int k = 1;
            for (int j = 1; j < n; ++j)
                if (s.S[j] >= s.S[k]) k = j;   // (score, index) maximum: the later wins a tie
            const double sec_db = mean_range(B.loud, s.a[k], s.b[k]);
            if (aud[k] && dur[k] >= p.climax_min_s && s.S[k] - med >= p.peak_sd * sg + p.margin &&
                sec_db - med_db >= p.peak_db) {
                s.lab[k] = kSecClimax;
                out.soft[out.n_soft++] = s.a[k];
            }
        }
    }
    // split sections at build starts: walk back from each climax start
    int ba[kWorkSecs / 2], bc[kWorkSecs / 2];
    int nbuild = 0;
    double* r = w.scratch.data();
    const float* zc = B.z[kZCent];
    const float* zh = B.z[kZHigh];
    const float* zo = B.z[kZOns];
    const float* zl = B.z[kZLowshare];
    const float* zt = B.z[kZTension];
    for (int i = 0; i < nb; ++i)
        r[i] = 0.35 * Is[i] + 0.2 * zc[i] + 0.2 * zh[i] + 0.15 * zo[i] + 0.1 * zt[i] + p.acc_r * B.acc[i];
    for (int k = 0; k < n; ++k) {
        if (s.lab[k] != kSecClimax || (k > 0 && s.lab[k - 1] == kSecClimax)) continue;
        const int c = s.a[k];
        int floor_b = 0;
        for (int j = k - 1; j >= 0; --j)
            if (s.lab[j] == kSecClimax) { floor_b = s.b[j]; break; }
        for (int Lb : p.build_lens) {
            const int a = c - Lb;
            if (a < floor_b || a < 1) continue;
            const double sl = slope_of(r + a, c - a);
            const double rise = 0.5 * (r[c - 1] + r[c - 2]) - 0.5 * (r[a] + r[a + 1]);
            const bool dropout = mean_range(zl, a, c) < mean_range(zl, c, s.b[k]) - 1.0;
            const bool riser = slope_of(zc + a, c - a) > 0.03 || slope_of(zo + a, c - a) > 0.03 ||
                               slope_of(zh + a, c - a) > 0.03;
            const bool below = mean_range(Is, a, c) < s.S[k] - 0.3;
            // a build rises throughout: a flat breakdown in front of the riser is not part of it
            const int h = (c - a) / 2;
            const bool steady = Lb >= 8 ? slope_of(r + a, h) >= p.build_slope : true;
            if (below && steady && ((sl >= 1.1 * p.build_slope && rise >= p.build_rise + p.margin) || (dropout && riser))) {
                if (nbuild < kWorkSecs / 2) { ba[nbuild] = a; bc[nbuild] = c; ++nbuild; }
                break;
            }
        }
    }
    // rebuild the section list with the builds cut in
    int cuts[3 * kWorkSecs];
    int nc = 0;
    for (int k = 0; k < n; ++k) cuts[nc++] = s.a[k];
    for (int k = 0; k < nbuild; ++k) { cuts[nc++] = ba[k]; cuts[nc++] = bc[k]; }
    std::sort(cuts, cuts + nc);
    nc = static_cast<int>(std::unique(cuts, cuts + nc) - cuts);
    if (nc > kWorkSecs) nc = kWorkSecs;   // shortcut: only reachable with ~300 sections, the tail piece grows instead
    Secs nw;
    nw.n = nc;
    for (int i = 0; i < nc; ++i) {
        nw.a[i] = cuts[i];
        nw.b[i] = i + 1 < nc ? cuts[i + 1] : nb;
        bool in_build = false;
        for (int j = 0; j < nbuild; ++j)
            if (nw.a[i] >= ba[j] && nw.b[i] <= bc[j]) { in_build = true; break; }
        if (in_build) {
            nw.lab[i] = kSecBuild;
        } else {   // inherit CLIMAX (or "undecided") from the original section containing it
            int src = 0;
            for (int k = 0; k < n; ++k)
                if (s.a[k] <= nw.a[i]) src = k;
            nw.lab[i] = s.lab[src];
        }
    }
    s = nw;
    n = s.n;
    section_means(w, s);
    for (int k = 0; k < n; ++k) {
        if (s.lab[k] != kNone) continue;
        const double low = mean_range(zl, s.a[k], s.b[k]);
        if (k == 0 && (n == 1 || s.S[0] < std::max(s.S[1], static_cast<double>(p.manifest_s)))) {
            s.lab[k] = kSecIntro;
        } else if (k == 1 && s.lab[0] == kSecIntro && s.S[1] < 0 && n > 2 && s.S[1] < s.S[2]) {
            s.lab[k] = kSecIntro;
        } else if (k > 0 && k < n - 1 && s.S[k] < s.S[k - 1] - 0.5 && low < -0.5) {
            s.lab[k] = kSecBreak;
        }
    }
    for (int k = n - 1; k > 0; --k) {
        bool tail_free = true;   // nothing from here on is a CLIMAX or a BUILD
        for (int j = k; j < n; ++j)
            if (s.lab[j] == kSecClimax || s.lab[j] == kSecBuild) tail_free = false;
        if (s.lab[k] == kNone && (s.S[k] < s.S[k - 1] || s.S[k] < 0) && k >= n - 2 && tail_free &&
            edges[s.b[k]] - edges[s.a[k]] <= p.outro_max_s)   // a long quiet tail is a section, not an outro
            s.lab[k] = kSecOutro;
        else if (k < n - 2)
            break;
    }
    for (int k = 0; k < n; ++k)
        if (s.lab[k] == kNone) s.lab[k] = s.S[k] >= p.manifest_s ? kSecLift : kSecVerse;
    // one build-up is one section, even when it crossed a segment boundary
    for (int k = 1; k < s.n;) {
        if (s.lab[k] == kSecBuild && s.lab[k - 1] == kSecBuild) {
            s.b[k - 1] = s.b[k];
            for (int j = k; j + 1 < s.n; ++j) { s.a[j] = s.a[j + 1]; s.b[j] = s.b[j + 1]; s.lab[j] = s.lab[j + 1]; }
            --s.n;
        } else {
            ++k;
        }
    }
    section_means(w, s);
}

// PART3-MARKER
// ---- plan ----------------------------------------------------------------------------------------------------
// Planned state per bar (into map.bar_state / bar_anticip), the POSSESSED regions (into map.regions) and the share.
void plan_states(SongMapWork& w, Secs& s, const LabelOut& lo, SongMap& map) {
    const SongMapParams& p = w.p;
    const BarStore& B = w.bars;
    const float* Is = B.Is;
    const int nb = B.n;
    const int ph = w.seg_ph;
    std::uint8_t* st = map.bar_state;
    for (int i = 0; i < nb; ++i) {
        st[i] = kAwake;
        map.bar_anticip[i] = 0.0f;
    }
    const double sm = lo.mu_s, ss = lo.sd_s;   // the same statistic the labels used
    for (int k = 0; k < s.n; ++k) {
        const int a = s.a[k], b = s.b[k];
        const double sc = s.S[k];
        if (s.lab[k] == kSecBuild) {
            const int h = a + (b - a) / 2;
            for (int i = a; i < h; ++i) st[i] = kAwake;   // a build-up is never dormant: anticipation starts at its first bar
            for (int i = h; i < b; ++i) st[i] = kManifest;
            for (int i = a; i < b; ++i) map.bar_anticip[i] = static_cast<float>((i - a + 1.0) / (b - a));
        } else if (sc >= p.manifest_s || (sc >= 0 && ss >= p.flat_sd && sc >= sm + 0.35 * ss)) {
            for (int i = a; i < b; ++i) st[i] = kManifest;
        } else if (sc >= p.awake_s) {
            for (int i = a; i < b; ++i) st[i] = kAwake;
        } else {
            for (int i = a; i < b; ++i) st[i] = kDormant;
        }
    }
    // POSSESSED regions: climax sections, each held for at least the minimum, then sorted and merged across short gaps
    const double* edges = B.edges;
    auto bar_s = [edges](int i) { return edges[i + 1] - edges[i]; };
    double aud = 0.0;
    int n_aud = 0;
    for (int i = 0; i < nb; ++i)
        if (!B.silent[i]) { aud += bar_s(i); ++n_aud; }
    // a short track cannot hold 6 s / 8 bars of POSSESSED under the ceiling: scale the minimum hold to what one region may take
    const double max_single_s = std::max(3.0, p.ceiling * 0.85 * aud);
    const double hold_s = std::min(static_cast<double>(p.hold_min_s), max_single_s);
    int hold_bars = p.hold_min_bars;
    if (aud < 45.0) {
        const double avg_bar_s = n_aud > 0 ? aud / n_aud : 2.0;
        hold_bars = std::min(p.hold_min_bars, std::max(2, static_cast<int>(std::floor(max_single_s / avg_bar_s))));
    }
    auto need_bars = [&](int a) {   // minimum hold in bars (>= hold_bars and >= hold_s seconds)
        int need = hold_bars;
        for (;;) {
            double sum = 0.0;
            for (int i = a; i < std::min(nb, a + need); ++i) sum += bar_s(i);
            if (!(a + need < nb && sum < hold_s)) break;
            ++need;
        }
        return need;
    };
    int ra[kWorkSecs], rb[kWorkSecs];
    double rs[kWorkSecs];
    int nr = 0;
    auto add_region = [&](int k) {
        const double sc = s.S[k];
        int a0 = s.a[k];
        // enter on the first phrase downbeat where the climax is actually up (not the section's run-in)
        for (int i = s.a[k]; i < s.b[k]; ++i)
            if (Is[i] >= std::max(sc, lo.thr)) { a0 = i; break; }
        const int g = a0 - mod4(a0 - ph);
        if (g >= s.a[k] && Is[g] >= sc - 0.15) a0 = g;
        // a fading tail (> 2 bars clearly under the section level) is not held
        int b0 = s.b[k];
        while (b0 - a0 > 2 && Is[b0 - 1] < sc - 0.5 && Is[b0 - 2] < sc - 0.5) --b0;
        int sec_start = s.a[k];
        for (int j = 0; j < s.n; ++j)
            if (s.a[j] <= a0 && a0 < s.b[j]) { sec_start = s.a[j]; break; }
        bool soft = false;
        for (int j = 0; j < lo.n_soft; ++j) soft = soft || lo.soft[j] == sec_start;
        if (soft) b0 = a0;   // soft climax: the minimum hold only (applied below)
        b0 = std::min(nb, std::max(b0, a0 + need_bars(a0)));   // the minimum hold, before any merge
        // a0 grows with k (each section starts after the previous one ends), so the list is already sorted by start
        ra[nr] = a0; rb[nr] = b0; rs[nr] = sc;
        ++nr;
    };
    for (int k = 0; k < s.n; ++k)
        if (s.lab[k] == kSecClimax) add_region(k);
    // every track gets at least one possession (owner decision 2026-12-05): with no CLIMAX section, the most
    // likely one is promoted, the highest-scoring audible section that is not a break, intro or outro
    if (nr == 0 && s.n > 0) {
        int best = -1;
        for (int pass = 0; pass < 2 && best < 0; ++pass)
            for (int k = 0; k < s.n; ++k) {
                if (pass == 0 && (s.lab[k] == kSecBreak || s.lab[k] == kSecIntro || s.lab[k] == kSecOutro)) continue;
                int loud = 0;
                for (int i = s.a[k]; i < s.b[k]; ++i) loud += B.silent[i] ? 0 : 1;
                if (loud < 2) continue;
                if (best < 0 || s.S[k] > s.S[best]) best = k;
            }
        if (best >= 0) {
            s.lab[best] = kSecClimax;
            add_region(best);
        }
    }
    {   // merge overlapping and near regions: afterwards every gap is > merge_gap_bars, so nothing is counted twice
        int m = 0;
        for (int r = 0; r < nr; ++r) {
            if (m > 0 && ra[r] <= rb[m - 1] + p.merge_gap_bars) {
                rb[m - 1] = std::max(rb[m - 1], rb[r]);
                rs[m - 1] = std::max(rs[m - 1], rs[r]);
            } else {
                ra[m] = ra[r]; rb[m] = rb[r]; rs[m] = rs[r];
                ++m;
            }
        }
        nr = m;
    }
    // safety ceiling on the audible duration (silent bars do not count, as in the final share)
    const double cap = p.ceiling * aud;
    auto total = [&]() {
        double t = 0.0;
        for (int r = 0; r < nr; ++r)
            for (int i = ra[r]; i < rb[r]; ++i)
                if (!B.silent[i]) t += bar_s(i);
        return t;
    };
    if (total() > cap) {
        // over the ceiling, the weakest whole regions are dropped. A region is never shortened: once POSSESSED
        // starts it holds for the whole climax (owner decision 2026-12-04: no limit on one possession's length),
        // and the strongest region always stays, whatever its length.
        while (total() > cap && nr > 1) {
            int weakest = 0;
            for (int r = 1; r < nr; ++r)
                if (rs[r] < rs[weakest]) weakest = r;
            for (int r = weakest; r + 1 < nr; ++r) { ra[r] = ra[r + 1]; rb[r] = rb[r + 1]; rs[r] = rs[r + 1]; }
            --nr;
        }
    }
    // a CLIMAX section with no region left is a LIFT, so sections, regions and the climax counter agree
    for (int k = 0; k < s.n; ++k) {
        if (s.lab[k] != kSecClimax) continue;
        bool hit = false;
        for (int r = 0; r < nr; ++r) hit = hit || (ra[r] < s.b[k] && rb[r] > s.a[k]);
        if (!hit) s.lab[k] = kSecLift;
    }
    map.n_regions = 0;
    for (int r = 0; r < nr; ++r) {
        for (int i = ra[r]; i < rb[r]; ++i) st[i] = kPossessed;
        if (map.n_regions < kSongMapMaxRegions) {   // shortcut: more than 32 regions cannot pass the ceiling
            map.regions[map.n_regions].bar0 = ra[r];
            map.regions[map.n_regions].bar1 = rb[r];
            ++map.n_regions;
        }
    }
    // POSSESSED is entered from MANIFEST and left through it: raise the run-in and tail bars (never over a silent bar)
    for (int r = 0; r < nr; ++r) {
        double t = 0.0;
        for (int i = ra[r] - 1, n = 0; i >= 0 && n < 4; --i, ++n) {
            if (B.silent[i] || st[i] == kPossessed) break;
            if (n >= p.manifest_lead_bars && t >= p.manifest_lead_s) break;
            if (st[i] < kManifest) st[i] = kManifest;
            t += bar_s(i);
        }
        // the tail is skipped when the region falls into a quiet bar (BREAK / OUTRO / intensity drop), the same
        // rule the runtime uses for its quick release, so the costume leaves with the music
        bool quiet_after = false;
        if (rb[r] < nb) {
            for (int k = 0; k < s.n; ++k)
                if (s.a[k] <= rb[r] && rb[r] < s.b[k]) quiet_after = s.lab[k] == kSecBreak || s.lab[k] == kSecOutro;
            if (rb[r] > 0 && B.Is[rb[r] - 1] - B.Is[rb[r]] >= p.quiet_drop) quiet_after = true;
        }
        for (int i = rb[r], n = 0; !quiet_after && i < nb && n < p.manifest_tail_bars; ++i, ++n) {
            if (B.silent[i] || st[i] == kPossessed) break;
            if (st[i] < kManifest) st[i] = kManifest;
        }
    }
    double poss = 0.0;
    for (int i = 0; i < nb; ++i) {
        if (B.silent[i]) st[i] = kDormant;
        else if (st[i] == kPossessed) poss += bar_s(i);
    }
    map.share = aud > 0.0 ? static_cast<float>(poss / aud) : 0.0f;
}

}  // namespace

// ---- driver --------------------------------------------------------------------------------------------------
// w.cursor: 0 validity + feature rows, 1 / 2 novelty for K = 8 / 4 (w.cursor2 = next bar), 3 segment + labels + plan.
bool finalize_sections(SongMapWork& w, SongMap& map) {
    const SongMapParams& p = w.p;
    const BarStore& B = w.bars;
    const int nb = B.n;
    const bool banded = nb >= 2 * p.min_section_bars;
    if (w.cursor == 0) {
        double audible = 0.0;
        for (int i = 0; i < nb; ++i)
            if (!B.silent[i]) audible += B.edges[i + 1] - B.edges[i];
        if (nb < 8 || audible < 20.0) return true;   // too little music to plan: the map stays invalid
        if (banded) prepare_features(w);
        w.cursor = banded ? 1 : 3;
        w.cursor2 = 0;
        return false;
    }
    if (w.cursor == 1 || w.cursor == 2) {
        const int q = w.cursor - 1;
        const int b1 = std::min(nb, w.cursor2 + kNovSlice);
        novelty_slice(w, p.seg_k[q], w.cursor2, b1, w.seg_nov.data() + q * kSongMapMaxBars);
        w.cursor2 = b1;
        if (b1 >= nb) {
            ++w.cursor;
            w.cursor2 = 0;
        }
        return false;
    }
    Secs s;
    LabelOut lo;
    segment_bars(w, s);
    label_sections(w, s, lo);
    w.sec_thr = lo.thr;
    plan_states(w, s, lo, map);
    // sections into the map (a track past kSongMapMaxSections lets the last one grow)
    const int ns = std::min(s.n, kSongMapMaxSections);
    map.n_sections = ns;
    map.climax_count = map.n_regions;   // one count for the UI: the POSSESSED regions (every CLIMAX section has one)
    for (int k = 0; k < ns; ++k) {
        const int b = k == ns - 1 ? s.b[s.n - 1] : s.b[k];
        SongMapSection& o = map.sections[k];
        o.bar0 = s.a[k];
        o.bar1 = b;
        o.t0 = static_cast<float>(B.edges[s.a[k]]);
        o.t1 = static_cast<float>(B.edges[b]);
        o.label = s.lab[k];
        o.score = static_cast<float>(s.S[k]);
    }
    map.phrase = map.locked ? 4.0f : 0.0f;
    map.valid = true;
    return true;
}

}  // namespace sm
}  // namespace grwave
