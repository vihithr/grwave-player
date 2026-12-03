"""Song map prototype (Phase 2d research). Everything here is meant to port to plain C++17:
FFT magnitudes, sums, one-pole filters, an autocorrelation, a dynamic-programming beat
tracker, a small self-similarity matrix and rule tables. No library beat / key / chord detector.

Pipeline:  PCM (any sr) -> decimate to ~22 kHz -> per-frame features (N=2048, hop=512)
           -> onset envelope -> global tempo (autocorrelation) -> DP beats -> downbeat phase
           -> bars -> per-bar features -> intensity (floored z-scores)
           -> segmentation (SSM novelty + intensity steps, snapped to 4-bar phrases)
           -> section labels -> state plan (DORMANT/AWAKE/MANIFEST/POSSESSED per bar)
"""
import numpy as np

from common import halfband_decimate

N = 2048
HOP = 512

# ---- tunables (would live in params.h :: SongMapParams) ------------------------------------
P = dict(
    silence_db=-50.0,
    # floors of sigma for the z-scores (physical units): a flat track gets small z, not inflated noise
    floor=dict(loud=2.0, low=2.5, high=2.5, cent=0.15, ons=0.6, width=0.03, peaks=1.2),
    w=dict(loud=0.30, low=0.16, high=0.16, cent=0.08, ons=0.12, peaks=0.12, width=0.06),
    tempo_lo=78.0, tempo_hi=185.0, tempo_prior_bpm=125.0, tempo_prior_oct=1.0,
    dp_alpha=100.0,
    lock_conf=0.12,        # normalised autocorrelation at the beat lag needed to call the grid "locked"
    seg_k=(8, 4),          # checkerboard half-sizes in bars
    min_section_bars=4, max_section_bars=16,
    climax_z=0.35, climax_sd=0.6, climax_outlier_sd=1.0, flat_sd=0.2, soft_sd=0.3, soft_contrast=0.8, climax_near=0.35, climax_contrast=0.5, climax_min_s=6.0,
    hold_min_bars=8, hold_min_s=6.0, merge_gap_bars=2,
    build_lens=(16, 12, 8, 4), build_slope=0.035, build_rise=0.35,
    outro_max_s=30.0, manifest_s=0.25, awake_s=-0.6,
    ceiling=0.35,
    # accelerando (local tempo trend)
    rt_win_s=10.0, rt_hop_s=2.0, rt_sep_s=12.0, rt_bpo=24, rt_f0=0.8, rt_f1=12.0, rt_maxshift=10,
    rt_span_s=12.0, rt_dead=0.06, rt_scale=0.06, rt_pos=0.04, rt_min_run_s=24.0, w_acc=0.30, acc_r=0.15,
    # peak guarantee
    peak_on=True, peak_sd=1.0, peak_sd_floor=0.15, peak_db=1.5,
    # decision margins
    margin=0.04,
)

LABELS = ["INTRO", "VERSE", "LIFT", "BUILD", "CLIMAX", "BREAK", "OUTRO"]
DORMANT, AWAKE, MANIFEST, POSSESSED = 0, 1, 2, 3


