"""Network architectures. Layers are limited to what the plug-in's own engine computes (Source/DSP/Neural)."""
from __future__ import annotations

import torch
import torch.nn as nn

from .features import BANDS
from .features import FEATURES as MEASURES

FEATURES = MEASURES + 1  # the last one says how far the output lies behind the newest frame: 0 (now) or 1 (two frames)
AHEAD = 2


class Groups(nn.Module):
    """Parallel GRUs of 128 units whose outputs are shuffled between the layers. Wider single layers would need some
    twenty times more GPU calls per step (measured on the RTX 2060), and more multiplications in the plug-in."""

    def __init__(self, groups, layers, units=128):
        super().__init__()
        self.groups, self.units = groups, units
        self.cells = nn.ModuleList(nn.ModuleList(nn.GRU(units, units, batch_first=True) for _ in range(groups)) for _ in range(layers))

    def forward(self, x, state=None):
        """state: layers x groups list of 1 x batch x units, or None."""
        out = []
        for l, layer in enumerate(self.cells):
            y, s = zip(*(g(p, None if state is None else state[l][i]) for i, (g, p) in enumerate(zip(layer, x.chunk(self.groups, 2)))))
            out.append(list(s))
            y = torch.cat(y, 2)
            if self.groups > 1:
                y = y.reshape(*y.shape[:2], self.groups, self.units).transpose(2, 3).reshape(y.shape)
            x = x + y
        return x, out


class BandNet(nn.Module):
    """Small real-time network: 121 features per frame in, 40 band gains and a presence value out."""

    def __init__(self, groups=2, layers=2, inputs=FEATURES, bands=BANDS):
        super().__init__()
        w = 128 * groups
        self.enter = nn.Linear(inputs, w)
        self.core = Groups(groups, layers)
        self.gains = nn.Linear(w, bands)
        self.presence = nn.Linear(w, 1)
        self.config = dict(kind="band", groups=groups, layers=layers, inputs=inputs, bands=bands)

    def forward(self, x, state=None):
        h, state = self.core(torch.tanh(self.enter(x)), state)
        return torch.sigmoid(self.gains(h)), torch.sigmoid(self.presence(h)), state


class VoiceNet(nn.Module):
    """Larger network: the band gains, then for every bin below 6 kHz a short complex filter over the last five frames
    (deep filtering: Mack & Habets 2020, Schroeter et al. 2022), which restores what a gain per band cannot. The same weights
    serve two latencies: the output belongs to the newest frame, or to the one 10.7 ms before it."""
    LOW, ORDER = 128, 5

    def __init__(self, groups=3, layers=3, channels=24):
        super().__init__()
        c, w = channels, 128 * groups
        self.enter = nn.Linear(FEATURES, w)
        self.c1 = nn.Conv2d(2, c, (2, 5), (1, 2))
        self.c2 = nn.Conv2d(c, c, (1, 5), (1, 2), (0, 2))
        self.c3 = nn.Conv2d(c, c, (1, 3), (1, 2), (0, 1))
        self.low = nn.Linear(c * 16, w)
        self.core = Groups(groups, layers)
        self.gains = nn.Linear(w, BANDS)
        self.presence = nn.Linear(w, 1)
        self.fine = Groups(2, 1)
        self.narrow = nn.Linear(w, 256)
        self.coefficients = nn.Linear(256, self.LOW * self.ORDER * 2 // 4)
        self.expand = nn.ConvTranspose2d(self.ORDER * 2 + c, self.ORDER * 2, (1, 4), (1, 2), (0, 1))
        self.last = nn.ConvTranspose2d(self.ORDER * 2 + c, self.ORDER * 2, (1, 4), (1, 2), (0, 1))
        self.alpha = nn.Linear(256, 1)
        self.config = dict(kind="voice", groups=groups, layers=layers, channels=channels)

    def forward(self, x, low, state=None, keep=False):
        """x: batch x frames x 121; low: batch x 2 x frames x 128, the lowest bins divided by their running level; one frame
        more in front of it when the sound goes on from an earlier piece. keep: returns the state as well."""
        import torch.nn.functional as F
        e1 = torch.relu(self.c1(F.pad(low, (2, 2, 1 - (low.shape[2] - x.shape[1]), 0))))  # 64
        e2 = torch.relu(self.c2(e1))                          # 32
        e3 = torch.relu(self.c3(e2))                          # 16
        b, c, t, f = e3.shape
        h = torch.tanh(self.enter(x) + self.low(e3.permute(0, 2, 1, 3).reshape(b, t, -1)))
        h, first = self.core(h, None if state is None else state[0])
        g, p = torch.sigmoid(self.gains(h)), torch.sigmoid(self.presence(h))
        d, second = self.fine(torch.tanh(self.narrow(h)), None if state is None else state[1])
        q = self.coefficients(d).reshape(b, t, self.ORDER * 2, self.LOW // 4).permute(0, 2, 1, 3)  # 32 wide
        q = torch.tanh(self.expand(torch.cat([q, e2], 1)))
        q = torch.tanh(self.last(torch.cat([q, e1], 1)))
        out = g, p, q.reshape(b, self.ORDER, 2, t, self.LOW), torch.sigmoid(self.alpha(d))
        return (*out, (first, second)) if keep else out


def build(config):
    c = dict(config)
    return {"band": BandNet, "voice": VoiceNet}[c.pop("kind")](**c)


def count(net):
    return sum(p.numel() for p in net.parameters())
