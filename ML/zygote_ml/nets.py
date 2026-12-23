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


def tokens(low, edges=(64, 96, 128), widths=(4, 8, 8), high=8):
    """The frame is read in parts of the frequency axis: four bins wide up to 3 kHz, eight up to 6 kHz, and above it groups of
    the 40 bands. Returns (first bin, width) of the low parts and the bands of the high ones."""
    from .features import centres
    parts, at = [], 0
    for end, w in zip(edges, widths):
        while at < end:
            parts.append((at, w))
            at += w
    c = centres()
    above = [b for b in range(BANDS) if c[b] >= low * 46.875 - 200]
    groups = [list(map(int, g)) for g in torch.tensor(above).tensor_split(min(high, len(above)))]
    return parts, [g for g in groups if g]


class Grid(nn.Module):
    """Two paths through the plane of time and frequency (dual-path recurrent networks: Luo et al. 2020; in the frequency domain:
    Le et al. 2021). The frame is cut into parts; one small GRU, the same for every part, runs along time, a pair of them
    along the parts. The weights are few and stay in the first cache of a processor, so the same load allows several times more
    operations than wide layers. Input and output are those of VoiceNet.

    extra: channels of the lowest bins of a second version of the same recording (real, imaginary). The network that hears the result
    of the signal processing also hears the recording as it was, and may take from both: one more coefficient per bin for the
    second version, and a share for every band.

    look: frames every block looks ahead (a weighted sum over the coming frames at its entrance); what the network says then
    belongs to the frame blocks x look before the newest one, and `still` more."""
    LOW, ORDER = 128, 5

    def __init__(self, width=64, blocks=4, across=32, look=0, high=8, extra=0, order=5, still=AHEAD):
        super().__init__()
        d = width
        self.ORDER, self.aid = order, int(extra > 0)
        rows = 2 * (order + self.aid)
        self.parts, self.groups = tokens(self.LOW, high=high)
        k = len(self.parts) + len(self.groups)
        self.count, self.look, self.delay = k, look, still + blocks * look
        # What a part hears: real part, imaginary part and level of its bins and one neighbour on each side, now and one frame before, and the three measures of the bands nearby.
        self.channels = 3 + extra
        n = self.LOW * self.channels * 2 + FEATURES
        mask = torch.zeros(k, n)
        from .features import centres
        c = centres()
        for i, (a, w) in enumerate(self.parts):
            for t in range(2):
                for q in range(self.channels):
                    o = (t * self.channels + q) * self.LOW
                    mask[i, o + max(0, a - 1): o + min(self.LOW, a + w + 1)] = 1
            near = [b for b in range(BANDS) if (a - 2) * 46.875 <= c[b] <= (a + w + 1) * 46.875] or [min(range(BANDS), key=lambda b: abs(c[b] - (a + w / 2) * 46.875))]
            for b in near:
                mask[i, [2 * self.channels * self.LOW + m * BANDS + b for m in range(3)]] = 1
        for i, g in enumerate(self.groups):
            for b in range(max(0, g[0] - 1), min(BANDS, g[-1] + 2)):
                mask[len(self.parts) + i, [2 * self.channels * self.LOW + m * BANDS + b for m in range(3)]] = 1
        mask[:, -1] = 1
        self.register_buffer("mask", mask, persistent=False)
        self.enter = nn.Parameter(torch.randn(k, d, n) * mask[:, None] / mask.sum(1)[:, None, None].sqrt())
        self.offset = nn.Parameter(torch.zeros(k, d))
        self.norms = nn.ModuleList(nn.LayerNorm(d) for _ in range(2 * blocks))
        self.along = nn.ModuleList(nn.GRU(d, d, batch_first=True) for _ in range(blocks))
        self.after = nn.ModuleList(nn.Linear(d, d) for _ in range(blocks))
        self.over = nn.ModuleList(nn.GRU(d, across, batch_first=True, bidirectional=True) for _ in range(blocks))
        self.join = nn.ModuleList(nn.Linear(2 * across, d) for _ in range(blocks))
        if look:
            self.ahead = nn.ParameterList(nn.Parameter(torch.cat([torch.ones(1, d), torch.zeros(look, d)]) + 0.02 * torch.randn(look + 1, d)) for _ in range(blocks))
        self.last = nn.LayerNorm(d)
        self.wide = nn.Linear(d, 2 * d)
        w = max(q for _, q in self.parts)
        self.coefficients = nn.Parameter(torch.randn(len(self.parts), w * rows, 2 * d) * 0.02)
        self.shift = nn.Parameter(torch.zeros(len(self.parts), w * rows))
        # A gain per band, from the two parts nearest to it.
        middle = [(a + q / 2) * 46.875 for a, q in self.parts] + [sum(c[b] for b in g) / len(g) for g in self.groups]
        near = torch.tensor([sorted(range(k), key=lambda i: abs(middle[i] - c[b]))[:2] for b in range(BANDS)])
        for i, g in enumerate(self.groups):
            for b in g:
                near[b, 0], near[b, 1] = len(self.parts) + i, near[b, 1] if near[b, 0] == len(self.parts) + i else near[b, 0]
        self.register_buffer("near", near, persistent=False)
        self.gains = nn.Parameter(torch.randn(BANDS, 2, 2 * d) * 0.05)
        self.level = nn.Parameter(torch.ones(BANDS))
        if self.aid:
            self.shares = nn.Parameter(torch.randn(BANDS, 2, 2 * d) * 0.02)
            self.even = nn.Parameter(torch.full((BANDS,), 1.5))
        self.presence = nn.Linear(2 * d, 1)
        self.config = dict(kind="grid", width=width, blocks=blocks, across=across, look=look, high=high, extra=extra, order=order, still=still)

    def forward(self, x, low, state=None, keep=False):
        """x: batch x frames x 121; low: batch x channels x (1 +) frames x 128."""
        b, t = x.shape[:2]
        if low.shape[2] == t:
            low = torch.nn.functional.pad(low, (0, 0, 1, 0))
        flat = low.permute(0, 2, 1, 3).flatten(2)
        v = torch.cat([flat[:, 1:], flat[:, :-1], x], 2)
        k, d, n = self.enter.shape
        h = torch.nn.functional.linear(v, (self.enter * self.mask[:, None]).reshape(k * d, n), self.offset.reshape(-1)).reshape(b, t, k, d)
        out = []
        for i, (along, after, over, join) in enumerate(zip(self.along, self.after, self.over, self.join)):
            f, kept = self.look, None
            z = h
            if f:  # the coming frames are here already: this block answers f frames later than the one before it
                past = h.new_zeros(b, f, k, d) if state is None else state[i][1]
                long = torch.cat([past.to(h.dtype), h], 1)
                kept = long[:, -f:]
                z = sum(long[:, j: j + t] * self.ahead[i][j] for j in range(f + 1))
                h = long[:, :t]
            y = self.norms[2 * i](z).transpose(1, 2).reshape(b * k, t, d)
            y, s = along(y, None if state is None else state[i][0])
            out.append([s, kept] if f else [s])
            h = h + after(y).reshape(b, k, t, d).transpose(1, 2)
            y, _ = over(self.norms[2 * i + 1](h).reshape(b * t, k, d))
            h = h + join(y).reshape(b, t, k, d)
        h = torch.tanh(self.wide(self.last(h)))
        q = torch.einsum("btkd,kod->btko", h[:, :, : len(self.parts)], self.coefficients) + self.shift
        order = self.ORDER + self.aid
        w = q.shape[-1] // (2 * order)
        q = q.reshape(b, t, len(self.parts), 2 * order, w)
        q = torch.cat([q[:, :, i, :, :size] for i, (_, size) in enumerate(self.parts)], 3)  # batch x frames x 2 order x 128
        near = h[:, :, self.near]
        g = torch.sigmoid(torch.einsum("btjnd,jnd->btj", near, self.gains) + self.level)
        p = torch.sigmoid(self.presence(h.mean(2)))
        q = q.reshape(b, t, order, 2, self.LOW).permute(0, 2, 3, 1, 4)
        one = torch.sigmoid(torch.einsum("btjnd,jnd->btj", near, self.shares) + self.even) if self.aid else torch.ones_like(p)
        return (g, p, q, one, out) if keep else (g, p, q, one)


