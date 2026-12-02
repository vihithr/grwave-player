// C-04 HYAKKI glyphs: Japanese yokai night parade folklore. Emblem = a symmetric KITSUNE (fox spirit) mask with
// pointed ears, slanted slit eyes and cheek lines; cap = hitodama will-o'-wisp (orb with a rising tail);
// corner = torii beam end (kasagi, shimaki, pillar, nuki). Folklore imagery only; no shrine names or crests.
// Original work authored for this repo as 32x32 vector strokes + 24x24 dot matrix; no third-party art.
#include "costumes/glyphs.h"

namespace grwave {
namespace glyphs {

namespace {

// Emblem strokes (LEFT half only, mirror_x; x in 0..16).
const int8_t kEmblemStrokes[] = {
    11, 16,6, 11,6, 6,1, 4,10, 1,15, 4,17, 2,21, 6,22, 9,26, 13,29, 16,31,  // kitsune mask outline: ear, cheek tufts, snout
    4, 6,4, 5,8, 8,7, 6,4,  // inner ear
    5, 4,13, 9,14, 14,17, 9,17, 4,13,  // slanted slit eye
    3, 16,9, 14,12, 16,15,  // forehead mark
    2, 5,19, 11,21,  // cheek line
    2, 7,23, 11,24,  // cheek line
    3, 16,25, 14,27, 16,29,  // nose diamond
    0};

// Emblem dot matrix (24 x 24, bit 23 = leftmost column): lit = body, dark = carved detail.
const uint32_t kEmblemMatrix[kGlyphMatrixRows] = {
    0b000000000000000000000000,  // r00
    0b000010000000000000010000,  // r01
    0b000011000000000000110000,  // r02
    0b000011100000000001110000,  // r03
    0b000000111111111111100000,  // r04
    0b000001111111111111100000,  // r05
    0b000111111111111111111000,  // r06
    0b000111111111011111111000,  // r07
    0b001111111110011111111100,  // r08
    0b001111111110011111111100,  // r09
    0b011100011110011110001110,  // r10
    0b011110001111111100011110,  // r11
    0b000111000011110000111100,  // r12
    0b000111111111111111111000,  // r13
    0b001100111111111111001100,  // r14
    0b001111001111111100111100,  // r15
    0b000011111111111111110000,  // r16
    0b000000011111111100000000,  // r17
    0b000000111111111111000000,  // r18
    0b000000011110011110000000,  // r19
    0b000000001110011100000000,  // r20
    0b000000000111111000000000,  // r21
    0b000000000001100000000000,  // r22
    0b000000000000000000000000,  // r23
};

// Cap: peak glyph (strokes only, not mirrored).
const int8_t kCapStrokes[] = {
    13, 19,1, 17,6, 20,11, 24,15, 25,22, 21,28, 16,30, 11,28, 7,22, 8,16, 12,12, 14,7, 19,1,  // hitodama: orb with a rising tail
    7, 16,15, 19,20, 19,25, 16,27, 13,25, 13,20, 16,15,  // inner flame core
    0};

// Corner: top-left bracket; the renderer rotates it for the other corners.
const int8_t kCornerStrokes[] = {
    6, 1,1, 6,5, 31,5, 31,9, 7,9, 1,1,  // kasagi: top beam with upturned tip
    2, 9,12, 31,12,  // shimaki: second beam
    2, 11,12, 11,31,  // pillar, outer edge
    2, 16,12, 16,31,  // pillar, inner edge
    2, 7,18, 31,18,  // nuki: tie beam past the pillar
    2, 7,21, 31,21,  // nuki: lower edge
    0};

}  // namespace

const Glyph kC04Emblem = {kEmblemStrokes, kEmblemMatrix, true};
const Glyph kC04Cap = {kCapStrokes, nullptr, false};
const Glyph kC04Corner = {kCornerStrokes, nullptr, false};

}  // namespace glyphs
}  // namespace grwave
