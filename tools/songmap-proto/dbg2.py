import sys
import numpy as np
from common import decode
import run_all
import songmap

name = sys.argv[1]
path = dict(run_all.TRACKS)[name]
sr, L, R = decode(path)
m = songmap.analyze(L, R, sr)
e = m["edges"]
B = m["B"]
ff = m["ff"]
fps = ff["fps"]
o = m["onset"]
print("bar  t     loud   ons  Is   flux  state")
for i in range(len(e) - 1):
    print("%3d %6.1f %6.1f %5.2f %5.2f %5.2f %d" % (i, e[i], B["loud"][i], B["ons"][i], m["Is"][i], B["flux"][i], m["states"][i]))
# local onset-rate: windowed autocorr tempo (8 s window, 2 s hop)
w = int(8 * fps)
hop = int(2 * fps)
print("local tempo (autocorr, 8s windows)")
for s in range(0, len(o) - w, hop):
    x = o[s:s + w] - o[s:s + w].mean()
    n = len(x)
    F = np.fft.rfft(x, 2 * n)
    r = np.fft.irfft(F * np.conj(F))[:n]
    r /= r[0] + 1e-12
    lo, hi = int(60 * fps / 220), int(60 * fps / 60)
    j = lo + int(np.argmax(r[lo:hi]))
    print("%6.1f s  bpm %6.1f  r %.2f   density %.2f/s" % (s / fps, 60 * fps / j, r[j], ((o[s:s+w] > o[s:s+w].mean() + o[s:s+w].std()).sum()) / 8.0))
