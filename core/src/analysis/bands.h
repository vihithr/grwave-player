// Spectrum analyzer: L+R mono sum -> Hann -> FFT -> 43 log bands mapped to 0..1.
#pragma once

#include <vector>

#include "analysis/fft.h"
#include "analysis/params.h"

namespace grwave {

constexpr int kBandCount = 43;

class BandAnalyzer {
public:
    BandAnalyzer(int sample_rate, int window_size, const Params& params);

    // Computes instantaneous band targets (0..1). silent = treat input as zeros. No allocation.
    void analyze(const float* left, const float* right, bool silent, const Params& params,
                 float* out_targets);

    // Band edge frequencies (kBandCount + 1 values), for tests and labels.
    const float* edges_hz() const { return edges_hz_; }
    float bin_hz() const { return bin_hz_; }

private:
    struct BandMap {
        int first_bin;   // inclusive, used when count > 0
        int count;       // bins whose centre lies in [lo, hi)
        float center_bin;  // fractional bin of the band centre (interpolation path)
        float tilt_db;
    };

    Fft fft_;
    int n_;
    float bin_hz_;
    float edges_hz_[kBandCount + 1];
    BandMap map_[kBandCount];
    std::vector<float> re_, im_, power_;
};

}  // namespace grwave
