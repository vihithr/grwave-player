// Radix-2 iterative complex FFT with precomputed twiddles and a Hann window.
#pragma once

#include <vector>

namespace grwave {

class Fft {
public:
    // size must be a power of two. Allocates once.
    explicit Fft(int size);

    int size() const { return n_; }
    const float* window() const { return window_.data(); }

    // In-place forward transform of n complex values (re, im arrays). No allocation.
    void forward(float* re, float* im) const;

private:
    int n_;
    std::vector<int> bitrev_;
    std::vector<float> cos_;   // n/2 twiddles
    std::vector<float> sin_;
    std::vector<float> window_;
};

bool is_power_of_two(int n);

}  // namespace grwave
