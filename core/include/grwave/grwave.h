/*
 * GRʷAVE Player core — public C ABI.
 *
 * The core is a pure function of (PCM window, dt, params, viewport) -> draw list.
 * It never touches audio devices, files, the DOM, the OS or a clock.
 * Only POD types cross this boundary.
 */
#ifndef GRWAVE_GRWAVE_H
#define GRWAVE_GRWAVE_H

#define GRWAVE_ABI_VERSION      5   /* v5 adds the song map calls; v1..v4 calls unchanged */
#define GRWAVE_SONGMAP_CHUNK        16384
#define GRWAVE_SONGMAP_MAX_SECTIONS 128
#define GRWAVE_OVERVIEW_MAX_POINTS 1024
#define GRWAVE_PLAYLIST_BYTES   16384
#define GRWAVE_PLAYLIST_MAX_ITEMS 256
#define GRWAVE_DRAWLIST_VERSION 0x00010001   /* major << 16 | minor */
#define GRWAVE_BAND_COUNT       43
#define GRWAVE_ARCHETYPE_COUNT  4

#ifdef __cplusplus
extern "C" {
#endif

typedef struct grwave_ctx grwave_ctx;

grwave_ctx* grwave_create(int sample_rate, int window_size);  /* window_size: 2048 */
void        grwave_destroy(grwave_ctx*);

/* Host writes window_size float32 samples (-1..1) per channel before each frame. 0 = L, 1 = R. */
float*      grwave_input_buffer(grwave_ctx*, int channel);

void        grwave_set_viewport(grwave_ctx*, float css_width, float css_height, float dpr);
void        grwave_set_layout(grwave_ctx*, int layout_id);          /* 0 = Telemetry */
/* Param ids: 0 attack_s, 1 release_s, 2 peak_hold_s, 3 peak_gravity, 4 db_floor,
 * 5 reduced_motion (0/1), 6 time_s, 7 contest_mode (0 manual, 1 contest), 8 contest_period_s,
 * 9 show_mode (0/1), 10 show_min_scene_s. */
void        grwave_set_param(grwave_ctx*, int param_id, float value);
void        grwave_set_track_info(grwave_ctx*, const char* utf8_title, float position_s, float duration_s);
/* Stop / track change / end: clears meters and activation (not the archetype pick). */
void        grwave_reset(grwave_ctx*);

/* Manual archetype pick, 0..3 (C-01..C-04). In contest mode the turn restarts from this pick. */
void        grwave_set_archetype(grwave_ctx*, int archetype_id);

/* state: 0 = stopped, 1 = playing, 2 = paused. When not playing, core treats input as silence. */
void        grwave_frame(grwave_ctx*, float dt_seconds, int state);

const float* grwave_drawlist_data(grwave_ctx*);
int          grwave_drawlist_length(grwave_ctx*);                   /* in floats */
const char*  grwave_strings_data(grwave_ctx*);
int          grwave_strings_length(grwave_ctx*);                    /* in bytes */

const float* grwave_bands(grwave_ctx*);      /* 43 smoothed values, 0..1 */
const float* grwave_band_peaks(grwave_ctx*); /* 43 peak-cap values, 0..1 */
const float* grwave_levels(grwave_ctx*);     /* [rmsL, rmsR, peakL, peakR], 0..1 */

/* [state 0..3, reveal 0..1, surge 0..1, drive, energy, onset, hi_density, width] */
const float* grwave_activation(grwave_ctx*);
/* [archetype, prev_archetype, transition_t 0..1 (1 = settled), mode 0/1, turn_elapsed_s] */
const float* grwave_stage(grwave_ctx*);

/* ABI v3 (Phase 2b): scenes and the Show Director.
 * grwave_set_scene: manual pick 0..count-1 (cuts at once; in Show mode the turn restarts from it).
 * Name / code: static UTF-8 strings ("CANDLE CIRCLE", "S-02"), NULL when out of range; ctx may be NULL.
 * Show mode is param 9 (0 manual, 1 rotate on phrase boundaries); param 10 = minimum seconds per scene. */
void        grwave_set_scene(grwave_ctx*, int scene_index);
int         grwave_scene_count(grwave_ctx*);
const char* grwave_scene_name(grwave_ctx*, int scene_index);
const char* grwave_scene_code(grwave_ctx*, int scene_index);
/* [scene, prev_scene, cut_t 0..1 (1 = settled), show_mode 0/1, scene_elapsed_s,
 *  phase (0 idle, 1 boot, 2 live, 3 signal lost), phase_t_s, cut_count, boundary_cut_count] */
const float* grwave_show_state(grwave_ctx*);

/* ABI v4 (Phase 2c): the player face. The overview and the playlist survive grwave_reset().
 * Overview: the host writes up to GRWAVE_OVERVIEW_MAX_POINTS pairs [peakL, peakR] (0..1, whole track)
 * into the core-owned buffer, then commits the pair count (0 clears). */
float*      grwave_overview_buffer(grwave_ctx*);
void        grwave_set_overview(grwave_ctx*, int points);
/* Playlist: the host writes UTF-8 lines "<duration_s>\t<title>\n" (up to GRWAVE_PLAYLIST_MAX_ITEMS) into the
 * core-owned buffer (GRWAVE_PLAYLIST_BYTES), then commits the byte count and the current index (-1 none).
 * The list page follows the current item; grwave_playlist_page turns it by delta (+1 / -1). */
char*       grwave_playlist_buffer(grwave_ctx*);
void        grwave_set_playlist(grwave_ctx*, int bytes, int current);
void        grwave_playlist_page(grwave_ctx*, int delta);
/* Turn the list to the page that holds item index (a track imported while another one plays). */
void        grwave_playlist_show(grwave_ctx*, int index);
/* Canvas click mapping at CSS px (x, y) for the current viewport:
 * [kind 0 none / 1 track / 2 seek / 3 page / 4 add (the + SUMMON cell), index (track index, or page delta +-1), t (seek 0..1)]. */
const float* grwave_hit_test(grwave_ctx*, float x_css, float y_css);
/* Debug / verification: 20 floats, valid until the next call:
 * [low_hit, low_hold, env_l, env_r, bpm, bpm_conf, beat_phase, state 0..3, reveal 0..1, surge 0..1,
 *  map_conf, section (label id or -1), section_t, bars_to_climax (-1 none), anticip, bpm_map, climax_index,
 *  climax_count, hold_bars_left (-1 outside POSSESSED), songmap builder state (0 none, 1 feeding, 2 finalizing, 3 done, 4 failed)]. */
const float* grwave_debug_features(grwave_ctx*);

/* ABI v5 (Phase 2d): the song map. The host decodes a track and feeds it in chunks; the core analyses it into a
 * bar grid, labelled sections and an activation plan. The map and its builder survive grwave_reset() and are
 * dropped by _begin / _clear.
 * _begin(sample_rate, duration_s): 0 ok, <0 bad arguments or track too long (> 30 min). Allocates the work buffers.
 * _buffer(channel 0/1): core-owned, GRWAVE_SONGMAP_CHUNK floats; write up to that many frames, then _feed(frames).
 * _step(work_units): after the last feed; >0 call again, 0 done, <0 failed.
 * _info: 9 floats [state (0 idle, 1 feeding, 2 finalizing, 3 done, 4 failed), bpm, conf, locked 0/1, bars,
 *   sections, climaxes, possessed_share, duration_s] (zeros while there is no valid map).
 * _sections: n_sections x [t0_s, t1_s, label (0 INTRO, 1 VERSE, 2 LIFT, 3 BUILD, 4 CLIMAX, 5 BREAK, 6 OUTRO),
 *   score, bars], at most GRWAVE_SONGMAP_MAX_SECTIONS; valid until the next call. */
int          grwave_songmap_begin(grwave_ctx*, int sample_rate, float duration_s);
float*       grwave_songmap_buffer(grwave_ctx*, int channel);
void         grwave_songmap_feed(grwave_ctx*, int frames);
int          grwave_songmap_step(grwave_ctx*, int work_units);
void         grwave_songmap_clear(grwave_ctx*);
const float* grwave_songmap_info(grwave_ctx*);
const float* grwave_songmap_sections(grwave_ctx*);

#ifdef __cplusplus
}
#endif

#endif /* GRWAVE_GRWAVE_H */
