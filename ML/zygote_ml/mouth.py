"""Z-MouthNet: does a 2.7 ms frame belong to a mouth click? The inputs are written by the plug-in's own detector
(--tune moDump=1), so training and plug-in cannot differ.

    python -m zygote_ml.mouth data|train

Voices: VCTK (CC BY 4.0), TSP (BSD-style). Clicks: made here, and short transients cut from Freesound recordings (CC0). The
generator of the comparisons (Analysis/Python/zr/defects.py) is a different one on purpose: it is used for tests only."""
from __future__ import annotations

import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Analysis" / "Python"))
from zr import defects as D, material as M, scenes as SC  # noqa: E402
from zr.render import Job, render  # noqa: E402

from . import tiny  # noqa: E402
from .breath import tsp  # noqa: E402

FS, INPUTS = 48000, 117
STORE = M.DATA / "mouth_frames.npz"
HEADER = ROOT / "Source" / "DSP" / "Modules" / "MouthModel.h"


def transients(rng, count):
    """The sharpest 1 - 8 ms of recordings of taps, mouse and key clicks, cutlery and the like, high-passed."""
    names = ("mouse", "keyboard", "typing", "tap", "click", "cutlery", "dishes", "door", "clap", "scissors", "coin", "lock", "munching", "water", "chew", "writing", "zipper")
    files = [p for part in ("dns5_freesound", "dns5_freesound_1") for p in sorted((M.DATA / part).rglob("*.wav")) if any(n in p.name.lower() for n in names) and not M.held_out(p)]
    out = []
    while len(out) < count and files:
        x = M.load(files[int(rng.integers(len(files)))])
        x = sosfilt(butter(2, float(rng.uniform(700, 2500)), "high", fs=FS, output="sos"), x)
        e = np.convolve(x ** 2, np.ones(48) / 48, "same")
        for _ in range(3):
            p = int(np.argmax(e))
            m = int(rng.uniform(1e-3, 8e-3) * FS)
            a = p - int(rng.uniform(5e-5, 1e-3) * FS)
            if a > 0 and a + m < len(x) and e[p] > 30 * np.median(e):
                c = x[a: a + m] * np.exp(-np.arange(m) / (m * rng.uniform(0.15, 0.6)))
                c *= np.minimum(1, np.minimum(np.arange(m) / 5, np.arange(m)[::-1] / 10))
                out.append(c / (np.abs(c).max() + 1e-9))
            e[max(0, p - 4800): p + 4800] = 0
    return out


def one(rng, library):
    """One click, peak 1."""
    kind = rng.random()
    if library and kind < 0.35:
        return library[int(rng.integers(len(library)))]
    m = int(rng.uniform(1.5e-3, 1.2e-2) * FS)
    t = np.arange(m) / FS
    if kind < 0.75:
        s = np.zeros(m)
        for _ in range(int(rng.integers(1, 5))):
            f = 900 * 2 ** rng.uniform(0, 3.8)
            late = rng.uniform(0, 6e-4) * (rng.random() < 0.4)
            u = np.maximum(0, t - late)
            s += rng.uniform(0.2, 1) * np.sin(2 * np.pi * f * u + rng.uniform(0, 6.28)) * np.exp(-u / 10 ** rng.uniform(-3.7, -2.55)) * (t >= late)
        s += rng.uniform(0, 0.6) * (rng.random() < 0.7) * rng.standard_normal(m) * np.exp(-t / 10 ** rng.uniform(-3.7, -2.7))
    else:
        f = 1200 * 2 ** rng.uniform(0, 3.0)
        s = sosfilt(butter(1, [f * 0.6, min(f * 1.7, 22000)], "band", fs=FS, output="sos"), rng.standard_normal(m + 200))[200:]
        c, w = rng.uniform(1e-4, 1.5e-3), 10 ** rng.uniform(-3.9, -2.8)
        s = s * np.where(t < c, np.exp(-0.5 * ((t - c) / (0.4 * c)) ** 2), np.exp(-(t - c) / w))
    s = s * np.minimum(1, t / 10 ** rng.uniform(-4.6, -3.5)) * np.minimum(1, np.arange(m)[::-1] / 12)
    return s / (np.abs(s).max() + 1e-9)


def clicks(x, rng, library, per_second):
    n = len(x)
    seg = D.speech_segments(x)
    borders = [b for p in seg for b in p]
    ref = D.active_rms(x) * 4
    y = np.zeros(n)
    for _ in range(int(rng.poisson(per_second * n / FS))):
        p = int(borders[int(rng.integers(len(borders)))] + rng.uniform(-0.1, 0.07) * FS) if borders and rng.random() < 0.55 else int(rng.integers(n))
        a = ref * 10 ** (rng.uniform(-46, -6) / 20)
        for _ in range(int(rng.choice([1, 1, 2, 3, 4]))):
            s = one(rng, library) * a * rng.uniform(0.25, 1)
            if 0 <= p < n - len(s):
                y[p: p + len(s)] += s
            p += int(10 ** rng.uniform(-3, -1.5) * FS)
    return y


