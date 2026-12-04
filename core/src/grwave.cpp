// C ABI implementation. Owns grwave_ctx; all allocation happens in grwave_create.
#include "grwave/grwave.h"

#include <algorithm>
#include <new>

#include "context.h"
#include "layouts/frame.h"
#include "layouts/stage.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"

using namespace grwave;

static_assert(GRWAVE_BAND_COUNT == kBandCount, "band count mismatch");
static_assert(GRWAVE_OVERVIEW_MAX_POINTS == face::kOverviewMaxPoints, "overview size mismatch");
static_assert(GRWAVE_PLAYLIST_BYTES == face::kPlaylistBytes, "playlist size mismatch");
static_assert(GRWAVE_SONGMAP_CHUNK == kSongMapChunk, "song map chunk mismatch");
static_assert(GRWAVE_SONGMAP_MAX_SECTIONS == kSongMapMaxSections, "song map sections mismatch");
static_assert(GRWAVE_PLAYLIST_MAX_ITEMS == face::kPlaylistMaxItems, "playlist items mismatch");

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
    feat.band = ballistics.bands();
    features.reset(feat);
    activation.set_songmap(&songmap.result());
    reset_scene();
}

namespace {

forms::Look make_look(const Archetype& a, const ActivationOut& act, const Frame& f, const stage::Geo& g) {
    forms::Look k;
    k.a = &a;
    // POSSESSED is the costume peak: it always wears the full costume, whatever base state it rose from.
    k.r1 = maxf(unit(act.reveal_awake), unit(act.surge));
    k.r2 = maxf(unit(act.reveal_manifest), unit(act.surge));
    k.surge = unit(act.surge);
    k.flash = unit(act.flash);
    k.state = act.state < 0 ? 0 : (act.state > 3 ? 3 : act.state);
    k.time = f.time_s;
    k.hair = g.hair;
    k.s = clampf(g.u * 0.96f, 0.3f, 4.0f);
    k.reduced = f.reduced_motion;
    return k;
}

// The whole canvas: letterbox + stage, the active scene in the body (slice wipe between archetypes),
// the surge flash, boot / lost overlays and the HUD strips.
void build_stage(grwave_ctx* ctx, const Frame& f, float dt) {
    DrawList& dl = ctx->drawlist;
    const stage::Geo g = stage::fit(Rect{0.0f, 0.0f, ctx->view_w, ctx->view_h}, ctx->dpr);
    if (!g.valid) {
        dl.clear(kSlotBg);
        return;
    }
    const ActivationOut& act = ctx->activation.out();
    const StageOut& stg = ctx->contest.out();
    const ShowOut& sh = ctx->show.out();
    const Scene& scene = scene_at(sh.scene);
    forms::Look cur = make_look(archetype(stg.archetype), act, f, g);
    forms::Look old = cur;
    old.a = &archetype(stg.prev);

    const Rect body = stage::body(g);
    stage::backdrop(dl, g, f, sh, body, cur);
    // Flat by default: no glow in DORMANT, a little in AWAKE / MANIFEST, full only in POSSESSED.
    dl.set_glow_scale(0.15f * cur.r1 + 0.35f * cur.r2 + 0.5f * cur.surge);
    // The player face around the stage window; its motion runs on the face clock (frozen while paused).
    {
        forms::Look fk = cur;
        fk.time = ctx->face.clock;
        face::draw(dl, g, f, sh, scene, fk, ctx->face, ctx->face_data());
        dl.set_glow(0.0f);
    }

    if (!stage::replaces_scene(sh) && scene.build) {
        stage::field_emblem(dl, g, f, scene, body, cur);   // field layer: under the scene, never over its data
        // Scene state advances once per frame: when the stage builds the scene twice (wipe or
        // crossfade), only one build gets dt, the other gets 0.
        SceneCtx sc{body, stage::scene_u(g), dt, cur, sh.cut_t, ctx->scene_mem(), body, stage::scene_px(g)};
        const bool wiping = stg.transition_t < 1.0f && stg.prev != stg.archetype;
        const float t = clamp01(stg.transition_t);
        if (wiping && f.reduced_motion) {   // crossfade, no motion
            SceneCtx so = sc;
            so.dt = 0.0f;
            so.look = old;
            so.look.alpha = 1.0f - t;
            sc.look.alpha = t;
            dl.clip_rect(body.x, body.y, body.w, body.h);
            scene.build(dl, f, so);
            scene.build(dl, f, sc);
            dl.clip_reset();
        } else if (wiping) {   // slice wipe: old archetype above the scan line, new below
            const float scan_y = g.snap(body.y + (1.0f - t) * body.h);
            SceneCtx so = sc;
            so.dt = 0.0f;
            so.look = old;
            so.clip = Rect{body.x, body.y, body.w, scan_y - body.y};
            sc.clip = Rect{body.x, scan_y, body.w, body.bottom() - scan_y};
            if (sc.clip.h <= 0.5f) so.dt = dt;   // only the old half is built this frame
            if (so.clip.h > 0.5f) {
                dl.clip_rect(so.clip.x, so.clip.y, so.clip.w, so.clip.h);
                scene.build(dl, f, so);
                dl.clip_reset();
            }
            if (sc.clip.h > 0.5f) {
                dl.clip_rect(sc.clip.x, sc.clip.y, sc.clip.w, sc.clip.h);
                scene.build(dl, f, sc);
                dl.clip_reset();
            }
            // one-row static band on the scan line
            const float row = maxf(g.hair * 2.0f, g.snap(2.0f * g.u));
            dl.set_glow(0.0f);
            dl.set_color(kSlotInk, 0.55f);
            dl.rect(body.x, scan_y - row * 0.5f, body.w, row);
            float xy[2 * 96];
            const unsigned seed = static_cast<unsigned>(f.time_s * 60.0f);
            for (int i = 0; i < 96; ++i) {
                xy[2 * i] = body.x + hash01(seed * 131u + static_cast<unsigned>(i) * 17u) * body.w;
                xy[2 * i + 1] = scan_y + (hash01(seed * 733u + static_cast<unsigned>(i) * 29u) - 0.5f) * row * 4.0f;
            }
            dl.set_color(kSlotInkDim, 0.7f);
            dl.dots(row, 96, xy);
        } else {
            dl.clip_rect(body.x, body.y, body.w, body.h);
            scene.build(dl, f, sc);
            dl.clip_reset();
        }
        dl.set_glow(0.0f);
    }

    // one controlled flash at the surge rise (rate limited by the activation module)
    if (cur.flash > 0.01f && !f.reduced_motion) {
        dl.set_color(kSlotFlash, 0.12f * cur.flash);
        dl.rect(g.st.x, g.st.y, g.st.w, g.st.h);
    }
    stage::overlay(dl, g, f, sh, scene, body, cur);
}

// ---- ABI v4 helpers (P-A) ---------------------------------------------------------------------------

void face_step(grwave_ctx* ctx, float dt, int state) {
    if (state == 0) ctx->face.reset();   // stopped: no trails
    face::step(ctx->face, ctx->feat, dt, state == 1, ctx->params.reduced_motion);
}

void face_reset(grwave_ctx* ctx, bool entering_lost) {
    ctx->face.reset();
    if (entering_lost) ctx->lost_current = ctx->pl_current;
}

}  // namespace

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
        case kParamShowMode: ctx->show.set_show(v != 0.0f); ctx->publish_outputs(); break;
        case kParamShowMinScene: p.show.min_scene_s = v < 4.0f ? 4.0f : (v > 600.0f ? 600.0f : v); break;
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
    ctx->features.reset(ctx->feat);
    const bool was_lost = ctx->show.out().phase == kPhaseLost;
    ctx->show.reset_track(ctx->show.is_natural_end(ctx->position_s, ctx->duration_s), ctx->duration_s);
    if (!was_lost && ctx->show.out().phase == kPhaseLost) {   // the outro names the track that ended
        for (int i = 0; i <= ctx->title_len; ++i) ctx->lost_title[i] = ctx->title[i];
        ctx->lost_title_len = ctx->title_len;
        ctx->lost_duration_s = ctx->duration_s;
    }
    face_reset(ctx, !was_lost && ctx->show.out().phase == kPhaseLost);
    ctx->reset_scene();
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
    // ---- L block (seek): a jump of the playhead clears the bands, peak holds, scope traces, afterimages and
    // level dials BEFORE this frame is analysed, so nothing from the old passage survives a seek into silence.
    // The scene / face clocks and the activation state keep running. Mirrors grwave_reset().
    const bool seek_now = ctx->features.detect_jump(state == 1, ctx->position_s);
    if (seek_now) {
        ctx->ballistics.reset();
        ctx->scope.reset();
        ctx->afterimage.reset();
        for (float& t : ctx->targets) t = 0.0f;
        ctx->raw = RawLevels{};
    }
    // The host's analyser window still holds the old passage for ~46 ms: feed silence for 0.1 s after the seek.
    if (seek_now || ctx->features.seek_hold()) {
        for (auto& ch : ctx->input) std::fill(ch.begin(), ch.end(), 0.0f);
    }
    // ---- end L block
    ctx->analyzer.analyze(l, r, silent, p, ctx->targets);
    measure_levels(l, r, ctx->window, silent, p.level_db_floor, ctx->raw);
    ctx->ballistics.step(ctx->targets, ctx->raw, dt, p);
    ctx->scope.capture(l, r, ctx->window, silent);
    ctx->afterimage.step(ctx->ballistics.bands(), dt, p.ghost_interval_s, p.ghost_life_s, !p.reduced_motion);

    const float* lv = ctx->ballistics.levels();
    const bool playing = state == 1;
    // ---- P-B block (Phase 2c transport rules): stop clears, pause decays, a seek clears the envelopes
    ctx->features.set_sample_rate(ctx->sample_rate);
    if (state == 0) ctx->features.reset(ctx->feat);   // stopped: clear every envelope and the tempo lock
    ctx->features.step(ctx->ballistics.bands(), lv, l, r, ctx->window, ctx->analyzer.edges_hz(), dt, playing, ctx->feat,
                       ctx->position_s);
    if (state == 0) ctx->activation.reset();   // stopped: snap to DORMANT, clear every envelope
    else ctx->activation.step(ctx->ballistics.bands(), lv, dt, playing, p.reduced_motion, p.act, ctx->feat.phrase_lift,
                              ctx->position_s, ctx->duration_s, &p.songmap);
    // ---- end P-B block
    const ActivationOut& ao = ctx->activation.out();
    ctx->contest.step(dt, ao.onset, ao.energy, playing, p.reduced_motion, p.contest);
    if (ctx->show.step(dt, state, ctx->feat, ao, ctx->contest.out(), scene_count(), p.reduced_motion, p.show))
        ctx->reset_scene();
    ctx->publish_outputs();
    face_step(ctx, dt, state);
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
    if (ctx->show.out().phase == kPhaseLost) {   // SIGNAL LOST: the ended track at its end, not the next one
        f.title = ctx->lost_title;
        f.title_len = ctx->lost_title_len;
        f.position_s = f.duration_s = ctx->lost_duration_s;
    }
    f.dpr = ctx->dpr;
    f.act = &ctx->activation.out();
    f.stage = &ctx->contest.out();
    f.contest_period_s = ctx->contest.period();
    f.text_sink = ctx->text_sink;
    f.feat = &ctx->feat;
    f.songmap = ctx->songmap.state() == kSongMapDone && ctx->songmap.result().valid ? &ctx->songmap.result() : nullptr;
    DrawList& dl = ctx->drawlist;
    dl.begin();
    build_stage(ctx, f, dt);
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

