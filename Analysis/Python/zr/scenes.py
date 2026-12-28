"""Test scenes with a known clean target. Rooms used for tuning (MOTUS, synthetic) are never the ones used for the final
figures (ACE), and the speakers differ as well: VCTK for tuning, PTDB-TUG for the figures."""
from __future__ import annotations

import hashlib
import pickle
import random
from dataclasses import dataclass

import numpy as np
import soundfile as sf
from scipy.signal import fftconvolve

from . import defects as D
from . import material as M

FS = M.FS
CACHE = M.DATA / "cache"


@dataclass
class Scene:
    tag: str
    mix: np.ndarray      # what the plug-in gets
    target: np.ndarray   # what should come out
    dry: np.ndarray


def vctk(count, seconds, seed=1):
    """Sentences of different speakers joined with short pauses."""
    rng = random.Random(seed)
    speakers = sorted(p for p in (M.DATA / "vctk").iterdir() if p.is_dir())
    rng.shuffle(speakers)
    out = []
    for s in speakers[:count]:
        files = sorted(s.glob("*.flac"))
        rng.shuffle(files)
        parts, n = [], 0
        for f in files:
            x = M.load(f)
            e = np.convolve(x ** 2, np.ones(960) / 960, "same")
            on = np.flatnonzero(e > e.max() * 1e-4)
            x = x[max(0, on[0] - 960): on[-1] + 2400]
            x = np.r_[x, np.zeros(int(rng.uniform(0.15, 0.5) * FS), np.float32)]
            parts.append(x)
            n += len(x)
            if n >= seconds * FS:
                break
        x = M.without_rumble(np.concatenate(parts)[: int(seconds * FS)])
        out.append((s.name, (x * 0.08 / (np.sqrt(np.mean(x ** 2)) + 1e-9)).astype(np.float32)))
    return out


def response(kind, i, rng, channels=1):
    """Impulse response(s), direct sound at sample 48, peak 1. Returns (h[channels], name)."""
    if kind == "ace":
        files = D.recorded_rirs()
        p = files[i % len(files)]
        h, _ = sf.read(p, always_2d=True)
        name = p.parent.parent.name + " " + p.parent.name
    else:
        files = sorted((M.DATA / "motus" / "raw_rirs").glob("*.wav"))
        p = files[(i * 7) % len(files)]
        h, _ = sf.read(p, always_2d=True)
        h = h[:, [0, 16][:channels]] if channels == 2 else h[:, [int(rng.integers(32))]]
        name = p.stem[:6]
    h = h[:, :channels]
    d = int(np.argmax(np.abs(h[:, 0])))
    h = h[max(0, d - 48): d + int(2.4 * FS)]
    return (h / np.abs(h).max()).T, name


def reverberant(kind="motus", count=12, seconds=6.0, seed=1, channels=1, early=0.05, speakers="vctk", dying=None):
    """Speech in rooms. The target is the direct sound with the reflections of the first 50 ms; or, with dying, with a room that falls by 60 dB within so many seconds
    (what the networks of 0.3 learn to leave)."""
    key = hashlib.md5(repr((kind, count, seconds, seed, channels, early, speakers, 3) + ((dying,) if dying else ())).encode()).hexdigest()[:12]
    path = CACHE / f"rev_{key}.pkl"
    if path.exists():
        return pickle.loads(path.read_bytes())
    rng = np.random.default_rng(seed)
    voices = vctk(count, seconds, seed) if speakers == "vctk" else M.speech(count, seconds, seed)
    out = []
    for i, (n, x) in enumerate(voices):
        if kind == "synthetic" or (kind == "mixed" and i % 3 == 2):
            y, t, p = D.room(x, rng, early_ms=early * 1000, dying=dying)
            y, t, tag = y[None], t[None], "synthetic %.2f s %+.0f dB" % (p["t60"], p["drr_db"])
        else:
            h, tag = response("motus" if kind == "mixed" else kind, i + seed, rng, channels)
            g = h.copy()
            if dying:
                g *= 10 ** (-3 * np.clip(np.arange(g.shape[1]) - 48, 0, None) / FS / dying)
            else:
                g[:, 48 + int(early * FS):] = 0
            y = np.stack([fftconvolve(x, a)[: len(x)] for a in h])
            t = np.stack([fftconvolve(x, a)[: len(x)] for a in g])
        k = 0.1 / D.active_rms(y[0])
        shape = (lambda a: (a * k).astype(np.float32)[0] if a.shape[0] == 1 else (a * k).astype(np.float32).T)
        out.append(Scene(f"{n} / {tag}", shape(y), shape(t), (x * k).astype(np.float32)))
    CACHE.mkdir(parents=True, exist_ok=True)
    path.write_bytes(pickle.dumps(out))
    return out
