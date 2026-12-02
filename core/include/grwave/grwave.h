/*
 * GRʷAVE Player core — public C ABI.
 *
 * The core is a pure function of (PCM window, dt, params, viewport) -> draw list.
 * It never touches audio devices, files, the DOM, the OS or a clock.
 * Only POD types cross this boundary.
 */
#ifndef GRWAVE_GRWAVE_H
#define GRWAVE_GRWAVE_H

#define GRWAVE_ABI_VERSION      1
#define GRWAVE_DRAWLIST_VERSION 0x00010000   /* major << 16 | minor */
#define GRWAVE_BAND_COUNT       43

#ifdef __cplusplus
extern "C" {
#endif

typedef struct grwave_ctx grwave_ctx;

grwave_ctx* grwave_create(int sample_rate, int window_size);  /* window_size: 2048 */
void        grwave_destroy(grwave_ctx*);

/* Host writes window_size float32 samples (-1..1) per channel before each frame. 0 = L, 1 = R. */
float*      grwave_input_buffer(grwave_ctx*, int channel);

void        grwave_set_viewport(grwave_ctx*, float css_width, float css_height, float dpr);
void        grwave_set_layout(grwave_ctx*, int layout_id);          /* 0 = Console */
void        grwave_set_param(grwave_ctx*, int param_id, float value);
void        grwave_set_track_info(grwave_ctx*, const char* utf8_title, float position_s, float duration_s);
void        grwave_reset(grwave_ctx*);                              /* stop / track change / end */

/* state: 0 = stopped, 1 = playing, 2 = paused. When not playing, core treats input as silence. */
void        grwave_frame(grwave_ctx*, float dt_seconds, int state);

const float* grwave_drawlist_data(grwave_ctx*);
int          grwave_drawlist_length(grwave_ctx*);                   /* in floats */
const char*  grwave_strings_data(grwave_ctx*);
int          grwave_strings_length(grwave_ctx*);                    /* in bytes */

const float* grwave_bands(grwave_ctx*);      /* 43 smoothed values, 0..1 */
const float* grwave_band_peaks(grwave_ctx*); /* 43 peak-cap values, 0..1 */
const float* grwave_levels(grwave_ctx*);     /* [rmsL, rmsR, peakL, peakR], 0..1 */

#ifdef __cplusplus
}
#endif

#endif /* GRWAVE_GRWAVE_H */
