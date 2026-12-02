// Draw list writer, protocol v1.1 (Phase 1 design §3, Phase 2 design §5).
// Stream: [GRWAVE_DRAWLIST_VERSION, record_count] then [opcode, argc, args...] records.
// Fixed capacity; anything that does not fit is dropped and counted, never a crash.
#pragma once

#include <vector>

namespace grwave {

enum Opcode {
    kOpClear = 0,
    kOpSetColor = 1,
    kOpSetGlow = 2,
    kOpRect = 3,
    kOpRectStroke = 4,
    kOpRoundRect = 5,          // kept for compatibility; Phase 2 layouts never emit it
    kOpLine = 6,
    kOpPolyline = 7,
    kOpArc = 8,
    kOpText = 9,
    kOpLinearGradientRect = 10,
    // v1.1
    kOpPolygon = 11,           // n, x0, y0, ... filled, even-odd
    kOpDots = 12,              // size, n, x0, y0, ... axis-aligned squares centred on points
    kOpClipRect = 13,          // x, y, w, h — replaces any previous clip
    kOpClipReset = 14,         // no args
    kOpCount = 15,
};

// Fixed argc per opcode; -1 = variable (POLYLINE 2 + 2n, POLYGON 1 + 2n, DOTS 2 + 2n); -2 = unknown.
int opcode_argc(int opcode);

enum TextAlign { kAlignLeft = 0, kAlignCenter = 1, kAlignRight = 2 };
enum TextFont { kFontMono = 0, kFontDisplay = 1 };

class DrawList {
public:
    DrawList(int float_capacity, int string_capacity);

    void begin();   // writes header, clears strings
    void end();     // patches record count

    void clear(int slot);
    void set_color(int slot, float alpha);
    void set_glow(float amount);
    // Multiplies every later set_glow amount (reset to 1 by begin()). The stage uses it to keep the
    // whole frame flat in DORMANT and let glow grow with the activation state.
    void set_glow_scale(float s) { glow_scale_ = s > 0.0f ? (s < 1.0f ? s : 1.0f) : 0.0f; }
    float glow_scale() const { return glow_scale_; }
    void rect(float x, float y, float w, float h);
    void rect_stroke(float x, float y, float w, float h, float line_width);
    void round_rect(float x, float y, float w, float h, float radius, float line_width);
    void line(float x1, float y1, float x2, float y2, float line_width);
    // xy holds n interleaved points.
    void polyline(float line_width, int n, const float* xy);
    void arc(float cx, float cy, float r, float a0, float a1, float line_width);
    // utf8 need not be terminated; len in bytes.
    void text(float x, float y, float size_px, int align, int font, const char* utf8, int len);
    void text(float x, float y, float size_px, int align, int font, const char* utf8_z);
    void linear_gradient_rect(float x, float y, float w, float h, int slot_top, int slot_bottom,
                              float alpha);
    // v1.1
    void polygon(int n, const float* xy);              // n >= 3
    void dots(float size, int n, const float* xy);     // n >= 1
    void clip_rect(float x, float y, float w, float h);
    void clip_reset();

    const float* data() const { return buf_.data(); }
    int length() const { return len_; }
    int capacity() const { return static_cast<int>(buf_.size()); }
    const char* strings() const { return str_.data(); }
    int strings_length() const { return str_len_; }
    int record_count() const { return records_; }
    int overflow_count() const { return overflow_; }   // records dropped in the current frame
    int overflow_total() const { return overflow_total_; }

private:
    bool reserve(int floats);
    void put(float v) { buf_[len_++] = v; }

    std::vector<float> buf_;
    std::vector<char> str_;
    int len_ = 0;
    int str_len_ = 0;
    int records_ = 0;
    int overflow_ = 0;
    int overflow_total_ = 0;
    float glow_scale_ = 1.0f;
};

}  // namespace grwave
