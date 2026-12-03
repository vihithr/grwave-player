// Song map builder: the state machine (begin / feed / step) over the analysis stages. See songmap.h.
// feed() runs the streaming front end (decimator, STFT, frame features) as the audio arrives; step() resumes the
// finalize stages one quantum at a time (songmap_rhythm.cpp, songmap_bars.cpp, songmap_sections.cpp).
#include "analysis/songmap.h"

#include <algorithm>
#include <cmath>

#include "analysis/songmap_internal.h"

namespace grwave {

namespace {
// Longest accepted track. shortcut: 30 min keeps the bar grid (<= 1024 bars at >= 78 BPM) and the doubled-hop frame
// count inside capacity; raise it together with kSongMapMaxBars.
constexpr float kMaxDurationS = 1800.0f;

enum Stage {
    kStOnset = 0, kStAcf, kStBeats, kStBars, kStPeaks, kStBarFeatures, kStRate, kStIntensity, kStSections
};
}  // namespace

namespace sm {

SongMapWork::SongMapWork() : rt_fft(kRtFft) {}

int SongMapWork::init(const SongMapParams& params, int rate_hz, float duration_s) {
    p = params;
    rate = rate_hz;
    const bool dec = rate > 32000;
    const double est_an = std::ceil(static_cast<double>(duration_s) * rate) / (dec ? 2.0 : 1.0);
    // Analysis frames at the base hop, with 2 % slack for a host that feeds slightly more than it announced. A longer
    // track widens the hop (whole multiples of 512) so the frame count stays inside kSongMapMaxFrames.
    const double frames1 = est_an >= kFrameN ? 1.0 + (est_an - kFrameN) / kBaseHop : 0.0;
    const int mult = std::max(1, static_cast<int>(std::ceil((frames1 * 1.02 + 4.0) / kSongMapMaxFrames)));
    hop = kBaseHop * mult;
    const double frames_est = est_an >= kFrameN ? 1.0 + (est_an - kFrameN) / hop : 0.0;
    const int cap = std::min(kSongMapMaxFrames, static_cast<int>(frames_est * 1.02) + 4);
    fps = static_cast<double>(dec ? rate / 2 : rate) / hop;

    fr.n = 0;
    fr.cap = cap;
    for (std::vector<float>* v : {&fr.pow, &fr.side, &fr.low, &fr.high, &fr.cent, &fr.flux, &fr.lflux, &fr.peaks, &fr.height})
        v->assign(cap, 0.0f);
    fr.chroma.assign(static_cast<size_t>(cap) * kChroma, 0.0f);
    frames.init(rate, hop, &fr);

    onset.assign(cap, 0.0);
    cs1.assign(cap + 1, 0.0);
    cs2.assign(cap + 1, 0.0);
    onset_peak.assign(cap, 0);
    lag_lo = static_cast<int>(std::floor(60.0 * fps / p.tempo_hi));
    lag_hi = static_cast<int>(std::ceil(60.0 * fps / p.tempo_lo));
    acf_n = 2 * lag_hi + 2;
    acf.assign(acf_n, 0.0);
    dp_c.assign(cap, 0.0);
    dp_p.assign(cap, -1);
    dp_pen.assign(2 * lag_hi + 4, 0.0);
    beats.assign(cap, 0);
    scratch.assign(kSongMapMaxBars, 0.0);
    seg_v.assign(static_cast<size_t>(kSongMapMaxBars) * (kChroma + 7), 0.0);
    seg_nov.assign(2 * static_cast<size_t>(kSongMapMaxBars), 0.0);

    // rate trend
    rt_w = static_cast<int>(std::nearbyint(p.rt_win_s * fps));
    rt_hop = std::max(1, static_cast<int>(std::nearbyint(p.rt_hop_s * fps)));
    rt_sep = static_cast<int>(std::nearbyint(p.rt_sep_s * fps));
    rt_nb = static_cast<int>(std::log2(p.rt_f1 / p.rt_f0) * p.rt_bpo) + 1;
    rt_win.assign(std::max(rt_w, 1), 1.0f);
    for (int i = 0; i < rt_w && rt_w > 1; ++i)
        rt_win[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * i / (rt_w - 1)));
    rt_fg_idx.assign(rt_nb, 0);
    rt_fg_frac.assign(rt_nb, 0.0f);
    for (int k = 0; k < rt_nb; ++k) {
        const double pos = p.rt_f0 * std::pow(2.0, static_cast<double>(k) / p.rt_bpo) * kRtFft / fps;
        const int i0 = static_cast<int>(std::floor(pos));
        rt_fg_idx[k] = std::min(i0, kRtFft / 2);
        rt_fg_frac[k] = static_cast<float>(pos - i0);
    }
    rt_ker_a.assign(7, 0.0f);
    for (int d = -3; d <= 3; ++d) rt_ker_a[d + 3] = static_cast<float>(std::exp(-0.5 * (d / 1.2) * (d / 1.2)));
    rt_re.assign(kRtFft, 0.0f);
    rt_im.assign(kRtFft, 0.0f);
    rt_sa.assign(rt_nb, 0.0f);
    rt_sb.assign(rt_nb, 0.0f);
    rt_tmp.assign(2 * (kRtFft / 2 + 1) + rt_nb, 0.0f);
    const int rt_cap = cap / rt_hop + 2;
    rt_t.assign(rt_cap, 0.0);
    rt_d.assign(rt_cap, 0.0);
    rt_c.assign(rt_cap, 0.0);
    return 0;
}

}  // namespace sm