void grwave_set_scene(grwave_ctx* ctx, int scene_index) {
    if (!ctx) return;
    if (ctx->show.set_scene(scene_index, scene_count())) ctx->reset_scene();
    ctx->publish_outputs();
}

int grwave_scene_count(grwave_ctx* ctx) {
    (void)ctx;
    return scene_count();
}

const char* grwave_scene_name(grwave_ctx* ctx, int scene_index) {
    (void)ctx;
    return scene_index >= 0 && scene_index < scene_count() ? scene_at(scene_index).name : nullptr;
}

const char* grwave_scene_code(grwave_ctx* ctx, int scene_index) {
    (void)ctx;
    return scene_index >= 0 && scene_index < scene_count() ? scene_at(scene_index).code : nullptr;
}

const float* grwave_show_state(grwave_ctx* ctx) { return ctx ? ctx->show_abi : nullptr; }

// ---- ABI v4 (Phase 2c): the player face ------------------------------------------------------------

float* grwave_overview_buffer(grwave_ctx* ctx) { return ctx ? ctx->overview : nullptr; }

void grwave_set_overview(grwave_ctx* ctx, int points) {
    if (!ctx) return;
    if (points < 0) points = 0;
    if (points > face::kOverviewMaxPoints) points = face::kOverviewMaxPoints;
    for (int i = 0; i < 2 * points; ++i) {   // the host wrote the buffer: sanitise in place
        const float v = ctx->overview[i];
        ctx->overview[i] = finite(v) ? clamp01(v < 0.0f ? -v : v) : 0.0f;
    }
    ctx->overview_points = points;
    face::overview_range(ctx->overview, points, &ctx->ov_lo_db, &ctx->ov_hi_db);
    ctx->activation.set_profile(ctx->overview, points, ctx->duration_s);   // L: song lifecycle scale (activation.h)
}

