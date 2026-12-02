// Hard-telemetry primitives: 45° chamfered panels, tick scales, corner brackets, hairline grids.
// All allocation-free; colours are set by the caller.
#pragma once

#include "render/drawlist.h"
#include "render/geom.h"

namespace grwave {
namespace shapes {

// Corner mask bits for chamfers / brackets.
enum Corner { kTL = 1, kTR = 2, kBR = 4, kBL = 8, kAll = 15 };

// Writes the outline of r with 45° cuts of size c at the corners in mask, clockwise from top-left.
// xy must hold 16 floats. Returns the point count (4..8).
int chamfer_points(Rect r, float c, int mask, float* xy);

void chamfer_fill(DrawList& dl, Rect r, float c, int mask = kAll);
// Closed stroke with mitred corners.
void chamfer_stroke(DrawList& dl, Rect r, float c, float lw, int mask = kAll);

// Tick scale along a line starting at (x, y), length len. vertical runs downward, else rightward.
// dir: +1 ticks grow right/down from the line, -1 left/up. divisions >= 1; every major_every-th
// tick (counting from 0) is long.
void tick_scale(DrawList& dl, float x, float y, float len, bool vertical, int divisions, int major_every,
                float minor_len, float major_len, int dir, float lw);

// L-shaped bracket at a corner of r (one of kTL/kTR/kBR/kBL), arm length arm.
void bracket(DrawList& dl, Rect r, int corner, float arm, float lw);

// Interior hairlines dividing r into cols x rows cells.
void hairline_grid(DrawList& dl, Rect r, int cols, int rows, float lw);

// 7-segment digit in the box (x, y, w, h), segment thickness t. lit = true draws the lit segments of
// digit (0..9; anything else draws a dash), false the unlit (ghost) ones, so the caller sets one colour
// per pass and a row of digits batches into two colour runs.
void seven_seg(DrawList& dl, float x, float y, float w, float h, float t, int digit, bool lit);
unsigned seven_seg_mask(int digit);   // bits a..g = 0..6

}  // namespace shapes
}  // namespace grwave
