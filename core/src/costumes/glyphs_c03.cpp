// C-03 TALISMAN glyphs: Chinese folk ghost lore. Emblem = a hanging paper talisman strip carrying an INVENTED
// stroke grammar (wedges, hooked bars, dashes, square spirals) plus a square seal; no real characters, text,
// temple or deity names are drawn. Cap = square seal stamp; corner = square-spiral key fret bracket.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes (full shape).
const int8_t kEmblemStrokes[] = {
    9, 10,1, 22,1, 24,3, 24,29, 22,31, 10,31, 8,29, 8,3, 10,1,  // hanging paper strip, chamfered
    5, 12,9, 14,5, 16,9, 18,5, 20,9,  // invented glyph A: peak wave
    7, 20,16, 20,11, 12,11, 12,16, 17,16, 17,14, 15,14,  // invented glyph B: square spiral
    2, 16,18, 16,22,  // invented glyph C: spine
    3, 16,18, 21,18, 21,21,  // invented glyph C: right hook
    3, 16,21, 12,21, 12,19,  // invented glyph C: left hook
    2, 18,21, 20,23,  // invented glyph C: slash
    5, 12,24, 20,24, 20,29, 12,29, 12,24,  // seal stamp, square
    0};

// Emblem dot matrix (24 x 24, bit 23 = leftmost column): lit = body, dark = carved detail.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000000000000000000000,  // r00
    0b000000011111111110000000,  // r01
    0b000000111111111111000000,  // r02
    0b000000111101101111000000,  // r03
    0b000000111101101111000000,  // r04
    0b000000111010010111000000,  // r05
    0b000000111010010111000000,  // r06
    0b000000111111111111000000,  // r07
    0b000000111000000111000000,  // r08
    0b000000111111111111000000,  // r09
    0b000000111110011111000000,  // r10
    0b000000111011011111000000,  // r11
    0b000000111111111111000000,  // r12
    0b000000111111000011000000,  // r13
    0b000000111111111011000000,  // r14
    0b000000111000111011000000,  // r15
    0b000000111111111111000000,  // r16
    0b000000111111111111000000,  // r17
    0b000000111000000111000000,  // r18
    0b000000111011010111000000,  // r19
    0b000000111011110111000000,  // r20
    0b000000111000000111000000,  // r21
    0b000000011111111110000000,  // r22
    0b000000000000000000000000,  // r23
};

// Cap: peak glyph (strokes only, not mirrored).
const int8_t kCapStrokes[] = {
    9, 7,3, 25,3, 29,7, 29,25, 25,29, 7,29, 3,25, 3,7, 7,3,  // seal stamp, chamfered square
    8, 22,22, 22,10, 10,10, 10,22, 18,22, 18,14, 14,14, 14,18,  // square-spiral mark
    0};

// Corner: top-left bracket; the renderer rotates it for the other corners.
const int8_t kCornerStrokes[] = {
    4, 31,1, 5,1, 1,5, 1,31,  // chamfered bracket
    7, 5,15, 5,5, 15,5, 15,13, 9,13, 9,9, 12,9,  // square-spiral fret
    7, 19,5, 19,9, 23,9, 23,5, 27,5, 27,9, 31,9,  // meander along top
    7, 5,19, 9,19, 9,23, 5,23, 5,27, 9,27, 9,31,  // meander along left
    0};

}  // namespace

const Glyph kC03Emblem = {kEmblemStrokes, kEmblemMatrix, false};
const Glyph kC03Cap = {kCapStrokes, nullptr, false};
const Glyph kC03Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
