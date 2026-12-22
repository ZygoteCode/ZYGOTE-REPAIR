"""Runs settings of the plug-in engine over scenes and scores the results in parallel."""
from __future__ import annotations

import os
from concurrent.futures import ProcessPoolExecutor

import numpy as np

from . import metrics as ME
from .render import Job, render

NAMES = ("sisdr", "pesq", "estoi", "tail", "damage")
_pool = None


def pool(workers=int(os.environ.get("ZYREPAIR_WORKERS", "4"))):
    global _pool
    if _pool is None:
        os.environ["OPENBLAS_NUM_THREADS"] = "1"
        _pool = ProcessPoolExecutor(workers)
    return _pool


def measure(ref, y, base, fs, skip):
    """Improvements over the unprocessed signal: SI-SDR, PESQ, ESTOI; level change where the unwanted part dominates by
    6 dB; mean loss of the loud bins of the target."""
    ref, y, base = (np.asarray(a, np.float64) for a in (ref, y, base))
    if ref.ndim == 2:
        ref, y, base = ref[:, 0], y[:, 0], base[:, 0]
    e = lambda z: np.convolve(z ** 2, np.ones(fs // 50) / (fs // 50), "same")
    a = int(skip * fs)
    rest = e(base - ref)
    m = (rest > 4 * e(ref)) & (rest > rest.max() * 1e-5)
    m[:a] = False
    tail = float(ME.db(np.sum(y[m] ** 2) + 1e-12) - ME.db(np.sum(base[m] ** 2) + 1e-12)) if m.sum() > fs / 20 else float("nan")
    r, y, b = ref[a:], y[a:], base[a:]
    return (ME.si_sdr(r, y) - ME.si_sdr(r, b), ME.pesq_wb(r, y, fs) - ME.pesq_wb(r, b, fs), ME.estoi(r, y, fs) - ME.estoi(r, b, fs), tail, ME.speech_damage(r, y, fs))


def evaluate(scenes, variants, skip=1.0, threads=4, fs=48000):
    """variants: list of (sets, tune). Returns an array [variant][scene][metric] and the mean load per variant."""
    jobs = [Job(s.mix, sets=dict(v), tune=dict(t), report=True) for v, t in variants for s in scenes]
    out = render(jobs, threads)
    futures = [pool().submit(measure, s.target, out[i * len(scenes) + k][0], s.mix, fs, skip) for i in range(len(variants)) for k, s in enumerate(scenes)]
    r = np.array([f.result() for f in futures]).reshape(len(variants), len(scenes), len(NAMES))
    load = np.array([o[1]["load"] for o in out]).reshape(len(variants), len(scenes)).mean(1)
    return r, load


def parse(text):
    """'name=value,t.name=value' to (sets, tune)."""
    s, t = {}, {}
    for a in text.split(","):
        if a:
            k, v = a.split("=")
            (t if k.startswith("t.") else s)[k[2:] if k.startswith("t.") else k] = v
    return s, t
