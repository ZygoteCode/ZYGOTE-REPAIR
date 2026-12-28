"""Recordings that go with a preset: a voice, what is wrong with it, and what it should become.

    mix, target, side = make("female fan=20..28 room=.3..5:4..8 breath=3:-24..-16", seed, seconds)

Words describe the voice (any male female sing soft whisper bright dark close), name=value the defects, in any order; they are
applied in the order of nature: mouth and breath, the room, the surroundings, the recorder. a..b is a random range."""
from __future__ import annotations

import functools

import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt

from . import defects as D
from . import material as M

FS = M.FS
NOISES = ("white", "pink", "brown", "hiss", "roomtone", "electrical", "traffic", "fan", "aircon", "computer", "street", "crowd", "outdoor", "static", "tape", "typing", "copier", "radio", "chair")


def between(text, r):
    a, _, b = str(text).partition("..")
    return float(r.uniform(float(a), float(b))) if b else float(a)


def filtered(x, kind, hz, order=2):
    return sosfilt(butter(order, hz, kind, fs=FS, output="sos"), x)


@functools.lru_cache(maxsize=4)
def _singing():
    root = M.TUNE / "VocalSet"
    kept = ("female1", "female2", "male1", "male2")  # never used for training
    files = [p for p in root.rglob("*.wav") if any(q in kept for q in p.parts) and ("song" in p.name.lower() or "row" in p.name.lower() or "caro" in p.name.lower() or "dona" in p.name.lower())]
    return sorted(files) or sorted(p for p in root.rglob("*.wav") if any(q in kept for q in p.parts))


@functools.lru_cache(maxsize=64)
def _speech(sex, seed, seconds):
    out = []
    k = 0
    while not out:
        for n, x in M.speech(8, seconds, seed + 1000 * k):
            if sex is None or ("_%s" % sex) in n:
                out.append(x)
        k += 1
    return out[0]


@functools.lru_cache(maxsize=64)
def _sentences(seed, seconds):
    """Sentences of one speaker with real pauses between them and no breath of their own: whoever lowers the breaths of a
    recording lowers all of them, and those that belong to the reference would count as damage."""
    r = np.random.default_rng(seed)
    speakers = sorted(p for p in (M.DATA / "vctk").iterdir() if p.is_dir())
    files = sorted(speakers[int(r.integers(len(speakers)))].glob("*.flac"))
    parts, n = [np.zeros(int(0.5 * FS))], 0
    while n < seconds * FS:
        x = M.load(files[int(r.integers(len(files)))])
        e = np.convolve(x ** 2, np.ones(960) / 960, "same")
        on = np.flatnonzero(e > e.max() * 1e-3)
        x = x[max(0, on[0] - 480): on[-1] + 1440].astype(np.float64)
        x[:480] *= np.linspace(0, 1, 480)
        x[-960:] *= np.linspace(1, 0, 960)
        parts += [x, np.zeros(int(r.uniform(0.6, 1.2) * FS))]
        n = sum(len(p) for p in parts)
    x = M.without_rumble(np.concatenate(parts)[: int(seconds * FS)])
    x = x + 0.001 * D.rms(x) * r.standard_normal(len(x))
    return (x * 0.08 / D.rms(x)).astype(np.float32)


