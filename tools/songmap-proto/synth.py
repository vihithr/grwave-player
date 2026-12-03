"""Synthetic test signals for the song map (the same four become native core tests)."""
import json
import os
import numpy as np

import songmap
import plot

SR = 44100
BPM = 128.0
BEAT = 60.0 / BPM
BAR = 4 * BEAT
rng = np.random.default_rng(7)


def kick(n):
    t = np.arange(n) / SR
    f = 50 + 90 * np.exp(-t * 30)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 9)


def tone(freq, n, harm=4):
    t = np.arange(n) / SR
    return sum(np.sin(2 * np.pi * freq * h * t) / h for h in range(1, harm + 1))


def noise_hp(n, cutoff):
    x = rng.standard_normal(n)
    # one-pole high-pass with a per-sample cutoff (riser sweep)
    c = np.broadcast_to(cutoff, (n,))
    a = np.exp(-2 * np.pi * c / SR)
    y = np.zeros(n)
    prev_x = prev_y = 0.0
    for i in range(n):
        prev_y = a[i] * (prev_y + x[i] - prev_x)
        prev_x = x[i]
        y[i] = prev_y
    return y


def bars(n_bars, kick_on=True, bass=True, pad=True, lead=False, hats=False, roll=False, riser=False, gain=1.0):
    n = int(n_bars * BAR * SR)
    x = np.zeros(n)
    beat_n = int(BEAT * SR)
    chords = [(220.0, 261.6, 329.6), (174.6, 220.0, 261.6), (196.0, 246.9, 293.7), (164.8, 207.7, 246.9)]
    for b in range(n_bars):
        s = int(b * BAR * SR)
        e = min(n, int((b + 1) * BAR * SR))
        ch = chords[(b // 2) % 4]
        if pad:
            x[s:e] += 0.05 * sum(tone(f, e - s, 3) for f in ch)
        if lead:
            x[s:e] += 0.06 * sum(tone(2 * f, e - s, 5) for f in ch)
        for k in range(4):
            bs = s + k * beat_n
            if kick_on and bs < n:
                m = min(beat_n, n - bs)
                x[bs:bs + m] += 0.6 * kick(m)
            if bass and bs < n:
                m = min(beat_n, n - bs)
                x[bs:bs + m] += 0.15 * tone(ch[0] / 4, m, 2) * np.exp(-np.arange(m) / SR * 3)
            if hats:
                hs = bs + beat_n // 2
                if hs + 2000 < n:
                    x[hs:hs + 2000] += 0.08 * rng.standard_normal(2000) * np.exp(-np.arange(2000) / 300)
        if roll:
            prog = b / max(1, n_bars - 1)
            div = 4 if prog < 0.25 else 8 if prog < 0.5 else 16 if prog < 0.75 else 32
            step = int(BAR * SR / div)
            for j in range(div):
                hs = s + j * step
                m = min(1500, n - hs)
                if m > 0:
                    x[hs:hs + m] += (0.05 + 0.15 * prog) * rng.standard_normal(m) * np.exp(-np.arange(m) / 400)
    if riser:
        cut = np.linspace(200, 8000, n)
        x += np.linspace(0.02, 0.25, n) * noise_hp(n, cut)
    return x * gain


def trance_one():
    return np.concatenate([bars(16, gain=0.6), bars(8, kick_on=False, bass=False, gain=0.6),
                           bars(8, kick_on=False, bass=False, roll=True, riser=True, gain=0.6),
                           bars(16, lead=True, hats=True, gain=0.9), bars(8, lead=False, gain=0.5)])


def flat():
    return bars(64, gain=0.7)


def two_climaxes():
    return np.concatenate([bars(16, gain=0.6), bars(16, lead=True, hats=True, gain=0.9),
                           bars(8, kick_on=False, bass=False, gain=0.5),
                           bars(8, kick_on=False, bass=False, roll=True, riser=True, gain=0.6),
                           bars(16, lead=True, hats=True, gain=0.9), bars(8, gain=0.5)])


def crescendo():
    dur = 150.0
    n = int(dur * SR)
    t = np.arange(n) / SR
    x = np.zeros(n)
    voices = [130.8, 196.0, 261.6, 329.6, 392.0, 523.3, 659.3, 784.0]
    env = np.where(t < 135, 10 ** ((-34 + 28 * (t / 135) ** 1.5) / 20), 10 ** (-6 / 20) * np.exp(-(t - 135) / 3))
    for i, f in enumerate(voices):
        on = np.clip((t - i * 14) / 4, 0, 1)  # one more voice every 14 s
        vib = 1 + 0.004 * np.sin(2 * np.pi * (5 + 0.3 * i) * t)
        x += on * np.sin(2 * np.pi * np.cumsum(f * vib) / SR) * (1 + 0.3 * (t / dur) * i / 8)
        x += on * 0.4 * (t / dur) * np.sin(2 * np.pi * np.cumsum(3 * f * vib) / SR)  # brightening
    return 0.25 * x * env


def one_peak():
    """Compressed, mostly flat track with a single section 4 dB louder (peak guarantee, no build, no drop)."""
    return np.concatenate([bars(40, gain=0.5), bars(16, lead=True, hats=True, gain=0.8), bars(16, gain=0.5),
                           bars(8, gain=0.3)])


def accelerando():
    """Constant-pattern track: steady 100 BPM, then 60 s of accelerando to 190 BPM with a slow level rise, held."""
    sr = SR
    dur = 125.0
    n = int(dur * sr)
    t = np.arange(n) / sr
    bpm = np.interp(t, [0, 20, 80, 125], [100, 100, 190, 190])
    ph = np.cumsum(bpm / 60.0) / sr
    gain = np.interp(t, [0, 20, 80, 125], [0.45, 0.45, 0.62, 0.62])
    x = np.zeros(n)
    k0 = 0
    for k in range(1, int(ph[-1]) + 2):
        for sub, kind in ((0.0, "k"), (0.5, "h")):
            i = int(np.searchsorted(ph, k + sub))
            if i >= n:
                continue
            m = min(2000 if kind == "h" else int(0.25 * sr), n - i)
            if kind == "k":
                x[i:i + m] += 0.6 * kick(m)
            else:
                x[i:i + m] += 0.08 * rng.standard_normal(m) * np.exp(-np.arange(m) / 300)
    chords = [(220.0, 261.6, 329.6), (174.6, 220.0, 261.6)]
    ci = (ph // 4).astype(int) % 2
    for c in range(2):
        pad = 0.05 * sum(tone(f, n, 3) for f in chords[c])
        x += np.where(ci == c, pad, 0.0)
    x[n - int(5 * sr):] *= np.linspace(1, 0, 5 * sr)
    return x * gain


CASES = dict(synth_build_drop=trance_one, synth_flat=flat, synth_two_climaxes=two_climaxes,
             synth_crescendo=crescendo, synth_one_peak=one_peak, synth_accelerando=accelerando)


def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
    res = {}
    for name, fn in CASES.items():
        x = fn().astype(np.float32)
        x /= max(1.0, np.abs(x).max() / 0.98)
        m = songmap.analyze(x, x.copy(), SR)
        e = m["edges"]
        bar_s = np.diff(e)
        m["share_new"] = float(bar_s[m["states"] == 3].sum() / m["dur"])
        m["share_old"] = 0.0
        t = np.arange(int(m["dur"] * 60)) / 60
        plot.plot_track(name + " (old machine not run)", m, (t, np.zeros(len(t), int)), os.path.join(out, name + ".png"))
        lab = [(round(float(e[a]), 1), l) for (a, b), l in zip(m["secs"], m["labels"])]
        poss = [(round(float(e[a]), 1), round(float(e[b] - e[a]), 1)) for a, b in m["possessed"]]
        res[name] = dict(bpm=round(m["bpm"], 1), conf=round(m["conf"], 2), sections=lab, possessed=poss,
                         share=round(m["share_new"] * 100, 1))
        print(name, json.dumps(res[name]), flush=True)
    with open(os.path.join(out, "synth-results.json"), "w") as f:
        json.dump(res, f, indent=1)
    plot.contact_sheet([os.path.join(out, n + ".png") for n in CASES], os.path.join(out, "contact-sheet-synth.png"))


if __name__ == "__main__":
    main()
