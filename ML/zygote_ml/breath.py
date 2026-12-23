"""Z-BreathNet: breath or not, for every frame of the plug-in's own voice analysis. A few thousand weights, trained in
a minute on the processor, evaluated once per frame (5.3 ms).

    python -m zygote_ml.breath data      frames of voices with real breaths and other noises placed in the pauses
    python -m zygote_ml.breath train     two versions: without future frames, and with 21 ms of them; writes the header

Voices: VCTK (CC BY 4.0). Breaths and other noises: Freesound recordings of the DNS challenge (CC0), one tenth of the
files kept for tests. Figures on PTDB-TUG speakers come from scripts outside this module."""
from __future__ import annotations

import sys
import time
from pathlib import Path

import numpy as np
import torch
from scipy.signal import fftconvolve

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Analysis" / "Python"))
from zr import defects as D, material as M, scenes as SC  # noqa: E402
from zr.render import Job, render  # noqa: E402

FS, HOP = 48000, 256
STORE = M.DATA / "breath_frames.npz"
HEADER = ROOT / "Source" / "DSP" / "Modules" / "BreathModel.h"
INPUTS, INNER, HIDDEN = 37, 16, 32
OFFSETS = (-46, -34, -24, -16, -11, -7, -4, -2, 0)
PAST = -min(OFFSETS)


def features(f):
    """[frames, 37] from the analysis frames; the same lines are in BreathModel::describe()."""
    c = lambda v, lo, hi, k: np.clip(v, lo, hi) / k
    head = [c(f["level"] - f["speech"], -60, 20, 20), c(f["snr"], 0, 60, 20), f["voicing"], f["sibilance"], f["flatness"],
            np.log2(np.maximum(f["centroid"], 50) / 2000), f["partials"] / 8, c(f["onset"], -20, 40, 10), f["active"]]
    band = c(f["band"] - f["level"][:, None], -60, 10, 20)
    over = c(f["band"] - f["floor"], 0, 50, 20)
    return np.concatenate([np.stack(head, 1), band, over], 1).astype(np.float32)


def other_noises(rng, held_out, count):
    files = [p for part in ("dns5_freesound", "dns5_freesound_1") for p in sorted((M.DATA / part).rglob("*.wav")) if "breath" not in p.name and M.held_out(p) == held_out]
    out = []
    while len(out) < count:
        x = M.load(files[int(rng.integers(len(files)))])
        n = int(rng.uniform(0.08, 0.7) * FS)
        if len(x) < 2 * n:
            continue
        a = int(rng.integers(len(x) - n))
        s = x[a:a + n] * np.minimum(1, np.minimum(np.arange(n), np.arange(n)[::-1]) / (0.01 * FS))
        r = D.rms(s)
        if r > 1e-5:
            out.append((s / r).astype(np.float32))
    return out


def scenes(voices, rng, held_out):
    out = []
    noises = other_noises(rng, held_out, len(voices))
    for (n, x), s in zip(voices, noises):
        b, l = D.breaths(x, rng, 3, (-34, -8), held_out=held_out)
        ref = D.active_rms(x)
        y = x + b
        seg = D.speech_segments(x)
        gaps = [(p[1], q[0]) for p, q in zip(seg, seg[1:]) if q[0] - p[1] > len(s) + 960]
        gaps = [g for g in gaps if not any(a < g[1] and a + m > g[0] for a, m in l["events"])]
        other = None
        if gaps and rng.random() < 0.7:
            a, e = gaps[int(rng.integers(len(gaps)))]
            p = int(rng.integers(a, e - len(s)))
            y[p:p + len(s)] += s * ref * 10 ** (rng.uniform(-35, -12) / 20)
            other = (p, len(s))
        # Six in ten stand in a room: its tail after every word sounds like a breath, and is none.
        t60 = float(np.exp(rng.uniform(np.log(0.2), np.log(2.2)))) if rng.random() < 0.6 else 0.0
        if t60 and rng.random() < 0.3:
            h, _ = SC.response("motus", int(rng.integers(1000)), rng, 1)
            y, t60 = fftconvolve(y, h[0])[: len(y)], 1.0
        elif t60:
            y = D.room(y, rng, t60=t60, drr_db=float(rng.uniform(-6, 10)), early_ms=50.0)[0]
        ref = D.active_rms(y)
        room = M.coloured(len(x), float(rng.uniform(-6, 0)), int(rng.integers(1 << 30)))
        y = y + room / D.rms(room) * ref * 10 ** (rng.uniform(-68, -32) / 20)
        # microphone and level: a tilt of up to 3 dB per octave
        X = np.fft.rfft(y)
        f = np.maximum(np.fft.rfftfreq(len(y), 1 / FS), 60)
        y = np.fft.irfft(X * (f / 1000) ** (rng.uniform(-3, 3) / 6.02), len(y))
        if rng.random() < 0.3:  # calls, old files, encoders
            y = D.narrowed(y, 3400 * 5 ** rng.random())
        y *= 0.06 / D.active_rms(y)
        out.append(((y * 10 ** (rng.uniform(-14, 6) / 20)).astype(np.float32), l["events"], other, t60))
    return out


