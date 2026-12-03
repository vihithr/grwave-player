"""Rough re-implementation of today's activation (core/src/dynamics/activation.cpp, Phase 2c final wave)
for side-by-side timelines. Bands / levels / phrase_lift are approximated from the PCM at 60 fps;
the state machine itself follows the C++ line by line with the default ActivationParams."""
import math
import numpy as np

FPS = 60.0
NB = 43


class AP:  # ActivationParams defaults (params.h)
    w_energy = 0.50; w_hi = 0.36; w_onset = 0.11; w_width = 0.05; w_lift = 0.30
    warmup_s = 10.0; warm_cap = 0.62
    drop_rise = 0.30; drop_onset = 1.5; drop_tau_s = 5.0; onset_norm = 3.0
    energy_lo = 0.45; energy_span = 0.40; energy_abs_mix = 0.2; energy_avg_s = 12.0; energy_rel_gain = 4.0
    onset_band_hi = 7; onset_base_s = 0.25; onset_mean_s = 4.0; onset_floor = 0.03
    hi_band_lo = 30; hi_lo = 0.03; hi_span = 0.17; hi_abs_mix = 0.2; hi_rel_gain = 0.8; hi_rel_floor = 0.02
    rel_center = 0.25; rise_s = 0.6; fall_s = 2.0
    awake_enter = 0.20; awake_leave = 0.12; manifest_enter = 0.48; manifest_leave = 0.36; min_dwell_s = 4.0
    surge_onset = 2.5; surge_level = 0.56; climax_level = 0.70; climax_hold_s = 2.0; possess_after_manifest_s = 3.0
    burst_rise_s = 0.15; burst_hold_s = 1.6; burst_fall_s = 1.2; cooldown_s = 6.0
    possess_leave_margin = 0.25; possess_grace_s = 1.5; possess_max_hold_s = 20.0; possess_hold_pct = 0.80
    possess_share_max = 0.22; possess_share_after_s = 30.0; possess_share_cap = 0.23
    profile_mix = 0.80; profile_window_s = 1.5; profile_lo_pct = 0.20; profile_mid_pct = 0.55; profile_top_pct = 0.92
    profile_lo_a = 0.14; profile_mid_a = 0.38; profile_top_a = 0.72; profile_top_hold_s = 4.0; profile_fall_scale = 0.6
    profile_range_lo_db = 3.5; profile_range_span_db = 2.0


def fa(dt, tau):
    return 1 - math.exp(-dt / tau) if tau > 1e-4 else 1.0