char* grwave_playlist_buffer(grwave_ctx* ctx) { return ctx ? ctx->playlist : nullptr; }

void grwave_set_playlist(grwave_ctx* ctx, int bytes, int current) {
    if (!ctx) return;
    if (bytes < 0) bytes = 0;
    if (bytes > face::kPlaylistBytes) bytes = face::kPlaylistBytes;
    // Never keep a partial UTF-8 sequence at the cut.
    while (bytes > 0 && bytes < face::kPlaylistBytes && (static_cast<unsigned char>(ctx->playlist[bytes]) & 0xC0) == 0x80) --bytes;
    ctx->playlist[bytes] = '\0';
    ctx->pl_count = face::parse_playlist(ctx->playlist, bytes, ctx->pl_items, face::kPlaylistMaxItems);
    const int cur = current >= 0 && current < ctx->pl_count ? current : -1;
    if (cur != ctx->pl_current && cur >= 0) ctx->pl_page = cur / face::kListPage;   // the page follows the track
    ctx->pl_current = cur;
    const int pages = face::page_count(ctx->pl_count);
    if (ctx->pl_page >= pages) ctx->pl_page = pages - 1;
    if (ctx->pl_page < 0) ctx->pl_page = 0;
}

void grwave_playlist_page(grwave_ctx* ctx, int delta) {
    if (!ctx) return;
    const int pages = face::page_count(ctx->pl_count);
    int p = ctx->pl_page + (delta > 0 ? 1 : (delta < 0 ? -1 : 0));
    ctx->pl_page = p < 0 ? 0 : (p >= pages ? pages - 1 : p);
}