def part(job):
    voices, seed = job
    rng = np.random.default_rng(seed)
    high = butter(3, 1100, "high", fs=FS, output="sos")
    clips = []
    library = transients(rng, 60)
    for _, x in voices:
        room = M.coloured(len(x), float(rng.uniform(-6, 0)), int(rng.integers(1 << 30)))
        x = x + room / D.rms(room) * D.active_rms(x) * 10 ** (-rng.uniform(42, 72) / 20)
        # Other microphones: a tilt of up to 3 dB per octave.
        X = np.fft.rfft(x)
        f = np.maximum(np.fft.rfftfreq(len(x), 1 / FS), 60)
        x = np.fft.irfft(X * (f / 1000) ** (rng.uniform(-3, 3) / 6.02), len(x)) * 10 ** (rng.uniform(-14, 4) / 20)
        a = clicks(x, rng, library, 5.0)
        clips.append((x.astype(np.float32), a))
    out = render([Job((x + a).astype(np.float32), sets=dict(mouthOn=1, quality=int(rng.integers(3))), tune=dict(moDump=1), report=True, dump=INPUTS + 1) for x, a in clips], 1)
    R, L = [], []
    for (x, a), (_, r) in zip(clips, out):
        d = r["dump"]
        t = d[:, 0].astype(int)
        energy = lambda v: np.r_[0, np.cumsum(sosfiltfilt(high, v) ** 2)]
        ok = (t > 24000) & (t < len(x) - 200)
        d, t = d[ok], t[ok]
        e, v = (c[t + 52] - c[t - 52] for c in (energy(a), energy(x)))
        q = 10 * np.log10((e + 1e-14) / (v + 1e-14))
        label = np.where((q > 0) & (e > 1e-10), 1, np.where(q < -14, 0, -1))
        keep = (label == 1) | ((label == 0) & (rng.random(len(d)) < 0.6))
        R.append(d[keep, 1:].astype(np.float16))
        L.append(label[keep].astype(np.int8))
    return np.concatenate(R), np.concatenate(L)


def make(workers=4):
    t = time.time()
    voices = tsp(20, 6.0) + SC.vctk(100, 6.0, seed=72)
    store = {}
    with ProcessPoolExecutor(workers) as pool:
        for name, v in {"train": voices[:-16] * 2, "valid": voices[-16:]}.items():
            jobs = [(v[i:i + 8], (2000 if name == "train" else 9000) + i) for i in range(0, len(v), 8)]
            X, Y = (np.concatenate(a) for a in zip(*pool.map(part, jobs)))
            store.update({name + "_x": X, name + "_y": Y})
            print(f"{name}: {len(v)} clips, {len(Y)} frames, clicks {np.mean(Y == 1):.3f}, {time.time() - t:.0f} s", flush=True)
    np.savez(STORE, **store)


def main():
    d = np.load(STORE)
    x, y = d["train_x"].astype(np.float32), d["train_y"] == 1
    w = np.where(y, 0.5 / y.mean(), 0.5 / (~y).mean()) ** 0.5
    layers = tiny.train(x, y, w, (24, 12))
    v, t = d["valid_x"].astype(np.float32), d["valid_y"] == 1
    p = tiny.run(layers, v)
    q = np.sort(p[~t])
    at = lambda f: q[int(len(q) * (1 - f)) - 1]
    print("AUC %.4f | found at 1 / 0.3 / 0.1 %% false frames: %.1f / %.1f / %.1f %% | thresholds %.2f / %.2f / %.2f" % (
        tiny.auc(p, t), *(100 * np.mean(p[t] > at(f)) for f in (.01, .003, .001)), *(at(f) for f in (.01, .003, .001))))
    out = ["#pragma once\n", "// Written by ML/zygote_ml/mouth.py. Weights of Z-MouthNet, trained by this project on VCTK (CC BY 4.0) and TSP voices with",
           "// synthetic mouth clicks. 117 inputs, 24 and 12 units, one output (log-odds).\n", "namespace zygote::repair::mouthmodel", "{"]
    for n, (a, b) in zip(("First", "Second", "Last"), layers):
        out += [tiny.array(f"k{n}", a), tiny.array(f"k{n}Bias", b)]
    HEADER.write_text("\n".join(out + ["} // namespace zygote::repair::mouthmodel\n"]), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    make() if sys.argv[1] == "data" else main()
