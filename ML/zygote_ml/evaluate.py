"""Judges networks on fixed scenes with speakers, noises and rooms that never appear in training.

    python -m zygote_ml.evaluate noise noise-grid noise-voice-whisper [--count 40]

Prints for every run the mean gain in error (dB), PESQ and ESTOI against the untouched recording, and what is left of the scenes that hold
next to no defect: the error a network adds to a good recording. For De-Clip and De-Reverb "untouched" is what the signal processing made of it.
With --keep the figures of every scene go to ML/runs/<run>/judged.json."""
from __future__ import annotations

import argparse
import json
import math
import os
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")

import numpy as np
import torch

from . import nets
from .chain import LOW, Chain, cut_off, first_tap, intact, reach, unclipped
from .features import BANDS, HOP, SIZE
from .guard import RUNS
from .mixer import Mixer

SECONDS, SKIP = 8, 1


def judge(job):
    from pesq import pesq
    from pystoi import stoi
    from scipy.signal import resample_poly
    x, s, y = (v[SKIP * 48000:].astype(np.float64) for v in job)
    err = lambda v: 10 * np.log10(np.sum((v - s) ** 2) / np.sum(s ** 2) + 3e-4)  # below -35 dB nothing is heard: no better, no worse
    low = [resample_poly(v, 1, 3) for v in (x, s, y)]

    def p(a):
        try:
            return pesq(16000, low[1], a, "wb")
        except Exception:
            return float("nan")

    i = [stoi(low[1], a, 16000, extended=True) for a in (low[0], low[2])]
    return err(x) - err(y), p(low[2]) - p(low[0]), i[1] - i[0], err(y)


def answer(run, mix, more, dev):
    """The recordings after a network alone."""
    s = torch.load(RUNS / run / "best.pt", map_location=dev, weights_only=True)
    net = nets.build(s["config"]).to(dev).eval()
    net.load_state_dict(nets.finished(s["mean"]))
    guided = run.split("-")[0] in Mixer.GUIDED  # then what comes with the recording is no second version of it
    y = respond(net, Chain(dev, s.get("live", False)), mix, () if guided else more, run.startswith("clip") and s.get("generation", 2) >= 3, more if guided and getattr(net, "guide", 0) else ())
    if not run.startswith("clip"):
        return y
    cut = cut_off(mix, more[0])
    return unclipped(y, cut, more[0], intact(cut, more[0]) if s.get("generation", 2) >= 3 else None)  # the networks of 0.2 never change anything but what was cut off


def opened(p, seconds):
    """How far De-Clip lets its network change what was not cut off (DeClip::refine): it has to have said within the last seconds that something was bent. p: batch x steps."""
    out, held = [], torch.zeros_like(p[:, 0])
    up, down = 1 - math.exp(-seconds / 0.03), 1 - math.exp(-seconds / 2.0)
    for t in range(p.shape[1]):
        held = held + (p[:, t] - held) * torch.where(p[:, t] > held, up, down)
        x = ((held - 0.4) / 0.3).clamp(0, 1)
        out.append(x * x * (3 - 2 * x))
    return torch.stack(out, 1)


