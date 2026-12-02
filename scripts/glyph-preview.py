#!/usr/bin/env python3
"""Render PNG previews of the costume glyph tables (core/src/costumes/glyphs_cNN.cpp).

For every archetype found it writes <out>/glyphs_CNN.png: emblem (strokes + dot matrix), cap and
corner at three sizes (small / medium / large), on the LAB screen colour in the archetype accent.
Usage: python scripts/glyph-preview.py [out_dir] [C02 C03 ...] [--sizes=12,20,32] [--zoom=4] [--suffix=_x]
Needs Pillow. The renderer mirrors the in-engine one closely enough to judge shape, not pixels.
"""
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'core', 'src', 'costumes')
SCREEN = (2, 3, 4)
GRID = (20, 26, 34)
DIM = (91, 102, 117)
ACCENT = {
    'C01': ((255, 122, 26), (157, 255, 106), (166, 107, 255)),
    'C02': ((255, 176, 0), (255, 45, 138), (25, 227, 208)),
    'C03': ((255, 42, 26), (232, 198, 106), (63, 214, 160)),
    'C04': ((255, 74, 42), (127, 216, 255), (242, 239, 230)),
}
SIZES = (32, 96, 256)
SS = 4  # supersampling


def parse(code):
    path = os.path.join(SRC, 'glyphs_%s.cpp' % code.lower())
    if not os.path.exists(path):
        return None
    txt = open(path, encoding='utf-8').read()
    txt = re.sub(r'//[^\n]*', '', txt)
    arrays = {}
    for m in re.finditer(r'const\s+(?:int8_t|uint32_t)\s+(\w+)\s*\[[^\]]*\]\s*=\s*\{(.*?)\};', txt, re.S):
        vals = []
        for tok in re.findall(r'0b[01]+|-?\d+', m.group(2)):
            vals.append(int(tok, 2) if tok.startswith('0b') else int(tok))
        arrays[m.group(1)] = vals
    glyphs = {}
    for m in re.finditer(r'const\s+Glyph\s+(k\w+)\s*=\s*\{\s*(\w+)\s*,\s*(\w+)\s*,\s*(true|false)\s*\}', txt):
        name, strokes, matrix, mirror = m.groups()
        glyphs[name] = (arrays[strokes], arrays.get(matrix), mirror == 'true')
    return glyphs


def polylines(strokes):
    out, i = [], 0
    while i < len(strokes) and strokes[i] != 0:
        n = strokes[i]
        pts = [(strokes[i + 1 + 2 * k], strokes[i + 2 + 2 * k]) for k in range(n)]
        out.append(pts)
        i += 1 + 2 * n
    return out


def draw_strokes(d, strokes, mirror, ox, oy, size, color, lw, fill=None):
    k = size / 32.0
    for pts in polylines(strokes):
        variants = [pts]
        if mirror:
            variants.append([(32 - x, y) for x, y in pts])
        for v in variants:
            xy = [(ox + x * k, oy + y * k) for x, y in v]
            if fill is not None and v[0] == v[-1] and len(v) > 3:
                d.polygon(xy, fill=fill)
            d.line(xy, fill=color, width=max(1, int(round(lw))), joint='curve')


def draw_matrix(d, rows, ox, oy, size, color, dim):
    cell = size / 24.0
    for r in range(24):
        for c in range(24):
            on = (rows[r] >> (23 - c)) & 1
            cx, cy = ox + (c + 0.5) * cell, oy + (r + 0.5) * cell
            rad = cell * 0.38
            if on:
                d.rectangle([cx - rad, cy - rad, cx + rad, cy + rad], fill=color)
            elif dim:
                d.rectangle([cx - rad * 0.25, cy - rad * 0.25, cx + rad * 0.25, cy + rad * 0.25], fill=dim)


def panel(kind, g, size, color, color2):
    """One glyph on a size x size tile (supersampled)."""
    s = size * SS
    img = Image.new('RGB', (s, s), SCREEN)
    d = ImageDraw.Draw(img)
    strokes, matrix, mirror = g
    lw = max(1.0, size / 32.0 * 1.15) * SS
    if kind == 'matrix':
        if matrix:
            draw_matrix(d, matrix, 0, 0, s, color, DIM)
    else:
        fill = None
        draw_strokes(d, strokes, mirror, 0, 0, s, color, lw, fill)
    return img.resize((size, size), Image.LANCZOS)


def sheet(code, glyphs, outdir, sizes=SIZES, zoom=1, suffix=''):
    acc = ACCENT[code]
    pad, label_h = 12, 16
    cols = [('emblem', 'Emblem'), ('matrix', 'Emblem matrix'), ('cap', 'Cap'), ('corner', 'Corner')]
    shown = [sz * zoom for sz in sizes]
    widths = [max(max(shown), 96)] * len(cols)
    total_h = sum(shown) + pad * (len(shown) + 1) + label_h
    total_w = sum(widths) + pad * (len(cols) + 1)
    img = Image.new('RGB', (total_w, total_h), (5, 6, 8))
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype('consola.ttf', 11)
    except OSError:
        font = ImageFont.load_default()
    x = pad
    for ci, (key, title) in enumerate(cols):
        d.text((x, 2), '%s %s' % (code, title), fill=DIM, font=font)
        y = label_h + pad
        for sz in sizes:
            if key in ('emblem', 'matrix'):
                g = glyphs['k%sEmblem' % code]
            elif key == 'cap':
                g = glyphs['k%sCap' % code]
            else:
                g = glyphs['k%sCorner' % code]
            col = acc[0]
            tile = panel('matrix' if key == 'matrix' else 'strokes', g, sz, col, acc[1])
            if zoom > 1:   # true-size render, enlarged with hard pixels so small sizes can be judged
                tile = tile.resize((sz * zoom, sz * zoom), Image.NEAREST)
            szz = sz * zoom
            d.rectangle([x - 1, y - 1, x + szz, y + szz], outline=GRID)
            img.paste(tile, (x, y))
            y += szz + pad
        x += widths[ci] + pad
    os.makedirs(outdir, exist_ok=True)
    path = os.path.join(outdir, 'glyphs_%s%s.png' % (code, suffix))
    img.save(path)
    return path


def main():
    # Options: --sizes=12,20,32 (tile sizes in px), --zoom=4 (enlarge each true-size tile with hard
    # pixels), --suffix=_after (appended to the file name).
    opts = {a[2:].split('=', 1)[0]: a.split('=', 1)[1] for a in sys.argv[1:] if a.startswith('--') and '=' in a}
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    outdir = args[0] if args else os.path.join(os.environ.get('KIROCREW_SCRATCH', '.'), 'p2e')
    codes = [a.upper() for a in args[1:]] or ['C01', 'C02', 'C03', 'C04']
    sizes = tuple(int(v) for v in opts['sizes'].split(',')) if 'sizes' in opts else SIZES
    zoom = int(opts.get('zoom', '1'))
    for code in codes:
        g = parse(code)
        if not g:
            print('skip', code, '(no glyph file)')
            continue
        print(sheet(code, g, outdir, sizes, zoom, opts.get('suffix', '')))


if __name__ == '__main__':
    main()

