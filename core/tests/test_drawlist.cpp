// Draw list protocol tests (design §3, §8).
#include <cmath>
#include <cstring>

#include "context.h"
#include "render/drawlist.h"
#include "render/theme_slots.h"
#include "render/text_format.h"
#include "test.h"
#include "test_util.h"

using namespace grwave_test;

namespace {

struct ParseResult {
    bool ok;
    int records;
    int texts;
    int polylines;
    int ops_seen[grwave::kOpCount];
    bool header_found;
};

// Walks a draw list the way a painter would and validates every record.
ParseResult parse(const float* d, int len, const char* strings, int str_len) {
    ParseResult r{};
    r.ok = true;
    if (len < 2) { r.ok = false; return r; }
    GW_CHECK(d[0] == static_cast<float>(GRWAVE_DRAWLIST_VERSION));
    const int expected = static_cast<int>(d[1]);
    GW_CHECK(static_cast<float>(expected) == d[1]);
    int i = 2;
    while (i < len) {
        if (i + 2 > len) { r.ok = false; break; }
        const float opf = d[i];
        const float argcf = d[i + 1];
        GW_CHECK(opf == std::floor(opf) && argcf == std::floor(argcf) && argcf >= 0.0f);
        const int op = static_cast<int>(opf);
        const int argc = static_cast<int>(argcf);
        if (i + 2 + argc > len) { r.ok = false; break; }
        const float* a = d + i + 2;
        const int table = grwave::opcode_argc(op);
        GW_CHECK_MSG(table != -2, "unknown opcode %d at %d", op, i);
        if (table >= 0) {
            GW_CHECK_MSG(argc == table, "op %d argc %d != %d", op, argc, table);
        } else if (op == grwave::kOpPolyline) {  // line_width, n, then n points
            GW_CHECK(argc >= 2);
            const int n = static_cast<int>(a[1]);
            GW_CHECK_MSG(argc == 2 + 2 * n, "polyline argc %d n %d", argc, n);
            GW_CHECK(n >= 2);
            ++r.polylines;
        } else if (op == grwave::kOpPolygon) {  // n, then n points
            GW_CHECK(argc >= 1);
            const int n = static_cast<int>(a[0]);
            GW_CHECK_MSG(argc == 1 + 2 * n && n >= 3, "polygon argc %d n %d", argc, n);
        } else if (op == grwave::kOpDots) {  // size, n, then n points
            GW_CHECK(argc >= 2);
            const int n = static_cast<int>(a[1]);
            GW_CHECK_MSG(argc == 2 + 2 * n && n >= 1 && a[0] > 0.0f, "dots argc %d n %d size %f", argc, n, a[0]);
        }        for (int k = 0; k < argc; ++k) GW_CHECK_MSG(std::isfinite(a[k]), "non-finite arg %d of op %d", k, op);
        if (op == grwave::kOpSetColor || op == grwave::kOpClear) {
            GW_CHECK(a[0] >= 0.0f && a[0] < grwave::kPaletteSlotCount && a[0] == std::floor(a[0]));
        }
        if (op == grwave::kOpSetColor) GW_CHECK(a[1] >= 0.0f && a[1] <= 1.0f);
        if (op == grwave::kOpSetGlow) GW_CHECK(a[0] >= 0.0f && a[0] <= 1.0f);
        if (op == grwave::kOpLinearGradientRect) {
            GW_CHECK(a[4] >= 0.0f && a[4] < grwave::kPaletteSlotCount && a[5] >= 0.0f && a[5] < grwave::kPaletteSlotCount);
            GW_CHECK(a[6] >= 0.0f && a[6] <= 1.0f);
        }
        if (op == grwave::kOpText) {
            const int off = static_cast<int>(a[5]);
            const int n = static_cast<int>(a[6]);
            GW_CHECK(off >= 0 && n > 0 && off + n <= str_len);
            GW_CHECK(a[3] >= 0.0f && a[3] <= 2.0f && (a[4] == 0.0f || a[4] == 1.0f));
            GW_CHECK(a[2] > 0.0f);
            ++r.texts;
        }
        if (op >= 0 && op < grwave::kOpCount) ++r.ops_seen[op];
        ++r.records;
        i += 2 + argc;
    }
    GW_CHECK_MSG(r.records == expected, "header says %d records, parsed %d", expected, r.records);
    (void)strings;
    return r;
}

bool strings_contain(grwave_ctx* ctx, const char* needle) {
    const char* s = grwave_strings_data(ctx);
    const int n = grwave_strings_length(ctx);
    const int m = static_cast<int>(std::strlen(needle));
    for (int i = 0; i + m <= n; ++i)
        if (std::memcmp(s + i, needle, m) == 0) return true;
    return false;
}

}  // namespace

