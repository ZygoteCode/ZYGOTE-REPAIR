"""Test material. Speech and singing used here are never used for training (see ML/datasets/registry.json)."""
from __future__ import annotations

import hashlib
import json
import random
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[3]
TUNE = ROOT.parent / "ZYGOTE-TUNE" / "Research" / "Datasets"
DATA = ROOT / "ML" / "data"
FS = 48000


def load(path, start=0.0, seconds=None, fs=FS):
    info = sf.info(str(path))
    a = int(start * info.samplerate)
    n = -1 if seconds is None else int(seconds * info.samplerate)
    x, r = sf.read(str(path), start=a, frames=n, dtype="float32", always_2d=True)
    x = x[:, 0]
    if r != fs:
        g = np.gcd(r, fs)
        x = resample_poly(x, fs // g, r // g).astype(np.float32)
    return x


def without_rumble(x, fs=FS):
    """Nothing below 30 Hz, everything from 60 Hz on, without phase. No voice is down there, but the rumble of studios and streets is, in many
    "clean" recordings only 20 dB below the voice. As a part of the reference it would count as damage when a module takes it away."""
    x = np.asarray(x)
    f = np.fft.rfftfreq(len(x), 1 / fs)
    return np.fft.irfft(np.fft.rfft(x) * np.sin(0.5 * np.pi * np.clip((f - 30) / 30, 0, 1)) ** 2, len(x)).astype(np.float32)


def held_out(path) -> bool:
    """A tenth of every noise and impulse-response collection is kept for measurements only (split by name)."""
    return int(hashlib.md5(Path(path).name.encode()).hexdigest(), 16) % 10 == 0


def speech(count=12, seconds=4.0, seed=1):
    """PTDB-TUG microphone recordings, balanced over speakers; pauses at the ends trimmed to 0.3 s."""
    root = TUNE / "PTDB-TUG" / "extracted" / "SPEECH DATA"
    speakers = sorted(root.glob("*/MIC/*"))
    rng = random.Random(seed)
    rng.shuffle(speakers)
    out = []
    k = 0
    while len(out) < count:
        files = sorted(speakers[k % len(speakers)].glob("*.wav"))
        f = files[rng.randrange(len(files))]
        k += 1
        x = load(f)
        e = np.convolve(x ** 2, np.ones(960) / 960, "same")
        act = np.flatnonzero(e > np.percentile(e, 95) * 1e-3)
        if len(act) < FS:
            continue
        a = max(0, act[0] - int(0.3 * FS))
        x = x[a: a + int(seconds * FS)]
        if len(x) < seconds * FS * 0.75:
            continue
        x = without_rumble(np.pad(x, (0, max(0, int(seconds * FS) - len(x)))))
        out.append((f.stem, (x * 0.08 / (np.sqrt(np.mean(x ** 2)) + 1e-9)).astype(np.float32)))
    return out


def noises(count=6, seconds=4.0, seed=1):
    """Held-out recordings of the DNS Challenge Freesound part."""
    files = sorted(p for p in (DATA / "dns5_freesound").rglob("*.wav") if held_out(p))
    rng = random.Random(seed)
    out = []
    while len(out) < count:
        f = files[rng.randrange(len(files))]
        x = load(f)
        if len(x) < seconds * FS or np.sqrt(np.mean(x ** 2)) < 1e-4:
            continue
        a = rng.randrange(0, len(x) - int(seconds * FS) + 1)
        x = x[a: a + int(seconds * FS)]
        out.append((f.stem, x / (np.sqrt(np.mean(x ** 2)) + 1e-9)))
    return out


def coloured(n, slope_db_per_octave=-3.0, seed=0):
    rng = np.random.default_rng(seed)
    s = np.fft.rfft(rng.standard_normal(n))
    f = np.maximum(np.fft.rfftfreq(n, 1 / FS), 20.0)
    x = np.fft.irfft(s * (f / 1000.0) ** (slope_db_per_octave / 6.02), n)
    return (x / np.sqrt(np.mean(x ** 2))).astype(np.float32)


def mix(clean, noise, snr_db):
    act = clean[np.abs(clean) > 0]
    p = np.mean(clean ** 2)
    return (clean + noise[: len(clean)] * np.sqrt(p * 10 ** (-snr_db / 10))).astype(np.float32)
