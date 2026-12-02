// The player face (Phase 2c design §"The face", Revision 1, prior-study §7.1): one 960 x 540 canvas
// that is always a music player. Header (mark, archetype, transport, state, tempo, loudness), L/R channel
// wings along the stage edges, the stage window that hosts the active scene, the spectrum strip with its
// fixed scale, and the footer (now playing, whole-track overview, canvas track list, telemetry bay).
// The costume decorates rails, corners, wings and cells and grows with the reveal; DORMANT still shows
// the whole player, cold and clean. Layout constants are in stage units; scenes only get the window.
#pragma once

#include "analysis/features.h"
#include "costumes/forms.h"
#include "dynamics/history.h"
#include "layouts/frame.h"
#include "layouts/stage.h"
#include "render/drawlist.h"
#include "render/geom.h"
#include "scenes/scene.h"
#include "show/director.h"

namespace grwave {
namespace face {

// ---- geometry (stage units, 960 x 540) --------------------------------------------------------------
// Landscape face (stage::kLandscape). The drawing code reads the active layout from stage::Geo::lay.
constexpr Rect kHeader = stage::kLandscape.header;
constexpr Rect kRailTop = stage::kLandscape.rail_top;
constexpr Rect kWingL = stage::kLandscape.wing_l;
constexpr Rect kWingR = stage::kLandscape.wing_r;
constexpr float kWingLabelH = stage::kLandscape.wing_label_h;   // label row at the top of each wing
constexpr Rect kTab = stage::kLandscape.tab;                    // window title tab (scene, mode)
constexpr Rect kWindow = stage::kLandscape.window;              // the scene body: scenes draw only here
constexpr Rect kStrip = stage::kLandscape.strip;
constexpr Rect kPlot = stage::kLandscape.plot;                  // spectrum bars; baseline = bottom
constexpr Rect kRailBottom = stage::kLandscape.rail_bottom;
constexpr Rect kFooter = stage::kLandscape.footer;
constexpr float kNowY = stage::kLandscape.now_y;                // top of the NOW PLAYING line
constexpr Rect kOverview = stage::kLandscape.overview;
constexpr Rect kList = stage::kLandscape.list;                  // two rows of track cells
constexpr Rect kBay = stage::kLandscape.bay;                    // telemetry bay

constexpr int kListCols = 3;   // three wide cells per row: a title reads to ~22 characters
constexpr int kListRows = 2;
constexpr int kListPage = kListCols * kListRows;
constexpr int kWingRows = 43;                     // head row in the middle, 21 each side
constexpr int kWingHistory = 24;                  // delayed rows kept per wing
constexpr float kWingRate = 32.0f;                // history rows per second (a hit reaches the end in ~0.66 s)

// ---- host data (owned by the context, set through the C ABI) ----------------------------------------
constexpr int kOverviewMaxPoints = 1024;
constexpr int kPlaylistBytes = 16384;
constexpr int kPlaylistMaxItems = 256;

struct Item {
    int off;        // title start in the playlist text
    int len;        // title bytes
    float dur;      // seconds, 0 = unknown
};

struct Data {
    const float* overview = nullptr;   // points pairs [peakL, peakR], 0..1
    int overview_points = 0;
    const char* text = nullptr;        // playlist UTF-8 text (titles are slices)
    const Item* items = nullptr;
    int count = 0;
    int current = -1;                  // index shown as the playing cell (the ended track in SIGNAL LOST)
    int page = 0;
    // display range of the overview peaks in dB (set once per track; shape remap, not a dB scale)
    float ov_lo_db = -36.0f, ov_hi_db = 0.0f;
};

// Parses "<duration_s>\t<title>\n" lines. Returns the item count (<= max_items).
int parse_playlist(const char* text, int bytes, Item* items, int max_items);

// Display range of an overview: lo = 10th percentile of the per-point peak dB, hi = the track max,
// at least 4 dB apart, so a compressed master still shows its shape. Allocation-free.
void overview_range(const float* pairs, int points, float* lo_db, float* hi_db);

// ---- per-context face state (no heap; reset on stop / track change / seek) ---------------------------
struct State {
    HistoryRing<kWingHistory, 2> wing[2];   // per channel: [envelope, hit]
    float pulse = 0.0f;                     // playing-cell lamp, set on downbeat / low hit, ~180 ms release
    float bpm_held = 0.0f;                  // last locked tempo, shown dimmed while paused or briefly unlocked
    float bpm_age = 1e9f;                   // seconds of playing since the lock was last seen
    float clock = 0.0f;                     // face motion clock: frozen while not playing
    float last_hit = 0.0f;
    void reset();
};

// Advances the face state once per frame. playing = host state 1.
void step(State& st, const Features& f, float dt, bool playing, bool reduced_motion);

// Window (scene body) in CSS px.
Rect window(const stage::Geo& g);

// Everything outside the window. Drawn before the scene (the scene is clipped to the window).
void draw(DrawList& dl, const stage::Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene,
          const forms::Look& k, const State& st, const Data& d);

// Canvas click mapping. kind: 0 none, 1 track (index), 2 seek (t 0..1), 3 page (index = delta +-1),
// 4 add (the + SUMMON cell: the host opens its file picker).
struct Hit {
    int kind = 0;
    int index = -1;
    float t = 0.0f;
};
Hit hit_test(const stage::Geo& g, const Data& d, float x, float y);

// Number of list pages for a count (>= 1).
inline int page_count(int count) { return count <= kListPage ? 1 : (count + kListPage - 1) / kListPage; }

}  // namespace face
}  // namespace grwave
