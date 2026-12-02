// Phase 2c P-A: the player face 鈥?ABI v4 (overview, playlist, page, hit test), reset rules, wings
// left/right independence, draw-list budget.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "context.h"
#include "layouts/face.h"
#include "layouts/stage.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

constexpr int kN = 2048;

void write_playlist(grwave_ctx* ctx, const char* s, int current) {
    char* b = grwave_playlist_buffer(ctx);
    const int n = static_cast<int>(std::strlen(s));
    std::memcpy(b, s, n);
    grwave_set_playlist(ctx, n, current);
}

void write_overview(grwave_ctx* ctx, int points) {
    float* o = grwave_overview_buffer(ctx);
    for (int i = 0; i < points; ++i) {
        o[2 * i] = 0.5f + 0.5f * std::sin(0.05f * static_cast<float>(i));
        o[2 * i + 1] = 0.3f;
    }
    grwave_set_overview(ctx, points);
}

// Centre (CSS px) of a stage-unit point for the context's viewport.
void to_css(grwave_ctx* ctx, float ux, float uy, float* x, float* y) {
    const grwave::stage::Geo g = grwave::stage::fit(grwave::Rect{0.0f, 0.0f, ctx->view_w, ctx->view_h}, ctx->dpr);
    *x = g.sx(ux);
    *y = g.sy(uy);
}

}  // namespace

