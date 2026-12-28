"""Z-WhereNet: where are the clicks of a mouth? One answer every 0.67 ms. The network only says where; what the voice was like there an interpolation of the
samples knows better than any network (Source/DSP/Modules/MouthDeClick.cpp, restore).

    python -m zygote_ml.where train                               five minutes on the graphics card, writes ML/runs/where-Where.pt and where-Live.pt
    python -m zygote_ml.where train --minutes 10 --steps 100000 --take     the same beside those that are in use: a new one takes their place, also in the header, only if it is better
    python -m zygote_ml.where header                              Source/DSP/Modules/MouthWhere.h

What it hears: the levels of twelve bands in frames of 2.7 ms, against the loudest moment of the last seconds. Five layers of 32 units look 83 ms back in all; the answer
is for the frame 14 frames before the newest one, in Live 8. (Four layers with 30 ms could not know that the spike comes after the closure of a T, nor that the pulses of a
rough voice return.)

Voices bring clicks of their own, and nobody has marked them. A frame that stands 8 dB above everything between 2.5 and 14 ms on both sides may be one: it teaches
nothing. The release of a T, a K or a P is the same spike, but the consonant goes on behind it: these frames count four times as `no click`. The small detector
of 0.1 took many of them for clicks, and lowering a frame hid that; rebuilding the samples does not. The same goes for the pulses of a creaking voice at the end of
a sentence: they stand alone, too, but the lows jump with them, and those of a click do not."""
from __future__ import annotations

import argparse
import math
import time
from pathlib import Path

import numpy as np
import torch

from .mixer import FS, Mixer, convolve
from .tiny import array

ROOT = Path(__file__).resolve().parents[2]
RUNS = ROOT / "ML" / "runs"
SIZE, HOP, BANDS = 128, 32, 12
EDGES = (1050, 1500, 2100, 2800, 3600, 4600, 5800, 7200, 9000, 11500, 15000, 20000)
KERNEL, DILATIONS, UNITS = 5, (1, 2, 4, 8, 16), 32
AHEAD = {"Live": 8, "Where": 14}  # frames between the newest one and the one it judges
RELEASE = 5.0  # dB per second at which the loudest moment is forgotten


