"""Prototype: tempo-trend via log-frequency shift of the onset modulation spectrum."""
import sys
import numpy as np
from common import decode
import run_all
import songmap

BPO = 24          # bins per octave
F0, F1 = 0.8, 12.0
WIN_S, SEP_S = 10.0, 12.0


def modspec(o, fps, s, w):
    x = o[s:s + w]
    x = (x - x.mean()) * np.hanning(len(x))
    nfft = 4096
    X = np.abs(np.fft.rfft(x, nfft))
    f = np.arange(len(X)) * fps / nfft
    nb = int(np.log2(F1 / F0) * BPO) + 1
    fg = F0 * 2 ** (np.arange(nb) / BPO)
    v = np.interp(fg, f, X)
    v = np.convolve(v, np.exp(-0.5 * (np.arange(-3, 4) / 1.2) ** 2), "same")
    v = v - v.mean()
    return v / (np.linalg.norm(v) + 1e-12)


def shift(a, b, maxs=10):
    best = []
    for s in range(-maxs, maxs + 1):
        if s >= 0:
            c = (a[:len(a) - s] * b[s:]).sum() if s else (a * b).sum()
        else:
            c = (a[-s:] * b[:len(b) + s]).sum()
        best.append(c)
    best = np.array(best)
    j = int(np.argmax(best))
    d = 0.0
    if 0 < j < len(best) - 1:
        den = best[j - 1] - 2 * best[j] + best[j + 1]
        if abs(den) > 1e-9:
            d = 0.5 * (best[j - 1] - best[j + 1]) / den
    return (j - maxs + d) / BPO, best[j]


def curve(o, fps):
    w = int(WIN_S * fps)
    sep = int(SEP_S * fps)
    hop = int(2 * fps)
    out = []
    for s in range(0, len(o) - w - sep, hop):
        a = modspec(o, fps, s, w)
        b = modspec(o, fps, s + sep, w)
        d, c = shift(a, b)
        out.append(((s + sep / 2 + w / 2) / fps, d, c))
    return out


if __name__ == "__main__":
    for name in sys.argv[1:]:
        sr, L, R = decode(dict(run_all.TRACKS)[name])
        ff = songmap.frame_features(L, R, sr)
        o = songmap.onset_envelope(ff)
        cv = curve(o, ff["fps"])
        print(name)
        print(" ".join("%d:%+.2f/%.1f" % (t, d, c) for t, d, c in cv[::2]))
