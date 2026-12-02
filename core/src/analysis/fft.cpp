#include "analysis/fft.h"

#include <cmath>

namespace grwave {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

bool is_power_of_two(int n) { return n > 0 && (n & (n - 1)) == 0; }

Fft::Fft(int size) : n_(size), bitrev_(size), cos_(size / 2), sin_(size / 2), window_(size) {
    int bits = 0;
    while ((1 << bits) < n_) ++bits;
    for (int i = 0; i < n_; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b) r |= ((i >> b) & 1) << (bits - 1 - b);
        bitrev_[i] = r;
    }
    for (int k = 0; k < n_ / 2; ++k) {
        const double a = -2.0 * kPi * k / n_;
        cos_[k] = static_cast<float>(std::cos(a));
        sin_[k] = static_cast<float>(std::sin(a));
    }
    // Periodic Hann (exact coherent gain 0.5).
    for (int i = 0; i < n_; ++i)
        window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / n_));
}

void Fft::forward(float* re, float* im) const {
    for (int i = 0; i < n_; ++i) {
        const int j = bitrev_[i];
        if (j > i) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= n_; len <<= 1) {
        const int half = len >> 1;
        const int step = n_ / len;
        for (int start = 0; start < n_; start += len) {
            for (int k = 0; k < half; ++k) {
                const float wr = cos_[k * step];
                const float wi = sin_[k * step];
                const int a = start + k;
                const int b = a + half;
                const float tr = re[b] * wr - im[b] * wi;
                const float ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

}  // namespace grwave
