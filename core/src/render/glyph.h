// Glyph renderer for costumes/archetype.h Glyph data (32-unit grid strokes, 24x24 dot matrix).
// Three modes (Phase 2 design §3), all allocation-free:
//   trace(p)     strokes drawn up to path-length fraction p (draw-on)
//   matrix(fill) dot cells lit where mask = 1 and the spectrum maps above the cell's row
//   scan(y)      only the parts of strokes above a horizontal scanline
#pragma once

#include "costumes/archetype.h"
#include "render/drawlist.h"
#include "render/geom.h"

namespace grwave {
namespace glyph {

constexpr int kMaxPolylinePoints = 64;

// Maps the 32 x 32 glyph grid onto a square of side `size` at (x, y), after rot quarter turns
// clockwise about the grid centre.
struct Xform {
    float x, y, size;
    int rot;   // 0..3
    void apply(float gx, float gy, float* ox, float* oy) const;
};

// Sum of authored polyline lengths in grid units (mirrored halves not counted twice).
float length(const Glyph& g);

// Draw-on: polylines are drawn in authored order like a pen, until p * length(g) is used up;
// a mirrored polyline and its source are drawn together.
void trace(DrawList& dl, const Glyph& g, const Xform& xf, float p, float lw);
inline void stroke(DrawList& dl, const Glyph& g, const Xform& xf, float lw) { trace(dl, g, xf, 1.0f, lw); }

// Fills every closed polyline (last point == first) as a POLYGON. Returns how many were filled.
int fill(DrawList& dl, const Glyph& g, const Xform& xf);

// Strokes clipped to y < scan_y (grid units, 0 = top, after the transform's rotation).
void scan(DrawList& dl, const Glyph& g, const Xform& xf, float scan_y, float lw);

// Dot-matrix mode in box (cells are square, centred). bands (count values 0..1) light columns
// symmetrically: centre columns read the low bands, outer columns the high bands. A masked cell
// is lit when its height (bottom = 0) is below band * fill. rows_from_top limits the drawn rows
// (kGlyphMatrixRows = all). Lit and unlit cells go to two DOTS batches with the given colours;
// pass dim_alpha 0 to skip unlit cells. Returns the number of lit cells.
int matrix(DrawList& dl, const Glyph& g, Rect box, const float* bands, int count, float fill, float dot,
           int lit_slot, float lit_alpha, int dim_slot, float dim_alpha, int rows_from_top = kGlyphMatrixRows);

// True if the glyph's matrix bit for (col, row) is set.
bool cell(const Glyph& g, int col, int row);

}  // namespace glyph
}  // namespace grwave
