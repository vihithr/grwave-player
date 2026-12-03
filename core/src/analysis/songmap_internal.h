// Song map builder internals (Phase 2d): the work state shared by the analysis stages. Not part of the public API.
// Stages, in order: frames (streaming, inside feed) -> onset -> tempo -> beats -> bars -> bar features -> peaks of
// the onset envelope -> rate trend -> intensity -> sections (songmap_sections.cpp). Every buffer is sized once in
// SongMapWork::init(); the stages only index into it. Each stage function does one quantum (about half a
// millisecond of work) per call and returns true when the stage is complete, so step() can stay short.
#pragma once

#include <vector>

#include "analysis/fft.h"
#include "analysis/params.h"
#include "analysis/songmap.h"

namespace grwave {
namespace sm {

constexpr int kFrameN = 2048;           // STFT size at the analysis rate
constexpr int kBaseHop = 512;           // hop at the analysis rate (doubled and so on for very long tracks)
constexpr int kBins = kFrameN / 2 + 1;
constexpr int kChroma = 12;
constexpr int kRtFft = 4096;            // rate-trend spectrum size
constexpr int kDecTaps = 31;            // half-band decimator
constexpr int kDecDelay = (kDecTaps - 1) / 2;

// Order of the robust z-scores in BarStore::z (first seven follow SongMapParams::floor).
enum { kZLoud = 0, kZLow, kZHigh, kZCent, kZOns, kZWidth, kZPeaks, kZLowshare, kZTension, kZCount };

// Per-frame features (the prototype's `ff` dict), one value per analysis frame.
struct FrameStore {
    int n = 0;                 // frames computed so far
    int cap = 0;               // frames the arrays can hold
    std::vector<float> pow, side, low, high, cent, flux, lflux, peaks, height;
    std::vector<float> chroma; // cap * kChroma
};

// Per-bar features and the intensity (the prototype's `B`, `Z`, `I`, `Is`).
struct BarStore {
    int n = 0;
    double edges[kSongMapMaxBars + 1] = {};   // seconds
    float loud[kSongMapMaxBars] = {}, low[kSongMapMaxBars] = {}, lowshare[kSongMapMaxBars] = {};
    float high[kSongMapMaxBars] = {}, cent[kSongMapMaxBars] = {}, ons[kSongMapMaxBars] = {};
    float width[kSongMapMaxBars] = {}, peaks[kSongMapMaxBars] = {}, height[kSongMapMaxBars] = {};
    float flux[kSongMapMaxBars] = {}, dur[kSongMapMaxBars] = {};
    float pc_active[kSongMapMaxBars] = {}, entropy[kSongMapMaxBars] = {};
    float hchange[kSongMapMaxBars] = {}, keydist[kSongMapMaxBars] = {};
    float chroma_n[kSongMapMaxBars][kChroma] = {};   // chroma / its maximum
    bool silent[kSongMapMaxBars] = {};
    float acc[kSongMapMaxBars] = {};                  // accelerando, 0..2
    float I[kSongMapMaxBars] = {}, Is[kSongMapMaxBars] = {};
    float z[kZCount][kSongMapMaxBars] = {};
};

// Streaming front end: half-band decimator (rates above 32 kHz), mono / side, 2048-point STFT frames. Samples go in
// one by one, so the result does not depend on how the input is chunked. Two frames share one complex FFT.
class FrameStage {
public:
    FrameStage();
    void init(int rate, int hop, FrameStore* store);   // sizes everything
    void push(const float* l, const float* r, int n);
    void flush();                                       // end of input: decimator tail, the last frame pair

    int an_rate() const { return an_rate_; }
    long long samples_in() const { return in_count_; }

private:
    void push_decimated(float l, float r);
    void window_frame(bool second);
    void run_pair(bool have_second);
    void spectrum_features(int f, const float* mag);

    FrameStore* fr_ = nullptr;
    Fft fft_;
    int rate_ = 0, an_rate_ = 0, hop_ = kBaseHop;
    bool decimate_ = false;
    double h_[kDecTaps] = {};
    float dl_[2][32] = {};
    long long in_count_ = 0;       // input samples received (per channel)
    // analysis-rate ring (mono, side)
    float ring_m_[kFrameN] = {}, ring_s_[kFrameN] = {};
    long long count_ = 0;          // analysis samples produced
    long long next_end_ = kFrameN; // count at which the next frame is complete
    int next_frame_ = 0;
    int pend_ = -1;                // frame waiting for its pair (windowed in re_)
    std::vector<float> win_, re_, im_, mag_a_, mag_b_, prev_lm_;
    // bin ranges
    int kl0_ = 0, kl1_ = 0, kh0_ = 0, kh1_ = 0, kc0_ = 0, kc1_ = 0, kf0_ = 0, kf1_ = 0, kfl1_ = 0;
    int kch0_ = 0, kch1_ = 0, kpk0_ = 0, kpk1_ = 0;
    double bin_hz_ = 0.0;
    bool first_ = true;
};

struct SongMapWork {
    SongMapWork();

