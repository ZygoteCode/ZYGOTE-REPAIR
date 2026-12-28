"""Synthetic degradation: every generator returns the defect alone plus the parameters that made it, so the clean
reference is always kept and every experiment can be repeated from its seed.

    d = Degrader(seed=3)
    y, log = d.apply(x, ["noise", "hum", "click"])      # y = x + defects, log = list of parameters
"""
from __future__ import annotations

import functools
from pathlib import Path

import numpy as np
from scipy.signal import butter, fftconvolve, firwin, lfilter, resample_poly, sosfilt

from . import material as M

FS = 48000


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)) + 1e-20))


def active_rms(x, fs=FS):
    """Level of the parts where the signal is present (within 30 dB of the loud passages)."""
    n = fs // 50
    e = np.square(x[: len(x) // n * n]).reshape(-1, n).mean(1)
    return float(np.sqrt(np.mean(e[e > np.percentile(e, 95) * 1e-3]) + 1e-20))


def envelope(x, seconds, fs=FS):
    n = max(1, int(seconds * fs))
    return np.sqrt(np.convolve(np.square(x), np.ones(n) / n, "same") + 1e-20)


def speech_segments(x, fs=FS, threshold_db=-32.0):
    """[(start, end)] of the stretches with speech."""
    e = 20 * np.log10(envelope(x, 0.02, fs))
    on = e > np.percentile(e, 97) + threshold_db
    d = np.diff(np.r_[0, on.astype(int), 0])
    s = [(a, b) for a, b in zip(np.flatnonzero(d == 1), np.flatnonzero(d == -1)) if b - a > 0.04 * fs]
    out = []
    for a, b in s:
        if out and a - out[-1][1] < 0.05 * fs:
            out[-1] = (out[-1][0], b)
        else:
            out.append((a, b))
    return out


def resonator(f, bandwidth, fs=FS):
    r = np.exp(-np.pi * bandwidth / fs)
    return [1.0 - r], [1.0, -2 * r * np.cos(2 * np.pi * f / fs), r * r]


# ---- noise -----------------------------------------------------------------------------------------------

def noise(n, rng, kind=None):
    """Unit-RMS noise."""
    kind = kind or rng.choice(["white", "pink", "brown", "hiss", "room", "electrical", "traffic", "recorded"])
    log = {"kind": str(kind)}
    if kind == "recorded":
        x, log["file"] = recorded_noise(n, rng)
    elif kind == "electrical":
        f = rng.uniform(80, 130)
        t = np.arange(n) / FS
        buzz = np.sign(np.sin(2 * np.pi * f * t)) * rng.uniform(0.2, 0.6)
        x = M.coloured(n, 0.0, int(rng.integers(1 << 30))) + sosfilt(butter(2, 1500, "high", fs=FS, output="sos"), buzz)
        log["buzz_hz"] = float(f)
    elif kind == "traffic":
        x = M.coloured(n, -7.0, int(rng.integers(1 << 30)))
        g = np.interp(np.arange(n), np.linspace(0, n, 12), 10 ** (rng.uniform(-8, 4, 12) / 20))
        x = x * g
    else:
        slope = {"white": 0.0, "pink": -3.0, "brown": -6.0, "hiss": 3.0, "room": -4.5}[str(kind)]
        x = M.coloured(n, slope, int(rng.integers(1 << 30)))
        log["slope"] = slope
    return (x / rms(x)).astype(np.float32), log


@functools.lru_cache(maxsize=2)
def _noise_files(held_out=True):
    out = []
    for part in ("dns5_freesound", "dns5_freesound_1"):
        out += [p for p in (M.DATA / part).rglob("*.wav") if M.held_out(p) == held_out and p.stem.startswith(("fan", "copy", "drag"))]
    return sorted(out)


def recorded_noise(n, rng, held_out=True):
    files = _noise_files(held_out)
    for _ in range(50):
        p = files[int(rng.integers(len(files)))]
        x = M.load(p)
        if len(x) > FS and rms(x) > 1e-4:
            break
    x = np.resize(x, n + FS)
    a = int(rng.integers(FS))
    return x[a: a + n], p.stem


# ---- hum -------------------------------------------------------------------------------------------------

def hum(n, rng, f0=None, harmonics=None, slope=None, drift=0.0, am=0.0):
    f0 = f0 or float(rng.choice([50.0, 60.0]) + rng.uniform(-0.06, 0.06))
    harmonics = harmonics or int(rng.integers(4, 30))
    slope = float(rng.uniform(3, 9)) if slope is None else slope
    t = np.arange(n) / FS
    f = f0 * (1 + drift * np.sin(2 * np.pi * 0.15 * t + rng.uniform(0, 6)))
    ph = 2 * np.pi * np.cumsum(f) / FS
    x = np.zeros(n)
    for h in range(1, harmonics + 1):
        x += (1.0 if h % 2 else 0.5) * 10 ** ((-slope * np.log2(h) + rng.uniform(-6, 6)) / 20) * np.sin(h * ph + rng.uniform(0, 6.28))
    x *= 1 + am * np.sin(2 * np.pi * 0.4 * t)
    return (x / rms(x)).astype(np.float32), {"f0": f0, "harmonics": harmonics, "slope": slope, "drift": drift, "am": am}


# ---- impulses --------------------------------------------------------------------------------------------

def clicks(n, rng, per_second=2.0, kind="digital", peak=1.0):
    """kind: digital (1 - 8 samples), vinyl (0.2 - 2 ms, damped), thump (5 - 20 ms, low)."""
    x = np.zeros(n)
    events = []
    for _ in range(int(rng.poisson(per_second * n / FS))):
        a = peak * 10 ** (rng.uniform(-12, 0) / 20) * rng.choice([-1, 1])
        if kind == "digital":
            m = int(rng.integers(1, 9))
            s = rng.standard_normal(m)
        elif kind == "vinyl":
            m = int(rng.uniform(0.2e-3, 2e-3) * FS)
            t = np.arange(m) / m
            s = np.sin(2 * np.pi * (rng.uniform(0.5, 2.5) * t + rng.uniform())) * np.exp(-3 * t)
        else:
            m = int(rng.uniform(5e-3, 20e-3) * FS)
            s = np.sin(np.pi * np.arange(m) / m) ** 2 * np.sin(2 * np.pi * rng.uniform(0.6, 1.4) * np.arange(m) / m)
        s = s / (np.abs(s).max() + 1e-9) * a
        p = int(rng.integers(0, max(1, n - m)))
        x[p: p + m] += s
        events.append((p, m))
    return x.astype(np.float32), {"kind": kind, "per_second": per_second, "events": events}


def crackle(n, rng, density=60.0, level=0.02):
    """Dense small pulses of a worn record: Poisson times, heavy-tailed heights, 0.05 - 0.5 ms."""
    x = np.zeros(n + 64)
    count = int(rng.poisson(density * n / FS))
    at = rng.integers(0, n, count)
    for p in at:
        m = int(rng.integers(2, 24))
        h = level * min(20.0, rng.pareto(2.2) + 0.3) * rng.choice([-1, 1])
        x[p: p + m] += h * np.exp(-3 * np.arange(m) / m) * np.cos(np.pi * np.arange(m) / m * rng.uniform(0.5, 2))
    return x[:n].astype(np.float32), {"density": density, "level": level, "events": [(int(p), 12) for p in np.sort(at)]}


def mouth(x, rng, per_second=3.0, level_db=(-38, -18)):
    """Mouth clicks: groups of 1 - 3 damped bursts of 0.5 - 6 ms, one or two resonances between 1.2 and 9 kHz, mostly
    in the pauses and around the beginnings and ends of the voice; level against the speech."""
    n = len(x)
    ref = active_rms(x) * 4
    seg = speech_segments(x)
    borders = [a for a, b in seg] + [b for a, b in seg]
    y = np.zeros(n)
    events = []
    for _ in range(int(rng.poisson(per_second * n / FS))):
        if borders and rng.random() < 0.65:
            p = int(borders[int(rng.integers(len(borders)))] + rng.uniform(-0.09, 0.05) * FS)
        else:
            p = int(rng.integers(n))
        a = ref * 10 ** (rng.uniform(*level_db) / 20)
        for _ in range(int(rng.integers(1, 4))):
            m = int(rng.uniform(1.5e-3, 9e-3) * FS)
            t = np.arange(m) / FS
            tau = rng.uniform(0.3e-3, 2.0e-3)
            s = np.zeros(m)
            for _ in range(int(rng.integers(1, 3))):
                s += rng.uniform(0.4, 1) * np.sin(2 * np.pi * rng.uniform(1200, 9000) * t + rng.uniform(0, 6.28))
            s = s * np.exp(-t / tau) + 0.35 * rng.standard_normal(m) * np.exp(-t / tau)
            s *= np.minimum(1, t / 1.0e-4)
            s = s / np.abs(s).max() * a * rng.uniform(0.4, 1)
            if 0 <= p < n - m:
                y[p: p + m] += s
                events.append((p, m))
            p += int(rng.uniform(4e-3, 25e-3) * FS)
    return y.astype(np.float32), {"per_second": per_second, "events": sorted(events)}


# ---- low-frequency bursts --------------------------------------------------------------------------------

def plosives(x, rng, count=4, level_db=(-3, 9)):
    """Air bursts of p / b / t in front of a beginning of the voice: low-passed turbulence with a fast rise and a
    30 - 120 ms fall; peak against the peak of the speech."""
    n = len(x)
    y = np.zeros(n)
    peak = np.percentile(np.abs(x), 99.9)
    seg = [a for a, _ in speech_segments(x) if FS // 10 < a < n - FS // 4]
    events = []
    rng.shuffle(seg)
    for a in seg[:count]:
        d = rng.uniform(0.03, 0.12)
        m = int((d * 3 + 0.02) * FS)
        t = np.arange(m) / FS
        rise = rng.uniform(0.002, 0.010)
        env = np.minimum(1, t / rise) * np.exp(-np.maximum(0, t - rise) / (d / 2))
        fc = rng.uniform(45, 160)
        s = sosfilt(butter(2, fc, fs=FS, output="sos"), rng.standard_normal(m + 4800))[4800:]
        s = s / (rms(s) + 1e-9) + rng.uniform(0.5, 2.0) * np.cos(2 * np.pi * rng.uniform(12, 40) * t)
        s = s * env * 0.5 * (1 - np.cos(np.pi * np.minimum(1, (m - 1 - np.arange(m)) / (0.02 * FS))))
        g = peak * 10 ** (rng.uniform(*level_db) / 20) / np.abs(s).max()
        p = int(a - rng.uniform(0.005, 0.045) * FS)
        k = min(m, n - p)
        y[p: p + k] += s[:k] * g
        events.append((p, k))
    return y.astype(np.float32), {"events": sorted(events)}


def wind(n, rng, channels=1, gust=1.0):
    """Turbulence at the microphone: spectrum falling 8 - 12 dB per octave (27 - 40 dB per decade) above a corner of 20 - 70 Hz, gusts with
    random heights at 0.3 - 2 Hz, faster flutter; independent between channels but with the same gusts."""
    knots = max(4, int(n / FS * rng.uniform(1.5, 4)))
    g = np.interp(np.linspace(0, knots - 1, n), np.arange(knots), 10 ** (rng.uniform(-26, 6, knots) * gust / 20))
    out = []
    corner, slope = rng.uniform(20, 70), rng.uniform(8, 12)
    for _ in range(channels):
        s = np.fft.rfft(rng.standard_normal(n))
        f = np.maximum(np.fft.rfftfreq(n, 1 / FS), 5.0)
        s *= 1 / (1 + (f / corner) ** 2) ** (slope / 12.04) * (f / (f + 12))
        w = np.fft.irfft(s, n)
        fl = sosfilt(butter(2, rng.uniform(4, 14), fs=FS, output="sos"), rng.standard_normal(n))
        w *= g * np.exp(0.35 * fl / rms(fl))
        out.append(w / rms(w))
    w = np.stack(out, 1) if channels > 1 else out[0]
    return w.astype(np.float32), {"corner_hz": float(corner), "slope": float(slope)}


# ---- voice events ----------------------------------------------------------------------------------------

@functools.lru_cache(maxsize=2)
def breath_library(held_out=True):
    """Single breaths cut from the CC0 'breath_spit' recordings: noise-like events of 0.2 - 1.2 s."""
    out = []
    for part in ("dns5_freesound", "dns5_freesound_1"):
        for p in sorted((M.DATA / part).rglob("breath_spit*.wav")):
            if M.held_out(p) != held_out:
                continue
            x = M.load(p)
            e = 20 * np.log10(envelope(x, 0.03) + 1e-9)
            floor, top = np.percentile(e, 5), np.percentile(e, 98)
            if top - floor < 15 or top < -60:
                continue
            on = e > max(floor + 8, top - 25)
            d = np.diff(np.r_[0, on.astype(int), 0])
            for a, b in zip(np.flatnonzero(d == 1), np.flatnonzero(d == -1)):
                if 0.2 * FS < b - a < 1.2 * FS:
                    s = x[a:b]
                    c = np.max(np.abs(s)) / rms(s)
                    r = np.fft.irfft(np.abs(np.fft.rfft(s, 2 * len(s))) ** 2)
                    lag = r[FS // 400: FS // 70]
                    if c < 9 and lag.max() < 0.45 * r[0]:       # no clicks, no voice
                        f = min(len(s) // 4, FS // 50)
                        w = np.ones(len(s))
                        w[:f] = 0.5 - 0.5 * np.cos(np.pi * np.arange(f) / f)
                        w[-f:] = w[:f][::-1]
                        out.append((s * w / rms(s)).astype(np.float32))
    return out


def breaths(x, rng, count=3, level_db=(-26, -12), held_out=True):
    """Real breaths placed in the pauses (or in front of the first word); level against the active speech."""
    lib = breath_library(held_out)
    n = len(x)
    y = np.zeros(n)
    seg = speech_segments(x)
    gaps = [(0, seg[0][0])] if seg else [(0, n)]
    gaps += [(a[1], b[0]) for a, b in zip(seg, seg[1:])] + ([(seg[-1][1], n)] if seg else [])
    gaps = [g for g in gaps if g[1] - g[0] > 0.24 * FS]
    rng.shuffle(gaps)
    ref = active_rms(x)
    events = []
    for a, b in gaps[:count]:
        fit = [s for s in lib if len(s) < b - a - 0.04 * FS]
        if not fit:
            continue
        s = fit[int(rng.integers(len(fit)))]
        p = int(rng.integers(a, b - len(s)))
        y[p: p + len(s)] += s * ref * 10 ** (rng.uniform(*level_db) / 20)
        events.append((p, len(s)))
    return y.astype(np.float32), {"events": sorted(events)}


def sibilance(x, gain_db=9.0):
    """Makes the sibilants of a voice too strong: returns the excess and the excess-free voice is x."""
    hi = sosfilt(butter(4, 4500, "high", fs=FS, output="sos"), x)
    mid = sosfilt(butter(4, [300, 3000], "band", fs=FS, output="sos"), x)
    r = 20 * np.log10(envelope(hi, 0.012) + 1e-9) - 20 * np.log10(envelope(mid, 0.012) + 1e-9)
    g = np.clip((r + 2) / 8, 0, 1) * (envelope(hi, 0.012) > 0.03 * envelope(x, 0.012).max())
    k = int(0.004 * FS)
    g = np.convolve(g, np.hanning(k) / np.hanning(k).sum(), "same")
    return (hi * (10 ** (gain_db * g / 20) - 1)).astype(np.float32), {"gain_db": gain_db, "mask": g.astype(np.float32)}


# ---- clipping, room, bleed -------------------------------------------------------------------------------

def clip(x, kind="hard", drive_db=9.0):
    """Clipped copy (not a difference): the threshold lies `drive_db` below the peak."""
    t = np.abs(x).max() * 10 ** (-drive_db / 20)
    if kind == "hard":
        y = np.clip(x, -t, t)
    elif kind == "adc":
        y = np.clip(x, -t, t)
        y = np.round(y * 32768) / 32768
    else:
        y = t * np.tanh(x / t)
    return y.astype(np.float32), {"kind": kind, "threshold": float(t), "clipped": float(np.mean(np.abs(x) >= t))}


@functools.lru_cache(maxsize=1)
def recorded_rirs():
    return sorted(p for p in (M.DATA / "ace_single").rglob("*RIR*.wav"))


def room(x, rng, t60=None, drr_db=None, early_ms=30.0, dying=None):
    """Synthetic room: direct sound, sparse early reflections, diffuse tail with frequency-dependent decay.
    Returns (reverberant, direct with early reflections, log). dying: instead of a cut after early_ms the room of the second falls by 60 dB within so many seconds,
    which is what the networks of 0.3 learn to leave (ML/zygote_ml/mixer.py: raw_reverb)."""
    t60 = t60 or float(rng.uniform(0.25, 1.5))
    drr_db = float(rng.uniform(-3, 9)) if drr_db is None else drr_db
    n = int((t60 * 1.1 + 0.05) * FS)
    t = np.arange(n) / FS
    tail = np.zeros(n)
    for lo, hi, k in ((60, 500, 1.15), (500, 2000, 1.0), (2000, 6000, 0.75), (6000, 20000, 0.45)):
        b = sosfilt(butter(2, [lo, hi], "band", fs=FS, output="sos"), rng.standard_normal(n + 4800))[4800:]
        tail += b * np.exp(-6.908 * t / (t60 * k))
    onset = rng.uniform(0.004, 0.015)
    tail *= np.clip((t - onset) / 0.015, 0, 1)
    early = np.zeros(n)
    for _ in range(int(rng.integers(5, 14))):
        p = int(rng.uniform(0.002, 0.045) * FS)
        early[p] += rng.choice([-1, 1]) * rng.uniform(0.1, 0.5) * np.exp(-p / FS / 0.03)
    late = early + tail * 0.5 * rms(early) * np.sqrt(n) / (rms(tail) * np.sqrt(n) + 1e-9) * 2
    late *= 10 ** (-drr_db / 20) / np.sqrt(np.sum(late ** 2))
    h = late.copy()
    h[0] += 1.0
    e = h.copy()
    if dying:
        e *= 10 ** (-3 * t / dying)
    else:
        e[int(early_ms * 1e-3 * FS):] = 0
    y = fftconvolve(x, h)[: len(x)]
    d = fftconvolve(x, e)[: len(x)]
    return y.astype(np.float32), d.astype(np.float32), {"t60": t60, "drr_db": drr_db, "early_ms": early_ms}


def narrowed(x, hz):
    """What a converter to a lower rate or an encoder leaves: nothing above hz, no delay."""
    h = firwin(1601, hz / (FS / 2), window=("kaiser", 9))
    return fftconvolve(np.asarray(x, np.float64), h, "same")


def bleed(x, other, rng, level_db=-12.0, t60=0.3):
    """Another source heard through the room by the microphone of x. Returns (bleed, log); the dry `other` is what its
    own microphone delivers (side-chain)."""
    n = len(x)
    d = int(rng.uniform(0.002, 0.012) * FS)
    y, _, _ = room(np.r_[np.zeros(d), other][:n], rng, t60=t60, drr_db=rng.uniform(0, 6))
    y *= active_rms(x) / active_rms(other) * 10 ** (level_db / 20)
    return y.astype(np.float32), {"level_db": level_db, "delay": d, "t60": t60}


class Degrader:
    """Random combinations with a log of every parameter."""

    def __init__(self, seed=0):
        self.seed = seed
        self.rng = np.random.default_rng(seed)

    def apply(self, x, defects, snr_db=None):
        r, y, log = self.rng, x.astype(np.float32).copy(), []
        ref = active_rms(x)
        for d in defects:
            if d == "reverb":
                y, _, p = room(y, r)
            elif d == "clip":
                y, p = clip(y, str(r.choice(["hard", "adc"])), float(r.uniform(3, 12)))
            else:
                if d == "noise":
                    s = float(r.uniform(5, 30)) if snr_db is None else snr_db
                    a, p = noise(len(x), r)
                    a = a * ref * 10 ** (-s / 20)
                    p["snr_db"] = s
                elif d == "hum":
                    a, p = hum(len(x), r)
                    lv = float(r.uniform(-35, -10))
                    a = a * ref * 10 ** (lv / 20)
                    p["level_db"] = lv
                elif d == "click":
                    a, p = clicks(len(x), r, 2.0, str(r.choice(["digital", "vinyl"])), float(np.abs(x).max()))
                elif d == "crackle":
                    a, p = crackle(len(x), r, float(r.uniform(20, 150)), ref * 0.2)
                elif d == "mouth":
                    a, p = mouth(x, r)
                elif d == "plosive":
                    a, p = plosives(x, r)
                elif d == "wind":
                    a, p = wind(len(x), r)
                    lv = float(r.uniform(-15, 5))
                    a = a * ref * 10 ** (lv / 20)
                    p["level_db"] = lv
                elif d == "breath":
                    a, p = breaths(x, r)
                elif d == "ess":
                    a, p = sibilance(y, float(r.uniform(4, 12)))
                    p.pop("mask")
                else:
                    raise ValueError(d)
                y = y + a
            log.append({"defect": d, "seed": self.seed, **{k: v for k, v in p.items() if k != "events"}, "events": len(p.get("events", []))})
        return y.astype(np.float32), log