GW_TEST(face_playlist_overview_page_and_hit_test) {
    using namespace grwave;
    // parser: durations, titles with UTF-8, empty lines skipped
    {
        const char* s = "180.5\tDanse macabre\n\n93\tSaint-Sa\xC3\xABns\n0\tNo length";
        face::Item it[8];
        const int n = face::parse_playlist(s, static_cast<int>(std::strlen(s)), it, 8);
        GW_CHECK(n == 3);
        GW_CHECK(std::fabs(it[0].dur - 180.5f) < 1e-3f && it[0].len == 13 && std::memcmp(s + it[0].off, "Danse macabre", 13) == 0);
        GW_CHECK(it[1].dur == 93.0f && it[1].len == 12);
        GW_CHECK(it[2].dur == 0.0f && std::memcmp(s + it[2].off, "No length", 9) == 0);
    }
    grwave_ctx* ctx = grwave_create(48000, kN);
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    char list[4096];
    int len = 0;
    for (int i = 0; i < 19; ++i) len += std::snprintf(list + len, sizeof(list) - len, "%d\tTrack %02d\n", 60 + i, i + 1);
    write_playlist(ctx, list, 2);
    write_overview(ctx, 512);
    GW_CHECK(ctx->pl_count == 19 && ctx->pl_current == 2 && ctx->pl_page == 0);
    GW_CHECK(ctx->overview_points == 512);
    // the page follows the current track; paging clamps
    write_playlist(ctx, list, 17);
    GW_CHECK(ctx->pl_page == 2);
    grwave_playlist_page(ctx, 1);
    GW_CHECK(ctx->pl_page == 3);
    grwave_playlist_page(ctx, -1);
    GW_CHECK(ctx->pl_page == 2);
    // reset clears audio state, not the overview or the playlist
    grwave_reset(ctx);
    GW_CHECK(ctx->pl_count == 19 && ctx->overview_points == 512 && ctx->pl_page == 2);
    // hit test: overview -> seek fraction, cells -> track index, pager -> delta
    float x, y;
    to_css(ctx, face::kOverview.x + 0.25f * face::kOverview.w, face::kOverview.y + 0.5f * face::kOverview.h, &x, &y);
    const float* h = grwave_hit_test(ctx, x, y);
    GW_CHECK(h[0] == 2.0f && std::fabs(h[2] - 0.25f) < 0.01f);
    to_css(ctx, face::kList.x + 5.0f, face::kList.y + 5.0f, &x, &y);
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK_MSG(h[0] == 1.0f && h[1] == 12.0f, "cell hit %f %f", h[0], h[1]);   // page 2 (6 per page), first cell
    to_css(ctx, face::kList.x + 5.0f, face::kList.bottom() - 4.0f, &x, &y);
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK_MSG(h[0] == 1.0f && h[1] == 15.0f, "second row %f %f", h[0], h[1]);
    to_css(ctx, face::kList.right() - 6.0f, face::kList.y + 5.0f, &x, &y);   // next page button
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK_MSG(h[0] == 3.0f && h[1] == 1.0f, "next %f %f", h[0], h[1]);
    to_css(ctx, face::kList.right() - 53.0f, face::kList.y + 5.0f, &x, &y);   // prev page button
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK_MSG(h[0] == 3.0f && h[1] == -1.0f, "prev %f %f", h[0], h[1]);
    to_css(ctx, face::kList.right() - 25.0f, face::kList.bottom() - 4.0f, &x, &y);   // + SUMMON under the pager
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK_MSG(h[0] == 4.0f, "add (pager) %f", h[0]);
    {   // a short list: + SUMMON is the slot after the last track (3 tracks -> row 2, column 1)
        grwave_ctx* c2 = grwave_create(48000, kN);
        grwave_set_viewport(c2, 1280.0f, 720.0f, 1.0f);
        write_playlist(c2, "60\tA\n61\tB\n62\tC\n", 0);
        to_css(c2, face::kList.x + 5.0f, face::kList.bottom() - 4.0f, &x, &y);
        GW_CHECK_MSG(grwave_hit_test(c2, x, y)[0] == 4.0f, "add (slot) %f", grwave_hit_test(c2, x, y)[0]);
        to_css(c2, face::kList.x + 5.0f, face::kList.y + 5.0f, &x, &y);
        GW_CHECK(grwave_hit_test(c2, x, y)[0] == 1.0f);
        write_playlist(c2, "", -1);   // empty list: the add cell is cell 1
        GW_CHECK(grwave_hit_test(c2, x, y)[0] == 4.0f);
        // portrait phone: a stacked face; the add cell follows the 3 tracks in the single column
        grwave_set_viewport(c2, 390.0f, 844.0f, 3.0f);
        write_playlist(c2, "60\tA\n61\tB\n62\tC\n", 0);
        const stage::Geo g = stage::fit(Rect{0.0f, 0.0f, 390.0f, 844.0f}, 3.0f);
        GW_CHECK(g.lay.portrait && g.u > 0.8f);
        const Rect L = g.lay.list;
        const int rows = g.lay.list_rows;
        // the stacked face uses the whole upright screen: more rows than a page, no letterbox band
        GW_CHECK_MSG(rows > face::kListPage && rows <= stage::kPortraitMaxRows, "portrait rows %d", rows);
        GW_CHECK_MSG(g.st.h >= 0.97f * 844.0f, "portrait face %.0f of 844 px", g.st.h);
        GW_CHECK(g.lay.wing_r.y > g.lay.wing_l.bottom());   // L and R are two bars
        const float ch = (L.h - static_cast<float>(rows - 1) * 4.0f) / static_cast<float>(rows);
        const float* hp = grwave_hit_test(c2, g.sx(L.x + 5.0f), g.sy(L.y + 3.0f * (ch + 4.0f) + 2.0f));
        GW_CHECK_MSG(hp[0] == 4.0f, "portrait add %f", hp[0]);
        hp = grwave_hit_test(c2, g.sx(L.x + 5.0f), g.sy(L.y + 1.0f * (ch + 4.0f) + 2.0f));
        GW_CHECK_MSG(hp[0] == 1.0f && hp[1] == 1.0f, "portrait track %f %f", hp[0], hp[1]);
        // a long list on its last page: the screen is pulled back to stay full (20 tracks, page 4/4)
        write_playlist(c2, "1\tA\n1\tB\n1\tC\n1\tD\n1\tE\n1\tF\n1\tG\n1\tH\n1\tI\n1\tJ\n1\tK\n1\tL\n1\tM\n1\tN\n1\tO\n1\tP\n1\tQ\n1\tR\n1\tS\n1\tT\n", 19);
        hp = grwave_hit_test(c2, g.sx(L.x + 5.0f), g.sy(L.y + 2.0f));
        GW_CHECK_MSG(hp[0] == 1.0f && hp[1] == static_cast<float>(20 - rows), "portrait first row %f %f", hp[0], hp[1]);
        hp = grwave_hit_test(c2, g.sx(L.x + 5.0f), g.sy(L.y + static_cast<float>(rows - 1) * (ch + 4.0f) + 2.0f));
        GW_CHECK_MSG(hp[0] == 1.0f && hp[1] == 19.0f, "portrait last row %f %f", hp[0], hp[1]);
        grwave_destroy(c2);
    }
    to_css(ctx, 480.0f, 200.0f, &x, &y);   // the stage window is not a control
    h = grwave_hit_test(ctx, x, y);
    GW_CHECK(h[0] == 0.0f);
    GW_CHECK(grwave_hit_test(ctx, std::nanf(""), 3.0f)[0] == 0.0f);
    // overview 0 clears; garbage is sanitised
    grwave_overview_buffer(ctx)[0] = std::nanf("");
    grwave_overview_buffer(ctx)[1] = -3.0f;
    grwave_set_overview(ctx, 1);
    GW_CHECK(ctx->overview[0] == 0.0f && ctx->overview[1] == 1.0f);
    grwave_set_overview(ctx, 0);
    GW_CHECK(ctx->overview_points == 0);
    // display range: a compressed master (peaks 0.8 .. 1.0) still gets >= 4 dB of shape; silence is ignored
    {
        float pairs[2 * 200];
        for (int i = 0; i < 200; ++i) pairs[2 * i] = pairs[2 * i + 1] = i < 10 ? 0.0f : 0.8f + 0.2f * static_cast<float>(i % 7) / 6.0f;
        float lo = 0.0f, hi = 0.0f;
        face::overview_range(pairs, 200, &lo, &hi);
        GW_CHECK_MSG(std::fabs(hi) < 0.1f && hi - lo >= 4.0f - 1e-3f && lo > -6.0f, "range %f .. %f", lo, hi);
        face::overview_range(pairs, 0, &lo, &hi);
        GW_CHECK(lo == -36.0f && hi == 0.0f);
    }
    grwave_set_overview(ctx, 99999);
    GW_CHECK(ctx->overview_points == face::kOverviewMaxPoints);
    // an over-long count is clamped and never splits a UTF-8 sequence
    std::memset(grwave_playlist_buffer(ctx), 0, face::kPlaylistBytes + 1);
    grwave_set_playlist(ctx, 1 << 30, 0);
    GW_CHECK(ctx->pl_count == 0 && ctx->pl_current == -1);
    grwave_destroy(ctx);
}

