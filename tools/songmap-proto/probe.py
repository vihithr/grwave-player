import sys
import numpy as np
from common import decode
import run_all

name = sys.argv[1]
path = dict(run_all.TRACKS)[name]
sr, L, R = decode(path)
m = (L + R) / 2
blk = 5 * sr
for i in range(0, len(m) - blk + 1, blk):
    x = m[i:i + blk]
    X = np.abs(np.fft.rfft(x[:2 ** 17])) ** 2
    f = np.fft.rfftfreq(2 ** 17, 1 / sr)
    tot = 10 * np.log10(X.sum() + 1e-9)
    lo = 10 * np.log10(X[(f > 30) & (f < 150)].sum() + 1e-9)
    mid = 10 * np.log10(X[(f > 150) & (f < 2000)].sum() + 1e-9)
    hi = 10 * np.log10(X[(f > 2000)].sum() + 1e-9)
    rms = 10 * np.log10((x * x).mean() + 1e-12)
    print(f"{i / sr:6.0f}s rms {rms:6.1f}  lo {lo - tot:6.1f} mid {mid - tot:6.1f} hi {hi - tot:6.1f}  peak {np.abs(x).max():.2f}")