SongMapBuilder::SongMapBuilder() = default;
SongMapBuilder::~SongMapBuilder() = default;

int SongMapBuilder::begin(int sample_rate, float duration_s) {
    clear();
    if (sample_rate < 8000 || sample_rate > 768000) return -1;
    if (!(duration_s > 0.0f) || duration_s > kMaxDurationS) return -2;
    rate_ = sample_rate;
    duration_s_ = duration_s;
    in_[0].assign(kSongMapChunk, 0.0f);
    in_[1].assign(kSongMapChunk, 0.0f);
    work_.reset(new sm::SongMapWork());
    work_->init(params_, sample_rate, duration_s);
    state_ = kSongMapFeeding;
    return 0;
}

float* SongMapBuilder::buffer(int channel) {
    if (state_ == kSongMapIdle || channel < 0 || channel > 1) return nullptr;
    return in_[channel].data();
}

void SongMapBuilder::feed(int frames) {
    if (state_ != kSongMapFeeding || frames <= 0) return;
    if (frames > kSongMapChunk) frames = kSongMapChunk;
    work_->frames.push(in_[0].data(), in_[1].data(), frames);
    fed_ += frames;
}

int SongMapBuilder::step(int work_units) {
    if (state_ == kSongMapIdle || state_ == kSongMapFailed) return -1;
    if (state_ == kSongMapDone) return 0;
    sm::SongMapWork& w = *work_;
    if (state_ == kSongMapFeeding) {
        w.dur_s = static_cast<double>(w.frames.samples_in()) / rate_;
        w.frames.flush();
        w.stage = kStOnset;
        w.cursor = w.cursor2 = 0;
        state_ = kSongMapFinalizing;
        if (w.fr.n < 2 * w.lag_hi + 2) {   // too short to carry a tempo: done, the map stays invalid
            state_ = kSongMapDone;
            return 0;
        }
    }
    auto next = [&w](int stage) {
        w.stage = stage;
        w.cursor = w.cursor2 = 0;
    };
    for (int units = std::max(1, work_units); units > 0; --units) {
        switch (w.stage) {
            case kStOnset:
                if (sm::onset_step(w)) next(kStAcf);
                break;
            case kStAcf:
                if (sm::tempo_acf_step(w)) {
                    sm::tempo_pick(w);
                    next(kStBeats);
                }
                break;
            case kStBeats:
                if (sm::beats_dp_step(w)) next(kStBars);
                break;
            case kStBars:
                if (sm::bars_from_beats_step(w) < 0) {
                    state_ = kSongMapFailed;   // the bar grid does not fit kSongMapMaxBars
                    return -3;
                }
                next(kStPeaks);
                break;
            case kStPeaks:
                if (sm::onset_peaks_step(w)) next(kStBarFeatures);
                break;
            case kStBarFeatures:
                if (sm::bar_features_step(w)) next(kStRate);
                break;
            case kStRate:
                if (sm::rate_trend_step(w)) next(kStIntensity);
                break;
            case kStIntensity: {
                sm::accel_per_bar(w);
                sm::intensity_step(w);
                const sm::BarStore& b = w.bars;
                map_.duration_s = static_cast<float>(w.dur_s);
                map_.sample_rate = rate_;
                map_.bpm = static_cast<float>(w.bpm);
                map_.conf = static_cast<float>(w.conf);
                map_.locked = w.conf >= w.p.lock_conf;
                map_.n_bars = b.n;
                for (int i = 0; i <= b.n; ++i) map_.bar_t[i] = static_cast<float>(b.edges[i]);
                for (int i = 0; i < b.n; ++i) {
                    map_.bar_i[i] = b.Is[i];
                    map_.silent_bar[i] = b.silent[i];
                }
                next(kStSections);
                break;
            }
            default:
                if (sm::finalize_sections(w, map_)) {
                    state_ = kSongMapDone;
                    return 0;
                }
                break;
        }
    }
    return 1;
}

void SongMapBuilder::clear() {
    state_ = kSongMapIdle;
    rate_ = 0;
    duration_s_ = 0.0f;
    fed_ = 0;
    in_[0] = std::vector<float>();
    in_[1] = std::vector<float>();
    work_.reset();
    map_ = SongMap();
}

}  // namespace grwave
