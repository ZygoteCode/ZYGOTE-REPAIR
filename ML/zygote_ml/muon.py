"""Orthogonal steps for the matrices of a network (Muon: Jordan et al. 2024; scale of the steps: Liu et al. 2025).

A step of Adam is of low rank: a few directions of a matrix learn, the others hardly at all. Here every step is turned into the nearest
orthogonal matrix, so all directions learn equally fast. torch.optim.Muon takes one matrix after the other, which cost two thirds of
a training step for these networks with their many small matrices; here all matrices of one shape go through the card together, and the three
gates of a GRU, which PyTorch stores on top of each other, count as three matrices."""
from __future__ import annotations

import collections
import math

import torch


def orthogonal(g, steps=5):
    """g: count x rows x columns. Newton-Schulz iteration: every singular value goes to about one."""
    wide = g.shape[1] < g.shape[2]
    x = g if wide else g.transpose(1, 2)
    x = x / (x.flatten(1).norm(dim=1)[:, None, None] + 1e-12)
    for _ in range(steps):
        a = torch.bmm(x, x.transpose(1, 2))
        x = 3.4445 * x + torch.bmm(-4.7750 * a + 2.0315 * torch.bmm(a, a), x)
    return x if wide else x.transpose(1, 2)


class Muon(torch.optim.Optimizer):
    def __init__(self, named, lr, momentum=0.95, weight_decay=0.01):
        """named: (name, matrix) pairs."""
        named = list(named)
        super().__init__([p for _, p in named], dict(lr=lr, momentum=momentum, weight_decay=weight_decay))
        self.shapes = collections.OrderedDict()  # (rows, columns) of a single matrix: indices of the parameters, and how many matrices each holds
        for i, (n, p) in enumerate(named):
            gates = 3 if "weight_ih" in n or "weight_hh" in n else 1
            self.shapes.setdefault((p.shape[0] // gates, p.shape[1]), []).append((i, gates))

    @torch.no_grad()
    def step(self, closure=None):
        group = self.param_groups[0]
        lr, m, decay = group["lr"], group["momentum"], group["weight_decay"]
        params = group["params"]
        grads = [p.grad if p.grad is not None else torch.zeros_like(p) for p in params]
        for p in params:
            if "momentum" not in self.state[p]:
                self.state[p]["momentum"] = torch.zeros_like(p)
        kept = [self.state[p]["momentum"] for p in params]
        bad = getattr(self, "found_inf", None)  # 1 when the slopes overflowed (steps.py): the step counts for nothing then. It stays on the card
        if bad is not None:
            grads = [torch.where(bad > 0, k, g) for g, k in zip(grads, kept)]  # the momentum drawn towards itself stays what it is
            lr = lr * (1 - bad)
        torch._foreach_lerp_(kept, grads, 1 - m)
        ahead = torch._foreach_lerp(grads, kept, m)
        torch._foreach_mul_(params, 1 - lr * decay)
        for (rows, columns), which in self.shapes.items():
            u = orthogonal(torch.cat([ahead[i].reshape(gates, rows, columns) for i, gates in which]).float())
            u = u * (-lr * 0.2 * math.sqrt(max(rows, columns)))
            at = 0
            for i, gates in which:
                params[i].add_(u[at: at + gates].reshape(params[i].shape))
                at += gates