def label(frames, events, other, t60=0.0):
    """1 breath, 0 voice or room, 2 consonant or another noise, -1 unknown (audible in a pause, but part of the recording)."""
    n = len(frames["voicing"])
    centre = (np.arange(n) + 1) * HOP - 2 * HOP + HOP // 2
    voiced = (frames["voicing"] > 0.5) & (frames["active"] > 0.5)
    k = np.arange(n)
    before = np.maximum.accumulate(np.where(voiced, k, -10000))
    after = np.minimum.accumulate(np.where(voiced, k, 10 ** 6)[::-1])[::-1]
    inside = after - before < 34
    consonant = inside & ~voiced & (frames["level"] > frames["speech"] - 28)
    y = np.where(inside | voiced | (frames["snr"] < 6), 0, -1)
    y[consonant] = 2  # not a breath either, but the case that matters
    # Irregular voice next to a pause, which the pitch analysis misses: tonal, or too loud for a breath of the recording.
    over = frames["level"] - frames["speech"]
    y[(y == -1) & (((over > -26) & (frames["flatness"] < 0.2)) | (over > -13))] = 2
    if other:
        y[(centre > other[0] - 256) & (centre < other[0] + other[1] + 256)] = 2
    if t60:  # what follows a word is the room
        y[(y == -1) & ((k - before) * HOP / FS < 0.6 * t60)] = 2
    for a, m in events:
        y[(centre > a - 512) & (centre < a + m + 512 + 0.5 * t60 * FS)] = -1
        y[(centre > a + 0.08 * m) & (centre < a + 0.9 * m)] = 1
    y[:60] = -1
    return y


def tsp(count, seconds):
    """Sentences of the TSP speakers, joined with pauses."""
    rng = np.random.default_rng(5)
    folders = sorted({p.parent for p in (M.DATA / "tsp").rglob("*.wav")})
    out = []
    for d in folders[:count]:
        files = sorted(d.glob("*.wav"))
        x = []
        while sum(map(len, x)) < seconds * FS:
            x += [M.load(files[int(rng.integers(len(files)))]), np.zeros(int(rng.uniform(0.15, 0.6) * FS), np.float32)]
        x = np.concatenate(x)[: int(seconds * FS)]
        out.append((d.name, (x * 0.08 / (np.sqrt(np.mean(x ** 2)) + 1e-9)).astype(np.float32)))
    return out


def part(job):
    """One share of the clips: (features, labels, clip number). Runs in a worker process."""
    voices, held_out, seed, first = job
    s = scenes(voices, np.random.default_rng(seed), held_out)
    out = render([Job(y, report=True, frames=True) for y, *_ in s], 1)
    X = [features(r["frames"]) for _, r in out]
    Y = [label(r["frames"], *about) for (_, *about), (_, r) in zip(s, out)]
    return np.concatenate(X), np.concatenate(Y), np.concatenate([np.full(len(y), first + i) for i, y in enumerate(Y)])


def make(workers=2):
    from concurrent.futures import ProcessPoolExecutor
    t = time.time()
    speakers = SC.vctk(104, 9.0, seed=71)
    speakers = tsp(20, 9.0) + speakers  # the TSP speakers go into training
    store = {}
    with ProcessPoolExecutor(workers) as pool:
        for name, voices in {"train": speakers[:-16] * 8, "valid": speakers[-16:] * 2}.items():
            jobs = [(voices[i:i + 8], name == "valid", 1000 + i, i) for i in range(0, len(voices), 8)]
            X, Y, C = (np.concatenate(v) for v in zip(*pool.map(part, jobs)))
            store.update({name + "_x": X, name + "_y": Y.astype(np.int8), name + "_c": C.astype(np.int32)})
            print(f"{name}: {len(voices)} clips, {len(Y)} frames, breath {np.mean(Y == 1):.3f}, consonants and noises {np.mean(Y == 2):.3f}, voice and room {np.mean(Y == 0):.3f}, {time.time() - t:.0f} s", flush=True)
    np.savez_compressed(STORE, **store)


class Net(torch.nn.Module):
    def __init__(self, offsets):
        super().__init__()
        self.offsets = offsets
        self.frame = torch.nn.Linear(INPUTS, INNER)
        self.join = torch.nn.Linear(INNER * len(offsets), HIDDEN)
        self.last = torch.nn.Linear(HIDDEN, 1)

    def forward(self, x, index):
        e = torch.tanh(self.frame(torch.stack([x[index + o] for o in self.offsets], 1)))
        return self.last(torch.tanh(self.join(e.flatten(1))))[:, 0]


