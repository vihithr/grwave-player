#include "render/drawlist.h"

#include "grwave/grwave.h"

namespace grwave {

namespace {
// Fixed argc table, indexed by opcode (design §3).
constexpr int kArgc[kOpCount] = {
    1,   // CLEAR slot
    2,   // SET_COLOR slot, alpha
    1,   // SET_GLOW amount
    4,   // RECT
    5,   // RECT_STROKE
    6,   // ROUND_RECT
    5,   // LINE
    -1,  // POLYLINE line_width, n, points
    6,   // ARC
    7,   // TEXT
    7,   // LINEAR_GRADIENT_RECT
    -1,  // POLYGON n, points
    -1,  // DOTS size, n, points
    4,   // CLIP_RECT
    0,   // CLIP_RESET
};

float sanitize(float v) { return v == v ? v : 0.0f; }
}  // namespace

int opcode_argc(int opcode) { return opcode >= 0 && opcode < kOpCount ? kArgc[opcode] : -2; }

DrawList::DrawList(int float_capacity, int string_capacity)
    : buf_(float_capacity < 2 ? 2 : float_capacity), str_(string_capacity < 1 ? 1 : string_capacity) {
    begin();
    end();
}

void DrawList::begin() {
    len_ = 0;
    str_len_ = 0;
    records_ = 0;
    overflow_ = 0;
    glow_scale_ = 1.0f;
    put(static_cast<float>(GRWAVE_DRAWLIST_VERSION));
    put(0.0f);
}

void DrawList::end() { buf_[1] = static_cast<float>(records_); }

bool DrawList::reserve(int floats) {
    if (len_ + floats > static_cast<int>(buf_.size())) {
        ++overflow_;
        ++overflow_total_;
        return false;
    }
    ++records_;
    return true;
}

void DrawList::clear(int slot) {
    if (!reserve(3)) return;
    put(kOpClear); put(1); put(static_cast<float>(slot));
}

void DrawList::set_color(int slot, float alpha) {
    if (!reserve(4)) return;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    put(kOpSetColor); put(2); put(static_cast<float>(slot)); put(sanitize(alpha));
}

void DrawList::set_glow(float amount) {
    if (!reserve(3)) return;
    amount = sanitize(amount) * glow_scale_;
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    put(kOpSetGlow); put(1); put(sanitize(amount));
}

void DrawList::rect(float x, float y, float w, float h) {
    if (!reserve(6)) return;
    put(kOpRect); put(4); put(sanitize(x)); put(sanitize(y)); put(sanitize(w)); put(sanitize(h));
}

void DrawList::rect_stroke(float x, float y, float w, float h, float lw) {
    if (!reserve(7)) return;
    put(kOpRectStroke); put(5);
    put(sanitize(x)); put(sanitize(y)); put(sanitize(w)); put(sanitize(h)); put(sanitize(lw));
}

void DrawList::round_rect(float x, float y, float w, float h, float r, float lw) {
    if (!reserve(8)) return;
    put(kOpRoundRect); put(6);
    put(sanitize(x)); put(sanitize(y)); put(sanitize(w)); put(sanitize(h)); put(sanitize(r)); put(sanitize(lw));
}

void DrawList::line(float x1, float y1, float x2, float y2, float lw) {
    if (!reserve(7)) return;
    put(kOpLine); put(5);
    put(sanitize(x1)); put(sanitize(y1)); put(sanitize(x2)); put(sanitize(y2)); put(sanitize(lw));
}

void DrawList::polyline(float lw, int n, const float* xy) {
    if (n < 2) return;
    if (!reserve(4 + 2 * n)) return;
    put(kOpPolyline); put(static_cast<float>(2 + 2 * n)); put(sanitize(lw)); put(static_cast<float>(n));
    for (int i = 0; i < 2 * n; ++i) put(sanitize(xy[i]));
}

void DrawList::arc(float cx, float cy, float r, float a0, float a1, float lw) {
    if (!reserve(8)) return;
    put(kOpArc); put(6);
    put(sanitize(cx)); put(sanitize(cy)); put(sanitize(r)); put(sanitize(a0)); put(sanitize(a1)); put(sanitize(lw));
}

void DrawList::text(float x, float y, float size, int align, int font, const char* s, int len) {
    if (!s || len <= 0) return;
    if (str_len_ + len > static_cast<int>(str_.size())) {
        ++overflow_;
        ++overflow_total_;
        return;
    }
    if (!reserve(9)) return;
    const int offset = str_len_;
    for (int i = 0; i < len; ++i) str_[str_len_++] = s[i];
    put(kOpText); put(7);
    put(sanitize(x)); put(sanitize(y)); put(sanitize(size));
    put(static_cast<float>(align)); put(static_cast<float>(font));
    put(static_cast<float>(offset)); put(static_cast<float>(len));
}

void DrawList::text(float x, float y, float size, int align, int font, const char* s) {
    if (!s) return;
    int len = 0;
    while (s[len]) ++len;
    text(x, y, size, align, font, s, len);
}

void DrawList::linear_gradient_rect(float x, float y, float w, float h, int top, int bottom, float alpha) {
    if (!reserve(9)) return;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    put(kOpLinearGradientRect); put(7);
    put(sanitize(x)); put(sanitize(y)); put(sanitize(w)); put(sanitize(h));
    put(static_cast<float>(top)); put(static_cast<float>(bottom)); put(sanitize(alpha));
}

void DrawList::polygon(int n, const float* xy) {
    if (n < 3 || !xy) return;
    if (!reserve(3 + 2 * n)) return;
    put(kOpPolygon); put(static_cast<float>(1 + 2 * n)); put(static_cast<float>(n));
    for (int i = 0; i < 2 * n; ++i) put(sanitize(xy[i]));
}

void DrawList::dots(float size, int n, const float* xy) {
    if (n < 1 || !xy) return;
    if (!reserve(4 + 2 * n)) return;
    put(kOpDots); put(static_cast<float>(2 + 2 * n)); put(sanitize(size)); put(static_cast<float>(n));
    for (int i = 0; i < 2 * n; ++i) put(sanitize(xy[i]));
}

void DrawList::clip_rect(float x, float y, float w, float h) {
    if (!reserve(6)) return;
    put(kOpClipRect); put(4);
    put(sanitize(x)); put(sanitize(y)); put(sanitize(w < 0.0f ? 0.0f : w)); put(sanitize(h < 0.0f ? 0.0f : h));
}

void DrawList::clip_reset() {
    if (!reserve(2)) return;
    put(kOpClipReset); put(0);
}

}  // namespace grwave