# =============================================================================================
# 1. frame features
# =============================================================================================
def frame_features(L, R, sr):
    """Decimate to sr/2 if sr > 32 kHz, then STFT. Returns a dict of per-frame arrays and fps."""
    if sr > 32000:
        L, R, sr = halfband_decimate(L), halfband_decimate(R), sr // 2
    mono = 0.5 * (L + R)
    side = 0.5 * (L - R)
    nfr = max(0, 1 + (len(mono) - N) // HOP)
    win = np.hanning(N).astype(np.float32)
    freqs = np.arange(N // 2 + 1) * sr / N
    b = lambda f: int(round(f * N / sr))
    k_low = (b(30), b(150))
    k_high = (b(4000), min(b(10000), N // 2))
    k_cent = (b(50), min(b(10000), N // 2))
    k_flux = (b(30), min(b(10000), N // 2))
    k_lflux = (b(30), b(200))
    k_ch = (b(100), b(2000))
    k_pk = (b(100), b(4000))

    out = {k: np.zeros(nfr, np.float32) for k in
           ("pow", "side", "low", "high", "cent", "flux", "lflux", "peaks", "height")}
    chroma = np.zeros((nfr, 12), np.float32)
    prev = None
    CH = 256  # frames per chunk (the C++ feed works in the same small pieces)
    for s in range(0, nfr, CH):
        e = min(nfr, s + CH)
        idx = (np.arange(s, e)[:, None] * HOP + np.arange(N)[None, :])
        fm = mono[idx]
        fs = side[idx]
        X = np.fft.rfft(fm * win, axis=1) * (4.0 / N)
        P2 = (X.real ** 2 + X.imag ** 2).astype(np.float32)
        mag = np.sqrt(P2)
        out["pow"][s:e] = np.mean(fm * fm, axis=1)
        out["side"][s:e] = np.mean(fs * fs, axis=1)
        out["low"][s:e] = P2[:, k_low[0]:k_low[1]].sum(1)
        out["high"][s:e] = P2[:, k_high[0]:k_high[1]].sum(1)
        m = mag[:, k_cent[0]:k_cent[1]]
        out["cent"][s:e] = (m * freqs[k_cent[0]:k_cent[1]]).sum(1) / (m.sum(1) + 1e-12)
        lm = np.log1p(100.0 * mag)
        if prev is None:
            prev = lm[:1]
        d = np.diff(np.vstack([prev, lm]), axis=0)
        d = np.maximum(d, 0)
        out["flux"][s:e] = d[:, k_flux[0]:k_flux[1]].sum(1)
        out["lflux"][s:e] = d[:, k_lflux[0]:k_lflux[1]].sum(1)
        prev = lm[-1:]
        # tonal peaks: local maxima above 5 % (chroma) / 10 % (count) of the frame's 100 Hz..4 kHz max
        k0, k1 = k_pk
        seg = mag[:, k0 - 1:k1 + 1]
        c = seg[:, 1:-1]
        ismax = (c > seg[:, :-2]) & (c >= seg[:, 2:])
        fmax = c.max(1, keepdims=True) + 1e-12
        pk10 = ismax & (c > 0.10 * fmax)
        out["peaks"][s:e] = pk10.sum(1)
        # parabolic refinement on log magnitude
        la, lb, lc = (np.log(seg[:, :-2] + 1e-9), np.log(c + 1e-9), np.log(seg[:, 2:] + 1e-9))
        den = la - 2 * lb + lc
        dlt = np.where(np.abs(den) > 1e-9, 0.5 * (la - lc) / np.where(den == 0, 1, den), 0.0)
        kk = np.arange(k0, k1)[None, :] + np.clip(dlt, -0.5, 0.5)
        f = kk * sr / N
        wpk = np.where(pk10, c, 0.0)
        out["height"][s:e] = (wpk * np.log2(np.maximum(f, 1))).sum(1) / (wpk.sum(1) + 1e-12)
        pk05 = ismax & (c > 0.05 * fmax)
        inch = (np.arange(k0, k1) >= k_ch[0]) & (np.arange(k0, k1) < k_ch[1])
        pk05 &= inch[None, :]
        pc = np.mod(np.rint(12 * np.log2(np.maximum(f, 1) / 440.0) + 69).astype(int), 12)
        w = np.where(pk05, c, 0.0)
        rows = np.repeat(np.arange(e - s), pc.shape[1])
        ch = np.zeros((e - s, 12), np.float32)
        np.add.at(ch, (rows, pc.ravel()), w.ravel())
        chroma[s:e] = ch
    out["chroma"] = chroma
    out["fps"] = sr / HOP
    out["sr"] = sr
    out["n_frames"] = nfr
    return out


def onset_envelope(ff):
    """Spectral flux minus its 1 s moving mean, half-wave rectified."""
    fps = ff["fps"]
    x = ff["flux"].astype(np.float64)
    w = max(1, int(round(fps)))
    k = np.ones(w) / w
    mean = np.convolve(x, k, mode="same")
    return np.maximum(0.0, x - mean)


# =============================================================================================
# 2. tempo + beats + bars
# =============================================================================================
def estimate_tempo(o, fps, p=P):
    x = o - o.mean()
    n = len(x)
    F = np.fft.rfft(x, 2 * n)
    r = np.fft.irfft(F * np.conj(F))[:n]
    r = r / (r[0] + 1e-12)
    lag_lo = int(np.floor(60 * fps / p["tempo_hi"]))
    lag_hi = int(np.ceil(60 * fps / p["tempo_lo"]))
    lags = np.arange(lag_lo, lag_hi + 1)
    sc = np.array([r[l] + 0.5 * (r[2 * l] if 2 * l < n else 0) + 0.25 * (r[l // 2] if l >= 2 else 0)
                   for l in lags])
    bpm = 60 * fps / lags
    prior = np.exp(-0.5 * (np.log2(bpm / p["tempo_prior_bpm"]) / p["tempo_prior_oct"]) ** 2)
    j = int(np.argmax(sc * prior))
    lag = float(lags[j])
    if 0 < j < len(lags) - 1:
        a, b_, c = sc[j - 1], sc[j], sc[j + 1]
        den = a - 2 * b_ + c
        if abs(den) > 1e-12:
            lag += 0.5 * (a - c) / den
    conf = float(r[int(round(lag))])
    return 60 * fps / lag, lag, conf


def rate_trend(o, fps, p=P):
    """Tempo trend that works without a beat lock and without octave errors.
    The onset envelope's modulation spectrum (|FFT| of a 10 s Hann window, 0.8..12 Hz) is resampled on a log-frequency
    grid (24 bins / octave). Two windows `rt_sep_s` apart are compared by cross-correlating the two log spectra:
    the lag of the peak is the change of the event rate in octaves (all harmonics of a speeding-up pattern shift by
    the same amount, so there is no octave ambiguity). Returns (window-pair centre times, d_oct per rt_sep_s, corr)."""
    bpo = p["rt_bpo"]
    w = int(round(p["rt_win_s"] * fps))
    hop = int(round(p["rt_hop_s"] * fps))
    sep = int(round(p["rt_sep_s"] * fps))
    nb = int(np.log2(p["rt_f1"] / p["rt_f0"]) * bpo) + 1
    fg = p["rt_f0"] * 2.0 ** (np.arange(nb) / bpo)
    nfft = 4096
    fr = np.arange(nfft // 2 + 1) * fps / nfft
    win = np.hanning(w)
    ker = np.exp(-0.5 * (np.arange(-3, 4) / 1.2) ** 2)

    def spec(s):
        x = o[s:s + w]
        X = np.abs(np.fft.rfft((x - x.mean()) * win, nfft))
        v = np.convolve(np.interp(fg, fr, X), ker, "same")
        v = v - v.mean()
        return v / (np.linalg.norm(v) + 1e-12)

    starts = list(range(0, len(o) - w - sep + 1, hop))
    cache = {}
    S = lambda s: cache.setdefault(s, spec(s))
    ms = p["rt_maxshift"]
    ts, ds, cs = [], [], []
    for s in starts:
        a, b = S(s), S(s + sep)
        c = np.array([(a[:nb - k] * b[k:]).sum() if k >= 0 else (a[-k:] * b[:nb + k]).sum() for k in range(-ms, ms + 1)])
        j = int(np.argmax(c))
        d = 0.0
        if 0 < j < len(c) - 1:
            den = c[j - 1] - 2 * c[j] + c[j + 1]
            if abs(den) > 1e-9:
                d = 0.5 * (c[j - 1] - c[j + 1]) / den
        ts.append((s + sep / 2 + w / 2) / fps)
        ds.append((j - ms + d) / bpo)
        cs.append(c[j])
    return np.array(ts), np.array(ds), np.array(cs)


def accel_per_bar(edges, t, d, c, p=P):
    """Per bar: the correlation-weighted mean rate of rise over +-rt_span_s (octaves per rt_sep_s), mapped to 0..2:
    A = clip((rate - dead) / scale, 0, 2). Needs the full span to be inside the track."""
    nb = len(edges) - 1
    out = np.zeros(nb)
    if len(t) < 2:
        return out
    wgt = np.clip(c, 0, 1) ** 2
    for i in range(nb):
        tc = 0.5 * (edges[i] + edges[i + 1])
        m = np.abs(t - tc) <= p["rt_span_s"]
        if m.sum() < 0.5 * (2 * p["rt_span_s"] / p["rt_hop_s"]) or wgt[m].sum() < 1e-6:
            continue
        rate = (d[m] * wgt[m]).sum() / wgt[m].sum()
        # a real accelerando rises in nearly every window pair; rubato swings both ways
        frac = (wgt[m] * (d[m] >= p["rt_pos"])).sum() / wgt[m].sum()
        cons = min(1.0, max(0.0, (frac - 0.5) / 0.3))
        out[i] = cons * min(2.0, max(0.0, (rate - p["rt_dead"]) / p["rt_scale"]))
    # an accelerando lasts: runs of rising bars shorter than rt_min_run_s are texture changes, not a tempo trend
    i = 0
    while i < nb:
        if out[i] > 0.15:
            j = i
            while j < nb and out[j] > 0.15:
                j += 1
            if edges[j] - edges[i] < p["rt_min_run_s"]:
                out[i:j] = 0.0
            i = j
        else:
            i += 1
    return out


def track_beats(o, period, alpha):
    """Ellis-style DP: C[t] = o[t] + max_p (C[p] - alpha * log((t-p)/period)^2)."""
    n = len(o)
    on = o / (o.std() + 1e-12)
    lo = max(1, int(round(period / 2)))
    hi = int(round(2 * period))
    offs = np.arange(lo, hi + 1)
    pen = -alpha * np.log(offs / period) ** 2
    C = on.copy()
    Pv = -np.ones(n, int)
    for t in range(lo, n):
        valid = offs <= t
        cand = C[t - offs[valid]] + pen[valid]
        j = int(np.argmax(cand))
        if cand[j] > 0:
            C[t] = on[t] + cand[j]
            Pv[t] = t - offs[valid][j]
    tail = max(1, int(round(period)))
    t = n - tail + int(np.argmax(C[n - tail:]))
    beats = []
    while t >= 0:
        beats.append(t)
        t = Pv[t]
    return np.array(beats[::-1], float)


def bars_from_beats(beats_f, fps, period, lflux, chroma, dur_s):
    """Pick the downbeat phase (low onsets + chroma change on the bar's first beat), build bar edges."""
    nb = len(beats_f)
    bi = beats_f.astype(int)
    acc = np.array([lflux[max(0, i - 2):i + 3].sum() for i in bi])
    # chroma per inter-beat span
    chb = np.zeros((nb, 12))
    for i in range(nb):
        a = bi[i]
        e = bi[i + 1] if i + 1 < nb else min(len(chroma), a + int(period))
        chb[i] = chroma[a:max(e, a + 1)].sum(0)
    nrm = np.linalg.norm(chb, axis=1) + 1e-12
    cos = np.r_[1.0, (chb[1:] * chb[:-1]).sum(1) / (nrm[1:] * nrm[:-1])]
    chg = 1 - cos
    z = lambda v: (v - v.mean()) / (v.std() + 1e-12)
    s = z(acc) + 0.7 * z(chg)
    phase = int(np.argmax([s[ph::4].mean() if len(s[ph::4]) else -9 for ph in range(4)]))
    down_t = beats_f[phase::4] / fps
    edges = list(down_t)
    if edges and edges[0] > 0.3:
        edges = [0.0] + edges
    elif edges:
        edges[0] = 0.0
    bar_s = 4 * period / fps
    edges = [e for e in edges if e < dur_s]
    while edges[-1] + bar_s < dur_s - 0.25 * bar_s:
        edges.append(edges[-1] + bar_s)
    if dur_s - edges[-1] > 0.25 * bar_s or len(edges) == 1:
        edges.append(dur_s)
    else:
        edges[-1] = dur_s
    return np.array(edges), phase, beats_f / fps


# =============================================================================================
# 3. per-bar features
# =============================================================================================
def db(x):
    return 10 * np.log10(np.maximum(x, 1e-12))


def bar_features(ff, o, edges):
    fps = ff["fps"]
    nb = len(edges) - 1
    B = {k: np.zeros(nb) for k in ("loud", "low", "lowshare", "high", "cent", "ons", "width", "peaks", "height",
                                   "flux", "pc_active", "entropy", "hchange", "keydist", "dur")}
    chroma = np.zeros((nb, 12))
    # onset peaks (onset density): local maxima of o above its 2 s running mean + 0.5 sd
    w = int(2 * fps)
    k = np.ones(w) / w
    mu = np.convolve(o, k, "same")
    sd = np.sqrt(np.maximum(np.convolve(o * o, k, "same") - mu * mu, 0))
    pk = np.zeros_like(o, bool)
    pk[1:-1] = (o[1:-1] > o[:-2]) & (o[1:-1] >= o[2:]) & (o[1:-1] > mu[1:-1] + 0.5 * sd[1:-1])
    for i in range(nb):
        a, e = int(edges[i] * fps), max(int(edges[i + 1] * fps), int(edges[i] * fps) + 1)
        e = min(e, ff["n_frames"])
        a = min(a, e - 1)
        sl = slice(a, e)
        pw = ff["pow"][sl].mean()
        B["loud"][i] = db(pw)
        # band shares relative to the bar's loudness: level-normalised recordings still show a
        # crescendo as brightening, and a bass drop-out shows even on a brickwalled master
        B["low"][i] = db(ff["low"][sl].mean())
        B["lowshare"][i] = B["low"][i] - B["loud"][i]
        B["high"][i] = db(ff["high"][sl].mean()) - B["loud"][i]
        B["cent"][i] = np.log2(max(1.0, np.average(ff["cent"][sl], weights=ff["pow"][sl] + 1e-12)))
        B["dur"][i] = edges[i + 1] - edges[i]
        B["ons"][i] = pk[sl].sum() / max(B["dur"][i], 1e-3)
        sp = ff["side"][sl].mean()
        B["width"][i] = sp / (sp + pw + 1e-12)
        B["peaks"][i] = ff["peaks"][sl].mean()
        B["height"][i] = ff["height"][sl].mean()
        B["flux"][i] = ff["flux"][sl].mean()
        chroma[i] = ff["chroma"][sl].sum(0)
    cmax = chroma.max(1, keepdims=True) + 1e-12
    cn = chroma / cmax
    B["pc_active"] = (cn >= 0.4).sum(1)
    pr = chroma / (chroma.sum(1, keepdims=True) + 1e-12)
    B["entropy"] = -(pr * np.log(pr + 1e-12)).sum(1) / np.log(12)
    nrm = np.linalg.norm(chroma, axis=1) + 1e-12
    cu = chroma / nrm[:, None]
    B["hchange"] = np.r_[0.0, 1 - (cu[1:] * cu[:-1]).sum(1)]
    g = chroma.sum(0)
    g = g / (np.linalg.norm(g) + 1e-12)
    B["keydist"] = 1 - cu @ g
    B["chroma"] = cn
    B["silent"] = B["loud"] < P["silence_db"]
    return B


def zf(x, floor, mask):
    """Robust z: median and 1.4826 * MAD of the audible bars, sigma floored in physical units."""
    if not mask.any():
        return np.zeros_like(x)
    m = np.median(x[mask])
    s = 1.4826 * np.median(np.abs(x[mask] - m))
    return np.clip((x - m) / max(s, floor), -3, 3)


def intensity(B, p=P):
    act = ~B["silent"]
    Z = {k: zf(B[k], p["floor"][k], act) for k in p["floor"]}
    I = sum(p["w"][k] * Z[k] for k in p["w"]) + p["w_acc"] * B["acc"]
    I = np.where(act, I, -3.0)
    Is = I.copy()
    if len(I) >= 3:
        Is[1:-1] = 0.25 * I[:-2] + 0.5 * I[1:-1] + 0.25 * I[2:]
    Z["lowshare"] = zf(B["lowshare"], 2.5, act)
    Z["tension"] = zf(0.5 * B["hchange"] + 0.5 * B["keydist"], 0.03, act)
    return I, Is, Z


# =============================================================================================
# 4. segmentation
# =============================================================================================
def novelty(Vm, K):
    n = len(Vm)
    S = Vm @ Vm.T
    g = np.exp(-0.5 * ((np.arange(-K, K) + 0.5) / (K / 2)) ** 2)
    G = np.outer(g, g)
    sgn = np.outer(np.r_[-np.ones(K), np.ones(K)], np.r_[-np.ones(K), np.ones(K)])
    ker = G * sgn
    Sp = np.pad(S, K, mode="constant", constant_values=S.mean())
    nov = np.zeros(n)
    for b in range(n):
        nov[b] = (Sp[b:b + 2 * K, b:b + 2 * K] * ker).sum()
    return np.maximum(nov, 0)


def segment(B, Z, Is, p=P):
    nb = len(Is)
    if nb < 2 * p["min_section_bars"]:
        return [(0, nb)], np.zeros(nb), 0
    tim = np.stack([Z[k] for k in ("loud", "low", "high", "cent", "ons", "width", "peaks")], 1) / 3.0
    V = np.hstack([B["chroma"] / (np.linalg.norm(B["chroma"], axis=1, keepdims=True) + 1e-12), tim])
    V = V - V.mean(0)
    V = V / (np.linalg.norm(V, axis=1, keepdims=True) + 1e-12)
    nov = np.zeros(nb)
    for K, wk in zip(p["seg_k"], (1.0, 0.5)):
        n_ = novelty(V, K)
        nov += wk * n_ / (n_.max() + 1e-12)
    step = np.zeros(nb)
    for b in range(4, nb - 3):
        step[b] = abs(Is[b:b + 4].mean() - Is[b - 4:b].mean())
    nov = 0.6 * nov / (nov.max() + 1e-12) + 0.4 * step / (step.max() + 1e-12)
    # phrase offset: the residue mod 4 that carries the most novelty
    ph = int(np.argmax([nov[r::4].sum() for r in range(4)]))
    thr = nov.mean() + 0.3 * nov.std()
    cand = [b for b in range(2, nb - 2) if nov[b] >= thr and nov[b] == nov[max(0, b - 3):b + 4].max()]
    snapped = []
    for b in cand:
        best = b
        if (b - ph) % 4 != 0:
            for d in (1, -1, 2, -2):
                c = b + d
                if 0 < c < nb and (c - ph) % 4 == 0 and nov[c] >= (0.5 if abs(d) == 1 else 0.8) * nov[b]:
                    best = c
                    break
        snapped.append(best)
    snapped = sorted(set(snapped))
    # enforce minimum length (keep the stronger boundary)
    bounds = [0]
    for b in snapped:
        if b - bounds[-1] < p["min_section_bars"]:
            if len(bounds) > 1 and nov[b] > nov[bounds[-1]] and b - bounds[-2] >= p["min_section_bars"]:
                bounds[-1] = b
            continue
        bounds.append(b)
    if nb - bounds[-1] < p["min_section_bars"] and len(bounds) > 1:
        bounds.pop()
    bounds.append(nb)
    # split over-long sections at their strongest phrase-aligned novelty (a section is <= max_section_bars)
    changed = True
    while changed:
        changed = False
        for a, b in zip(bounds[:-1], bounds[1:]):
            if b - a > p["max_section_bars"]:
                cs = [c for c in range(a + 4, b - 3) if (c - ph) % 4 == 0] or list(range(a + 4, b - 3))
                c = max(cs, key=lambda c: nov[c])
                bounds = sorted(bounds + [c])
                changed = True
                break
    return list(zip(bounds[:-1], bounds[1:])), nov, ph


# =============================================================================================
# 5. labels + plan
# =============================================================================================
def slope(y):
    if len(y) < 2:
        return 0.0
    x = np.arange(len(y)) - (len(y) - 1) / 2
    return float((x * (y - y.mean())).sum() / (x * x).sum())


def label_sections(secs, B, Z, Is, edges, p=P):
    S = np.array([Is[a:b].mean() for a, b in secs])
    n = len(secs)
    dur = np.array([edges[b] - edges[a] for a, b in secs])
    lab = [None] * n
    smax = S.max() if n else 0
    # section statistics (duration-weighted over audible sections): a climax is an outlier of these
    aud = np.array([not B["silent"][a:b].all() for a, b in secs])
    wts = dur * aud
    mu_s = float((S * wts).sum() / max(wts.sum(), 1e-9))
    sd_s = float(np.sqrt((wts * (S - mu_s) ** 2).sum() / max(wts.sum(), 1e-9)))
    thr = max(p["climax_z"], mu_s + p["climax_sd"] * sd_s)
    for k in range(n):
        a, b = secs[k]
        prev = S[max(0, k - 2):k]
        contrast = S[k] - prev.min() if len(prev) else S[k] - S.min()
        localmax = (k == 0 or S[k] >= S[k - 1]) and (k == n - 1 or S[k] >= S[k + 1])
        # crescendo route: the track's top section, a clear outlier of the section scores, needs no step
        # every rule fires only with a margin m over its threshold (a borderline decision is a coin flip between
        # two masters of the same song)
        m = p["margin"]
        outlier = (S[k] >= smax - m and S[k] >= mu_s + p["climax_outlier_sd"] * sd_s + m
                   and sd_s >= p["flat_sd"] + m)
        # drop route: a mid-track return to the track's top level after a clear dip (break / filter-down)
        ret = (k >= 2 and S[k] - S[k - 1] >= p["climax_contrast"] + m and S[k] >= smax - p["climax_near"]
               and S[k] >= max(mu_s, p["climax_z"]) + m and sd_s >= p["flat_sd"] + m and dur[k] >= p["climax_min_s"])
        if ret or (S[k] >= thr + m and (localmax or S[k] >= smax - p["climax_near"])
                and (contrast >= p["climax_contrast"] + m or outlier) and dur[k] >= p["climax_min_s"] and k > 0
                and sd_s >= p["flat_sd"] + m):
            lab[k] = "CLIMAX"
    # soft route (top-heavy tracks: most bars sit at the peak, so no section is an upward outlier, but the
    # track has real dips): the top section that follows a deep dip gets a climax held only for the minimum
    soft = set()
    if "CLIMAX" not in lab and sd_s >= p["soft_sd"] + p["margin"]:
        cand = [k for k in range(1, n) if S[k] >= smax - 0.15 and dur[k] >= p["climax_min_s"]
                and S[k] - S[max(0, k - 2):k].min() >= p["soft_contrast"] + p["margin"]]
        if cand:
            k = max(cand, key=lambda k: (S[k], -k))   # the stronger candidate wins, the earlier on a tie
            lab[k] = "CLIMAX"
            soft.add(secs[k][0])
    # peak guarantee: the track's strongest section is possessed once when it stands clearly above the typical
    # level, both in the intensity score (sigma of the audible bars) and in plain loudness (dB). A flat track
    # fails both tests; a compressed recording with one real peak (danse macabre 1925) passes.
    if p["peak_on"] and n > 1 and "CLIMAX" not in lab:
        aud_bars = np.concatenate([np.arange(a, b)[~B["silent"][a:b]] for a, b in secs]) if aud.any() else np.array([], int)
        if len(aud_bars):
            med = float(np.median(Is[aud_bars]))
            sg = max(1.4826 * float(np.median(np.abs(Is[aud_bars] - med))), p["peak_sd_floor"])
            med_db = float(np.median(B["loud"][aud_bars]))
            k = max(range(1, n), key=lambda k: (S[k], k))
            a, b = secs[k]
            sec_db = float(B["loud"][a:b].mean())
            if (aud[k] and dur[k] >= p["climax_min_s"] and S[k] - med >= p["peak_sd"] * sg + p["margin"]
                    and sec_db - med_db >= p["peak_db"]):
                lab[k] = "CLIMAX"
                soft.add(secs[k][0])
    # split sections at build starts: walk back from each climax start
    builds = []
    r = 0.35 * Is + 0.2 * Z["cent"] + 0.2 * Z["high"] + 0.15 * Z["ons"] + 0.1 * Z["tension"] + p["acc_r"] * B["acc"]
    for k in range(n):
        if lab[k] != "CLIMAX" or (k > 0 and lab[k - 1] == "CLIMAX"):
            continue
        c = secs[k][0]
        floor_b = 0
        for j in range(k - 1, -1, -1):
            if lab[j] == "CLIMAX":
                floor_b = secs[j][1]
                break
        for Lb in p["build_lens"]:
            a = c - Lb
            if a < floor_b or a < 1:
                continue
            y = r[a:c]
            sl = slope(y)
            rise = y[-2:].mean() - y[:2].mean()
            dropout = Z["lowshare"][a:c].mean() < Z["lowshare"][c:secs[k][1]].mean() - 1.0
            riser = slope(Z["cent"][a:c]) > 0.03 or slope(Z["ons"][a:c]) > 0.03 or slope(Z["high"][a:c]) > 0.03
            below = Is[a:c].mean() < S[k] - 0.3
            # a build rises throughout: a flat breakdown in front of the riser is not part of it
            h = (c - a) // 2
            steady = slope(r[a:a + h]) >= p["build_slope"] if Lb >= 8 else True
            if below and steady and ((sl >= 1.1 * p["build_slope"] and rise >= p["build_rise"] + p["margin"])
                                     or (dropout and riser)):
                builds.append((a, c))
                break
    # rebuild the section list with builds cut in
    cuts = sorted(set([a for a, _ in secs] + [a for a, _ in builds] + [c for _, c in builds]))
    nb = len(Is)
    new = list(zip(cuts, cuts[1:] + [nb]))
    old_lab = {secs[k][0]: lab[k] for k in range(n)}
    nl = []
    for a, b in new:
        if any(a >= ba and b <= bc for ba, bc in builds):
            nl.append("BUILD")
        else:
            # inherit CLIMAX from the original section containing it
            src = max(s for s in old_lab if s <= a)
            nl.append(old_lab[src])
    secs, lab = new, nl
    # drop splinters (< 2 bars) into their neighbour
    S = np.array([Is[a:b].mean() for a, b in secs])
    n = len(secs)
    for k in range(n):
        if lab[k] is not None:
            continue
        a, b = secs[k]
        low = Z["lowshare"][a:b].mean()
        if k == 0 and (n == 1 or S[0] < max(S[1], p["manifest_s"])):
            lab[k] = "INTRO"
        elif k == 1 and lab[0] == "INTRO" and S[1] < 0 and n > 2 and S[1] < S[2]:
            lab[k] = "INTRO"
        elif 0 < k < n - 1 and S[k] < S[k - 1] - 0.5 and low < -0.5:
            lab[k] = "BREAK"
        else:
            lab[k] = None
    for k in range(n - 1, 0, -1):
        if lab[k] is None and (S[k] < S[k - 1] or S[k] < 0) and k >= n - 2 and \
                all(l != "CLIMAX" and l != "BUILD" for l in lab[k:]) and \
                edges[secs[k][1]] - edges[secs[k][0]] <= p["outro_max_s"]:   # a long quiet tail is a section, not an outro
            lab[k] = "OUTRO"
        elif k < n - 2:
            break
    for k in range(n):
        if lab[k] is None:
            lab[k] = "LIFT" if S[k] >= p["manifest_s"] else "VERSE"
    # one build-up is one section, even when it crossed a segment boundary
    k = 1
    while k < len(secs):
        if lab[k] == "BUILD" and lab[k - 1] == "BUILD":
            secs[k - 1] = (secs[k - 1][0], secs[k][1])
            del secs[k], lab[k]
        else:
            k += 1
    S = np.array([Is[a:b].mean() for a, b in secs])
    return secs, lab, S, thr, soft


def plan_states(secs, lab, S, Is, B, edges, ph=0, p=P, soft=(), thr=0.35):
    nb = len(Is)
    st = np.full(nb, AWAKE)
    antic = np.zeros(nb)
    sm = S.mean() if len(S) else 0
    ss = S.std() if len(S) else 0
    for (a, b), l, s in zip(secs, lab, S):
        if l == "BUILD":
            h = a + (b - a) // 2
            st[a:h] = AWAKE   # a build-up is never dormant: anticipation starts at its first bar
            st[h:b] = MANIFEST
            antic[a:b] = np.linspace(0, 1, b - a, endpoint=False) + 1.0 / (b - a)
        elif s >= p["manifest_s"] or (s >= 0 and s >= sm + 0.5 * ss):
            st[a:b] = MANIFEST
        elif s >= p["awake_s"]:
            st[a:b] = AWAKE
        else:
            st[a:b] = DORMANT
    # POSSESSED regions: climax sections, merged across short gaps, min hold
    bar_s = np.diff(edges)
    regs = []
    for (a, b), l, s in zip(secs, lab, S):
        if l != "CLIMAX":
            continue
        # enter on the first phrase downbeat where the climax is actually up (not the section's run-in)
        a0 = next((i for i in range(a, b) if Is[i] >= max(s, thr)), a)
        g = a0 - ((a0 - ph) % 4)
        if g >= a and Is[g] >= s - 0.15:
            a0 = g
        # a fading tail (> 2 bars clearly under the section level) is not held
        b0 = b
        while b0 - a0 > 2 and Is[b0 - 1] < s - 0.5 and Is[b0 - 2] < s - 0.5:
            b0 -= 1
        a, b = a0, b0
        if (secs_start := next(sa for (sa, sb) in secs if sa <= a0 < sb)) in soft:
            b = a0   # soft climax: the minimum hold only (applied below)
        if regs and a - regs[-1][1] <= p["merge_gap_bars"]:
            regs[-1] = [regs[-1][0], b, max(regs[-1][2], s)]
        else:
            regs.append([a, b, s])
    for r in regs:
        a = r[0]
        need = p["hold_min_bars"]
        while a + need < nb and bar_s[a:a + need].sum() < p["hold_min_s"]:
            need += 1
        r[1] = min(nb, max(r[1], a + need))
    # safety ceiling on the audible duration
    aud = bar_s[~B["silent"]].sum()
    cap = p["ceiling"] * aud
    tot = lambda: sum(bar_s[a:b].sum() for a, b, _ in regs)
    if tot() > cap:
        # trim weakest first: cut each to its min hold, then drop
        for r in sorted(regs, key=lambda r: r[2]):
            if tot() <= cap:
                break
            a = r[0]
            need = p["hold_min_bars"]
            while a + need < nb and bar_s[a:a + need].sum() < p["hold_min_s"]:
                need += 1
            excess = tot() - cap
            keep = r[1]
            while keep > a + need and excess > 0:
                keep -= 1
                excess -= bar_s[keep]
            r[1] = keep
        while tot() > cap and regs:
            regs.remove(min(regs, key=lambda r: r[2]))
    for a, b, _ in regs:
        st[a:b] = POSSESSED
    st[B["silent"]] = DORMANT
    return st, antic, [(a, b) for a, b, _ in regs]


def analyze(L, R, sr, p=P):
    dur = len(L) / sr
    ff = frame_features(L, R, sr)
    o = onset_envelope(ff)
    bpm, lag, conf = estimate_tempo(o, ff["fps"], p)
    beats = track_beats(o, lag, p["dp_alpha"])
    edges, phase, beat_t = bars_from_beats(beats, ff["fps"], lag, ff["lflux"], ff["chroma"], dur)
    B = bar_features(ff, o, edges)
    rt = rate_trend(o, ff["fps"], p)
    B["acc"] = accel_per_bar(edges, *rt, p)
    I, Is, Z = intensity(B, p)
    secs, nov, ph = segment(B, Z, Is, p)
    secs, lab, S, thr, soft = label_sections(secs, B, Z, Is, edges, p)
    st, antic, regs = plan_states(secs, lab, S, Is, B, edges, ph, p, soft, thr)
    return dict(dur=dur, bpm=bpm, conf=conf, locked=conf >= p["lock_conf"], edges=edges, beats=beat_t,
                B=B, I=I, Is=Is, thr=thr, Z=Z, secs=secs, labels=lab, S=S, states=st, antic=antic,
                possessed=regs, nov=nov, phrase=ph, ff=ff, onset=o, rt=rt)