def smooth01(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def c01(x):
    return min(1.0, max(0.0, x))


def inputs(L, R, sr):
    """bands (smoothed, 0..1), levels [rmsL,rmsR] (VU), phrase_lift, at 60 fps; window 2048."""
    n = 2048
    hop = sr / FPS
    nfr = int((len(L) - n) / hop)
    win = np.hanning(n)
    lo, hi = 30.0, min(16000.0, 0.49 * sr)
    edges = lo * (hi / lo) ** (np.arange(NB + 1) / NB)
    binhz = sr / n
    k0 = np.maximum(1, np.ceil(edges[:-1] / binhz).astype(int))
    k1 = np.ceil(edges[1:] / binhz).astype(int)
    fc = np.sqrt(edges[:-1] * edges[1:])
    tilt = np.where(fc > 1000, 3.0 * np.log2(np.maximum(fc, 1) / 1000), 0.0)
    bands = np.zeros((nfr, NB), np.float32)
    lev = np.zeros((nfr, 2), np.float32)
    ms = np.zeros(nfr)
    CH = 512
    for s in range(0, nfr, CH):
        e = min(nfr, s + CH)
        st = (np.arange(s, e) * hop).astype(int)
        idx = st[:, None] + np.arange(n)[None, :]
        l, r = L[idx], R[idx]
        m = 0.5 * (l + r)
        X = np.fft.rfft(m * win, axis=1) * (4.0 / n)
        Pw = X.real ** 2 + X.imag ** 2
        cs = np.cumsum(np.c_[np.zeros(e - s), Pw], axis=1)
        out = np.zeros((e - s, NB))
        for b in range(NB):
            if k1[b] > k0[b]:
                out[:, b] = (cs[:, k1[b]] - cs[:, k0[b]]) / (k1[b] - k0[b])
            else:
                c = fc[b] / binhz
                k = int(c)
                f = c - k
                out[:, b] = Pw[:, k] * (1 - f) + Pw[:, k + 1] * f
        dbv = 10 * np.log10(out + 1e-20) + tilt
        bands[s:e] = np.clip((dbv + 72) / 72, 0, 1)
        for c, x in enumerate((l, r)):
            rms = np.sqrt((x * x).mean(1))
            lev[s:e, c] = np.clip((20 * np.log10(rms + 1e-10) + 60) / 60, 0, 1)
        ms[s:e] = (m[:, -int(hop):] ** 2).mean(1)
    dt = 1 / FPS
    # band ballistics: attack 12 ms / release 280 ms
    bs = np.zeros_like(bands)
    cur = np.zeros(NB)
    aa, ar = fa(dt, 0.012), fa(dt, 0.28)
    for i in range(nfr):
        x = bands[i]
        cur = cur + (x - cur) * np.where(x > cur, aa, ar)
        bs[i] = cur
    # VU 0.3 s
    lv = np.zeros_like(lev)
    c2 = np.zeros(2)
    av = fa(dt, 0.3)
    for i in range(nfr):
        c2 = c2 + (lev[i] - c2) * av
        lv[i] = c2
    # phrase lift
    lift = np.full(nfr, 0.5)
    f2 = s6 = None
    pl = 0.5
    for i in range(nfr):
        if f2 is None:
            f2 = s6 = ms[i]
        else:
            f2 += (ms[i] - f2) * fa(dt, 2.0)
            s6 += (ms[i] - s6) * fa(dt, 6.0)
        d = 10 * math.log10((f2 + 1e-9) / (s6 + 1e-9))
        t = 0.5 + 0.5 * max(-1, min(1, d / 3.0))
        pl += (t - pl) * fa(dt, 0.8)
        lift[i] = pl
    return bs, lv, lift


def overview(L, R, points=512):
    n = len(L)
    out = np.zeros((points, 2))
    for i in range(points):
        a, b = i * n // points, max((i + 1) * n // points, i * n // points + 1)
        out[i, 0] = np.abs(L[a:b]).max()
        out[i, 1] = np.abs(R[a:b]).max()
    return out


def run(L, R, sr, p=AP):
    bands, lev, lift = inputs(L, R, sr)
    dur = len(L) / sr
    ov = overview(L, R)
    # --- build profile
    pk = np.maximum(ov[:, 0], ov[:, 1])
    raw = np.where(pk > 1e-3, 20 * np.log10(np.maximum(pk, 1e-9)), -60.0)
    npt = len(raw)
    bucket = dur / npt
    w = int(min(npt, max(1, round(p.profile_window_s / bucket))))
    sm = np.zeros(npt)
    acc = 0.0
    for i in range(npt):
        acc += raw[i]
        if i >= w:
            acc -= raw[i - w]
        sm[i] = acc / min(i + 1, w)
    srt = np.sort(sm[sm > -50])
    m = len(srt)
    q = lambda f: srt[int(c01(f) * (m - 1) + 0.5)]
    pdb = [q(0.02), q(p.profile_lo_pct), q(p.profile_mid_pct), q(p.profile_top_pct), q(1.0)]
    hold_db = q(p.possess_hold_pct)
    for i in range(1, 5):
        pdb[i] = max(pdb[i], pdb[i - 1] + 0.3)
    rng = q(0.95) - q(0.10)
    conf = smooth01((rng - p.profile_range_lo_db) / p.profile_range_span_db)
    A = [0.0, p.profile_lo_a, p.profile_mid_a, p.profile_top_a, 0.95]

    dt = 1 / FPS
    s = dict(eavg=0, ainit=False, havg=0, hinit=False, sig=0, lows=0, lowmin=0, linit=False, ob=0, om=0, a=0,
             base=0, dwell=p.min_dwell_s, climax=0, burst=False, bt=0, holding=False, ht=0, below=0,
             played=0, poss=0, cool=0, tt=0, ht2=0)
    nfr = len(bands)
    states = np.zeros(nfr, int)
    drive_out = np.zeros(nfr)
    for i in range(nfr):
        pos = i * dt
        # read profile
        lvl, top, hold = 0.0, False, False
        if conf > 0:
            f = min(max(pos / bucket - 2.0, 0), npt - 1)
            i0 = int(f)
            i1 = min(i0 + 1, npt - 1)
            ld = sm[i0] + (sm[i1] - sm[i0]) * (f - i0)
            if ld >= pdb[4]:
                lvl = A[4]
            elif ld > pdb[0]:
                k = 0
                while k < 3 and ld > pdb[k + 1]:
                    k += 1
                lvl = A[k] + (A[k + 1] - A[k]) * (ld - pdb[k]) / (pdb[k + 1] - pdb[k])
            top = ld >= pdb[3]
            hold = ld >= min(hold_db, pdb[3])
        s["ht2"] = p.profile_top_hold_s if hold else max(0, s["ht2"] - dt)
        s["tt"] = p.profile_top_hold_s if top else max(0, s["tt"] - dt)
        # signals
        e = 0.5 * (lev[i, 0] + lev[i, 1])
        if e > 0.05:
            s["sig"] += dt
        avg_tau = min(p.energy_avg_s, max(1.0, s["sig"]))
        mean_tau = min(p.onset_mean_s, max(0.5, s["sig"]))
        if not s["ainit"]:
            if e > 0.05:
                s["eavg"] = e; s["ainit"] = True
        else:
            s["eavg"] += (e - s["eavg"]) * fa(dt, avg_tau)
        eabs = c01((e - p.energy_lo) / p.energy_span)
        erel = c01(p.rel_center + (e - s["eavg"]) * p.energy_rel_gain) if s["ainit"] else p.rel_center
        en = p.energy_abs_mix * eabs + (1 - p.energy_abs_mix) * erel
        b = bands[i]
        low = b[:p.onset_band_hi + 1].mean()
        hi = b[p.hi_band_lo:].mean()
        rise = max(0.0, low - s["ob"])
        s["ob"] += (low - s["ob"]) * fa(dt, p.onset_base_s)
        s["om"] += (rise - s["om"]) * fa(dt, mean_tau)
        onset = min(10.0, rise / max(s["om"], p.onset_floor))
        if not s["linit"]:
            s["lows"] = s["lowmin"] = low; s["linit"] = True
        s["lows"] += (low - s["lows"]) * fa(dt, 0.4)
        if s["lows"] < s["lowmin"]:
            s["lowmin"] = s["lows"]
        else:
            s["lowmin"] += (s["lows"] - s["lowmin"]) * fa(dt, p.drop_tau_s)
        drop = onset > p.drop_onset and (s["lows"] - s["lowmin"]) > p.drop_rise
        sm_ = lev[i, 0] + lev[i, 1]
        width = c01(abs(lev[i, 0] - lev[i, 1]) / sm_) if sm_ > 1e-4 else 0
        if not s["hinit"]:
            if e > 0.05 and hi > 0.005:
                s["havg"] = hi; s["hinit"] = True
        else:
            s["havg"] += (hi - s["havg"]) * fa(dt, avg_tau)
        habs = c01((hi - p.hi_lo) / p.hi_span)
        hrel = c01(p.rel_center + (hi - s["havg"]) / max(s["havg"], p.hi_rel_floor) * p.hi_rel_gain) if s["hinit"] else p.rel_center
        hn = p.hi_abs_mix * habs + (1 - p.hi_abs_mix) * hrel
        drive = p.w_energy * en + p.w_hi * hn + p.w_onset * min(onset / p.onset_norm, 1) + p.w_width * width
        drive += p.w_lift * max(0.0, (lift[i] - 0.5) * 2)
        if conf > 0:
            aud = c01((e - 0.03) / 0.07)
            drive += (lvl - drive) * p.profile_mix * conf * aud
        warm = c01(s["sig"] / p.warmup_s)
        drive = min(drive, p.warm_cap + (1 - p.warm_cap) * smooth01(warm))
        drive = c01(drive)
        fall = p.fall_s * (1 - (1 - p.profile_fall_scale) * conf)
        s["a"] += (drive - s["a"]) * fa(dt, p.rise_s if drive > s["a"] else fall)
        a = s["a"]
        drive_out[i] = a
        # machine
        s["dwell"] += dt
        s["played"] += dt
        if not s["burst"] and s["dwell"] >= p.min_dwell_s:
            nx = s["base"]
            if s["base"] == 0:
                if a > p.awake_enter: nx = 1
            elif s["base"] == 1:
                if a > p.manifest_enter: nx = 2
                elif a < p.awake_leave: nx = 0
            elif a < p.manifest_leave:
                nx = 1
            if nx != s["base"]:
                s["base"] = nx; s["dwell"] = 0
        the = p.burst_rise_s + p.burst_hold_s
        tend = the + p.burst_fall_s
        s["cool"] = max(0, s["cool"] - dt)
        if s["burst"]:
            s["bt"] += dt
            s["poss"] += dt
            if s["holding"]:
                s["bt"] = min(s["bt"], p.burst_rise_s)
                s["ht"] += dt
                s["below"] = s["below"] + dt if a < p.climax_level - p.possess_leave_margin else 0
                share_cut = s["poss"] + p.burst_fall_s >= p.possess_share_cap * dur
                if s["ht2"] <= 0 or s["below"] > p.possess_grace_s or s["ht"] >= p.possess_max_hold_s or share_cut:
                    s["holding"] = False
                    s["bt"] = the
            if not s["holding"] and s["bt"] >= tend:
                s["burst"] = False; s["bt"] = 0; s["cool"] = p.cooldown_s; s["climax"] = 0
                s["base"] = 2; s["dwell"] = 0
        else:
            topok = s["tt"] > 0 and conf > 0.3 and a > p.climax_level - 0.12
            if (a > p.climax_level or topok) and s["sig"] >= p.warmup_s:
                s["climax"] += dt
            else:
                s["climax"] = max(0, s["climax"] - 2 * dt)
            if s["base"] >= 1 and s["cool"] <= 0 and s["sig"] >= p.warmup_s:
                inm = s["base"] == 2 and s["dwell"] >= p.possess_after_manifest_s
                surge = inm and onset > p.surge_onset and a > p.surge_level
                clim = inm and s["climax"] >= p.climax_hold_s
                sec_ok = conf <= 0.5 or s["tt"] > 0
                share_ok = (s["sig"] < p.possess_share_after_s or s["poss"] <= p.possess_share_max * s["played"]) and \
                    not (s["poss"] >= p.possess_share_max * dur)
                if sec_ok and share_ok and (surge or clim or drop):
                    s["burst"] = True; s["bt"] = 0; s["climax"] = 0; s["base"] = 2
                    s["holding"] = conf > 0.5; s["ht"] = s["below"] = 0
        states[i] = 3 if s["burst"] else s["base"]
    return np.arange(nfr) / FPS, states, drive_out, conf