def voice(words, seed, seconds, breathless=False):
    r = np.random.default_rng(seed)
    if "sing" in words:
        files = _singing()
        x = M.load(files[int(r.integers(len(files)))])
        n = int(seconds * FS)
        x = np.resize(x, max(n, len(x)))
        a = int(r.integers(0, max(1, len(x) - n)))
        x = M.without_rumble(x[a: a + n])
        gate = np.ones(n)
        for q in (0.35, 0.72):  # a singer breathes between the phrases
            c, w = int((q + r.uniform(-0.08, 0.08)) * n), int(r.uniform(0.25, 0.35) * FS)
            gate = np.minimum(gate, np.clip((np.abs(np.arange(n) - c) - w) / (0.04 * FS), 0, 1))
        x = x * gate
        x = (x * 0.08 / (D.rms(x) + 1e-9)).astype(np.float32)
    elif breathless:
        x = _sentences(seed, seconds)
    else:
        x = _speech("F" if "female" in words else ("M" if "male" in words else None), seed, seconds)
    if "bright" in words:
        x = x + 0.9 * filtered(x, "high", 3500, 1)
    if "dark" in words:
        x = x - 0.6 * filtered(x, "high", 2500, 1)
    if "close" in words:
        x = x + 0.8 * filtered(x, "low", 220, 1)
    if "whisper" in words:  # the voice replaced by noise with the same envelope in every band
        y = np.zeros(len(x))
        noise = r.standard_normal(len(x))
        for lo, hi in ((200, 500), (500, 1000), (1000, 1800), (1800, 3000), (3000, 5000), (5000, 9000)):
            b = filtered(x, "band", [lo, hi])
            y += filtered(noise, "band", [lo, hi]) * D.envelope(b, 0.015) / np.sqrt((hi - lo) / 24000) * (lo / 1000) ** 0.4
        x = y * 0.03 / D.rms(y)
    if "soft" in words:
        x = x * 0.35
    return np.asarray(x, np.float32)


@functools.lru_cache(maxsize=8)
def _files(start):
    return sorted(p for part in ("dns5_freesound", "dns5_freesound_1") for p in (M.DATA / part).rglob("*.wav") if M.held_out(p) and p.stem.startswith(start))


def recorded(start, n, r):
    files = _files(start)
    for _ in range(40):
        x = M.load(files[int(r.integers(len(files)))])
        if len(x) > FS and D.rms(x) > 1e-4:
            break
    x = np.resize(x, n + FS)
    a = int(r.integers(FS))
    return x[a: a + n].astype(np.float64)


def surroundings(kind, n, r):
    t = np.arange(n) / FS
    unit = lambda v: v / D.rms(v)
    seed = lambda: int(r.integers(1 << 30))
    if kind in ("white", "pink", "brown", "hiss", "electrical", "traffic"):
        return D.noise(n, r, kind)[0]
    if kind == "roomtone":
        return unit(M.coloured(n, -4.5, seed()) + 0.3 * M.coloured(n, 0, seed()))
    if kind == "fan":
        return unit(recorded("fan", n, r))
    if kind == "copier":
        return unit(recorded("copy", n, r))
    if kind == "typing":
        return unit(recorded("typing", n, r))
    if kind == "chair":
        return unit(recorded("squeak", n, r))
    if kind == "aircon":
        f = r.uniform(90, 240)
        return unit(M.coloured(n, -5.5, seed()) + 0.25 * M.coloured(n, -1, seed()) + 0.25 * np.sin(2 * np.pi * f * t + 0.4 * np.sin(2 * np.pi * 0.3 * t)))
    if kind == "computer":
        f = r.uniform(180, 420)
        whine = 0.12 * np.sin(2 * np.pi * r.uniform(6000, 11000) * t)
        return unit(0.7 * unit(recorded("fan", n, r)) + 0.5 * M.coloured(n, -2.5, seed()) + 0.2 * np.sin(2 * np.pi * f * t) + whine)
    if kind == "crowd":
        y = sum(np.roll(x, int(r.integers(n))) * 10 ** (r.uniform(-6, 0) / 20) for _, x in M.speech(10, n / FS, seed()))
        h = r.standard_normal(FS) * np.exp(-6.9 * np.arange(FS) / FS / 0.7)
        return unit(fftconvolve(y, h)[:n])
    if kind in ("street", "outdoor"):
        y = D.noise(n, r, "traffic")[0] + 0.35 * M.coloured(n, -2.0, seed())
        for _ in range(int(r.integers(1, 4))):  # a car passes
            c, w = r.uniform(0, n / FS), r.uniform(0.6, 1.6)
            y = y + r.uniform(0.8, 2.0) * np.exp(-(((t - c) / w) ** 2)) * filtered(M.coloured(n, -1.5, seed()), "band", [150, 2500])
        return unit(y if kind == "street" else y + 0.6 * filtered(D.wind(n, r)[0], "low", 300))
    if kind == "static":
        return unit(M.coloured(n, 0, seed()) * (0.6 + 0.4 * np.abs(filtered(r.standard_normal(n), "low", 6)) * 60) + D.crackle(n, r, 150, 0.6)[0])
    if kind == "tape":
        return unit(M.coloured(n, 1.5, seed()) + 0.5 * M.coloured(n, -4, seed()))
    if kind == "radio":
        f = r.uniform(900, 2400)
        return unit(M.coloured(n, -0.5, seed()) + 0.35 * np.sin(2 * np.pi * f * t) * (0.6 + 0.4 * np.sin(2 * np.pi * r.uniform(0.2, 1.2) * t)) + 0.25 * np.sign(np.sin(2 * np.pi * 217 * t)) * (np.sin(2 * np.pi * 1.7 * t) > 0.3))
    raise ValueError(kind)


