"""Objective measures. None of them replaces listening; they are used to compare versions on equal material."""
from __future__ import annotations

import numpy as np
from scipy.signal import resample_poly, stft

EPS = 1e-12


def db(x):
    return 10.0 * np.log10(np.maximum(x, EPS))


def si_sdr(ref, x):
    """Scale-invariant signal-to-distortion ratio, dB."""
    ref = ref - ref.mean()
    x = x - x.mean()
    a = np.dot(x, ref) / (np.dot(ref, ref) + EPS)
    return float(db(np.sum((a * ref) ** 2) / (np.sum((x - a * ref) ** 2) + EPS)))


def snr(ref, x):
    return float(db(np.sum(ref ** 2) / (np.sum((x - ref) ** 2) + EPS)))


def activity(ref, fs, floor_db=-40.0, win=0.02):
    """Boolean mask of the samples where the clean voice is present, relative to its loud parts."""
    n = int(win * fs)
    e = np.convolve(ref ** 2, np.ones(n) / n, "same")
    return e > np.percentile(e, 95) * 10 ** (floor_db / 10)


def pause_level(x, mask, guard, fs):
    """RMS in dB where the voice is absent for at least `guard` seconds on both sides."""
    k = int(guard * fs)
    quiet = np.convolve(mask.astype(float), np.ones(2 * k + 1), "same") < 0.5
    if quiet.sum() < 0.05 * fs:
        return float("nan")
    return float(db(np.mean(x[quiet] ** 2)))


def lsd(ref, x, fs, floor_db=-60.0):
    """Log-spectral distance on active frames, dB (32 ms frames, bins below the floor are clipped)."""
    n = 2 * int(0.016 * fs)
    _, _, r = stft(ref, fs, nperseg=n)
    _, _, y = stft(x, fs, nperseg=n)
    pr, py = np.abs(r) ** 2, np.abs(y) ** 2
    top = np.percentile(pr.sum(0), 95) / pr.shape[0]
    lo = top * 10 ** (floor_db / 10)
    act = pr.sum(0) > np.percentile(pr.sum(0), 95) * 1e-4
    d = db(np.maximum(pr, lo)) - db(np.maximum(py, lo))
    return float(np.mean(np.sqrt(np.mean(d[:, act] ** 2, axis=0))))


def speech_damage(ref, x, fs):
    """Loss of the loud speech bins, dB: mean attenuation where the clean voice is within 30 dB of the frame peak."""
    n = 2 * int(0.016 * fs)
    _, _, r = stft(ref, fs, nperseg=n)
    _, _, y = stft(x, fs, nperseg=n)
    pr, py = np.abs(r) ** 2, np.abs(y) ** 2
    act = pr.sum(0) > np.percentile(pr.sum(0), 95) * 1e-3
    m = pr > pr.max(0, keepdims=True) * 1e-3
    m &= act[None, :]
    d = np.minimum(db(py[m]) - db(pr[m]), 0.0)
    return float(-d.mean())


def _to16k(x, fs):
    if fs == 16000:
        return x
    g = np.gcd(int(fs), 16000)
    return resample_poly(x, 16000 // g, int(fs) // g)


def pesq_wb(ref, x, fs):
    try:
        from pesq import pesq
    except ImportError:
        return float("nan")
    a, b = _to16k(ref, fs), _to16k(x, fs)
    try:
        return float(pesq(16000, a, b, "wb"))
    except Exception:
        return float("nan")


def estoi(ref, x, fs):
    from pystoi import stoi
    return float(stoi(_to16k(ref, fs), _to16k(x, fs), 16000, extended=True))


def report(ref, x, fs, noisy=None):
    m = activity(ref, fs)
    r = {"sisdr": si_sdr(ref, x), "pesq": pesq_wb(ref, x, fs), "estoi": estoi(ref, x, fs), "lsd": lsd(ref, x, fs), "damage": speech_damage(ref, x, fs),
         "pause": pause_level(x, m, 0.05, fs)}
    if noisy is not None:
        r["pause_drop"] = pause_level(noisy, m, 0.05, fs) - r["pause"]
    return r
