"""Master / opus pair check: POSSESSED starts of the two encodings must match within one phrase (8 bars)."""
import json
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
PAIRS = [("u-modern-trance", "mm3-possession-protocol"), ("u-eerie-trance", "mm3-seance-frequency"),
         ("u-upbeat", "mm3-lantern-jig")]


def check(res):
    ok = True
    for a, b in PAIRS:
        ra, rb = res[a], res[b]
        bar = 4 * 60.0 / ra["bpm"]
        sa = [s for s, _ in ra["possessed"]]
        sb = [s for s, _ in rb["possessed"]]
        good = len(sa) == len(sb) and all(abs(x - y) <= 8 * bar + 1e-6 for x, y in zip(sa, sb))
        ok &= good
        print("%-16s <-> %-26s starts %s vs %s  (8 bars = %.1f s)  %s" % (
            a, b, sa, sb, 8 * bar, "OK" if good else "FAIL"))
    return ok


if __name__ == "__main__":
    res = json.load(open(os.path.join(OUT, "results.json"), encoding="utf-8"))
    sys.exit(0 if check(res) else 1)