GW_TEST(face_text_wings_and_signal_lost_cell) {
    using namespace grwave;
    grwave_ctx* ctx = grwave_create(48000, kN);
    static char sink_buf[16384];
    TextBuf sink{sink_buf, 16383, 0};
    ctx->text_sink = &sink;
    auto has = [&](const char* s) {
        sink_buf[sink.len] = '\0';
        return std::strstr(sink_buf, s) != nullptr;
    };
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    write_playlist(ctx, "200\tFirst\n90\tSecond\n", 0);
    grwave_set_track_info(ctx, "First", 12.0f, 200.0f);
    // left channel only: the right wing stays at rest
    float* l = grwave_input_buffer(ctx, 0);
    float* r = grwave_input_buffer(ctx, 1);
    for (int k = 0; k < 240; ++k) {
        for (int i = 0; i < kN; ++i) {
            l[i] = 0.6f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(i + k * 800) / 48000.0f);
            r[i] = 0.0f;
        }
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    const HistoryRing<face::kWingHistory, 2>& wl = ctx->face.wing[0];
    const HistoryRing<face::kWingHistory, 2>& wr = ctx->face.wing[1];
    GW_CHECK(wl.count == face::kWingHistory && wr.count == face::kWingHistory);
    GW_CHECK_MSG(wl.row(0)[0] > 0.2f, "left wing %f", wl.row(0)[0]);
    GW_CHECK_MSG(wr.row(0)[0] < 0.02f, "right wing %f", wr.row(0)[0]);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 1);
    GW_CHECK(has("PLAY") && has("NOW PLAYING") && has("TRK 01/02") && has("CLP"));
    GW_CHECK(has("PLAY TIME") && has("/ 03:20") && has("LO") && has("COR") && has("1K"));
    GW_CHECK(has("01") && has("02") && has("01:30"));   // cells with numbers and durations
    // pause: the word changes, the wing trail stops scrolling and its envelope comes to rest (tau 0.16 s)
    const float before = wl.row(3)[0];
    const int head = wl.head;
    for (int i = 0; i < 30; ++i) grwave_frame(ctx, 1.0f / 60.0f, 2);
    GW_CHECK(wl.head == head);
    GW_CHECK_MSG(wl.row(3)[0] < 0.08f * before, "paused wing %f of %f", wl.row(3)[0], before);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 2);
    GW_CHECK(has("PAUSE"));
    // seek jump clears the trails
    grwave_set_track_info(ctx, "First", 150.0f, 200.0f);
    for (int i = 0; i < 3; ++i) grwave_frame(ctx, 1.0f / 60.0f, 1);
    // (cleared by features.jumped once P-B fills it; stop always clears)
    grwave_frame(ctx, 1.0f / 60.0f, 0);
    GW_CHECK(ctx->face.wing[0].count == 0 && ctx->face.wing[1].count == 0);
    // natural end: SIGNAL LOST keeps the ended track as the current cell while the host moves on
    grwave_set_track_info(ctx, "First", 199.8f, 200.0f);
    for (int i = 0; i < 10; ++i) grwave_frame(ctx, 1.0f / 60.0f, 1);
    grwave_reset(ctx);
    write_playlist(ctx, "200\tFirst\n90\tSecond\n", 1);
    grwave_set_track_info(ctx, "Second", 0.0f, 0.0f);
    grwave_reset(ctx);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 0);
    GW_CHECK(grwave_show_state(ctx)[5] == static_cast<float>(kPhaseLost));
    GW_CHECK(ctx->face_data().current == 0);
    GW_CHECK(has("LAST CONTACT") && has("TRK 01/02"));
    ctx->text_sink = nullptr;
    grwave_destroy(ctx);
}

