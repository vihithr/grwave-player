// Song map (Phase 2d): a whole-track analysis that plans the activation ahead of time.
// The host decodes the track and feeds it in chunks; SongMapBuilder turns it into a SongMap: a bar grid, a smoothed
// intensity per bar, labelled sections (INTRO .. OUTRO), a planned activation state per bar and the POSSESSED
// regions. The map is plain data (no pointers, copyable) and the builder owns every work buffer, allocated once in
// begin(). Nothing here runs in the per-frame loop except the inline lookups of SongMap.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "analysis/params.h"

namespace grwave {

namespace sm { struct SongMapWork; }   // builder internals, songmap_internal.h

constexpr int kSongMapMaxBars = 1024;
constexpr int kSongMapMaxSections = 128;
constexpr int kSongMapMaxRegions = 32;
constexpr int kSongMapChunk = 16384;       // frames per feed() call, per channel
constexpr int kSongMapMaxFrames = 32768;   // analysis frames; a longer track makes the builder double the hop

// Same order as LABELS in the prototype.
enum SectionLabel { kSecIntro = 0, kSecVerse, kSecLift, kSecBuild, kSecClimax, kSecBreak, kSecOutro, kSecLabelCount };

struct SongMapSection {
    float t0 = 0.0f, t1 = 0.0f;   // seconds, [t0, t1)
    int label = kSecVerse;        // SectionLabel
    float score = 0.0f;           // section intensity score (z-like, 0 = the track's average)
    int bar0 = 0, bar1 = 0;       // bar index range [bar0, bar1)
};

struct SongMapRegion {
    int bar0 = 0, bar1 = 0;       // planned POSSESSED bars [bar0, bar1)
};

struct SongMap {
    bool valid = false;           // false until a builder finished successfully
    float duration_s = 0.0f;      // length of the analysed track, seconds
    int sample_rate = 0;          // Hz of the fed audio
    float bpm = 0.0f;             // global tempo, BPM (0 when none)
    float conf = 0.0f;            // 0..1 normalised autocorrelation at the beat lag
    bool locked = false;          // conf >= lock_conf: the bar grid is trusted
    int n_bars = 0;               // bars in the grid
    float bar_t[kSongMapMaxBars + 1] = {};      // bar edges, seconds; bar i spans [bar_t[i], bar_t[i+1])
    float bar_i[kSongMapMaxBars] = {};          // smoothed intensity (Is) per bar, z-like
    std::uint8_t bar_state[kSongMapMaxBars] = {};   // planned ActivationState per bar (0 DORMANT .. 3 POSSESSED)
    float bar_anticip[kSongMapMaxBars] = {};    // 0..1 anticipation ramp before a planned rise
    bool silent_bar[kSongMapMaxBars] = {};      // bar below silence_db
    int n_sections = 0;
    SongMapSection sections[kSongMapMaxSections];
    int n_regions = 0;
    SongMapRegion regions[kSongMapMaxRegions];
    int climax_count = 0;         // POSSESSED regions (== n_regions once built; every CLIMAX section overlaps one)
    float phrase = 0.0f;          // bars per phrase of the grid (4 typical), 0 unknown
    float share = 0.0f;           // POSSESSED share of the audible time, 0..1

    // Index of the bar containing t (clamped to 0..n_bars-1), -1 when the map has no bars.
    int bar_at(float t) const {
        if (n_bars <= 0) return -1;
        int lo = 0, hi = n_bars - 1;
        while (lo < hi) {
            const int mid = (lo + hi + 1) / 2;
            if (bar_t[mid] <= t) lo = mid; else hi = mid - 1;
        }
        return lo;
    }
    // Index of the section containing t (clamped), -1 when there are none.
    int section_at(float t) const {
        if (n_sections <= 0) return -1;
        int lo = 0, hi = n_sections - 1;
        while (lo < hi) {
            const int mid = (lo + hi + 1) / 2;
            if (sections[mid].t0 <= t) lo = mid; else hi = mid - 1;
        }
        return lo;
    }
    // Bars from `bar` to the start of the next POSSESSED region (the planned entry, so the countdown ends where the
    // state changes; 0 = the bar is its first), or -1 when none follows. A map without regions (hand-built) falls
    // back to the CLIMAX sections.
    int next_climax_bar(int bar) const {
        if (n_regions > 0) {
            for (int i = 0; i < n_regions; ++i)
                if (regions[i].bar0 >= bar) return regions[i].bar0 - bar;
            return -1;
        }
        for (int i = 0; i < n_sections; ++i)
            if (sections[i].label == kSecClimax && sections[i].bar0 >= bar) return sections[i].bar0 - bar;
        return -1;
    }
};

enum SongMapState { kSongMapIdle = 0, kSongMapFeeding = 1, kSongMapFinalizing = 2, kSongMapDone = 3, kSongMapFailed = 4 };

class SongMapBuilder {
public:
    SongMapBuilder();
    ~SongMapBuilder();
    SongMapBuilder(const SongMapBuilder&) = delete;
    SongMapBuilder& operator=(const SongMapBuilder&) = delete;

    // Tuning for the next begin() (defaults mirror the prototype).
    void set_params(const SongMapParams& p) { params_ = p; }
    // Starts a new analysis (clears any previous map). Returns 0 ok, <0 on bad arguments or a track longer than the
    // capacity. Allocates every work buffer here.
    int begin(int sample_rate, float duration_s);
    // Core-owned input buffer of kSongMapChunk floats for channel 0 (left) or 1 (right); stable after begin().
    float* buffer(int channel);
    // The host wrote `frames` (<= kSongMapChunk) frames into both buffers.
    void feed(int frames);
    // After the last feed: runs about `work_units` of analysis. >0 call again, 0 done, <0 failed.
    int step(int work_units);
    // Drops the map and the buffers; state returns to idle.
    void clear();

    const SongMap& result() const { return map_; }
    int state() const { return state_; }
    int frames_fed() const { return fed_; }
    // Analysis work state, for the offline tools and tests (null when idle).
    const sm::SongMapWork* work() const { return work_.get(); }

private:
    int state_ = kSongMapIdle;
    int rate_ = 0;
    float duration_s_ = 0.0f;
    int fed_ = 0;                 // frames received so far
    std::vector<float> in_[2];    // the two chunk buffers
    SongMapParams params_;
    std::unique_ptr<sm::SongMapWork> work_;   // analysis state, allocated by begin()
    SongMap map_;
};

}  // namespace grwave
