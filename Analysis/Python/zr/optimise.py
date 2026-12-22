"""Tunes the constants of a module against scenes with a known target: CMA-ES (Hansen & Ostermeier 2001, with the
recommended settings of Hansen's tutorial) over the ZR_TUNED constants of a tuning build. The result is a proposal; it
counts only after it has been confirmed on rooms, noises and speakers that were not used here."""
from __future__ import annotations

import json
import sys
import time
from pathlib import Path

import numpy as np

from .bench import evaluate


def low_priority():
    if sys.platform == "win32":
        import ctypes
        k = ctypes.windll.kernel32
        k.GetCurrentProcess.restype = ctypes.c_void_p
        k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x4000)  # below normal, inherited by the workers


class Space:
    """name -> (low, high, start, 'lin' | 'log' | 'int')"""

    def __init__(self, table):
        self.names = list(table)
        self.table = table
        self.start = np.array([self.to_unit(n, table[n][2]) for n in self.names])

    def to_unit(self, n, v):
        lo, hi, _, kind = self.table[n]
        return (np.log(v / lo) / np.log(hi / lo)) if kind == "log" else (v - lo) / (hi - lo)

    def values(self, u):
        out = {}
        for n, x in zip(self.names, np.clip(u, 0, 1)):
            lo, hi, _, kind = self.table[n]
            v = lo * (hi / lo) ** x if kind == "log" else lo + (hi - lo) * x
            out[n] = float(round(v)) if kind == "int" else float("%.4g" % v)
        return out


def optimise(scenes, space, objective, sets, path, generations=20, size=None, sigma=0.15, seed=1, skip=1.0, threads=4, log=print, low=True, run=None):
    """objective(array [scene][metric]) -> score, higher is better. run(variants) -> array [variant][scene][metric] replaces
    the usual measures; names that begin with "set:" are controls of the plug-in, the others internal constants."""
    if low:
        low_priority()
    measure = run or (lambda variants: evaluate(scenes, variants, skip, threads)[0])

    def variant(u):
        v = space.values(u)
        return dict(sets, **{k[4:]: x for k, x in v.items() if k.startswith("set:")}), {k: x for k, x in v.items() if not k.startswith("set:")}

    n = len(space.names)
    size = size or 4 + int(3 * np.log(n))
    mu = size // 2
    w = np.log(mu + 0.5) - np.log(np.arange(1, mu + 1))
    w /= w.sum()
    me = 1 / np.sum(w ** 2)
    cs, cc = (me + 2) / (n + me + 5), (4 + me / n) / (n + 4 + 2 * me / n)
    c1 = 2 / ((n + 1.3) ** 2 + me)
    cm = min(1 - c1, 2 * (me - 2 + 1 / me) / ((n + 2) ** 2 + me))
    ds = 1 + cs + 2 * max(0, np.sqrt((me - 1) / (n + 1)) - 1)
    chi = np.sqrt(n) * (1 - 1 / (4 * n) + 1 / (21 * n * n))
    rng = np.random.default_rng(seed)
    m, C, ps, pc = space.start.copy(), np.eye(n), np.zeros(n), np.zeros(n)
    path = Path(path)
    r = measure([variant(m)])
    best = (float(objective(r[0])), space.values(m), np.nanmean(r[0], 0).tolist())
    log("start %.4f %s" % (best[0], np.round(best[2], 3)))
    for g in range(generations):
        t = time.time()
        d, Bm = np.linalg.eigh(C)
        d = np.sqrt(np.maximum(d, 1e-12))
        z = rng.standard_normal((size, n))
        y = (z * d) @ Bm.T
        x = np.clip(m + sigma * y, 0, 1)
        candidates = list(x) + [m.copy()]
        r = measure([variant(a) for a in candidates])
        f = np.array([objective(a) for a in r])
        for i in np.argsort(-f)[:1]:
            if f[i] > best[0]:
                best = (float(f[i]), space.values(candidates[i]), np.nanmean(r[i], 0).tolist())
        o = np.argsort(-f[:size])[:mu]
        y = (x[o] - m) / sigma
        step = w @ y
        m = np.clip(m + sigma * step, 0, 1)
        ps = (1 - cs) * ps + np.sqrt(cs * (2 - cs) * me) * (Bm @ ((Bm.T @ step) / d))
        h = np.linalg.norm(ps) / np.sqrt(1 - (1 - cs) ** (2 * (g + 1))) < (1.4 + 2 / (n + 1)) * chi
        pc = (1 - cc) * pc + h * np.sqrt(cc * (2 - cc) * me) * step
        C = (1 - c1 - cm) * C + c1 * (np.outer(pc, pc) + (1 - h) * cc * (2 - cc) * C) + cm * (y.T * w) @ y
        sigma *= np.exp((cs / ds) * (np.linalg.norm(ps) / chi - 1))
        path.write_text(json.dumps({"generation": g + 1, "best": best[0], "values": best[1], "metrics": best[2], "mean": space.values(m), "mean_score": float(f[size]), "sigma": float(sigma)}, indent=1))
        log("gen %d best %.4f mean %.4f sigma %.3f %s  %.0f s" % (g + 1, best[0], f[size], sigma, np.round(best[2], 3), time.time() - t))
    return best
