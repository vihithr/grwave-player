#!/usr/bin/env python3
"""Preview the POSSESSED emblem of all four archetypes: dot matrix masked to the traced silhouette
(same rule as forms::emblem in core/src/costumes/forms_field.cpp), outline drawn on top.
Usage: python tools/review/emblem-possessed-preview.py [out.png]   Needs Pillow."""
import importlib.util
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
spec = importlib.util.spec_from_file_location('gp', os.path.join(ROOT, 'scripts', 'glyph-preview.py'))
gp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gp)


def silhouette_x(strokes, gy):
    best = 16.0
    for pts in gp.polylines(strokes):
        if not any(x == 16 for x, _ in pts):
            continue
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            if (gy < y0 and gy < y1) or (gy > y0 and gy > y1):
                continue
            x = x0 + (x1 - x0) * (gy - y0) / (y1 - y0) if y1 != y0 else min(x0, x1)
            best = min(best, x)
    return best


def masked(strokes, rows, mirror):
    if not mirror:
        return rows
    out = []
    cell = 32.0 / 24.0
    for r in range(24):
        row = rows[r]
        edge = silhouette_x(strokes, (r + 0.5) * cell)
        for c in range(24):
            gx = (c + 0.5) * cell
            half = gx if gx < 16 else 32 - gx
            if half < edge + 0.6:
                row &= ~(1 << (23 - c))
        out.append(row)
    return out


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'after', 'emblem-possessed.png')
    size, pad = 256 * gp.SS, 16
    tiles = []
    for code in ('C01', 'C02', 'C03', 'C04'):
        g = gp.parse(code)
        name = next(n for n in g if n.endswith('Emblem'))
        strokes, rows, mirror = g[name]
        img = Image.new('RGB', (size, size), gp.SCREEN)
        d = ImageDraw.Draw(img)
        acc = gp.ACCENT[code]
        gp.draw_matrix(d, masked(strokes, rows, mirror), 0, 0, size, acc[0], gp.DIM)
        gp.draw_strokes(d, strokes, mirror, 0, 0, size, acc[2] if code != 'C04' else acc[1], 1.6 * 8 * gp.SS / 4)
        tiles.append(img.resize((256, 256), Image.LANCZOS))
    sheet = Image.new('RGB', (4 * 256 + 5 * pad, 256 + 2 * pad), (5, 6, 8))
    for i, t in enumerate(tiles):
        sheet.paste(t, (pad + i * (256 + pad), pad))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out)
    print(out)


if __name__ == '__main__':
    main()
