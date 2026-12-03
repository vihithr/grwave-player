"""Peak-guarantee measures per golden track: top section, S - med(I) in units of sigma, dB above median."""
import json
import glob
import os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for f in sorted(glob.glob(os.path.join(HERE, "golden", "*.json"))):
    g = json.load(open(f))
    Is = np.array(g["Is"])
    sil = np.array(g["silent"])
    loud = np.array(g["bar"]["loud"])
    aud = ~sil
    med = np.median(Is[aud])
    sg = max(1.4826 * np.median(np.abs(Is[aud] - med)), 0.15)
    S = np.array(g["S"])
    secs = g["secs"]
    k = max(range(1, len(secs)), key=lambda k: (S[k], k))
    a, b = secs[k]
    print("%-38s top sec %2d (%2d bars) S %.2f  (S-med)/sg %.2f  dB over median %+.1f  labels %s" % (
        g["name"], k, b - a, S[k], (S[k] - med) / sg, loud[a:b].mean() - np.median(loud[aud]), g["labels"][k]))
