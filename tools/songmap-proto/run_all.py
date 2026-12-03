import glob
import json
import os
import sys
import time

import numpy as np

from common import decode
import songmap
import oldmachine
import plot

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
os.makedirs(OUT, exist_ok=True)

UP = r"C:\Users\Administrator\.kiro\crew\uploads"
TRACKS = [(os.path.splitext(os.path.basename(p))[0], p)
          for p in sorted(glob.glob(r"F:\GRʷAVE Player\web\audio\*.opus"))]
for key, short in (("381a038c", "u-modern-trance"), ("b639b2cb", "u-eerie-trance"), ("3efcad6b", "u-upbeat"),
                   ("64ae2b43", "u-edm-a"), ("9cb7e212", "u-edm-b")):
    TRACKS += [(short, p) for p in glob.glob(os.path.join(UP, key + "*.mp3"))]


def segs(mask, t0, t1):
    out = []
    i = 0
    n = len(mask)
    while i < n:
        if mask[i]:
            j = i
            while j < n and mask[j]:
                j += 1
            out.append((float(t0[i]), float(t1[j - 1])))
            i = j
        else:
            i += 1
    return out


def main(filt=None):
    res = {}
    pngs = []
    for name, path in TRACKS:
        if filt and filt not in name:
            continue
        sr, L, R = decode(path)
        t = time.time()
        m = songmap.analyze(L, R, sr)
        t_new = time.time() - t
        cache = os.path.join(OUT, "old-" + name + ".npz")
        if os.path.exists(cache):
            z = np.load(cache)
            ot, ost, oconf = z["t"], z["s"], float(z["c"])
        else:
            ot, ost, odrive, oconf = oldmachine.run(L, R, sr)
            np.savez(cache, t=ot, s=ost, c=oconf)
        e = m["edges"]
        bar_s = np.diff(e)
        aud = bar_s[~m["B"]["silent"]].sum()
        m["share_new"] = float(bar_s[m["states"] == 3].sum() / max(aud, 1e-6))
        m["share_old"] = float((ost == 3).mean())
        png = os.path.join(OUT, name + ".png")
        plot.plot_track(name, m, (ot, ost), png)
        pngs.append(png)
        lab = [(round(float(e[a]), 1), round(float(e[b] - e[a]), 1), l, round(float(s), 2), b - a)
               for (a, b), l, s in zip(m["secs"], m["labels"], m["S"])]
        poss = segs(m["states"] == 3, e[:-1], e[1:])
        opos = segs(ost == 3, ot, ot + 1 / 60)
        fb = next((x[0] for x in lab if x[2] == "BUILD"), None)
        fc = next((x[0] for x in lab if x[2] == "CLIMAX"), None)
        sh = lambda st, v: float((st == v).mean())
        res[name] = dict(
            dur=round(m["dur"], 1), bpm=round(m["bpm"], 1), conf=round(m["conf"], 3), locked=bool(m["locked"]),
            bars=len(e) - 1, sections=lab, possessed=[(round(a, 1), round(b - a, 1)) for a, b in poss],
            share_new=round(m["share_new"] * 100, 1), share_old=round(m["share_old"] * 100, 1),
            old_possessed=[(round(a, 1), round(b - a, 1)) for a, b in opos],
            first_build=fb, first_climax=fc, t_proto_s=round(t_new, 2), old_profile_conf=round(float(oconf), 2),
            new_state_share=[round(float(bar_s[m["states"] == v].sum() / m["dur"]) * 100) for v in range(4)],
            old_state_share=[round(sh(ost, v) * 100) for v in range(4)],
            transitions_new=int((np.diff(m["states"]) != 0).sum()),
            transitions_old=int((np.diff(ost) != 0).sum()),
        )
        print(name, json.dumps(res[name]["possessed"]), res[name]["share_new"], res[name]["share_old"],
              m["bpm"], m["conf"], [x[2] for x in lab], flush=True)
    with open(os.path.join(OUT, "results.json" if not filt else f"results-{filt}.json"), "w", encoding="utf-8") as f:
        json.dump(res, f, indent=1)
    if not filt:
        plot.contact_sheet(pngs, os.path.join(OUT, "contact-sheet.png"))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else None)