GW_TEST(face_draw_budget_at_2560x1440) {
    // The face alone (any scene adds its own; worst case C-01 rib bars at full reveal ~33 k) stays inside the draw list in every archetype at
    // full reveal: measured by building it into a private list.
    using namespace grwave;
    grwave_ctx* ctx = grwave_create(48000, kN);
    grwave_set_viewport(ctx, 2560.0f, 1440.0f, 1.0f);
    char list[2048];
    int len = 0;
    for (int i = 0; i < 12; ++i) len += std::snprintf(list + len, sizeof(list) - len, "%d\tA rather long track title number %02d\n", 200 + i, i + 1);
    write_playlist(ctx, list, 3);
    write_overview(ctx, 1024);
    grwave_set_track_info(ctx, "A rather long track title number 04", 50.0f, 203.0f);
    for (int i = 0; i < 120; ++i) {
        fill_noise(ctx, kN, 9u + static_cast<unsigned>(i), 0.7f);
        grwave_frame(ctx, 1.0f / 60.0f, 1);
    }
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const stage::Geo g = stage::fit(Rect{0.0f, 0.0f, 2560.0f, 1440.0f}, 1.0f);
    int worst = 0;
    for (int a = 0; a < kArchetypeCount; ++a) {
        for (int st = 0; st < 3; ++st) {
            forms::Look k;
            k.a = &archetype(a);
            k.r1 = st >= 1 ? 1.0f : 0.0f;
            k.r2 = st >= 1 ? 1.0f : 0.0f;
            k.surge = st >= 2 ? 1.0f : 0.0f;
            k.state = st == 0 ? 0 : (st == 1 ? 2 : 3);
            k.hair = g.hair;
            k.s = g.u * 0.96f;
            Frame f{};
            f.bands = ctx->ballistics.bands();
            f.peaks = ctx->ballistics.peaks();
            f.levels = ctx->ballistics.levels();
            f.state = 1;
            f.title = ctx->title;
            f.title_len = ctx->title_len;
            f.position_s = 50.0f;
            f.duration_s = 203.0f;
            f.band_lo_hz = 30.0f;
            f.band_hi_hz = 16000.0f;
            f.db_floor = -72.0f;
            f.feat = &ctx->feat;
            f.act = &ctx->activation.out();
            f.stage = &ctx->contest.out();
            dl.begin();
            face::draw(dl, g, f, ctx->show.out(), scene_at(0), k, ctx->face, ctx->face_data());
            dl.end();
            GW_CHECK(dl.overflow_count() == 0);
            worst = dl.length() > worst ? dl.length() : worst;
        }
    }
    std::printf("    face draw list worst %d floats\n", worst);
    GW_CHECK_MSG(worst < kDrawListCapacity * 3 / 10, "face %d floats", worst);
    grwave_destroy(ctx);
}