def auc(p, y):
    o = np.argsort(np.argsort(p))
    n = y.sum()
    return (o[y].sum() - n * (n - 1) / 2) / (n * (~y).sum())


def train(future, epochs=14, seed=1):
    torch.manual_seed(seed)
    torch.set_num_threads(1)  # small steps: several threads only wait for each other on a busy machine
    d = np.load(STORE)
    offsets = OFFSETS + ((2, 4) if future else ())
    data = {}
    for n in ("train", "valid"):
        x, y, c = (d[f"{n}_{k}"] for k in "xyc")
        k = np.arange(len(y))
        ok = (y >= 0) & (k >= PAST) & (k + 4 < len(y))
        ok[ok] = (c[np.maximum(k[ok] - PAST, 0)] == c[k[ok]]) & (c[np.minimum(k[ok] + 4, len(y) - 1)] == c[k[ok]])
        data[n] = (torch.tensor(x), torch.tensor((y == 1).astype(np.float32)), torch.tensor(k[ok]), torch.tensor(y == 2))
    net = Net(offsets)
    mean, scale = data["train"][0].mean(0), data["train"][0].std(0) + 1e-3
    norm = lambda x: (x - mean) / scale
    x, y, index, hard = data["train"]
    x = norm(x)
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    steps = epochs * (len(index) // 2048)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, 6e-3, total_steps=steps + 1)
    # Breaths, consonants and the rest count one, one and a half and a half.
    count = lambda m: float(m.sum())
    b, h = y[index] == 1, hard[index]
    w = torch.where(y == 1, 1.0 / count(b), torch.where(hard, 1.5 / count(h), 0.5 / count(~b & ~h))) * len(index) / 3
    begin = time.time()
    for e in range(epochs):
        for b in torch.randperm(len(index)).split(2048)[: len(index) // 2048]:
            i = index[b]
            l = torch.nn.functional.binary_cross_entropy_with_logits(net(x, i), y[i] * 0.98 + 0.01, weight=w[i])
            opt.zero_grad()
            l.backward()
            opt.step()
            sched.step()
    print(f"{steps} steps, {time.time() - begin:.0f} s", flush=True)
    vx, vy, vi, vh = data["valid"]
    with torch.no_grad():
        p = torch.sigmoid(net(norm(vx), vi)).numpy()
    t, h = vy[vi].numpy() > 0.5, vh[vi].numpy()
    print("against consonants and noises: AUC %.4f, false at 0.5: %.1f %%, at 0.8: %.1f %%" % (auc(np.r_[p[t], p[h]], np.r_[np.ones(t.sum()), np.zeros(h.sum())] > 0), 100 * np.mean(p[h] > .5), 100 * np.mean(p[h] > .8)))
    print("future %d frames: AUC %.4f | breath frames found at 1 %% / 3 %% false: %.1f %% / %.1f %% | at 0.5: found %.1f %%, false %.2f %% | %d weights" % (
        4 if future else 0, auc(p, t), 100 * np.mean(p[t] > np.quantile(p[~t], .99)), 100 * np.mean(p[t] > np.quantile(p[~t], .97)), 100 * np.mean(p[t] > .5), 100 * np.mean(p[~t] > .5), sum(q.numel() for q in net.parameters())))
    # the normalisation goes into the first layer
    w = net.frame.weight.detach() / scale
    b = net.frame.bias.detach() - w @ mean
    return offsets, [(w.numpy(), b.numpy())] + [(l.weight.detach().numpy(), l.bias.detach().numpy()) for l in (net.join, net.last)]


def header(models):
    from .tiny import array
    out = ["#pragma once\n", "// Written by ML/zygote_ml/breath.py. Weights of Z-BreathNet, trained by this project on VCTK voices (CC BY 4.0) with",
           "// breaths and noises from Freesound (CC0). Layers: 37 values of a frame -> 16, frames side by side -> 32 -> 1.\n", "namespace zygote::repair::breathmodel", "{",
           f"inline constexpr int kInputs = {INPUTS}, kInner = {INNER}, kHidden = {HIDDEN};\n"]
    for tag, (offsets, layers) in models.items():
        out.append(f"inline constexpr int k{tag}Offsets[{len(offsets)}] {{ {', '.join(map(str, offsets))} }};")
        for n, (w, b) in zip(("Frame", "Join", "Last"), layers):
            out += [array(f"k{tag}{n}", w), array(f"k{tag}{n}Bias", b)]
    out.append("} // namespace zygote::repair::breathmodel\n")
    HEADER.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(HEADER.name, "%.0f KB" % (HEADER.stat().st_size / 1024))


if __name__ == "__main__":
    if sys.argv[1] == "data":
        make()
    else:
        header({"Now": train(False), "Ahead": train(True)})
