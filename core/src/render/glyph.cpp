#include "render/glyph.h"

#include <cmath>

namespace grwave {
namespace glyph {

namespace {

constexpr int kMaxPoints = kMaxPolylinePoints;

// Rotates grid coordinates by rot quarter turns clockwise about the grid centre.
void rotate_grid(int rot, float gx, float gy, float* ox, float* oy) {
    const float g = static_cast<float>(kGlyphGrid);
    switch (rot & 3) {
        case 1: *ox = g - gy; *oy = gx; break;
        case 2: *ox = g - gx; *oy = g - gy; break;
        case 3: *ox = gy; *oy = g - gx; break;
        default: *ox = gx; *oy = gy; break;
    }
}

// One authored polyline inside a stroke list.
struct Poly {
    const int8_t* pts;   // x0, y0, x1, y1, ...
    int n;
};

// Advances to the next polyline; returns false at the terminator.
bool next_poly(const int8_t*& s, Poly* out) {
    if (!s) return false;
    const int n = *s;
    if (n < 2) return false;
    out->pts = s + 1;
    out->n = n > kMaxPoints ? kMaxPoints : n;
    s += 1 + 2 * n;
    return true;
}

float poly_length(const Poly& p) {
    float len = 0.0f;
    for (int i = 1; i < p.n; ++i) {
        const float dx = static_cast<float>(p.pts[2 * i] - p.pts[2 * i - 2]);
        const float dy = static_cast<float>(p.pts[2 * i + 1] - p.pts[2 * i - 1]);
        len += std::sqrt(dx * dx + dy * dy);
    }
    return len;
}

bool is_closed(const Poly& p) {
    return p.n >= 4 && p.pts[0] == p.pts[2 * (p.n - 1)] && p.pts[1] == p.pts[2 * (p.n - 1) + 1];
}

// Converts grid points to device points and emits them as one polyline.
void emit_grid(DrawList& dl, const Xform& xf, const float* grid, int n, bool mirror, float lw) {
    float xy[2 * kMaxPoints];
    for (int i = 0; i < n; ++i) {
        const float gx = mirror ? static_cast<float>(kGlyphGrid) - grid[2 * i] : grid[2 * i];
        xf.apply(gx, grid[2 * i + 1], &xy[2 * i], &xy[2 * i + 1]);
    }
    dl.polyline(lw, n, xy);
}

}  // namespace

void Xform::apply(float gx, float gy, float* ox, float* oy) const {
    float rx, ry;
    rotate_grid(rot, gx, gy, &rx, &ry);
    const float k = size / static_cast<float>(kGlyphGrid);
    *ox = x + rx * k;
    *oy = y + ry * k;
}

float length(const Glyph& g) {
    float total = 0.0f;
    const int8_t* s = g.strokes;
    Poly p;
    while (next_poly(s, &p)) total += poly_length(p);
    return total;
}

void trace(DrawList& dl, const Glyph& g, const Xform& xf, float p, float lw) {
    if (!(p > 0.0f)) return;
    if (p > 1.0f) p = 1.0f;
    float budget = p >= 1.0f ? 1e9f : p * length(g);
    const int8_t* s = g.strokes;
    Poly poly;
    float grid[2 * kMaxPoints];
    while (budget > 0.0f && next_poly(s, &poly)) {
        const float total = poly_length(poly);
        int n = 0;
        float used = 0.0f;
        grid[0] = static_cast<float>(poly.pts[0]);
        grid[1] = static_cast<float>(poly.pts[1]);
        n = 1;
        for (int i = 1; i < poly.n; ++i) {
            const float x0 = static_cast<float>(poly.pts[2 * i - 2]);
            const float y0 = static_cast<float>(poly.pts[2 * i - 1]);
            const float x1 = static_cast<float>(poly.pts[2 * i]);
            const float y1 = static_cast<float>(poly.pts[2 * i + 1]);
            const float seg = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
            if (used + seg <= budget || seg <= 0.0f) {
                grid[2 * n] = x1;
                grid[2 * n + 1] = y1;
                ++n;
                used += seg;
            } else {
                const float t = (budget - used) / seg;
                grid[2 * n] = x0 + (x1 - x0) * t;
                grid[2 * n + 1] = y0 + (y1 - y0) * t;
                ++n;
                used = budget;
                break;
            }
        }
        if (n >= 2) {
            emit_grid(dl, xf, grid, n, false, lw);
            if (g.mirror_x) emit_grid(dl, xf, grid, n, true, lw);
        }
        budget -= total;
    }
}

int fill(DrawList& dl, const Glyph& g, const Xform& xf) {
    const int8_t* s = g.strokes;
    Poly poly;
    int count = 0;
    float xy[2 * kMaxPoints];
    while (next_poly(s, &poly)) {
        if (!is_closed(poly)) continue;
        const int n = poly.n - 1;
        if (n < 3) continue;
        for (int pass = 0; pass < (g.mirror_x ? 2 : 1); ++pass) {
            for (int i = 0; i < n; ++i) {
                const float gx = static_cast<float>(poly.pts[2 * i]);
                xf.apply(pass ? static_cast<float>(kGlyphGrid) - gx : gx, static_cast<float>(poly.pts[2 * i + 1]),
                         &xy[2 * i], &xy[2 * i + 1]);
            }
            dl.polygon(n, xy);
            ++count;
        }
    }
    return count;
}

void scan(DrawList& dl, const Glyph& g, const Xform& xf, float scan_y, float lw) {
    const int8_t* s = g.strokes;
    Poly poly;
    float grid[2 * kMaxPoints * 2];
    for (; next_poly(s, &poly);) {
        for (int pass = 0; pass < (g.mirror_x ? 2 : 1); ++pass) {
            int n = 0;   // points of the current visible run, in rotated grid space
            float px = 0.0f, py = 0.0f;
            bool have_prev = false;
            auto flush = [&]() {
                if (n >= 2) {
                    float xy[2 * kMaxPoints * 2];
                    for (int k = 0; k < n; ++k) {
                        // Rotated grid -> device (rot already applied).
                        const float kk = xf.size / static_cast<float>(kGlyphGrid);
                        xy[2 * k] = xf.x + grid[2 * k] * kk;
                        xy[2 * k + 1] = xf.y + grid[2 * k + 1] * kk;
                    }
                    dl.polyline(lw, n, xy);
                }
                n = 0;
            };
            for (int i = 0; i < poly.n; ++i) {
                float gx = static_cast<float>(poly.pts[2 * i]);
                if (pass) gx = static_cast<float>(kGlyphGrid) - gx;
                float rx, ry;
                rotate_grid(xf.rot, gx, static_cast<float>(poly.pts[2 * i + 1]), &rx, &ry);
                const bool above = ry < scan_y;
                if (have_prev) {
                    const bool prev_above = py < scan_y;
                    if (prev_above != above) {
                        const float t = (scan_y - py) / (ry - py);
                        const float cx = px + (rx - px) * t;
                        if (prev_above) {
                            if (n < 2 * kMaxPoints - 1) { grid[2 * n] = cx; grid[2 * n + 1] = scan_y; ++n; }
                            flush();
                        } else {
                            n = 0;
                            grid[0] = cx; grid[1] = scan_y; n = 1;
                        }
                    }
                }
                if (above && n < 2 * kMaxPoints - 1) { grid[2 * n] = rx; grid[2 * n + 1] = ry; ++n; }
                px = rx; py = ry; have_prev = true;
            }
            flush();
        }
    }
}

bool cell(const Glyph& g, int col, int row) {
    if (!g.matrix || col < 0 || col >= kGlyphMatrixCols || row < 0 || row >= kGlyphMatrixRows) return false;
    return (g.matrix[row] >> (kGlyphMatrixCols - 1 - col)) & 1u;
}

int matrix(DrawList& dl, const Glyph& g, Rect box, const float* bands, int count, float fill, float dot,
           int lit_slot, float lit_alpha, int dim_slot, float dim_alpha, int rows_from_top) {
    if (!g.matrix) return 0;
    const float side = minf(box.w, box.h);
    if (!(side > 0.0f)) return 0;
    const float cell_px = side / static_cast<float>(kGlyphMatrixCols);
    const float x0 = box.cx() - 0.5f * cell_px * kGlyphMatrixCols;
    const float y0 = box.cy() - 0.5f * cell_px * kGlyphMatrixRows;
    if (rows_from_top > kGlyphMatrixRows) rows_from_top = kGlyphMatrixRows;
    const float size = cell_px * clampf(dot, 0.2f, 1.0f);

    constexpr int kCells = kGlyphMatrixRows * kGlyphMatrixCols;
    float lit_xy[2 * kCells];
    float dim_xy[2 * kCells];
    int nl = 0, nd = 0;
    const float half = 0.5f * (static_cast<float>(kGlyphMatrixCols) - 1.0f);
    for (int r = 0; r < rows_from_top; ++r) {
        const float height = 1.0f - (static_cast<float>(r) + 0.5f) / static_cast<float>(kGlyphMatrixRows);
        for (int c = 0; c < kGlyphMatrixCols; ++c) {
            if (!cell(g, c, r)) continue;
            float v = 1.0f;
            if (bands && count > 0) {
                const float d = std::fabs(static_cast<float>(c) - half) / half;   // 0 centre .. 1 edge
                int idx = static_cast<int>(d * static_cast<float>(count - 1) + 0.5f);
                if (idx >= count) idx = count - 1;
                v = unit(bands[idx]);
            }
            const float cx = x0 + (static_cast<float>(c) + 0.5f) * cell_px;
            const float cy = y0 + (static_cast<float>(r) + 0.5f) * cell_px;
            if (height <= v * fill) {
                lit_xy[2 * nl] = cx; lit_xy[2 * nl + 1] = cy; ++nl;
            } else {
                dim_xy[2 * nd] = cx; dim_xy[2 * nd + 1] = cy; ++nd;
            }
        }
    }
    if (nd > 0 && dim_alpha > 0.0f) {
        dl.set_color(dim_slot, dim_alpha);
        dl.dots(size, nd, dim_xy);
    }
    if (nl > 0 && lit_alpha > 0.0f) {
        dl.set_color(lit_slot, lit_alpha);
        dl.dots(size, nl, lit_xy);
    }
    return nl;
}

}  // namespace glyph
}  // namespace grwave