def band(n, r, what):
    """Drums, guitar and mixtures, dry, as their own microphone gives them."""
    t = np.arange(n) / FS
    y = np.zeros(n)
    beat = r.uniform(0.42, 0.62)

    def hit(at, long, f):
        m = min(int(long * FS), n - at)
        if m > 0:
            y[at: at + m] += f(np.arange(m) / FS)

    k = 0
    while k * beat / 2 < n / FS:
        at = int(k * beat / 2 * FS)
        g = r.uniform(0.7, 1.0)
        if what in ("drums", "music") and k % 4 == 0:
            hit(at, 0.4, lambda s: g * np.sin(2 * np.pi * (52 * s + 4 * (1 - np.exp(-s * 35)))) * np.exp(-s / 0.1))
        if what in ("drums", "snare", "music") and k % 4 == 2:
            hit(at, 0.35, lambda s: g * (0.6 * filtered(r.standard_normal(len(s)), "high", 1200) * np.exp(-s / 0.07) + 0.5 * np.sin(2 * np.pi * 190 * s) * np.exp(-s / 0.05)))
        if what in ("drums", "cymbals", "music"):
            hit(at, 0.5, lambda s: 0.35 * g * filtered(r.standard_normal(len(s)), "high", 6500) * np.exp(-s / (0.35 if what == "cymbals" and k % 4 == 0 else 0.05)))
        if what in ("guitar", "music", "instrument"):
            f = 110 * 2 ** (r.choice([0, 3, 5, 7, 10, 12, 15, 17]) / 12)
            hit(at, 1.2, lambda s: 0.5 * g * sum(np.sin(2 * np.pi * f * h * np.sqrt(1 + 1e-4 * h * h) * s) * np.exp(-s * (1.5 + 0.8 * h)) / h for h in range(1, 14)))
        k += 1
    return (y / (D.rms(y) + 1e-9) * 0.08).astype(np.float32)


def make(recipe, seed, seconds=6.0):
    """(what the plug-in gets, what should come out, side-chain or None)"""
    for k in range(12):  # rare events may be missing by chance: then another recording
        y, t, side = _make(recipe, seed + 100003 * k, seconds)
        if np.sum((y - t) ** 2) > (3e-5 if "breath=" in recipe else 1e-6) * np.sum(t ** 2) or "=" not in recipe:
            break
    return y, t, side


