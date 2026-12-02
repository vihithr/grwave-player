// C-01 WITCHING HOUR glyphs: Western Halloween / occult / EMF-hunter imagery. Emblem = faceted geometric
// skull with a forehead triangle, cap = cracked faceted pumpkin, corner = witch-hat chevron bracket.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes: LEFT half only (mirror_x), x in 0..16.
const int8_t kEmblemStrokes[] = {
    9, 16,2, 10,3, 5,7, 3,13, 4,18, 7,21, 8,24, 10,28, 16,28,  // skull outline, left half (cranium, cheek, jaw)
    7, 6,12, 11,11, 14,15, 12,18, 7,18, 5,15, 6,12,  // eye socket: angular hexagon
    3, 16,18, 14,22, 16,24,  // nose cavity: diamond (with mirror)
    3, 16,6, 11,7, 7,10,  // brow facet
    2, 10,3, 11,7,  // temple facet
    2, 5,7, 7,10,  // temple facet 2
    2, 4,18, 8,21,  // cheek facet
    3, 16,8, 14,12, 16,12,  // forehead mark: alchemy triangle (with mirror)
    2, 8,24, 16,24,  // upper teeth line
    2, 10,24, 10,28,  // tooth gap 1
    2, 13,24, 13,28,  // tooth gap 2
    2, 16,24, 16,28,  // tooth gap centre
    0};

// Emblem dot matrix: symmetric faceted skull, holes = eyes, nose, teeth gaps.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000111111111111000000,  // r00
    0b000011111111111111110000,  // r01
    0b000111111111111111111000,  // r02
    0b001111111111111111111100,  // r03
    0b011111111111111111111110,  // r04
    0b011111111111111111111110,  // r05
    0b111111111111111111111111,  // r06
    0b111111111111111111111111,  // r07
    0b111111111111111111111111,  // r08
    0b111100000111111000001111,  // r09
    0b111000000011110000000111,  // r10
    0b111000000011110000000111,  // r11
    0b111100000011110000001111,  // r12
    0b111110000111111000011111,  // r13
    0b111111111111111111111111,  // r14
    0b111111111110011111111111,  // r15
    0b111111111100001111111111,  // r16
    0b111111111110011111111111,  // r17
    0b011111111111111111111110,  // r18
    0b001111111111111111111100,  // r19
    0b000111111111111111111000,  // r20
    0b000110101010010101011000,  // r21
    0b000110101010010101011000,  // r22
    0b000011111111111111110000,  // r23
};

// Cap: cracked faceted pumpkin, full shape (not mirrored).
const int8_t kCapStrokes[] = {
    13, 16,8, 22,7, 28,11, 30,17, 28,24, 22,28, 16,29, 10,28, 4,24, 2,17, 4,11, 10,7, 16,8,  // faceted body
    4, 14,8, 14,3, 18,3, 18,8,  // stem
    3, 11,8, 8,17, 11,28,  // rib left
    3, 21,8, 24,17, 21,28,  // rib right
    4, 8,14, 13,14, 11,18, 8,14,  // eye left
    4, 19,14, 24,14, 21,18, 19,14,  // eye right
    7, 9,22, 12,24, 14,22, 16,24, 18,22, 20,24, 23,22,  // jagged mouth
    3, 22,7, 21,10, 23,12,  // crack
    0};

// Corner: top-left bracket with a witch-hat chevron; the renderer rotates it.
const int8_t kCornerStrokes[] = {
    3, 31,1, 1,1, 1,31,  // bracket L
    7, 7,14, 9,8, 12,4, 15,3, 15,7, 17,14, 7,14,  // witch hat cone
    2, 4,14, 20,14,  // hat brim
    2, 8,11, 16,11,  // hat band
    3, 22,3, 26,6, 22,9,  // chevron along the top, 1
    3, 27,3, 31,6, 27,9,  // chevron along the top, 2
    3, 3,22, 6,26, 9,22,  // chevron down the left, 1
    3, 3,27, 6,31, 9,27,  // chevron down the left, 2
    0};

}  // namespace

const Glyph kC01Emblem = {kEmblemStrokes, kEmblemMatrix, true};
const Glyph kC01Cap = {kCapStrokes, nullptr, false};
const Glyph kC01Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
