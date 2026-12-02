// Synthetic signals and frame drivers shared by the tests.
#pragma once

#include <cmath>

#include "grwave/grwave.h"

namespace grwave_test {

constexpr double kPi = 3.14159265358979323846;

inline void fill_sine(grwave_ctx* ctx, int n, double freq, double sr, double amp, double phase0 = 0.0) {
    float* l = grwave_input_buffer(ctx, 0);
    float* r = grwave_input_buffer(ctx, 1);
    for (int i = 0; i < n; ++i) {
        const float v = static_cast<float>(amp * std::sin(phase0 + 2.0 * kPi * freq * i / sr));
        l[i] = v;
        r[i] = v;
    }
}

inline void fill_silence(grwave_ctx* ctx, int n) {
    float* l = grwave_input_buffer(ctx, 0);
    float* r = grwave_input_buffer(ctx, 1);
    for (int i = 0; i < n; ++i) { l[i] = 0.0f; r[i] = 0.0f; }
}

// Deterministic white noise in -amp..amp.
inline void fill_noise(grwave_ctx* ctx, int n, unsigned seed, float amp) {
    float* l = grwave_input_buffer(ctx, 0);
    float* r = grwave_input_buffer(ctx, 1);
    unsigned s = seed;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        const float a = (static_cast<float>(s >> 8) / 16777216.0f) * 2.0f - 1.0f;
        s = s * 1664525u + 1013904223u;
        const float b = (static_cast<float>(s >> 8) / 16777216.0f) * 2.0f - 1.0f;
        l[i] = a * amp;
        r[i] = b * amp;
    }
}

inline int argmax_band(grwave_ctx* ctx) {
    const float* b = grwave_bands(ctx);
    int best = 0;
    for (int i = 1; i < GRWAVE_BAND_COUNT; ++i)
        if (b[i] > b[best]) best = i;
    return best;
}

inline float max_band(grwave_ctx* ctx) {
    const float* b = grwave_bands(ctx);
    float m = 0.0f;
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) m = b[i] > m ? b[i] : m;
    return m;
}

}  // namespace grwave_test