GW_TEST(drawlist_valid_across_viewports_and_states) {
    struct Vp { float w, h, dpr; };
    const Vp vps[] = {{1280, 720, 1}, {1920, 1080, 2}, {360, 640, 3}, {639, 400, 1}, {640, 400, 1},
                      {2560, 1440, 1}, {3840, 1600, 1.5f}, {100, 80, 1}, {47, 47, 1}, {0, 0, 1}};
    for (const Vp& vp : vps) {
        for (int rm = 0; rm < 2; ++rm) {
            grwave_ctx* ctx = grwave_create(44100, 2048);
            grwave_set_viewport(ctx, vp.w, vp.h, vp.dpr);
            grwave_set_param(ctx, 5, static_cast<float>(rm));
            grwave_set_track_info(ctx, "A Very Long Title For The Haunted Console That Will Need Clipping", 133.0f, 296.0f);
            for (int i = 0; i < 200; ++i) {   // past the 2.4 s boot
                fill_noise(ctx, 2048, 99u + i, 0.9f);
                grwave_frame(ctx, 1.0f / 60.0f, i < 190 ? 1 : 2);
                const ParseResult r = parse(grwave_drawlist_data(ctx), grwave_drawlist_length(ctx),
                                            grwave_strings_data(ctx), grwave_strings_length(ctx));
                GW_CHECK(r.ok);
                GW_CHECK(r.records >= 1);
                GW_CHECK(ctx->drawlist.overflow_count() == 0);
                if (vp.w >= 360.0f && i == 189) {
                    GW_CHECK(r.ops_seen[grwave::kOpDots] > 0);   // pixel-font HUD
                    GW_CHECK(r.polylines >= 2);  // two live scope traces at least
                }
            }
            GW_CHECK_MSG(grwave_drawlist_length(ctx) < grwave::kDrawListCapacity, "len %d", grwave_drawlist_length(ctx));
            grwave_destroy(ctx);
        }
    }
}

