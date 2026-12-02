// C ABI implementation. Owns grwave_ctx; all allocation happens in grwave_create.
#include "grwave/grwave.h"

#include <new>

#include "context.h"
#include "layouts/telemetry.h"
#include "layouts/frame.h"

using namespace grwave;

static_assert(GRWAVE_BAND_COUNT == kBandCount, "band count mismatch");

namespace {

int sanitize_rate(int sr) { return sr >= 8000 && sr <= 768000 ? sr : 48000; }

int sanitize_window(int n) {
    if (!is_power_of_two(n) || n < kMinWindow || n > kMaxWindow) return kDefaultWindow;
    return n;
}

bool finite(float v) { return v == v && v - v == 0.0f; }

}  // namespace

grwave_ctx::grwave_ctx(int sr, int n)
    : sample_rate(sr),
      window(n),
      params(),
      input{std::vector<float>(n, 0.0f), std::vector<float>(n, 0.0f)},
      analyzer(sr, n, params),
      drawlist(kDrawListCapacity, kStringCapacity) {
    ballistics.reset();
    scope.reset();
    afterimage.reset();
}

extern "C" {

grwave_ctx* grwave_create(int sample_rate, int window_size) {
    return new (std::nothrow) grwave_ctx(sanitize_rate(sample_rate), sanitize_window(window_size));
}

void grwave_destroy(grwave_ctx* ctx) { delete ctx; }

float* grwave_input_buffer(grwave_ctx* ctx, int channel) {
    if (!ctx || channel < 0 || channel > 1) return nullptr;
    return ctx->input[channel].data();
}

void grwave_set_viewport(grwave_ctx* ctx, float w, float h, float dpr) {
    if (!ctx) return;
    ctx->view_w = finite(w) && w > 0.0f ? w : 0.0f;
    ctx->view_h = finite(h) && h > 0.0f ? h : 0.0f;
    ctx->dpr = finite(dpr) && dpr > 0.0f ? dpr : 1.0f;
}

void grwave_set_layout(grwave_ctx* ctx, int layout_id) {
    if (!ctx) return;
    (void)layout_id;  // Phase 1 ships only Console (0); unknown ids fall back to it.
    ctx->layout = 0;
}

void grwave_set_param(grwave_ctx* ctx, int id, float v) {
    if (!ctx || !finite(v)) return;
    Params& p = ctx->params;
    switch (id) {
        case kParamAttack: p.attack_s = v < 0.0005f ? 0.0005f : (v > 5.0f ? 5.0f : v); break;
        case kParamRelease: p.release_s = v < 0.001f ? 0.001f : (v > 10.0f ? 10.0f : v); break;
        case kParamPeakHold: p.peak_hold_s = v < 0.0f ? 0.0f : (v > 10.0f ? 10.0f : v); break;
        case kParamPeakGravity: p.peak_gravity = v < 0.01f ? 0.01f : (v > 100.0f ? 100.0f : v); break;
        case kParamDbFloor: p.db_floor = v > -12.0f ? -12.0f : (v < -160.0f ? -160.0f : v); break;
        case kParamReducedMotion: p.reduced_motion = v != 0.0f; break;
        case kParamTime: ctx->time_s = v; break;
        case kParamContestMode: ctx->contest.set_mode(v != 0.0f); break;
        case kParamContestPeriod: ctx->contest.set_period(v); break;
        default: break;
    }
}

void grwave_set_track_info(grwave_ctx* ctx, const char* title, float position_s, float duration_s) {
    if (!ctx) return;
    int n = 0;
    if (title) {
        while (title[n] && n < kTitleCapacity - 1) ++n;
        // Never keep a partial UTF-8 sequence at the cut.
        if (title[n]) {
            while (n > 0 && (static_cast<unsigned char>(title[n]) & 0xC0) == 0x80) --n;
        }
        for (int i = 0; i < n; ++i) ctx->title[i] = title[i];
    }
    ctx->title[n] = '\0';
    ctx->title_len = n;
    ctx->position_s = finite(position_s) && position_s > 0.0f ? position_s : 0.0f;
    ctx->duration_s = finite(duration_s) && duration_s > 0.0f ? duration_s : 0.0f;
}

void grwave_reset(grwave_ctx* ctx) {
    if (!ctx) return;
    ctx->ballistics.reset();
    ctx->scope.reset();
    ctx->afterimage.reset();
    for (float& t : ctx->targets) t = 0.0f;
    ctx->raw = RawLevels{};
    ctx->activation.reset();
    ctx->contest.reset();
    ctx->publish_outputs();
}

void grwave_set_archetype(grwave_ctx* ctx, int id) {
    if (!ctx) return;
    ctx->contest.pick(id, ctx->params.reduced_motion);
    ctx->publish_outputs();
}

void grwave_frame(grwave_ctx* ctx, float dt, int state) {
    if (!ctx) return;
    if (!finite(dt) || dt < 0.0f) dt = 0.0f;
    if (dt > kMaxDt) dt = kMaxDt;
    const Params& p = ctx->params;
    const bool silent = state != 1;
    const float* l = ctx->input[0].data();
    const float* r = ctx->input[1].data();

    ctx->time_s += dt;
    ctx->analyzer.analyze(l, r, silent, p, ctx->targets);
    measure_levels(l, r, ctx->window, silent, p.level_db_floor, ctx->raw);
    ctx->ballistics.step(ctx->targets, ctx->raw, dt, p);
    ctx->scope.capture(l, r, ctx->window, silent);
    ctx->afterimage.step(ctx->ballistics.bands(), dt, p.ghost_interval_s, p.ghost_life_s, !p.reduced_motion);

    const float* lv = ctx->ballistics.levels();
    const bool playing = state == 1;
    if (state == 0) ctx->activation.reset();   // stopped: snap to DORMANT, clear every envelope
    else ctx->activation.step(ctx->ballistics.bands(), lv, dt, playing, p.reduced_motion, p.act);
    const ActivationOut& ao = ctx->activation.out();
    ctx->contest.step(dt, ao.onset, ao.energy, playing, p.reduced_motion, p.contest);
    ctx->publish_outputs();
    const float signal_unit = db_to_unit(p.signal_lamp_db, p.level_db_floor);

    Frame f;
    f.bands = ctx->ballistics.bands();
    f.peaks = ctx->ballistics.peaks();
    f.levels = lv;
    f.scope = &ctx->scope.traces();
    f.ghosts = ctx->afterimage.ghosts();
    f.ghost_life_s = p.ghost_life_s;
    f.level_db_floor = p.level_db_floor;
    f.db_floor = p.db_floor;
    f.band_lo_hz = ctx->analyzer.edges_hz()[0];
    f.band_hi_hz = ctx->analyzer.edges_hz()[kBandCount];
    f.sample_rate = ctx->sample_rate;
    f.scope_span_samples = ctx->window / 2;
    f.time_s = ctx->time_s;
    f.energy = 0.5f * (lv[0] + lv[1]);
    f.signal = lv[0] > signal_unit || lv[1] > signal_unit;
    f.reduced_motion = p.reduced_motion;
    f.state = state;
    f.title = ctx->title;
    f.title_len = ctx->title_len;
    f.position_s = ctx->position_s;
    f.duration_s = ctx->duration_s;
    f.dpr = ctx->dpr;
    f.act = &ctx->activation.out();
    f.stage = &ctx->contest.out();
    f.contest_period_s = ctx->contest.period();
    f.text_sink = ctx->text_sink;

    DrawList& dl = ctx->drawlist;
    dl.begin();
    telemetry::build(dl, f, Rect{0.0f, 0.0f, ctx->view_w, ctx->view_h});
    dl.end();
}

const float* grwave_drawlist_data(grwave_ctx* ctx) { return ctx ? ctx->drawlist.data() : nullptr; }
int grwave_drawlist_length(grwave_ctx* ctx) { return ctx ? ctx->drawlist.length() : 0; }
const char* grwave_strings_data(grwave_ctx* ctx) { return ctx ? ctx->drawlist.strings() : nullptr; }
int grwave_strings_length(grwave_ctx* ctx) { return ctx ? ctx->drawlist.strings_length() : 0; }

const float* grwave_bands(grwave_ctx* ctx) { return ctx ? ctx->ballistics.bands() : nullptr; }
const float* grwave_band_peaks(grwave_ctx* ctx) { return ctx ? ctx->ballistics.peaks() : nullptr; }
const float* grwave_levels(grwave_ctx* ctx) { return ctx ? ctx->ballistics.levels() : nullptr; }
const float* grwave_activation(grwave_ctx* ctx) { return ctx ? ctx->act_abi : nullptr; }
const float* grwave_stage(grwave_ctx* ctx) { return ctx ? ctx->stage_abi : nullptr; }

}  // extern "C"
