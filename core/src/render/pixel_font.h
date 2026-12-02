// 5x7 pixel font drawn by the core as dot-matrix squares (one DOTS record per run).
// Original glyph table authored in this repo. ASCII only:
//   A-Z (a-z map to upper case), 0-9, space and  - . : / [ ] # + % _ < > = , ' ! ? ( ) * |
// Instrument substitutes (single bytes):
//   '{'  filled block  (stands for U+25AE)
//   '}'  hollow block  (stands for U+25AF)
//   '`'  superscript w (the w in GRʷAVE); UTF-8 U+02B7 draws the same glyph
// Strings are read as UTF-8: one glyph per code point, other non-ASCII code points draw the box.
//   '@'  right-pointing play triangle
// Unknown bytes draw as a small hollow box so missing glyphs are visible, never silent.
#pragma once

#include "render/drawlist.h"
#include "render/text_format.h"

namespace grwave {
namespace pixel_font {

constexpr int kCols = 5;
constexpr int kRows = 7;
constexpr int kAdvance = 6;   // columns per character including spacing

// Width in CSS px of s drawn with font pixel size px (no trailing gap).
float width(const char* s, float px);
float width_n(int chars, float px);

// Draws s with its top edge at y. align: kAlignLeft / kAlignCenter / kAlignRight relative to x.
// dot: square size relative to px (1 = solid letters, < 1 = visible dot matrix).
// sink (tests / debugging): receives the string followed by '\n'. Returns the drawn width.
float draw(DrawList& dl, float x, float y, float px, const char* s, int align = kAlignLeft, float dot = 1.0f,
           TextBuf* sink = nullptr);

// Row bits of a glyph (bit 4 = leftmost column); nullptr if the byte has no glyph.
const unsigned char* glyph_rows(char c);

}  // namespace pixel_font
}  // namespace grwave
