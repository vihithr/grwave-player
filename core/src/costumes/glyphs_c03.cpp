// C-03 TALISMAN glyphs: Chinese folk ghost lore. Emblem = a JIANGSHI face held still by a talisman: a
// round-crowned official's cap with a finial and an upturned brim, a long gaunt face with heavy-lidded
// eyes, and a paper talisman strip hanging from the brim over the face, swallowtail cut, carrying marks
// in an INVENTED grammar that is not any script (a dot, two chevrons, a diamond seal). Folklore imagery
// drawn as a restrained abstraction: no gore, no real characters (Latin, CJK or other), text, temple or
// deity names. Cap = square seal stamp with a diamond mark; corner = bracket with tick ladders and a
// diamond seal.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes, LEFT half (mirrored about x = 16). Drawn in this order by trace(): cap, face, features,
// then the talisman strip and its marks last, so the seal is the final stroke of the pen.
const int8_t kEmblemStrokes[] = {
    8, 16,5, 11,6, 8,8, 7,11, 2,9, 1,11, 3,13, 16,13,  // cap: crown, upturned brim, brim underside
    3, 16,1, 14,3, 16,5,  // finial (a diamond with its mirror)
    2, 7,11, 16,11,  // crown band
    5, 5,13, 5,20, 7,26, 10,29, 16,30,  // long gaunt face, angular jaw
    2, 6,15, 12,14,  // heavy brow
    5, 6,17, 12,16, 11,18, 7,18, 6,17,  // heavy-lidded eye
    2, 6,21, 8,23,  // sunken cheek
    4, 8,27, 11,27, 12,29, 13,27,  // mouth corner with a small fang
    4, 16,13, 13,13, 13,27, 16,25,  // talisman strip hanging from the brim, swallowtail cut
    2, 16,15, 16,16,  // invented marks: dot
    2, 14,17, 16,19,  // chevron
    2, 14,19, 16,21,  // chevron
    3, 16,22, 15,23, 16,24,  // diamond seal
    0};

// Emblem dot matrix (24 x 24, bit 23 = leftmost column): lit = cap, face and paper; dark = features,
// the gaps that set the strip off the face, and the strip's carved marks. Symmetric.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000000001100000000000,  // r00 finial
    0b000000000011110000000000,  // r01
    0b000000011111111110000000,  // r02 crown
    0b000001111111111111100000,  // r03
    0b000011111111111111110000,  // r04
    0b000011111111111111110000,  // r05
    0b011111111111111111111110,  // r06 upturned brim
    0b011111111111111111111110,  // r07
    0b000111110111111011111000,  // r08 face | strip | face
    0b000111110110011011111000,  // r09 dot
    0b000100000111111000001000,  // r10 brows
    0b000111110101101011111000,  // r11 chevron
    0b000100000110011000001000,  // r12 eyes
    0b000111110101101011111000,  // r13 chevron
    0b000111110110011011111000,  // r14
    0b000111110111111011111000,  // r15
    0b000101110111111011101000,  // r16 sunken cheeks
    0b000101110110011011101000,  // r17 seal
    0b000111110101101011111000,  // r18
    0b000111110110011011111000,  // r19
    0b000011110111111011110000,  // r20 jaw narrows
    0b000011110110011011110000,  // r21 swallowtail
    0b000001101000000101100000,  // r22 mouth, two small fangs
    0b000000011111111110000000,  // r23 chin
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

const Glyph kC03Emblem = {kEmblemStrokes, kEmblemMatrix, true};
const Glyph kC03Cap = {kCapStrokes, nullptr, false};
const Glyph kC03Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