def build(config):
    c = dict(config)
    return {"band": BandNet, "voice": VoiceNet, "grid": Grid}[c.pop("kind")](**c)


def adopt(net, weights):
    """Takes the weights of another network of the same width; what it had not (more input channels, more blocks) begins at zero."""
    own = net.state_dict()
    for k, v in own.items():
        w = weights.get(k)
        if w is None:
            if k.startswith(("after.", "join.")):
                v.zero_()
        elif w.shape == v.shape:
            v.copy_(w)
        elif k == "enter" and w.shape[:2] == v.shape[:2]:
            a, b = (w.shape[2] - FEATURES) // (2 * net.LOW), net.channels
            v.zero_()
            for t in range(2):
                v[:, :, t * b * net.LOW: (t * b + min(a, b)) * net.LOW] = w[:, :, t * a * net.LOW: (t * a + min(a, b)) * net.LOW]
            v[:, :, -FEATURES:] = w[:, :, -FEATURES:]
        elif k in ("coefficients", "shift") and w.shape[1] < v.shape[1]:
            v.zero_()
            v[:, : w.shape[1]] = w
        else:
            raise ValueError(f"{k}: {tuple(w.shape)} does not fit {tuple(v.shape)}")
    net.load_state_dict(own)


def operations(net):
    """Multiplications per frame of a Grid in the plug-in."""
    d, k, a = net.enter.shape[1], net.count, net.over[0].hidden_size
    block = k * (3 * d * 2 * d + d * d + 2 * 3 * a * (a + d) + 2 * a * d)
    return int(len(net.along) * block + net.mask.sum().item() * d + k * 2 * d * d + net.LOW * (net.ORDER + net.aid) * 2 * 2 * d + BANDS * 4 * d * (1 + net.aid))


def count(net):
    return sum(p.numel() for p in net.parameters())