GW_TEST(telemetry_text_content) {
    grwave_ctx* ctx = grwave_create(48000, 2048);
    static char sink_buf[8192];
    grwave::TextBuf sink{sink_buf, 8191, 0};
    ctx->text_sink = &sink;
    auto has = [&](const char* s) {
        sink_buf[sink.len] = '\0';
        return std::strstr(sink_buf, s) != nullptr;
    };
    grwave_set_viewport(ctx, 1280.0f, 720.0f, 1.0f);
    grwave_set_track_info(ctx, "Crypt Lullaby", 133.0f, 296.0f);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 1);   // first play: the boot sequence
    GW_CHECK(has("GR\xCA\xB7" "AVE"));
    GW_CHECK(has("CALIBRATING"));
    for (int i = 0; i < 200; ++i) grwave_frame(ctx, 1.0f / 60.0f, 1);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 1);
    GW_CHECK(has("S-01"));
    GW_CHECK(has("TELEMETRY"));
    GW_CHECK(has("[C-01] WITCHING HOUR // WESTERN OCCULT"));
    GW_CHECK(has("STATE {}}} DORMANT"));
    GW_CHECK(has("MANUAL"));
    GW_CHECK(has("NOW PLAYING"));
    GW_CHECK(has("/ 04:56"));
    // The face owns the spectrum strip; TELEMETRY draws the scope, XY, correlation and level dials.
    GW_CHECK(has("SCOPE CH1 L / CH2 R"));
    GW_CHECK(has("X/Y  GAIN X"));
    GW_CHECK(has("CORR "));
    GW_CHECK(has("LEVEL"));
    GW_CHECK(strings_contain(ctx, "Crypt Lullaby"));
    // A phone in portrait is letterboxed: the header and footer grammar still carries the essentials.
    grwave_set_viewport(ctx, 390.0f, 844.0f, 3.0f);
    sink.len = 0;
    grwave_frame(ctx, 1.0f / 60.0f, 1);
    GW_CHECK(has("[C-01]"));
    GW_CHECK(has("DORMANT"));
    GW_CHECK(has("/ 04:56"));
    ctx->text_sink = nullptr;
    grwave_destroy(ctx);
}GW_TEST(drawlist_overflow_truncates_and_counts) {
    grwave::DrawList dl(64, 16);
    dl.begin();
    for (int i = 0; i < 100; ++i) dl.rect(1, 2, 3, 4);
    dl.text(0, 0, 10, 0, 0, "this string is longer than sixteen bytes");
    dl.end();
    GW_CHECK(dl.length() <= 64);
    GW_CHECK(dl.overflow_count() > 0);
    const ParseResult r = parse(dl.data(), dl.length(), dl.strings(), dl.strings_length());
    GW_CHECK(r.ok);
    GW_CHECK(r.records == 10);  // (64 - 2) / 6
    dl.begin();
    dl.end();
    GW_CHECK(dl.overflow_count() == 0 && dl.length() == 2);
}

GW_TEST(drawlist_sanitizes_nan) {
    grwave::DrawList dl(256, 64);
    dl.begin();
    const float nan = std::nanf("");
    dl.line(nan, 1, 2, nan, 1);
    float pts[4] = {0, nan, 3, 4};
    dl.polyline(1, 2, pts);
    dl.set_color(3, nan);
    dl.end();
    const ParseResult r = parse(dl.data(), dl.length(), dl.strings(), dl.strings_length());
    GW_CHECK(r.ok && r.records == 3);
}

GW_TEST(utf8_clipping_never_splits_codepoints) {
    char buf[64];
    grwave::TextBuf t{buf, 64, 0};
    const char* s = "GR\xCA\xB7" "AVE";  // 6 code points, 7 bytes
    t.append_utf8_clipped(s, 7, 4);       // "GRʷ…"
    GW_CHECK(t.len == 4 + 3);
    GW_CHECK(std::memcmp(buf, "GR\xCA\xB7\xE2\x80\xA6", 7) == 0);
    grwave::TextBuf u{buf, 64, 0};
    u.append_mmss(3599.9f);
    GW_CHECK(u.len == 5 && std::memcmp(buf, "59:59", 5) == 0);
    grwave::TextBuf v{buf, 64, 0};
    v.append_fixed1(2.13f);
    GW_CHECK(v.len == 3 && std::memcmp(buf, "2.1", 3) == 0);
}

GW_TEST(title_truncated_on_utf8_boundary) {
    grwave_ctx* ctx = grwave_create(48000, 2048);
    char big[1200];
    for (int i = 0; i + 2 < 1199; i += 2) { big[i] = '\xCA'; big[i + 1] = '\xB7'; }
    big[1198] = 0;
    big[1199] = 0;
    grwave_set_track_info(ctx, big, 0, 0);
    GW_CHECK(ctx->title_len < grwave::kTitleCapacity);
    GW_CHECK(ctx->title_len % 2 == 0);
    grwave_set_track_info(ctx, nullptr, -5.0f, std::nanf(""));
    GW_CHECK(ctx->title_len == 0 && ctx->position_s == 0.0f && ctx->duration_s == 0.0f);
    grwave_destroy(ctx);
}