void grwave_playlist_show(grwave_ctx* ctx, int index) {
    if (!ctx || index < 0 || index >= ctx->pl_count) return;
    ctx->pl_page = index / face::kListPage;
}

const float* grwave_debug_features(grwave_ctx* ctx) {
    if (!ctx) return nullptr;
    const Features& f = ctx->feat;
    const ActivationOut& ao = ctx->activation.out();
    const float v[20] = {f.low_hit, f.low_hold, f.env_l, f.env_r, f.bpm, f.bpm_conf, f.beat_phase,
                         ctx->act_abi[0], ctx->act_abi[1], ctx->act_abi[2],
                         ao.map_conf, static_cast<float>(ao.section), ao.section_t, static_cast<float>(ao.bars_to_climax),
                         ao.anticip, ao.bpm_map, static_cast<float>(ao.climax_index), static_cast<float>(ao.climax_count),
                         static_cast<float>(ao.hold_bars_left), static_cast<float>(ctx->songmap.state())};
    for (int i = 0; i < 20; ++i) ctx->debug_abi[i] = finite(v[i]) ? v[i] : 0.0f;
    return ctx->debug_abi;
}

const float* grwave_hit_test(grwave_ctx* ctx, float x, float y) {
    if (!ctx) return nullptr;
    face::Hit h;
    if (finite(x) && finite(y)) {
        const stage::Geo g = stage::fit(Rect{0.0f, 0.0f, ctx->view_w, ctx->view_h}, ctx->dpr);
        h = face::hit_test(g, ctx->face_data(), x, y);
    }
    ctx->hit_abi[0] = static_cast<float>(h.kind);
    ctx->hit_abi[1] = static_cast<float>(h.index);
    ctx->hit_abi[2] = h.t;
    return ctx->hit_abi;
}