@torch.no_grad()
def respond(net, chain, mix, more=(), gated=False, beside=()):
    """What a network makes of recordings, sample for sample in their place. gated: see opened()."""
    from .train import hear, wants
    grid = isinstance(net, nets.Grid)
    delay, pace = (net.delay, net.pace) if grid else (nets.AHEAD, 1)
    order = net.ORDER
    rotor, inputs = (net.rotor, wants(net)) if grid else (0, {})
    before = reach(net) if grid else first_tap(delay, order) + order - 1
    out = []
    whole = -(-mix.shape[1] // HOP) + delay + 5  # frames; the network wants whole steps
    longer = (whole + -whole % pace) * HOP - mix.shape[1]
    for k in range(0, len(mix), 4):
        x = torch.nn.functional.pad(mix[k: k + 4], (0, longer))
        m = [torch.nn.functional.pad(v[k: k + 4], (0, longer)) for v in more]
        f, low = hear(chain.front, x, *m, **inputs, **(dict(beside=[torch.nn.functional.pad(v[k: k + 4], (0, longer)) for v in beside]) if beside else {}))
        f = torch.cat([f, torch.full_like(f[:, :, :1], 0.0 if chain.live else 1.0)], 2)
        g, sure, q, a, *rest = net(f, low if grid else low[:, :2])
        steps = f.shape[1]
        X = chain.frames(x, pace - 1, steps, before)
        other = chain.frames(m[0], pace - 1, steps, before) if m and grid else None  # those of version 0.1 hear one recording only
        if not grid:
            base = torch.zeros_like(q)
            base[:, delay, 0] = (g @ chain.front.spread.T)[:, :, :LOW]
            q = a.unsqueeze(1).unsqueeze(1) * q.reshape(*q.shape[:3], steps, LOW) + (1 - a.unsqueeze(1).unsqueeze(1)) * base
        Y = chain.apply(X, g, q, before, delay, other, None if other is None else a, rotor, net.add if grid else 0, *((rest[0], net.law, rest[1]) if grid else ()))
        if gated:
            first = X[:, (before - delay) * chain.every:][:, : Y.shape[1]]
            Y = first + opened(sure[:, :, 0], HOP / 48000).repeat_interleave(chain.every, 1)[:, :, None] * (Y - first)
        y = chain.sound(Y)
        o = SIZE - (pace - delay) * HOP
        out.append(y[:, o: o + mix.shape[1]])
    return torch.cat(out)


@torch.no_grad()
def scenes(task, count, dev, seed=77, live=False):
    """The same scenes for every network: made once and kept, so that the figures of different days, and of networks that learned from
    different mixtures, can be compared. To get others remove ML/cache/judged.*"""
    from .mixer import CACHE
    live = live and (CACHE / f"pairs.{task}-live.valid.json").exists()
    path = CACHE / f"judged.{task}{'-live' if live else ''}.{seed}.npy"
    x = np.load(path) if path.exists() else None
    if x is None or x.shape[1] < count:
        m = Mixer(task, "valid", dev, seed, live=live)
        parts = [m.make(4, SECONDS * 48000) for _ in range(max(80, count) // 4)]
        x = np.stack([(torch.cat(v) * 32767).round().clamp(-32767, 32767).short().cpu().numpy() for v in zip(*parts)])
        np.save(path, x)
    signals = [torch.from_numpy(v[:count]).to(dev).float() / 32767 for v in x]
    return signals[0], signals[1], signals[2:]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("task")
    p.add_argument("runs", nargs="+")
    p.add_argument("--count", type=int, default=40)
    p.add_argument("--keep", action="store_true")
    p.add_argument("--answered", default="", help="an empty file that is made when the graphics card is no longer needed")
    a = p.parse_args()
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    with torch.no_grad():
        mix, target, more = scenes(a.task, a.count, dev, live="-live" in a.runs[-1])
        answers = [answer(run, mix, more, dev).cpu().numpy() for run in a.runs]
    x, s, first = mix.cpu().numpy(), target.cpu().numpy(), (mix + more[-1] if a.task in Mixer.GUIDED else more[-1] if more else mix).cpu().numpy()
    del mix, target, more
    torch.cuda.empty_cache()
    if a.answered:  # the rest is work for the processor: the card is free for the next training
        Path(a.answered).touch()
    with ProcessPoolExecutor(5) as ex:
        for run, y in zip(a.runs, answers):
            r = np.array(list(ex.map(judge, [(x[k], s[k], y[k]) for k in range(len(x))])))
            good = 10 * np.log10(np.sum(s ** 2, 1) / (np.sum((first - s) ** 2, 1) + 1e-9)) > 30
            print("%-28s error %+6.2f dB (worst %+5.1f)  PESQ %+.3f  ESTOI %+.4f | %d good recordings keep an error of %.1f dB" % (run, r[:, 0].mean(), r[:, 0].min(), np.nanmean(r[:, 1]), r[:, 2].mean(), good.sum(), r[good, 3].mean() if good.any() else float("nan")), flush=True)
            if a.keep:
                (RUNS / run / "judged.json").write_text(json.dumps({"task": a.task, "scenes": r.tolist(), "mean": np.nanmean(r, 0).tolist()}))


if __name__ == "__main__":
    main()
