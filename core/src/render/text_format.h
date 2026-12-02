// Allocation-free text formatting into caller-owned buffers.
#pragma once

namespace grwave {

struct TextBuf {
    char* data;
    int cap;
    int len;

    void append(const char* s);
    void append(const char* s, int n);
    void append_uint(unsigned v, int min_digits);
    void append_mmss(float seconds);       // "mm:ss", minutes grow past 99
    void append_fixed1(float v);           // one decimal, e.g. "2.3"
    void append_fixed2(float v);           // two decimals, e.g. "13.70"
    void append_hex(unsigned v, int digits);  // upper-case, zero padded
    // Appends at most max_cp UTF-8 code points of s; if cut, ends with an ellipsis.
    void append_utf8_clipped(const char* s, int n, int max_cp);
};

int utf8_codepoints(const char* s, int n);

}  // namespace grwave
