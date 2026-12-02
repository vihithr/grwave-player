#include "render/text_format.h"

namespace grwave {

namespace {
bool is_continuation(unsigned char c) { return (c & 0xC0) == 0x80; }
}

int utf8_codepoints(const char* s, int n) {
    int cp = 0;
    for (int i = 0; i < n; ++i)
        if (!is_continuation(static_cast<unsigned char>(s[i]))) ++cp;
    return cp;
}

void TextBuf::append(const char* s, int n) {
    for (int i = 0; i < n && len < cap; ++i) data[len++] = s[i];
}

void TextBuf::append(const char* s) {
    while (*s && len < cap) data[len++] = *s++;
}

void TextBuf::append_uint(unsigned v, int min_digits) {
    char tmp[12];
    int n = 0;
    do {
        tmp[n++] = static_cast<char>('0' + v % 10);
        v /= 10;
    } while (v && n < 11);
    while (n < min_digits && n < 11) tmp[n++] = '0';
    while (n > 0 && len < cap) data[len++] = tmp[--n];
}

void TextBuf::append_mmss(float seconds) {
    if (!(seconds > 0.0f)) seconds = 0.0f;
    if (seconds > 359999.0f) seconds = 359999.0f;
    const unsigned total = static_cast<unsigned>(seconds);
    append_uint(total / 60, 2);
    append(":");
    append_uint(total % 60, 2);
}

void TextBuf::append_fixed1(float v) {
    if (!(v == v)) v = 0.0f;
    if (v < 0.0f) { append("-"); v = -v; }
    if (v > 1e6f) v = 1e6f;
    const unsigned tenths = static_cast<unsigned>(v * 10.0f + 0.5f);
    append_uint(tenths / 10, 1);
    append(".");
    append_uint(tenths % 10, 1);
}

void TextBuf::append_fixed2(float v) {
    if (!(v == v)) v = 0.0f;
    if (v < 0.0f) { append("-"); v = -v; }
    if (v > 1e6f) v = 1e6f;
    const unsigned hundredths = static_cast<unsigned>(v * 100.0f + 0.5f);
    append_uint(hundredths / 100, 1);
    append(".");
    append_uint(hundredths % 100, 2);
}

void TextBuf::append_hex(unsigned v, int digits) {
    static const char kHex[] = "0123456789ABCDEF";
    if (digits < 1) digits = 1;
    if (digits > 8) digits = 8;
    for (int i = digits - 1; i >= 0 && len < cap; --i) data[len++] = kHex[(v >> (4 * i)) & 0xF];
}

void TextBuf::append_utf8_clipped(const char* s, int n, int max_cp) {
    if (!s || n <= 0 || max_cp <= 0) return;
    if (utf8_codepoints(s, n) <= max_cp) {
        // Never emit a partial trailing sequence if the buffer is short.
        int room = cap - len;
        int take = n < room ? n : room;
        while (take > 0 && take < n && is_continuation(static_cast<unsigned char>(s[take]))) --take;
        append(s, take);
        return;
    }
    const int keep = max_cp - 1;
    int cp = 0;
    int i = 0;
    for (; i < n; ++i) {
        if (!is_continuation(static_cast<unsigned char>(s[i]))) {
            if (cp == keep) break;
            ++cp;
        }
    }
    while (i > 0 && cap - len < i + 3) {  // keep room for the ellipsis, cut on a boundary
        --i;
        while (i > 0 && is_continuation(static_cast<unsigned char>(s[i]))) --i;
    }
    append(s, i);
    append("\xE2\x80\xA6");
}

}  // namespace grwave