def _make(recipe, seed, seconds):
    r = np.random.default_rng(seed)
    parts = recipe.split()
    words = [p for p in parts if "=" not in p]
    spec = dict(p.split("=", 1) for p in parts if "=" in p)
    x = voice(words, seed, seconds, "breath" in spec)
    n = len(x)
    ref = D.active_rms(x)
    at = lambda a, db: a / (D.rms(a) + 1e-12) * ref * 10 ** (-db / 20)
    y, t, side = x.astype(np.float64), x.astype(np.float64), None
    if "music" in spec:  # accompaniment that belongs to the recording
        a = at(band(n, r, "music"), between(spec["music"], r))
        y, t = y + a, t + a
    if "ess" in spec:
        y = y + D.sibilance(x, between(spec["ess"], r))[0]
    if "mouth" in spec:
        rate, _, level = spec["mouth"].partition(":")
        lo, hi = (float(v) for v in level.split(".."))
        y = y + D.mouth(x, r, between(rate, r), (lo, hi))[0]
    if "breath" in spec:  # count:level[:what may stay, dB]
        q = spec["breath"].split(":")
        lo, hi = (float(v) for v in q[1].split(".."))
        b = D.breaths(x, r, int(float(q[0])), (lo, hi))[0]
        y = y + b
        if len(q) > 2:
            t = t + b * 10 ** (-float(q[2]) / 20)
    if "plosive" in spec:
        count, _, level = spec["plosive"].partition(":")
        lo, hi = (float(v) for v in level.split(".."))
        y = y + D.plosives(x, r, int(float(count)), (lo, hi))[0]
    if "room" in spec:  # decay:direct to reverberant[:early part that stays, ms; without it the room should die within 50 ms]
        q = spec["room"].split(":")
        where = dict(t60=between(q[0], r), drr_db=between(q[1], r), **(dict(early_ms=float(q[2])) if len(q) > 2 else dict(dying=0.05)))
        s = int(r.integers(1 << 30))
        t = np.asarray(D.room(t.astype(np.float32), np.random.default_rng(s), **where)[1], np.float64)
        y = np.asarray(D.room(y.astype(np.float32), np.random.default_rng(s), **where)[0], np.float64)
    if "bleed" in spec:
        what, _, level = spec["bleed"].partition(":")
        side = _speech(None, seed + 77, seconds) if what == "voice" else band(n, r, what)
        y = y + D.bleed(x, side, r, -between(level, r), t60=float(r.uniform(0.2, 0.5)))[0]
    for k in NOISES:
        if k in spec:
            y = y + at(surroundings(k, n, r), between(spec[k], r))
    if "wind" in spec:
        y = y + at(D.wind(n, r)[0], between(spec["wind"], r))
    if "hum" in spec:  # frequency:level[:harmonics]
        q = spec["hum"].split(":")
        y = y + at(D.hum(n, r, float(q[0]) + r.uniform(-0.04, 0.04), int(q[2]) if len(q) > 2 else None)[0], between(q[1], r))
    if "band" in spec:
        lo, hi = (float(v) for v in spec["band"].split(".."))
        y, t = filtered(y, "band", [lo, hi], 3), filtered(t, "band", [lo, hi], 3)
    if "comp" in spec:  # a compressor that has pulled everything up: 6 to 20 dB
        g = lambda v, e: v * (np.maximum(e, 1e-4) / ref) ** (-min(0.8, between(spec["comp"], np.random.default_rng(seed)) / 25))
        e = D.envelope(y, 0.05)
        y, t = g(y, e), g(t, e)
    if "crackle" in spec:
        density, _, level = spec["crackle"].partition(":")
        y = y + D.crackle(n, r, between(density, r), ref * between(level, r))[0]
    if "click" in spec:  # kind:rate:peak
        q = spec["click"].split(":")
        y = y + D.clicks(n, r, between(q[1], r), q[0], np.abs(x).max() * between(q[2], r))[0]
    if "glitch" in spec:  # short drop-outs of a digital transfer
        for _ in range(int(r.poisson(between(spec["glitch"], r) * n / FS))):
            p, m = int(r.integers(n)), int(r.uniform(0.0005, 0.003) * FS)
            y[p: p + m] = 0.0
    if "clip" in spec:  # kind:dB below the peak
        kind, _, drive = spec["clip"].partition(":")
        y = np.asarray(D.clip(y, kind, between(drive, r))[0], np.float64)
    top = max(1e-9, np.abs(y).max())
    g = min(1.0, 0.98 / top)
    return np.float32(y * g), np.float32(t * g), None if side is None else np.float32(side)
