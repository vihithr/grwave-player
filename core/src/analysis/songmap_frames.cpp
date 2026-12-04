// Song map, stage 1: the streaming front end. Half-band decimator, mono / side, 2048-point STFT and the per-frame
// features (the prototype's frame_features). Ported from the research prototype; new work.
#include <algorithm>
#include <cmath>

#include "analysis/songmap_internal.h"

namespace grwave {
namespace sm {

namespace {
constexpr double kPi = 3.14159265358979323846;

int bin_of(double hz, int rate) { return static_cast<int>(std::nearbyint(hz * kFrameN / rate)); }
}  // namespace

FrameStage::FrameStage() : fft_(kFrameN) {}

void FrameStage::init(int rate, int hop, FrameStore* store) {
    fr_ = store;
    rate_ = rate;
    hop_ = hop;
    decimate_ = rate > 32000;
    an_rate_ = decimate_ ? rate / 2 : rate;
    in_count_ = 0;
    count_ = 0;
    next_end_ = kFrameN;
    next_frame_ = 0;
    pend_ = -1;
    first_ = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 32; ++i) dl_[c][i] = 0.0f;
    for (int i = 0; i < kFrameN; ++i) ring_m_[i] = ring_s_[i] = 0.0f;
    // 31-tap windowed sinc at 0.45 of the half band, unity DC gain (the prototype's halfband_decimate).
    double sum = 0.0;
    for (int i = 0; i < kDecTaps; ++i) {
        const double m = i - (kDecTaps - 1) / 2.0;
        const double x = kPi * 0.45 * m;
        const double sinc = (m == 0.0) ? 1.0 : std::sin(x) / x;
        h_[i] = 0.45 * sinc * (0.54 - 0.46 * std::cos(2.0 * kPi * i / (kDecTaps - 1)));
        sum += h_[i];
    }
    for (int i = 0; i < kDecTaps; ++i) h_[i] /= sum;
    // numpy.hanning (symmetric).
    win_.assign(kFrameN, 0.0f);
    for (int i = 0; i < kFrameN; ++i) win_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / (kFrameN - 1)));
    re_.assign(kFrameN, 0.0f);
    im_.assign(kFrameN, 0.0f);
    mag_a_.assign(kBins + 1, 0.0f);
    mag_b_.assign(kBins + 1, 0.0f);
    prev_lm_.assign(kBins, 0.0f);

    const int ny = kFrameN / 2;
    bin_hz_ = static_cast<double>(an_rate_) / kFrameN;
    kl0_ = bin_of(30.0, an_rate_);
    kl1_ = bin_of(150.0, an_rate_);
    // High band 4..10 kHz, kept below the analysis Nyquist so a low input rate (8 kHz) cannot collapse it to nothing.
    const double hi_lo_hz = std::min(4000.0, 0.35 * an_rate_);
    const double hi_hi_hz = std::min(10000.0, 0.48 * an_rate_);
    kh0_ = std::max(1, bin_of(hi_lo_hz, an_rate_));
    kh1_ = std::min(ny, std::max(kh0_ + 1, bin_of(hi_hi_hz, an_rate_)));
    kc0_ = bin_of(50.0, an_rate_);
    kc1_ = kh1_;
    kf0_ = kl0_;
    kf1_ = kh1_;
    kfl1_ = bin_of(200.0, an_rate_);
    kch0_ = bin_of(100.0, an_rate_);
    kch1_ = bin_of(2000.0, an_rate_);
    kpk0_ = bin_of(100.0, an_rate_);
    kpk1_ = std::min(bin_of(4000.0, an_rate_), ny);   // bins [k0, k1) are scanned; k1 itself is the right neighbour
}

void FrameStage::push(const float* l, const float* r, int n) {
    if (!decimate_) {
        for (int i = 0; i < n; ++i) push_decimated(l[i], r[i]);
        in_count_ += n;
        return;
    }
    for (int i = 0; i < n; ++i) {
        const int pos = static_cast<int>(in_count_ & 31);
        dl_[0][pos] = l[i];
        dl_[1][pos] = r[i];
        // Output j = sum_m h[m] x[2j + 15 - m]: emitted when the newest input has index n = 2j + 15 (odd, >= 15).
        if ((in_count_ & 1) == 1 && in_count_ >= kDecDelay) {   // output j when the newest input is n = 2j + 15
            double yl = 0.0, yr = 0.0;
            for (int m = 0; m < kDecTaps; ++m) {
                const int idx = (pos - m) & 31;
                yl += h_[m] * dl_[0][idx];
                yr += h_[m] * dl_[1][idx];
            }
            push_decimated(static_cast<float>(yl), static_cast<float>(yr));
        }
        ++in_count_;
    }
}

void FrameStage::flush() {
    if (decimate_) {
        const float zero[kDecDelay] = {};
        push(zero, zero, kDecDelay);   // 15 virtual zero samples: the prototype's zero-padded 'same' edge
        // push() advanced in_count_ by the padding; the caller reads samples_in() before flush().
    }
    if (pend_ >= 0) {
        for (int i = 0; i < kFrameN; ++i) im_[i] = 0.0f;
        run_pair(false);
    }
}

void FrameStage::push_decimated(float l, float r) {
    const int idx = static_cast<int>(count_ & (kFrameN - 1));
    ring_m_[idx] = 0.5f * (l + r);
    ring_s_[idx] = 0.5f * (l - r);
    ++count_;
    if (count_ != next_end_) return;
    next_end_ += hop_;
    if (next_frame_ >= fr_->cap) return;
    if (pend_ < 0) {
        window_frame(false);
        pend_ = next_frame_;
    } else {
        window_frame(true);
        run_pair(true);
    }
    ++next_frame_;
}

