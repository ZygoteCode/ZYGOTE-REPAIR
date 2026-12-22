"""Small networks whose weights are compiled into the plug-in: training on the processor and the C++ header."""
from __future__ import annotations

import time

import numpy as np
import torch


def auc(p, y):
    o = np.argsort(np.argsort(p))
    n = y.sum()
    return (o[y].sum() - n * (n - 1) / 2) / (n * (~y).sum())


def array(name, a):
    text = lambda x: ("%.5g" % x) + ("f" if any(c in "%.5g" % x for c in ".e") else ".0f")
    lines, line = [], "   "
    for p in map(text, np.asarray(a).ravel()):
        if len(line) + len(p) > 128:
            lines.append(line)
            line = "   "
        line += " " + p + ","
    lines.append(line.rstrip(","))
    return f"inline constexpr float {name}[{np.asarray(a).size}] {{\n" + "\n".join(lines) + "\n};\n"


def train(x, y, w, hidden, epochs=12, lr=5e-3, batch=2048, seed=1, smooth=0.01, noise=0.0):
    """Multilayer perceptron with tanh units and one output. x, y, w: training data and the weight of every row. Returns the
    layers [(W, b), ...] with the normalisation of the inputs folded into the first."""
    torch.manual_seed(seed)
    torch.set_num_threads(1)
    x, y, w = (torch.tensor(np.asarray(v, np.float32)) for v in (x, y, w))
    mean, scale = x.mean(0), x.std(0) + 1e-3
    x = (x - mean) / scale
    sizes = [x.shape[1], *hidden, 1]
    layers = torch.nn.ModuleList(torch.nn.Linear(a, b) for a, b in zip(sizes, sizes[1:]))

    def net(v):
        for l in layers[:-1]:
            v = torch.tanh(l(v))
        return layers[-1](v)[:, 0]
    opt = torch.optim.AdamW(layers.parameters(), lr, weight_decay=1e-3)
    steps = epochs * (len(x) // batch)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, lr, total_steps=steps + 1)
    begin = time.time()
    for _ in range(epochs):
        for i in torch.randperm(len(x)).split(batch)[: len(x) // batch]:
            v = x[i] + noise * torch.randn(len(i), x.shape[1]) if noise else x[i]
            l = torch.nn.functional.binary_cross_entropy_with_logits(net(v), y[i] * (1 - 2 * smooth) + smooth, weight=w[i])
            opt.zero_grad()
            l.backward()
            opt.step()
            sched.step()
    out = [(l.weight.detach().numpy().copy(), l.bias.detach().numpy().copy()) for l in layers]
    a, b = out[0]
    out[0] = (a / scale.numpy(), b - (a / scale.numpy()) @ mean.numpy())
    print(f"{steps} steps, {time.time() - begin:.0f} s, {sum(p.numel() for p in layers.parameters())} weights", flush=True)
    return out


def run(layers, x):
    """Log-odds."""
    for a, b in layers[:-1]:
        x = np.tanh(x @ a.T + b)
    return (x @ layers[-1][0].T + layers[-1][1])[:, 0]
