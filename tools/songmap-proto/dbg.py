import sys
import numpy as np
from common import decode
import run_all
import songmap

for name in sys.argv[1:]:
    path = dict(run_all.TRACKS)[name]
    sr, L, R = decode(path)
    m = songmap.analyze(L, R, sr)
    e = m["edges"]
    S = m["S"]
    secs = m["secs"]
    dur = np.array([e[b] - e[a] for a, b in secs])
    aud = np.array([not m["B"]["silent"][a:b].all() for a, b in secs])
    w = dur * aud
    mu = (S * w).sum() / w.sum()
    sd = np.sqrt((w * (S - mu) ** 2).sum() / w.sum())
    print(name, "bpm %.1f conf %.2f mu %.2f sd %.2f thr %.2f" % (m["bpm"], m["conf"], mu, sd, m["thr"]))
    for (a, b), l, s in zip(secs, m["labels"], S):
        print("  %6.1fs %2d bars %-6s S %.2f  max-bar %.2f" % (e[a], b - a, l, s, m["Is"][a:b].max()))
    print("  possessed", [(round(float(e[a]), 1), round(float(e[b] - e[a]), 1)) for a, b in m["possessed"]])