// Copies the newest kFrameN samples, windowed, into re_ (first of a pair) or im_ (second); stores the time-domain
// powers of the frame.
void FrameStage::window_frame(bool second) {
    const long long start = count_ - kFrameN;
    float* dst = second ? im_.data() : re_.data();
    double pw = 0.0, sd = 0.0;
    for (int i = 0; i < kFrameN; ++i) {
        const int s = static_cast<int>((start + i) & (kFrameN - 1));
        const float m = ring_m_[s];
        const float d = ring_s_[s];
        pw += static_cast<double>(m) * m;
        sd += static_cast<double>(d) * d;
        dst[i] = m * win_[i];
    }
    fr_->pow[next_frame_] = static_cast<float>(pw / kFrameN);
    fr_->side[next_frame_] = static_cast<float>(sd / kFrameN);
}

// One complex FFT for two real frames: Z = A + iB, A[k] = (Z[k] + conj Z[N-k]) / 2, B[k] = (Z[k] - conj Z[N-k]) / 2i.
void FrameStage::run_pair(bool have_second) {
    fft_.forward(re_.data(), im_.data());
    const float scale = 4.0f / kFrameN;
    for (int k = 0; k <= kFrameN / 2; ++k) {
        const int j = (kFrameN - k) & (kFrameN - 1);
        const float ar = 0.5f * (re_[k] + re_[j]);
        const float ai = 0.5f * (im_[k] - im_[j]);
        mag_a_[k] = scale * std::sqrt(ar * ar + ai * ai);
        if (have_second) {
            const float br = 0.5f * (im_[k] + im_[j]);
            const float bi = -0.5f * (re_[k] - re_[j]);
            mag_b_[k] = scale * std::sqrt(br * br + bi * bi);
        }
    }
    spectrum_features(pend_, mag_a_.data());
    if (have_second) spectrum_features(pend_ + 1, mag_b_.data());
    fr_->n = pend_ + (have_second ? 2 : 1);
    pend_ = -1;
}

void FrameStage::spectrum_features(int f, const float* mag) {
    // band powers
    double low = 0.0, high = 0.0;
    for (int k = kl0_; k < kl1_; ++k) low += static_cast<double>(mag[k]) * mag[k];
    for (int k = kh0_; k < kh1_; ++k) high += static_cast<double>(mag[k]) * mag[k];
    // spectral centroid
    double cm = 0.0, cw = 0.0;
    for (int k = kc0_; k < kc1_; ++k) {
        cm += static_cast<double>(mag[k]) * (k * bin_hz_);
        cw += mag[k];
    }
    // positive log-magnitude flux
    double flux = 0.0, lflux = 0.0;
    for (int k = kf0_; k < kf1_; ++k) {
        const float lm = std::log1p(100.0f * mag[k]);
        if (first_) {
            prev_lm_[k] = lm;
            continue;
        }
        const float d = lm - prev_lm_[k];
        if (d > 0.0f) {
            flux += d;
            if (k < kfl1_) lflux += d;
        }
        prev_lm_[k] = lm;
    }
    first_ = false;
    // tonal peaks: local maxima above 5 % (chroma) / 10 % (count, height) of the frame's maximum in 100 Hz..4 kHz
    float fmax = 0.0f;
    for (int k = kpk0_; k < kpk1_; ++k) fmax = std::max(fmax, mag[k]);
    fmax += 1e-12f;
    const float t10 = 0.10f * fmax, t05 = 0.05f * fmax;
    int count = 0;
    double hsum = 0.0, wsum = 0.0;
    float chroma[kChroma] = {};
    for (int k = kpk0_; k < kpk1_; ++k) {
        const float c = mag[k];
        if (!(c > mag[k - 1] && c >= mag[k + 1]) || !(c > t05)) continue;
        // parabolic refinement on the log magnitude
        const float la = std::log(mag[k - 1] + 1e-9f), lb = std::log(c + 1e-9f), lc = std::log(mag[k + 1] + 1e-9f);
        const float den = la - 2.0f * lb + lc;
        float dlt = std::fabs(den) > 1e-9f ? 0.5f * (la - lc) / den : 0.0f;
        dlt = std::min(0.5f, std::max(-0.5f, dlt));
        const double hz = (k + static_cast<double>(dlt)) * bin_hz_;
        const double l2 = std::log2(std::max(hz, 1.0));
        if (c > t10) {
            ++count;
            hsum += c * l2;
            wsum += c;
        }
        if (k >= kch0_ && k < kch1_) {
            const long pc = static_cast<long>(std::nearbyint(12.0 * std::log2(std::max(hz, 1.0) / 440.0) + 69.0));
            chroma[((pc % 12) + 12) % 12] += c;
        }
    }
    fr_->low[f] = static_cast<float>(low);
    fr_->high[f] = static_cast<float>(high);
    fr_->cent[f] = static_cast<float>(cm / (cw + 1e-12));
    fr_->flux[f] = static_cast<float>(flux);
    fr_->lflux[f] = static_cast<float>(lflux);
    fr_->peaks[f] = static_cast<float>(count);
    fr_->height[f] = static_cast<float>(hsum / (wsum + 1e-12));
    for (int i = 0; i < kChroma; ++i) fr_->chroma[static_cast<size_t>(f) * kChroma + i] = chroma[i];
}

}  // namespace sm
}  // namespace grwave
