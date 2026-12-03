"""Run chosen tracks with parameter overrides: python dbg4.py key=val,key=val track [track...]"""
import sys
import numpy as np
from common import decode
import run_all
import songmap

ov = dict((kv.split("=")[0], float(kv.split("=")[1])) for kv in sys.argv[1].split(",") if kv)
p = dict(songmap.P)
p.update(ov)
for name in sys.argv[2:]:
    sr, L, R = decode(dict(run_all.TRACKS)[name])
    m = songmap.analyze(L, R, sr, p)
    e = m["edges"]
    print(name, "possessed", [(round(float(e[a]), 1), round(float(e[b] - e[a]), 1)) for a, b in m["possessed"]],
          " ".join("%s%d" % (l[0], b - a) for (a, b), l in zip(m["secs"], m["labels"])))
