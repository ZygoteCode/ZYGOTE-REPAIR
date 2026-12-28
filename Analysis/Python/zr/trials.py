"""Recordings for the figures of the single modules: speakers, noises and rooms that were used neither for tuning nor for
training. Eight per module, always the same ones."""
from __future__ import annotations

import numpy as np

from . import defects as D
from . import material as M
from . import metrics as ME
from . import scenes as SC

FS = M.FS


def make(module, count, seed=404):
    """(mix, target, side or None, info) on speakers and material that were not used for tuning."""
    r = np.random.default_rng(seed)
    if module == "reverb":
        return [(s.mix, s.target, None, {"tag": s.tag}) for s in SC.reverberant("ace", count, 6.0, seed=3, speakers="ptdb", dying=0.05)]
    out = []
    voices = M.speech(count * (4 if module in ("breath", "plosive") else 1), 6.0, seed)
    others = M.speech(count, 6.0, seed + 1) if module == "bleed" else []
    for i, (n, x) in enumerate(voices):
        if len(out) == count:
            break
        side, info = None, {"tag": n}
        ref = D.active_rms(x)
        if module == "noise":
            a, p = D.recorded_noise(len(x), r) if i % 2 else D.noise(len(x), r)
            snr = (5, 15, 25)[i % 3]
            y = x + a / D.rms(a) * ref * 10 ** (-snr / 20)
            info["snr"] = snr
        elif module == "click":
            a, _ = D.clicks(len(x), r, 2.0, ("digital", "vinyl")[i % 2], 0.4)
            y = x + a
        elif module == "mouth":
            a, _ = D.mouth(x, r, 3.0)
            y = x + a
        elif module == "crackle":
            a, _ = D.crackle(len(x), r, 80.0, ref * 0.25)
            y = x + a
        elif module == "hum":
            f = (50.0, 60.0)[i % 2]
            a, _ = D.hum(len(x), r, f)
            y = x + a / D.rms(a) * ref * 10 ** (-(10, 25)[i // 2 % 2] / 20)
            info["f0"] = f
        elif module == "clip":
            lo, hi, want = 0.0, float(np.abs(x).max()), (6, 12)[i % 2]
            for _ in range(40):
                t = 0.5 * (lo + hi)
                e = np.sum((x - np.clip(x, -t, t)) ** 2)
                lo, hi = (t, hi) if 10 * np.log10(np.sum(x ** 2) / (e + 1e-30)) < want else (lo, t)
            y = np.clip(x, -t, t)
            info["level"] = t
        elif module == "ess":
            a, l = D.sibilance(x, 9.0)
            y = x + a
        elif module == "plosive":
            a, l = D.plosives(x, r, 4)
            y = x + a
        elif module == "breath":
            a, l = D.breaths(x, r, 3, (-24, -10))
            y = x + a
        elif module == "wind":
            a, _ = D.wind(len(x), r)
            y = x + a / D.rms(a) * ref * 10 ** (-(-5, 5, 15)[i % 3] / 20)
        elif module == "bleed":
            side = others[i][1]
            a, _ = D.bleed(x, side, r, (-6, -15)[i % 2])
            y = x + a
        if np.sum((y - x)[int(0.75 * FS):] ** 2) < 1e-9:
            continue  # no room for the defect in this recording, or all of it in the part that score() leaves out
        out.append((np.asarray(y, np.float32), x.astype(np.float32), side, info))
    return out


def score(mix, target, y, fs=FS, skip=0.75):
    a = int(skip * fs)
    t, m, y = (np.asarray(v, np.float64)[a:] for v in (target, mix, y))
    fit = lambda v: v * np.dot(v, t) / (np.dot(v, v) + 1e-12)
    err = lambda v: 10 * np.log10(np.sum(t ** 2) / (np.sum((fit(v) - t) ** 2) + 1e-12))
    # Inside: error left where the defect is, against the defect. Outside: error added where there is none, against the voice.
    d = m - t
    e = np.convolve(d ** 2, np.ones(240) / 240, "same")
    on = np.convolve((e > e.max() * 1e-4).astype(float), np.ones(480), "same") > 0.5
    r = fit(y) - t
    db = lambda v: 10 * np.log10(v + 1e-20)
    inside = db(np.sum(r[on] ** 2)) - db(np.sum(d[on] ** 2))
    outside = db(np.sum(r[~on] ** 2)) - db(np.sum(t[~on] ** 2)) if (~on).sum() > fs // 10 else float("nan")
    # The same inside figure where the voice is silent: what a listener hears of a click in a pause.
    v = np.convolve(t ** 2, np.ones(960) / 960, "same")
    pause = on & (v < v.max() * 10 ** -3.5)
    alone = db(np.sum(r[pause] ** 2)) - db(np.sum(d[pause] ** 2)) if pause.sum() > 480 else float("nan")
    return [err(y) - err(m), ME.pesq_wb(t, y, fs) - ME.pesq_wb(t, m, fs), ME.estoi(t, y, fs) - ME.estoi(t, m, fs), inside, outside, alone]


def clean_score(x, y, fs=FS):
    a = int(0.75 * fs)
    x, y = np.asarray(x, np.float64)[a:], np.asarray(y, np.float64)[a:]
    y = y * np.dot(y, x) / (np.dot(y, y) + 1e-12)
    return float(10 * np.log10(np.sum(x ** 2) / (np.sum((y - x) ** 2) + 1e-12)))
