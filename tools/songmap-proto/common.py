"""Decoding helpers for the song-map prototype (ffmpeg -> float32 stereo)."""
import subprocess
import numpy as np


def decode(path, sr=44100):
    """Return (sr, L, R) float32 arrays, using ffmpeg. Mono files are duplicated."""
    cmd = ["ffmpeg", "-v", "error", "-i", path, "-ac", "2", "-ar", str(sr), "-f", "f32le", "-"]
    raw = subprocess.run(cmd, capture_output=True, check=True).stdout
    x = np.frombuffer(raw, dtype=np.float32).reshape(-1, 2)
    return sr, np.ascontiguousarray(x[:, 0]), np.ascontiguousarray(x[:, 1])


def halfband_decimate(x):
    """Decimate by 2 with a short symmetric FIR (portable: 31 taps, windowed sinc at 0.45 fs/2)."""
    n = 31
    m = np.arange(n) - (n - 1) / 2
    h = 0.45 * np.sinc(0.45 * m) * np.hamming(n)
    h /= h.sum()
    y = np.convolve(x, h, mode="same")
    return y[::2].astype(np.float32)