def edges():
    """As MouthDeClick::prepare at 48 kHz: eleven bands from 1 kHz, and 300 Hz to 1 kHz."""
    e = [min(max(round(min(f, 0.47 * FS) * SIZE / FS), 2), SIZE // 2) for f in EDGES]
    for i in range(1, len(e)):
        e[i] = max(e[i], min(e[i - 1] + 1, SIZE // 2))
    low = max(1, round(300 * SIZE / FS))
    return [*zip(e, e[1:]), (low, max(low + 1, e[0]))]


class Levels:
    def __init__(self, device):
        self.window = torch.sin(math.pi * (torch.arange(SIZE, device=device) + 0.5) / SIZE)
        self.gather = torch.zeros(SIZE // 2 + 1, BANDS, device=device)
        for b, (lo, hi) in enumerate(edges()):
            self.gather[lo:hi, b] = 1

    def power(self, x):
        """batch x frames x bands; frame f holds the samples from f * 32 on."""
        X = torch.fft.rfft(x.unfold(1, SIZE, HOP) * self.window)
        return (X.real ** 2 + X.imag ** 2) @ self.gather * 4 / SIZE ** 2 + 1e-12

    def __call__(self, x):
        P = self.power(x)
        dB = 10 * torch.log10(P)
        whole = 10 * torch.log10(P.sum(2))
        t = torch.arange(whole.shape[1], device=x.device) * RELEASE * HOP / FS
        loud = torch.clamp(torch.cummax(whole + t, 1).values - t, min=-90)
        return ((dB - loud[:, :, None]) / 20).clamp(-4, 1), P


class Where(torch.nn.Module):
    def __init__(self):
        super().__init__()
        sizes = [BANDS] + [UNITS] * len(DILATIONS)
        self.layers = torch.nn.ModuleList(torch.nn.Conv1d(a, b, KERNEL, dilation=d) for a, b, d in zip(sizes, sizes[1:], DILATIONS))
        self.last = torch.nn.Conv1d(UNITS, 1, 1)

    def forward(self, x):
        """batch x frames x bands -> log-odds, one per frame; frames before the first count as the quietest."""
        y = x.transpose(1, 2)
        for i, l in enumerate(self.layers):
            y = torch.nn.functional.pad(y, (l.dilation[0] * (KERNEL - 1), 0), value=-4.0 if i == 0 else 0.0)
            y = torch.relu(l(y))
        return self.last(y)[:, 0]


def loudest(d, lo, hi):
    """Of every frame the loudest one between lo and hi frames after it. d: batch x frames."""
    return torch.nn.functional.max_pool1d(torch.nn.functional.pad(d[:, None], (0, hi), value=-120.0)[:, :, lo:], hi - lo + 1, 1)[:, 0, : d.shape[1]]


def scene(m, levels, b, n):
    """(what is heard, frames with a click 1, without 0, unknown -1, weight of every frame)."""
    s = m.voice(b, n, 0.2, 0.03)
    c = m.clicks(s, n) * (1 - m.chance(0.15, b))
    h, _ = m.responses(b)
    room = m.chance(0.4, b) > 0
    direct = h.clone()
    direct[:, 48 + 144:] = 0  # what a room makes of a click later than 3 ms is no click any more
    s, whole, c = torch.where(room, convolve(s, h), s), torch.where(room, convolve(c, h), c), torch.where(room, convolve(c, direct), c)
    back = m.sounds(b, n) * 10 ** (-m.u(24, 66, b, 1) / 20) * m.chance(0.7, b) * s.pow(2).mean(1, keepdim=True).sqrt() * 1.6
    s = s + back
    x = s + whole
    g = 10 ** (m.u(-50, -6, b, 1) / 20) / x.abs().amax(1, keepdim=True).clamp(min=1e-5)
    seen, P = levels(x * g)
    high = lambda v: levels.power(v)[:, :, :11].sum(2) - 11e-12
    e, v = high(c * g), high(s * g)
    q = 10 * torch.log10((e + 1e-13) / (v + 1e-13))
    label = torch.where((q > -2) & (e > 3e-11), 1.0, torch.where(q < -14, 0.0, -1.0))
    # Clicks the voices brought along, the releases of consonants, and the pulses of a creaking voice.
    d, body = 10 * torch.log10(v + 1e-12), 10 * torch.log10(levels.power(s * g)[:, :, 11])
    ahead, behind = loudest(d, 4, 21), loudest(d.flip(1), 4, 21).flip(1)
    loud = d > d.amax(1, keepdim=True) - 60
    alone = (label == 0) & loud & (d > ahead + 8) & (d > behind + 8)
    pulse = alone & (body > d - 3) & (body > torch.minimum(loudest(body, 4, 9), loudest(body.flip(1), 4, 9).flip(1)) + 4)
    onset = (label == 0) & loud & (d > behind + 12) & (d <= ahead + 8)
    return seen, torch.where(alone & ~pulse, -1.0, label), 1 + 3 * (onset | pulse).float()


def train(a):
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    torch.manual_seed(a.seed)
    levels, m, v = Levels(dev), Mixer("mouth", "train", dev, 5 + a.seed, ahead=True), Mixer("mouth", "valid", dev, 77)
    nets = {name: (Where().to(dev), ahead) for name, ahead in AHEAD.items()}  # both learn from the same scenes: making them takes the time
    opts = {k: torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-4) for k, (net, _) in nets.items()}
    n = 4 * FS
    skip = 130  # frames in which it has not heard enough yet
    held = []
    with torch.no_grad():
        for _ in range(6):
            held.append(scene(v, levels, 16, n))

    def loss(z, label, weight, late):
        z, label, weight = z[:, late + skip:], label[:, skip: label.shape[1] - late], weight[:, skip: weight.shape[1] - late]
        yes, no = (label == 1).float(), (label == 0).float() * weight
        w = yes / yes.sum().clamp(min=1) * 0.5 + no / no.sum().clamp(min=1) * 0.5
        # Without a click it has to be sure: what is wrong with little doubt counts most.
        p = torch.sigmoid(z)
        return (w * torch.nn.functional.binary_cross_entropy_with_logits(z, yes, reduction="none") * (1 + 4 * no.sign() * p)).sum()

    t0, step = time.time(), 0
    while (gone := (time.time() - t0) / (60 * a.minutes)) < 1 and step < a.steps:
        gone = max(gone, step / a.steps)
        for opt in opts.values():
            opt.param_groups[0]["lr"] = 3e-3 * min(1, (step + 1) / 50) * (0.02 + 0.98 * 0.5 * (1 + math.cos(math.pi * gone)))
        with torch.no_grad():
            x, label, weight = scene(m, levels, a.batch, n)
        for _ in range(3):
            i = torch.randperm(len(x), device=dev)[: max(4, 2 * len(x) // 3)]
            for k, (net, late) in nets.items():
                l = loss(net(x[i]), label[i], weight[i], late)
                opts[k].zero_grad()
                l.backward()
                torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
                opts[k].step()
        step += 1
        m.renew()
        if step % 200 == 0 or step == a.steps:
            print(f"step {step} {time.time() - t0:.0f} s  {figures(*nets['Where'], held, skip)}", flush=True)
    RUNS.mkdir(exist_ok=True)
    taken = 0
    for k, (net, late) in nets.items():
        new, path = figures(net, late, held, skip), RUNS / f"where-{k}{a.tag}.pt"
        print(f"{k}: {new} {sum(p.numel() for p in net.parameters())} weights", flush=True)
        if a.take:
            s = torch.load(path, map_location=dev, weights_only=True)
            old = Where().to(dev)
            old.load_state_dict(s["net"])
            now = figures(old, s["ahead"], held, skip)
            good = new.found[1e-3] > now.found[1e-3] + 0.5 and new.found[3e-4] >= now.found[3e-4] and new.releases[1e-3] <= now.releases[1e-3] + 0.3
            print(f"{k}, in use: {now}\n{k}: {'the new one is taken' if good else 'the one in use stays'}", flush=True)
            if not good:
                continue
            path.replace(path.with_name(f"where-{k}{a.tag}-before.pt"))
            taken += 1
        torch.save({"net": net.state_dict(), "ahead": late}, path)
    if taken:
        header()


class Figures(str):
    """The text, and the numbers in it: share of the clicks found and of the releases taken for one, %, by the share of frames that are wrong."""
    found, releases = {}, {}


@torch.no_grad()
def figures(net, late, held, skip):
    z, y, w = (torch.cat(v) for v in zip(*[(net(x)[:, late + skip:].flatten(), l[:, skip: l.shape[1] - late].flatten(), q[:, skip: q.shape[1] - late].flatten()) for x, l, q in held]))
    yes, no, onset = z[y == 1], z[y == 0], z[(y == 0) & (w > 1)]
    at = no.sort().values
    out, found, releases = [], {}, {}
    for f in (3e-3, 1e-3, 3e-4):
        t = at[int(len(at) * (1 - f))]
        found[f], releases[f] = 100 * float((yes > t).float().mean()), 100 * float((onset > t).float().mean())
        out.append(f"{1000 * f:g} in 1000 wrong: found {found[f]:.1f} % (at {float(t):.1f}; releases {releases[f]:.1f} %)")
    text = Figures(" | ".join(out))
    text.found, text.releases = found, releases
    return text


def header():
    out = ["#pragma once\n", "// Written by ML/zygote_ml/where.py. Weights of Z-WhereNet, trained by this project; voices and sounds: docs/datasets/dataset_registry.md.",
           f"// {BANDS} levels in, {len(DILATIONS)} layers of {UNITS} units over {KERNEL} frames, one output (log-odds).\n", "namespace zygote::repair::mouthwhere", "{",
           f"inline constexpr int kUnits = {UNITS}, kKernel = {KERNEL}, kLayers = {len(DILATIONS)};", f"inline constexpr int kDilation[{len(DILATIONS)}] {{ {', '.join(map(str, DILATIONS))} }};"]
    for name in AHEAD:
        s = torch.load(RUNS / f"where-{name}.pt", map_location="cpu", weights_only=True)
        out.append(f"inline constexpr int k{name}Ahead = {s['ahead']};")
        for i in range(len(DILATIONS)):  # units x kernel (oldest frame first) x inputs
            out += [array(f"k{name}{i}", s["net"][f"layers.{i}.weight"].permute(0, 2, 1).numpy()), array(f"k{name}{i}Bias", s["net"][f"layers.{i}.bias"].numpy())]
        out += [array(f"k{name}Last", s["net"]["last.weight"].numpy()), array(f"k{name}LastBias", s["net"]["last.bias"].numpy())]
    (ROOT / "Source" / "DSP" / "Modules" / "MouthWhere.h").write_text("\n".join(out + ["} // namespace zygote::repair::mouthwhere\n"]), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("what", choices=["train", "header"])
    p.add_argument("--tag", default="")
    p.add_argument("--minutes", type=float, default=5)
    p.add_argument("--steps", type=int, default=2000)
    p.add_argument("--batch", type=int, default=24)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--take", action="store_true")
    a = p.parse_args()
    train(a) if a.what == "train" else header()
