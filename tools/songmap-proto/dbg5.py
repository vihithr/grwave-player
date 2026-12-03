"""Synthetic case with parameter overrides: python dbg5.py case key=val,..."""
import sys
import numpy as np
import synth
import songmap

case = sys.argv[1]
ov = dict((kv.split("=")[0], float(kv.split("=")[1])) for kv in sys.argv[2].split(",") if kv)
p = dict(songmap.P)
p.update(ov)
x = synth.CASES[case]().astype(np.float32)
x /= max(1.0, np.abs(x).max() / 0.98)
m = songmap.analyze(x, x.copy(), synth.SR, p)
e = m["edges"]
print(case, ov, "bpm %.1f" % m["bpm"])
print(" ".join("%s@%.0f" % (l[0], e[a]) for (a, b), l in zip(m["secs"], m["labels"])))
print("possessed", [(round(float(e[a]), 1), round(float(e[b] - e[a]), 1)) for a, b in m["possessed"]])
print("acc>0.2 bars at", [round(float(e[i])) for i in np.nonzero(m["B"]["acc"] > 0.2)[0]][::3])
