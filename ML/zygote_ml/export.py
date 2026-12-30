"""Packs trained weights for the plug-in.

    python -m zygote_ml.export noise-grid-b          ML/runs/noise-grid-b/best.pt -> ML/exports/noise-grid-b.zrn
    python -m zygote_ml.export noise-grid-b+noise-grid-b2     the mean of the weights of two runs, of which the second went on with the first

Weights are stored as 16-bit floats. The file carries test frames with the results PyTorch computed for them, so the plug-in
checks itself before it uses a model, and tables that say which inputs every part of the network hears."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

import numpy as np
import torch

from . import nets
from .chain import Chain
from .features import BANDS, FEATURES, FS, HOP
from .mixer import Mixer
from .train import RUNS, hear, wants

ROOT = Path(__file__).resolve().parents[2]
MODELS = ROOT / "ML" / "exports"  # what ships is copied to Models/ by hand, after the validation


def fnv(data: bytes) -> int:
    h = 14695981039346656037
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def half(v) -> bytes:
    return v.detach().cpu().contiguous().half().numpy().astype("<f2").tobytes()


def whole(*v) -> bytes:
    return struct.pack(f"<{len(v)}i", *map(int, v))


def body(net, generation=4) -> bytes:
    """Structure and weights in the order in which Source/DSP/Neural/Network.cpp reads them."""
    s = net.state_dict()
    d, a, k = net.enter.shape[1], net.over[0].hidden_size, net.count
    out = bytearray(whole(d, len(net.along), a, net.look, net.plain, net.delay - net.look * (len(net.along) - net.plain) * net.pace, k, len(net.parts), net.channels, net.ORDER, net.aid, net.pace, net.tops, net.heights, net.phases, net.rotor, net.pitch, net.add, net.untouched, net.law, net.fine, *([net.guide] if generation >= 4 else [])))
    for i in range(k):
        n = net.heard[i]
        out += whole(len(n)) + np.array(n, "<u2").tobytes() + half(net.enter[i][:, : len(n)].T)
    out += half(net.offset)
    for i in range(len(net.along)):
        if net.look and i >= net.plain:
            out += half(net.ahead[i - net.plain])
        g, o = f"along.{i}.", f"over.{i}."
        out += half(s[f"norms.{2 * i}.weight"]) + half(s[f"norms.{2 * i}.bias"])
        out += half(s[g + "weight_ih_l0"]) + half(s[g + "weight_hh_l0"]) + half(s[g + "bias_ih_l0"]) + half(s[g + "bias_hh_l0"])
        out += half(s[f"after.{i}.weight"]) + half(s[f"after.{i}.bias"])
        out += half(s[f"norms.{2 * i + 1}.weight"]) + half(s[f"norms.{2 * i + 1}.bias"])
        out += half(torch.cat([s[o + "weight_ih_l0"], s[o + "weight_ih_l0_reverse"]])) + half(torch.cat([s[o + "bias_ih_l0"], s[o + "bias_ih_l0_reverse"]]))
        out += half(s[o + "weight_hh_l0"].T) + half(s[o + "bias_hh_l0"]) + half(s[o + "weight_hh_l0_reverse"].T) + half(s[o + "bias_hh_l0_reverse"])
        out += half(s[f"join.{i}.weight"]) + half(s[f"join.{i}.bias"])
    out += half(net.last.weight) + half(net.last.bias) + half(net.wide.weight) + half(net.wide.bias)
    taps = (net.ORDER + net.aid + net.add) * net.pace
    most = net.coefficients.shape[1] // (2 * taps)
    for i, (at, w) in enumerate(net.parts):
        rows = torch.arange(2 * taps)[:, None] * most + torch.arange(w)[None]
        out += whole(at, w) + half(net.coefficients[i, rows.ravel()].T) + half(net.shift[i, rows.ravel()])
    out += net.near.cpu().numpy().astype("<u2").tobytes() + half(net.gains) + half(net.level) + half(net.presence.weight[0]) + half(net.presence.bias)
    if net.aid:
        out += half(net.shares) + half(net.even)
    if net.untouched:
        out += half(net.spared) + half(net.sparing)
    if net.fine:
        out += half(net.lines) + half(net.lining)
    return bytes(out)


def load(name, rounded=True, file="best.pt"):
    runs = [torch.load(RUNS / n / file, map_location="cpu", weights_only=True) for n in name.split("+")]
    s = runs[-1]
    if len(runs) > 1:  # Wortsman et al. 2022: runs that began at the same place lie in one valley, and its middle is a good place
        s["mean"] = {k: sum(r["mean"][k].float() for r in runs) / len(runs) for k in s["mean"]}
        s["step"], s["spent"] = sum(r["step"] for r in runs), sum(r["spent"] for r in runs)
    net = nets.build(s["config"])
    net.load_state_dict({k: v.half().float() if rounded else v for k, v in nets.finished(s["mean"]).items()})
    return net.eval(), s


# The rooms every network of this version was trained in, voices and instruments alike (prepare.py).
ROOMS = "MOTUS, TH Koeln, HOMULA-RIR, Multi Room Transition, a conference room, Arni, OK5, TU Ilmenau, K-West (CC BY 4.0), Aachen AIR 1.4 (MIT), and computed ones"


@torch.no_grad()
def pack(name, count=48, to=None):
    net, s = load(name)
    last = name.split("+")[-1]
    run = json.loads((RUNS / last / "config.json").read_text())
    task, live = run["task"], bool(s.get("live"))
    signals = Mixer(task, "valid", torch.device("cpu"), 77).make(1, 192 * HOP)
    chain, guided = Chain("cpu", live), task in Mixer.GUIDED
    f, low = hear(chain.front, signals[0], *(() if guided else signals[2:]), beside=signals[2:] if guided else (), **wants(net))
    f = torch.cat([f, torch.full_like(f[:, :, :1], 0.0 if live else 1.0)], 2)
    g, p, q, share, rest, far = net(f, low)
    rest = torch.zeros_like(g) if rest is None else rest
    measured = RUNS / last / "benchmark.txt"  # what the finished network was measured to do in the plug-in; without it the plug-in says so
    benchmark = measured.read_text(encoding="utf-8").strip() if measured.exists() else ""
    d = json.dumps({"id": f"Z-{task.capitalize()}Net-{s.get('generation', 3)}{'L' if live else ('S' if net.look else 'B')}", "task": task, "version": s.get("generation", 3), "live": live, "architecture": net.config, "parameters": nets.count(net), "sampleRate": FS, "step": HOP,
                    "precision": "float16", "data": run["data"], "rooms": ROOMS, "steps": s["step"], "minutes": round(s["spent"] / 60, 1), "validation": round(s["best"], 5),
                    "licence": "AGPL-3.0, trained by the ZYGOTE REPAIR project", **({"mixed": s["mixed"]} if "mixed" in s else {}), **({"benchmark": benchmark} if benchmark else {})}, separators=(",", ":")).encode()
    out = bytearray((b"ZRN4" if s.get("generation", 3) >= 4 else b"ZRN3") + struct.pack("<i", len(d)) + d + struct.pack("<i", len(task)) + task.encode() + whole(live) + body(net, s.get("generation", 3)))
    weights = len(out)
    # Result t of the network is for the moment in which frame t + pace - 1 has come. The first frames of a stream have no answer yet.
    g, p, q, share, rest, far = (None if v is None else torch.nn.functional.pad(v, (0, 0, net.pace - 1, 0)) for v in (g, p, q, share, rest, far))
    out += whole(count)
    for t in range(count):
        for v in (f[0, t], low[0, :, t], g[0, t], p[0, t], q[0, :, :, t], *([share[0, t]] if net.aid else []), *([rest[0, t]] if net.untouched else []), *([far[0, t]] if net.fine else [])):
            out += v.numpy().astype("<f4").tobytes()
    out += struct.pack("<Q", fnv(bytes(out)))
    MODELS.mkdir(exist_ok=True)
    path = Path(to) if to else MODELS / f"{name}.zrn"
    path.write_bytes(out)
    print(f"{path.name}: {weights / 2 ** 20:.2f} MB of weights, {len(out) / 2 ** 20:.2f} MB, {nets.operations(net) / 1e6:.2f} M operations per step of {net.pace} frames, sha256 {hashlib.sha256(out).hexdigest()[:16]}")
    exact, _ = load(name, False)
    e = (exact(f, low)[2] - q[:, :, :, net.pace - 1:]).abs()
    print(f"16-bit weights against 32-bit: difference of a coefficient {float(e.mean()):.6f} in the mean, {float(e.max()):.5f} at most")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("names", nargs="+")
    for n in p.parse_args().names:
        pack(n)