    // Returns 0, or <0 when the arguments need more memory than the capacity.
    int init(const SongMapParams& params, int rate, float duration_s);

    SongMapParams p;
    int rate = 0;
    int hop = kBaseHop;            // analysis hop
    double fps = 0.0;              // frames per second
    double dur_s = 0.0;            // seconds of audio actually fed (set when finalizing starts)
    FrameStore fr;
    FrameStage frames;

    // onset envelope and the running sums behind its moving means
    std::vector<double> onset, cs1, cs2;
    std::vector<unsigned char> onset_peak;   // peak picks of the onset envelope (bar onset density)

    // tempo
    std::vector<double> acf;       // normalised autocorrelation at lags 0..acf_n-1
    int acf_n = 0;
    int lag_lo = 0, lag_hi = 0;
    double bpm = 0.0, lag = 0.0, conf = 0.0;

    // beats
    std::vector<double> dp_c, dp_pen;
    std::vector<int> dp_p;
    int dp_lo = 1, dp_hi = 1;
    double dp_inv_std = 0.0;
    std::vector<int> beats;
    int n_beats = 0;
    int phase = 0;                 // downbeat phase among the beats (0..3)

    BarStore bars;

    // rate trend
    int rt_w = 0, rt_hop = 0, rt_sep = 0, rt_nb = 0, rt_starts = 0, n_rt = 0;
    std::vector<float> rt_win, rt_fg_frac, rt_ker_a;
    std::vector<int> rt_fg_idx;
    std::vector<float> rt_re, rt_im, rt_sa, rt_sb, rt_tmp;
    std::vector<double> rt_t, rt_d, rt_c;
    Fft rt_fft;

    std::vector<double> scratch;   // sorting space for the medians (kSongMapMaxBars)

    // segmentation (songmap_sections.cpp)
    std::vector<double> seg_v;     // kSongMapMaxBars * 19 feature rows of the self-similarity matrix
    std::vector<double> seg_nov;   // 2 * kSongMapMaxBars novelty curves (K = 8, 4)
    double seg_smean = 0.0;        // mean of the self-similarity matrix (padding of the checkerboard kernel)
    int seg_ph = 0;                // phrase offset in bars (0..3)
    double sec_thr = 0.0;          // climax threshold on the section score (for the tools)

    // Mean of the numpy 'same' window of `win` taps around frame i over a prefix-sum array (zero padded at the edges).
    double window_mean(const std::vector<double>& cs, int win, int i) const {
        const int lo = i - win / 2 < 0 ? 0 : i - win / 2;
        const int hi = i + (win - 1) - win / 2 > fr.n - 1 ? fr.n - 1 : i + (win - 1) - win / 2;
        return (cs[hi + 1] - cs[lo]) / win;
    }

    // state machine
    int stage = 0;
    int cursor = 0;
    int cursor2 = 0;
    bool flushed = false;
};

// ---- stages (songmap_rhythm.cpp, songmap_bars.cpp, songmap_sections.cpp) --------------------------------------
bool onset_step(SongMapWork& w);
bool tempo_acf_step(SongMapWork& w);
void tempo_pick(SongMapWork& w);
bool beats_dp_step(SongMapWork& w);
// Backtrace, downbeat phase and bar edges. 0 ok, <0 when the grid does not fit the capacity.
int bars_from_beats_step(SongMapWork& w);
bool rate_trend_step(SongMapWork& w);
void accel_per_bar(SongMapWork& w);                // fills bars.acc from the rate trend
bool onset_peaks_step(SongMapWork& w);
bool bar_features_step(SongMapWork& w);
void intensity_step(SongMapWork& w);               // robust z-scores, I, Is

// TODO(S3): segmentation, labels, state plan, POSSESSED regions; fills `map` and sets map.valid. One quantum per call;
// returns true when finished. The stub in songmap_sections.cpp finishes at once and leaves the map invalid.
bool finalize_sections(SongMapWork& w, SongMap& map);

}  // namespace sm
}  // namespace grwave
