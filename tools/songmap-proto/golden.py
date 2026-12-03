"""Dump golden inputs and stage values for the C++ port.

golden/<name>.f32      interleaved stereo float32 PCM at 44100 Hz (L0 R0 L1 R1 ...)
golden/<name>.json     stage values of the Python prototype (songmap.py) for that input
Usage: python golden.py [name ...]   (no names = the 6 bundled tracks and all synthetic cases)
"""
import glob
import json
import os
import sys

import numpy as np

import run_all
import songmap
import synth
from common import decode

HERE = os.path.dirname(os.path.abspath(__file__))
GOLD = os.path.join(HERE, "golden")
os.makedirs(GOLD, exist_ok=True)


def lst(a, nd=5):
    return np.round(np.asarray(a, dtype=float), nd).tolist()


def dump(name, L, R, sr):
    m = songmap.analyze(L, R, sr)
    ff = m["ff"]
    B = m["B"]
    e = m["edges"]
    pcm = np.empty(2 * len(L), np.float32)
    pcm[0::2] = L
    pcm[1::2] = R
    pcm.tofile(os.path.join(GOLD, name + ".f32"))
    frames = list(range(0, ff["n_frames"], 500)) + list(range(100, 106))
    fr = {k: lst([ff[k][i] for i in frames], 6) for k in ("pow", "side", "low", "high", "cent", "flux", "lflux", "peaks", "height")}
    fr["chroma"] = [lst(ff["chroma"][i], 5) for i in frames]
    st = m["states"]
    out = dict(
        name=name, sr=sr, n_samples=len(L), dur=m["dur"], an_sr=ff["sr"], n_frames=ff["n_frames"], fps=ff["fps"],
        frames=frames, frame_feat=fr,
        bpm=m["bpm"], conf=m["conf"], locked=bool(m["locked"]),
        beats_n=len(m["beats"]), beats_first=lst(m["beats"][:24], 4),
        edges=lst(e, 4), phrase=int(m["phrase"]),
        bar=dict((k, lst(B[k], 5)) for k in ("loud", "low", "lowshare", "high", "cent", "ons", "width", "peaks", "acc",
                                              "pc_active", "entropy", "hchange", "keydist")),
        silent=[bool(v) for v in B["silent"]],
        I=lst(m["I"]), Is=lst(m["Is"]), thr=float(m["thr"]),
        Z=dict((k, lst(v)) for k, v in m["Z"].items()),
        nov=lst(m["nov"]),
        secs=[[int(a), int(b)] for a, b in m["secs"]], labels=m["labels"], S=lst(m["S"]),
        states=[int(v) for v in st], antic=lst(m["antic"], 4),
        possessed=[[int(a), int(b)] for a, b in m["possessed"]],
        possessed_s=[[round(float(e[a]), 2), round(float(e[b] - e[a]), 2)] for a, b in m["possessed"]],
        rate_trend=dict(t=lst(m["rt"][0], 2), d=lst(m["rt"][1], 4), c=lst(m["rt"][2], 3)),
    )
    with open(os.path.join(GOLD, name + ".json"), "w", encoding="utf-8") as f:
        json.dump(out, f)
    print(name, "bars", len(e) - 1, "bpm %.1f" % m["bpm"], "possessed", out["possessed_s"], flush=True)


def main(names):
    bundled = [(n, p) for n, p in run_all.TRACKS if n.startswith(("mm3-", "pd-"))]
    for n, p in bundled:
        if names and n not in names:
            continue
        sr, L, R = decode(p)
        dump(n, L, R, sr)
    for n, fn in synth.CASES.items():
        if names and n not in names:
            continue
        x = fn().astype(np.float32)
        x /= max(1.0, np.abs(x).max() / 0.98)
        dump(n, x, x.copy(), synth.SR)


if __name__ == "__main__":
    main(sys.argv[1:])
