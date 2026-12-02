// FFT and band analysis tests (design §8).
#include <cmath>
#include <vector>

#include "analysis/bands.h"
#include "analysis/fft.h"
#include "analysis/levels.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

GW_TEST(fft_impulse_is_flat) {
    grwave::Fft fft(256);
    std::vector<float> re(256, 0.0f), im(256, 0.0f);
    re[0] = 1.0f;
    fft.forward(re.data(), im.data());
    for (int k = 0; k < 256; ++k) {
        GW_CHECK(std::fabs(re[k] - 1.0f) < 1e-5f);
        GW_CHECK(std::fabs(im[k]) < 1e-5f);
    }
}

GW_TEST(fft_sine_lands_in_its_bin) {
    const int n = 2048;
    grwave::Fft fft(n);
    std::vector<float> re(n), im(n, 0.0f);
    for (int i = 0; i < n; ++i) re[i] = static_cast<float>(std::cos(2.0 * kPi * 100.0 * i / n));
    fft.forward(re.data(), im.data());
    int best = 0;
    float best_mag = 0.0f;
    for (int k = 0; k <= n / 2; ++k) {
        const float m = std::sqrt(re[k] * re[k] + im[k] * im[k]);
        if (m > best_mag) { best_mag = m; best = k; }
    }
    GW_CHECK(best == 100);
    GW_CHECK(std::fabs(best_mag - n / 2.0f) < 0.5f);
}

static void check_1khz(int sr, bool allow_edge_neighbour) {
    grwave_ctx* ctx = grwave_create(sr, 2048);
    GW_CHECK(ctx != nullptr);
    grwave::Params p;
    grwave::BandAnalyzer an(sr, 2048, p);
    for (int i = 0; i < 30; ++i) {
        fill_sine(ctx, 2048, 1000.0, sr, 1.0, 0.37 * i);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    int want = 0;
    while (want + 1 < grwave::kBandCount && an.edges_hz()[want + 1] <= 1000.0f) ++want;
    const int b = argmax_band(ctx);
    const float lo = an.edges_hz()[b];
    const float hi = an.edges_hz()[b + 1];
    bool ok = b == want;
    if (!ok && allow_edge_neighbour && (b == want - 1 || b == want + 1)) {
        // 1 kHz within one FFT bin of the shared edge: leakage legitimately splits the tone.
        const float edge = b < want ? an.edges_hz()[want] : an.edges_hz()[want + 1];
        ok = std::fabs(edge - 1000.0f) < an.bin_hz();
    }
    GW_CHECK_MSG(ok, "sr=%d argmax band %d spans %.1f..%.1f Hz (value %.3f), 1 kHz is in band %d", sr, b, lo, hi,
                 grwave_bands(ctx)[b], want);
    GW_CHECK(grwave_bands(ctx)[b] > 0.8f);
    grwave_destroy(ctx);
}

GW_TEST(sine_1khz_peaks_in_band_containing_1khz) {
    // At 48 kHz the tone sits clearly inside its band: strict.
    check_1khz(48000, false);
    // At 44.1 kHz 1 kHz is 1.9 Hz (0.09 bin) above the 998.1 Hz band edge, so the
    // Hann main lobe is split almost evenly between the two bands. Accept either side.
    check_1khz(44100, true);
    // Away from an edge the tone must land in its own band at 44.1 kHz too.
    grwave_ctx* ctx = grwave_create(44100, 2048);
    grwave::Params p;
    grwave::BandAnalyzer an(44100, 2048, p);
    const double f = std::sqrt(static_cast<double>(an.edges_hz()[24]) * an.edges_hz()[25]);  // band 24 centre
    for (int i = 0; i < 30; ++i) {
        fill_sine(ctx, 2048, f, 44100, 1.0, 0.37 * i);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    GW_CHECK_MSG(argmax_band(ctx) == 24, "centre tone %.1f Hz -> band %d", f, argmax_band(ctx));
    grwave_destroy(ctx);
}

GW_TEST(silence_gives_all_bands_zero) {
    grwave_ctx* ctx = grwave_create(48000, 2048);
    fill_silence(ctx, 2048);
    for (int i = 0; i < 60; ++i) grwave_frame(ctx, 1.0f / 60.0f, 1);
    for (int i = 0; i < GRWAVE_BAND_COUNT; ++i) {
        GW_CHECK(grwave_bands(ctx)[i] == 0.0f);
        GW_CHECK(grwave_band_peaks(ctx)[i] == 0.0f);
    }
    for (int i = 0; i < 4; ++i) GW_CHECK(grwave_levels(ctx)[i] == 0.0f);
    grwave_destroy(ctx);
}

GW_TEST(noise_fills_every_band_without_duplicates) {
    const int rates[] = {44100, 48000};
    for (int sr : rates) {
        grwave::Params p;
        grwave::BandAnalyzer an(sr, 2048, p);
        std::vector<float> l(2048), r(2048);
        unsigned s = 12345u;
        for (int i = 0; i < 2048; ++i) {
            s = s * 1664525u + 1013904223u;
            l[i] = r[i] = ((static_cast<float>(s >> 8) / 16777216.0f) * 2.0f - 1.0f) * 0.5f;
        }
        float out[grwave::kBandCount];
        an.analyze(l.data(), r.data(), false, p, out);
        for (int b = 0; b < grwave::kBandCount; ++b) {
            GW_CHECK_MSG(out[b] > 0.0f, "sr=%d band %d empty", sr, b);
            if (b > 0) GW_CHECK_MSG(out[b] != out[b - 1], "sr=%d band %d duplicates %d", sr, b, b - 1);
        }
        // Edges: log spaced, 30 Hz .. 16 kHz.
        GW_CHECK(std::fabs(an.edges_hz()[0] - 30.0f) < 0.01f);
        GW_CHECK(std::fabs(an.edges_hz()[grwave::kBandCount] - 16000.0f) < 0.5f);
    }
}

GW_TEST(levels_measure_full_scale_sine) {
    std::vector<float> x(2048);
    for (int i = 0; i < 2048; ++i) x[i] = static_cast<float>(std::sin(2.0 * kPi * 1000.0 * i / 48000.0));
    grwave::RawLevels lv{};
    grwave::measure_levels(x.data(), x.data(), 2048, false, -60.0f, lv);
    GW_CHECK(std::fabs(lv.rms_db[0] - (-3.01f)) < 0.1f);   // sine RMS = -3 dBFS
    GW_CHECK(lv.peak[0] > 0.999f);
    grwave::measure_levels(x.data(), x.data(), 2048, true, -60.0f, lv);
    GW_CHECK(lv.rms[0] == 0.0f && lv.peak[1] == 0.0f);
}