// ---- ABI v5 (Phase 2d): the song map ------------------------------------------------------------------
int grwave_songmap_begin(grwave_ctx* ctx, int sample_rate, float duration_s) {
    if (!ctx || !finite(duration_s)) return -1;
    ctx->songmap.set_params(ctx->params.songmap);
    return ctx->songmap.begin(sample_rate, duration_s);
}

float* grwave_songmap_buffer(grwave_ctx* ctx, int channel) { return ctx ? ctx->songmap.buffer(channel) : nullptr; }

void grwave_songmap_feed(grwave_ctx* ctx, int frames) {
    if (ctx) ctx->songmap.feed(frames);
}

int grwave_songmap_step(grwave_ctx* ctx, int work_units) { return ctx ? ctx->songmap.step(work_units) : -1; }

void grwave_songmap_clear(grwave_ctx* ctx) {
    if (ctx) ctx->songmap.clear();
}

const float* grwave_songmap_info(grwave_ctx* ctx) {
    if (!ctx) return nullptr;
    const SongMap& m = ctx->songmap.result();
    float* o = ctx->songmap_info;
    o[0] = static_cast<float>(ctx->songmap.state());
    o[1] = m.valid ? m.bpm : 0.0f;
    o[2] = m.valid ? m.conf : 0.0f;
    o[3] = m.valid && m.locked ? 1.0f : 0.0f;
    o[4] = m.valid ? static_cast<float>(m.n_bars) : 0.0f;
    o[5] = m.valid ? static_cast<float>(m.n_sections) : 0.0f;
    o[6] = m.valid ? static_cast<float>(m.climax_count) : 0.0f;
    o[7] = m.valid ? m.share : 0.0f;
    o[8] = m.valid ? m.duration_s : 0.0f;
    for (int i = 1; i < 9; ++i) if (!finite(o[i])) o[i] = 0.0f;
    return o;
}

const float* grwave_songmap_sections(grwave_ctx* ctx) {
    if (!ctx) return nullptr;
    const SongMap& m = ctx->songmap.result();
    const int n = m.valid ? (m.n_sections < kSongMapMaxSections ? m.n_sections : kSongMapMaxSections) : 0;
    for (int i = 0; i < n; ++i) {
        const SongMapSection& s = m.sections[i];
        float* o = ctx->songmap_sections + 5 * i;
        o[0] = s.t0; o[1] = s.t1; o[2] = static_cast<float>(s.label); o[3] = s.score;
        o[4] = static_cast<float>(s.bar1 - s.bar0);
        for (int k = 0; k < 5; ++k) if (!finite(o[k])) o[k] = 0.0f;
    }
    return ctx->songmap_sections;
}

}  // extern "C"
