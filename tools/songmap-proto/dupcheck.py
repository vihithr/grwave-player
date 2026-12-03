"""Which test tracks carry the same music? Compare 50 ms RMS envelopes (best lag within +-2 s)."""
import itertools
import numpy as np
from common import decode
import run_all

env = {}
for name, path in run_all.TRACKS:
    sr, L, R = decode(path, 22050)
    m = 0.5 * (L + R)
    h = sr // 20
    n = len(m) // h
    e = np.sqrt((m[:n * h].reshape(n, h) ** 2).mean(1))
    env[name] = (len(m) / sr, 20 * np.log10(e + 1e-6), m)

for a, b in itertools.combinations(env, 2):
    da, ea, ma = env[a]
    db, eb, mb = env[b]
    if abs(da - db) > 5:
        continue
    n = min(len(ea), len(eb)) - 80
    best = max((np.corrcoef(ea[40:40 + n - 80], eb[40 + d:40 + d + n - 80])[0, 1], d) for d in range(-40, 41))
    k = min(len(ma), len(mb))
    same = np.array_equal(ma[:k], mb[:k])
    diff = float(np.sqrt(np.mean((ma[:k] - mb[:k]) ** 2)))
    print(f"{a:38s} {b:38s} dur {da:6.1f}/{db:6.1f} env-corr {best[0]:.3f} lag {best[1] * 50} ms "
          f"samples-equal {same} rms-diff {diff:.4f}")
