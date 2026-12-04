// Costume archetypes: pure data consumed by shared drawing routines (Phase 2 design §3).
// CONTRACT FILE — owned by the lead. Change only through design.md.
//
// Modules never branch on archetype id. They read form ids and glyphs from here.
#pragma once

#include <cstdint>

namespace grwave {

constexpr int kArchetypeCount = 4;

// Glyph geometry is authored on a 32 x 32 unit grid, origin top-left, y down.
//
// strokes: a sequence of polylines, each encoded as
//            n, x0, y0, x1, y1, ... x(n-1), y(n-1)        (n >= 2, coords 0..32)
//          and the whole list ends with a single 0.
//          A polyline whose last point equals its first is treated as closed (may be filled).
// mirror_x: when true, strokes describe the LEFT half only (x in 0..16) and the renderer
//           also draws each polyline mirrored about x = 16. The matrix is never mirrored.
// matrix:  kGlyphMatrixRows rows; bit (kGlyphMatrixCols - 1 - col) of row r is cell (col, r),
//          i.e. bit 23 is the leftmost column. nullptr = no dot-matrix form.
constexpr int kGlyphGrid = 32;
constexpr int kGlyphMatrixRows = 24;
constexpr int kGlyphMatrixCols = 24;

struct Glyph {
    const int8_t* strokes;
    const uint32_t* matrix;
    bool mirror_x;
};

enum BarForm   { kBarSegments = 0, kBarRibs, kBarPetals, kBarStrips, kBarWisps };
enum CapForm   { kCapTick = 0, kCapGlyph };
enum DialForm  { kDialRing = 0, kDialEye, kDialCompass, kDialSlitEye, kDialPetalEye };
enum RailForm  { kRailTicks = 0, kRailBones, kRailPapelPicado, kRailTrigrams, kRailShide };
enum ScopeForm { kScopeLine = 0, kScopeSpikes, kScopeDotted, kScopeBrush, kScopeWisp };
enum FieldForm { kFieldGrid = 0, kFieldAlchemy, kFieldSunburst, kFieldLuopan, kFieldTorii };
// POSSESSED aura around the emblem (the sunburst field already radiates for C-02, so it has none).
enum AuraForm  { kAuraNone = 0, kAuraEmf, kAuraTrigrams, kAuraWisps };

// Accent slot block: accent_slot_base + k, see design §5.
enum AccentSlot {
    kAccent = 0, kAccent2 = 1, kAccent3 = 2, kAccentHot = 3,
    kAccentGlow = 4, kAccentField = 5, kAccentInk = 6, kAccentSpare = 7,
};
constexpr int kAccentSlotFirst = 16;
constexpr int kAccentSlotsPerArchetype = 8;

struct Archetype {
    const char* code;        // "C-01"
    const char* name;        // "WITCHING HOUR"
    const char* tradition;   // short HUD tag, e.g. "WESTERN OCCULT"
    const char* note;        // one-line English context note
    int accent_slot_base;    // kAccentSlotFirst + kAccentSlotsPerArchetype * index

    Glyph emblem;            // central sigil (strokes + 24x24 matrix)
    Glyph cap;               // spectrum peak cap glyph (strokes; matrix optional)
    Glyph corner;            // top-left corner bracket; renderer rotates it for other corners

    BarForm bar;
    CapForm cap_form;
    DialForm dial;
    RailForm rail;
    ScopeForm scope;
    FieldForm field;

    float sway;              // 0..1 rail / strip sway amount
    float jitter;            // 0..1 stroke jitter at high activation
    float burst_spread;      // 0..1 how far burst particles travel in POSSESSED

    // Emblem eyes that light up in POSSESSED, in 32-grid units: left eye centre x, y, half-width,
    // half-height, tilt (inner tip drops by tilt, outer tip rises by it). The right eye mirrors about
    // x = 16. half-width 0 = no eyes.
    float eye[5];

    AuraForm aura;           // POSSESSED effect around the emblem
};

// Index 0..kArchetypeCount-1; out-of-range ids clamp to 0.
const Archetype& archetype(int id);

}  // namespace grwave
