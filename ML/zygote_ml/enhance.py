"""Runs a trained network on whole recordings, the way the plug-in does."""
from __future__ import annotations

import torch

from . import nets
from .features import HOP, SIZE, Front
from .train import RUNS, deep_filter, late, lowest


def load(name, which="mean", device="cpu", file="best.pt"):
    s = torch.load(RUNS / name / file, map_location=device, weights_only=True)
    n = nets.build(s["config"])
    n.load_state_dict(s[which])
    return n.to(device).eval()


@torch.no_grad()
def enhance(net, x, ahead=nets.AHEAD, limit=0.0):
    """x: batch x samples at 48 kHz. limit: amplitude of the original that stays."""
    dev = next(net.parameters()).device
    front = Front(dev)
    n = x.shape[1]
    X = front.stft(torch.nn.functional.pad(x.to(dev), (0, SIZE + ahead * HOP)))
    f, _ = front.features(X)
    f = torch.cat([f, torch.full_like(f[:, :, :1], ahead / nets.AHEAD)], 2)
    past = late(X, ahead)
    if net.config["kind"] == "band":
        g, _, _ = net(f)
        Y = past * (g @ front.spread.T)
    else:
        L = nets.VoiceNet.LOW
        g, _, q, a = net(f, lowest(X, L, front.memory))
        Y = past * (g @ front.spread.T)
        Y = torch.cat([a * deep_filter(X, q, nets.VoiceNet.ORDER) + (1 - a) * Y[:, :, :L], Y[:, :, L:]], 2)
    Y = limit * past + (1 - limit) * Y
    return front.istft(Y, Y.shape[1] * HOP)[:, ahead * HOP:][:, :n].cpu()
