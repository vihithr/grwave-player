/*
 * GRʷAVE Player core — public C ABI.
 *
 * The core is a pure function of (PCM window, dt, params, viewport) -> draw list.
 * It never touches audio devices, files, the DOM, the OS or a clock.
 * Only POD types cross this boundary.
 */
#ifndef GRWAVE_GRWAVE_H
#define GRWAVE_GRWAVE_H

#define GRWAVE_ABI_VERSION      2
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
 * 5 reduced_motion (0/1), 6 time_s, 7 contest_mode (0 manual, 1 contest), 8 contest_period_s. */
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

#ifdef __cplusplus
}
#endif

#endif /* GRWAVE_GRWAVE_H */
