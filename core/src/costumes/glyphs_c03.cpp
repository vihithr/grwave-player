// C-03 TALISMAN glyphs: Chinese folk ghost lore. Emblem = a hanging paper talisman strip on a cord, with a
// swallowtail cut, carrying marks in an INVENTED grammar that is not any script: a dot triad, a chamfered
// spiral, a stepped lightning stroke between two tick ladders, and a round seal with a diamond core.
// No real characters (Latin, CJK or other), text, temple or deity names are drawn.
// Cap = square seal stamp with a diamond mark; corner = bracket with tick ladders and a diamond seal.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes (full shape). Drawn in this order by trace(): strip, binding, then marks top to bottom.
const int8_t kEmblemStrokes[] = {
    6, 10,3, 22,3, 22,31, 16,29, 10,31, 10,3,  // hanging paper strip with a swallowtail cut
    2, 7,2, 25,2,  // binding bar
    2, 16,0, 16,2,  // hanging cord
    2, 13,5, 13,6,  // dot triad
    2, 19,5, 19,6,
    2, 16,7, 16,8,
    11, 13,15, 13,11, 14,10, 18,10, 19,11, 19,15, 18,16, 15,16, 15,12, 17,12, 17,14,  // chamfered spiral
    4, 18,17, 15,19, 18,19, 14,22,  // stepped lightning stroke
    2, 11,17, 12,17,  // left tick ladder
    2, 11,19, 12,19,
    2, 11,21, 12,21,
    2, 20,18, 21,18,  // right tick ladder, offset half a step
    2, 20,20, 21,20,
    9, 15,23, 17,23, 19,25, 19,26, 17,28, 15,28, 13,26, 13,25, 15,23,  // round seal
    2, 16,25, 16,26,  // seal core dot
    0};

// Emblem dot matrix (24 x 24, bit 23 = leftmost column): lit = paper, dark = carved mark.
// Cord and binding bar on top, a 10-cell strip, swallowtail on the last row.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000000001100000000000,  // r00 cord
    0b000001111111111111100000,  // r01 binding bar
    0b000000011111111110000000,  // r02
    0b000000011011110110000000,  // r03 dot triad
    0b000000011110011110000000,  // r04
    0b000000011111111110000000,  // r05
    0b000000011000000110000000,  // r06 spiral
    0b000000011111110110000000,  // r07
    0b000000011000010110000000,  // r08
    0b000000011011010110000000,  // r09
    0b000000011011110110000000,  // r10
    0b000000011000000110000000,  // r11
    0b000000011111111110000000,  // r12
    0b000000011111100110000000,  // r13 lightning
    0b000000011111001110000000,  // r14
    0b000000011000011110000000,  // r15
    0b000000011011111110000000,  // r16
    0b000000011111111110000000,  // r17
    0b000000011101101110000000,  // r18 seal ring
    0b000000011011110110000000,  // r19
    0b000000011011110110000000,  // r20
    0b000000011101101110000000,  // r21
    0b000000011111111110000000,  // r22
    0b000000011000000110000000,  // r23 swallowtail
};

// Cap: peak glyph (strokes only, not mirrored). A seal stamp carrying the emblem's own marks, no letter or
// character of any script: the diamond core of the round seal set on its point with a core dot, flanked by
// the emblem's two tick ladders (offset half a step, as on the strip). Closed shapes and straight ticks
// only, no open hooks or spirals, so it cannot be read as a letter at 12-32 px.
const int8_t kCapStrokes[] = {
    9, 5,3, 27,3, 29,5, 29,27, 27,29, 5,29, 3,27, 3,5, 5,3,  // seal stamp: square, 2-unit 45-degree chamfers
    5, 16,9, 23,16, 16,23, 9,16, 16,9,  // diamond on its point
    5, 15,15, 17,15, 17,17, 15,17, 15,15,  // core dot
    2, 6,11, 8,11,  // left tick ladder
    2, 6,16, 8,16,
    2, 6,21, 8,21,
    2, 24,13, 26,13,  // right tick ladder, offset half a step
    2, 24,18, 26,18,
    0};

// Corner: top-left bracket; the renderer rotates it for the other corners. A chamfered bracket with
// a tick ladder hanging from each arm (offset half a step, as on the emblem) and a small diamond
// seal in the crook.
const int8_t kCornerStrokes[] = {
    4, 31,1, 5,1, 1,5, 1,31,  // chamfered bracket
    5, 9,5, 13,9, 9,13, 5,9, 9,5,  // diamond seal in the crook
    2, 18,1, 18,4,  // tick ladder along the top
    2, 23,1, 23,4,
    2, 28,1, 28,4,
    2, 1,20, 4,20,  // tick ladder along the left, offset half a step
    2, 1,25, 4,25,
    2, 1,30, 4,30,
    0};

}  // namespace

const Glyph kC03Emblem = {kEmblemStrokes, kEmblemMatrix, false};
const Glyph kC03Cap = {kCapStrokes, nullptr, false};
const Glyph kC03Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
