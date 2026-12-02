#include "analysis/bands.h"

#include <cmath>

namespace grwave {

BandAnalyzer::BandAnalyzer(int sample_rate, int window_size, const Params& params)
    : fft_(window_size),
      n_(window_size),
      bin_hz_(static_cast<float>(sample_rate) / static_cast<float>(window_size)),
      re_(window_size),
      im_(window_size),
      power_(window_size / 2 + 1) {
    const int nyquist_bin = n_ / 2;
    double lo = params.band_lo_hz;
    double hi = params.band_hi_hz;
    const double nyquist = 0.5 * sample_rate;
    if (hi > nyquist * 0.98) hi = nyquist * 0.98;
    if (lo >= hi) lo = hi * 0.5;
    const double ratio = std::pow(hi / lo, 1.0 / kBandCount);
    for (int i = 0; i <= kBandCount; ++i) edges_hz_[i] = static_cast<float>(lo * std::pow(ratio, i));

    for (int b = 0; b < kBandCount; ++b) {
        const double flo = edges_hz_[b];
        const double fhi = edges_hz_[b + 1];
        // Bins whose centre frequency k*bin_hz lies in [flo, fhi).
        int k0 = static_cast<int>(std::ceil(flo / bin_hz_));
        int k1 = static_cast<int>(std::ceil(fhi / bin_hz_));  // exclusive
        if (k0 < 1) k0 = 1;  // never use DC
        if (k1 > nyquist_bin) k1 = nyquist_bin;
        BandMap& m = map_[b];
        m.first_bin = k0;
        m.count = k1 > k0 ? k1 - k0 : 0;
        const double fc = std::sqrt(flo * fhi);
        m.center_bin = static_cast<float>(fc / bin_hz_);
        m.tilt_db = fc > params.tilt_pivot_hz
                        ? static_cast<float>(params.tilt_db_per_oct * std::log2(fc / params.tilt_pivot_hz))
                        : 0.0f;
    }
}

void BandAnalyzer::analyze(const float* left, const float* right, bool silent, const Params& params,
                           float* out) {
    const float* w = fft_.window();
    if (silent) {
        for (int i = 0; i < n_; ++i) { re_[i] = 0.0f; im_[i] = 0.0f; }
    } else {
        for (int i = 0; i < n_; ++i) {
            float s = 0.5f * (left[i] + right[i]);
            if (!(s == s)) s = 0.0f;  // NaN guard
            re_[i] = s * w[i];
            im_[i] = 0.0f;
        }
    }
    fft_.forward(re_.data(), im_.data());

    // Full-scale sine -> normalised magnitude 1.0 at its bin (Hann coherent gain 0.5).
    const float norm = 4.0f / static_cast<float>(n_);
    const int bins = n_ / 2;
    for (int k = 0; k <= bins; ++k) {
        const float mr = re_[k] * norm;
        const float mi = im_[k] * norm;
        power_[k] = mr * mr + mi * mi;
    }

    const float floor_db = params.db_floor < -1.0f ? params.db_floor : -1.0f;
    for (int b = 0; b < kBandCount; ++b) {
        const BandMap& m = map_[b];
        float p;
        if (m.count > 0) {
            float sum = 0.0f;
            for (int k = 0; k < m.count; ++k) sum += power_[m.first_bin + k];
            p = sum / static_cast<float>(m.count);
        } else {
            // Band narrower than one bin: interpolate power at the band centre.
            float c = m.center_bin;
            if (c < 1.0f) c = 1.0f;
            if (c > static_cast<float>(bins - 1)) c = static_cast<float>(bins - 1);
            const int k = static_cast<int>(c);
            const float f = c - static_cast<float>(k);
            p = power_[k] * (1.0f - f) + power_[k + 1] * f;
        }
        const float db = 10.0f * std::log10(p + 1e-20f) + m.tilt_db;
        float v = (db - floor_db) / -floor_db;
        if (!(v > 0.0f)) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        out[b] = v;
    }
}

}  // namespace grwave
