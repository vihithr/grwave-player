// C-02 CALAVERA glyphs: Dia de los Muertos. Emblem = a joyful symmetric calavera whose eye sockets are
// 8-petal marigold flowers; cap = 8-point marigold with a chamfered heart; corner = a bracket with a punched
// tin star and papel-picado style diamond perforations. A remembrance festival, so nothing menacing.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes (LEFT half only, mirror_x; x in 0..16).
const int8_t kEmblemStrokes[] = {
    10, 16,1, 8,1, 3,5, 1,11, 1,18, 3,22, 5,24, 6,28, 9,31, 16,31,  // skull outline: cranium, cheek, jaw
    17, 9,7, 10,10, 13,8, 11,11, 14,12, 11,13, 13,16, 10,14, 9,17, 8,14, 5,16, 7,13, 4,12, 7,11, 5,8, 8,10, 9,7,  // flower eye socket: 8-petal marigold
    5, 9,11, 10,12, 9,13, 8,12, 9,11,  // flower centre
    3, 16,2, 14,4, 16,6,  // forehead diamond
    4, 16,20, 14,18, 13,21, 16,24,  // nose: heart-point cavity
    5, 6,19, 8,21, 6,23, 4,21, 6,19,  // cheek diamond
    2, 5,26, 16,26,  // smile, upper line
    2, 7,29, 16,29,  // smile, lower line
    2, 8,26, 8,29,  // tooth seam
    2, 11,26, 11,29,  // tooth seam
    2, 14,26, 14,29,  // tooth seam
    0};

// Emblem dot matrix (24 x 24, bit 23 = leftmost column): lit = body, dark = carved detail.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000000000000000000000,  // r00
    0b000001111111111111100000,  // r01
    0b000011111110011111110000,  // r02
    0b000111111110011111111000,  // r03
    0b001111111111111111111100,  // r04
    0b001110001111111100011100,  // r05
    0b011100000011111000001110,  // r06
    0b011100100011110001001110,  // r07
    0b011100110001110011001110,  // r08
    0b011100110001110011001110,  // r09
    0b011100100011110001001110,  // r10
    0b011100000011110000001110,  // r11
    0b011110000111111000011110,  // r12
    0b011111111111111111111110,  // r13
    0b011111111100101111111110,  // r14
    0b001000111100001111000100,  // r15
    0b001101111100001111101100,  // r16
    0b000111111110011111111000,  // r17
    0b000011111111111111110000,  // r18
    0b000000000000000000000000,  // r19
    0b000011110101101011110000,  // r20
    0b000000000000000000000000,  // r21
    0b000000111111111111000000,  // r22
    0b000000000000000000000000,  // r23
};

// Cap: peak glyph (strokes only, not mirrored).
const int8_t kCapStrokes[] = {
    17, 16,1, 19,9, 27,5, 23,13, 31,16, 23,19, 27,27, 19,23, 16,31, 13,23, 5,27, 9,19, 1,16, 9,13, 5,5, 13,9, 16,1,  // 8-point marigold star
    9, 14,12, 18,12, 20,14, 20,18, 18,20, 14,20, 12,18, 12,14, 14,12,  // inner chamfered octagon
    5, 16,14, 18,16, 16,18, 14,16, 16,14,  // centre diamond
    0};

// Corner: top-left bracket; the renderer rotates it for the other corners.
const int8_t kCornerStrokes[] = {
    4, 31,1, 5,1, 1,5, 1,31,  // chamfered bracket
    17, 11,5, 12,9, 15,7, 13,10, 17,11, 13,12, 15,15, 12,13, 11,17, 10,13, 7,15, 9,12, 5,11, 9,10, 7,7, 10,9, 11,5,  // punched tin star, 8 points
    5, 11,10, 12,11, 11,12, 10,11, 11,10,  // star centre
    5, 21,4, 23,6, 21,8, 19,6, 21,4,  // punch
    5, 26,4, 28,6, 26,8, 24,6, 26,4,  // punch
    5, 30,4, 32,6, 30,8, 28,6, 30,4,  // punch
    5, 6,19, 8,21, 6,23, 4,21, 6,19,  // punch
    5, 6,24, 8,26, 6,28, 4,26, 6,24,  // punch
    5, 6,28, 8,30, 6,32, 4,30, 6,28,  // punch
    0};

}  // namespace

const Glyph kC02Emblem = {kEmblemStrokes, kEmblemMatrix, true};
const Glyph kC02Cap = {kCapStrokes, nullptr, false};
const Glyph kC02Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
