"""Accelerando probe: per track, the share of bars with acc > 0.2."""
import sys
import numpy as np
from common import decode
import run_all
import songmap

names = sys.argv[1:] or [n for n, _ in run_all.TRACKS]
for name in names:
    sr, L, R = decode(dict(run_all.TRACKS)[name])
    m = songmap.analyze(L, R, sr)
    acc = m["B"]["acc"]
    e = m["edges"]
    print("%-40s acc>0.2: %3d/%3d bars  max %.2f  first/last bar at %s" % (
        name, (acc > 0.2).sum(), len(acc), acc.max(),
        ("%.0fs/%.0fs" % (e[np.argmax(acc > 0.2)], e[len(acc) - 1 - np.argmax(acc[::-1] > 0.2)])) if (acc > 0.2).any() else "-"))
