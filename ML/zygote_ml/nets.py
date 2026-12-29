"""Network architectures. Layers are limited to what the plug-in's own engine computes (Source/DSP/Neural)."""
from __future__ import annotations

import torch
import torch.nn as nn

from .features import BANDS, FINE, PITCHES, SPREAD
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


def normal(layer, x):
    """Layer normalisation in the precision of x: automatic mixed precision would go through 32 bits and back every time."""
    with torch.autocast(x.device.type, enabled=False):
        return torch.nn.functional.layer_norm(x, layer.normalized_shape, layer.weight.to(x.dtype), layer.bias.to(x.dtype), layer.eps)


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

    pace: frames per step. With 2 the network thinks once for two frames, which are 10.7 ms, and answers for both: half the
    operations, or a larger network for the same.

    look: steps every block looks ahead (a weighted sum over the coming ones at its entrance), but the first `plain` blocks. What the
    network says then belongs to the frame (blocks - plain) x look x pace before the newest one, and `still` more. A network that got
    its first blocks from another one (adopt) and new ones that look ahead begins with exactly what that one knew.

    tops: only so many blocks work on the parts above the filter (6 kHz) as well; 0: all of them. Up there two are enough, and what the
    highs hold cannot disturb the later decisions about the voice. Where the later blocks look ahead, the highs wait for them.

    untouched: one more value per band, the share of the recording that passes as it came. A filter whose coefficients come out of a network is never
    exactly `take the frame as it is`: on recordings that were good already every network left an error 23 to 25 dB below the voice, however long
    it had been trained. Now that error is multiplied by what is not passed.

    fine: for networks that answer at least eight frames late (Studio). The parts below 750 Hz also hear the fine view of the lows (features.py), and give a gain for every one of its
    64 lines, 11.7 Hz apart, besides the filter over five frames; and for every bin how much the answer of the lines counts. Five frames hold a fundamental and the wind beside it
    in one bin; the seventeen of the lines do not (chain.py, Lines). A longer filter with free coefficients was tried first and not learned: sixteen complex numbers per bin have
    to be right to a hundredth, a gain between 0 and 1 does not.

    law: what the gain of a band lets through below -10 dB falls three times as fast (chain.py).

    guide: the lows also hear how loud two other signals are in every bin (features.py), which tell where the unwanted source sounds: the side-chain of De-Bleed, and what its filter has taken
    out already. The filter takes what follows linearly from the side-chain; of a guitar beside a singer that is 5 dB, because its pick-up hears every string in another way than the
    microphone does. (As a second version to choose from, like in De-Clip, the untouched microphone did harm: every per cent of it that a network took brought bleed back.)"""
    LOW, ORDER = 128, 5
    DEEP = 4  # parts below 750 Hz, four bins each

    def __init__(self, width=64, blocks=4, across=32, look=0, high=8, extra=0, order=5, still=AHEAD, pace=1, plain=0, heights=0, tops=0, phases=0, rotor=0, pitch=0, add=0, untouched=0, law=0, fine=0, guide=0):
        super().__init__()
        d = width
        self.ORDER, self.aid = order, int(extra > 0)
        self.add = add  # beside filtering the frames it may add something of its own to every low bin (chain.py)
        rows = 2 * (order + self.aid + add) * pace
        self.pace = pace
        self.parts, self.groups = tokens(self.LOW, high=high)
        k = len(self.parts) + len(self.groups)
        self.count, self.look, self.plain, self.delay = k, look, plain, still + (blocks - plain) * look * pace
        self.tops = tops or blocks
        self.wait = (blocks - max(plain, self.tops)) * look  # steps between what the last block says and what the highs say
        # What a part hears: real part, imaginary part and level of its bins and one neighbour on each side, in the frames of this step
        # (the newest first) and in the one before them, and the three measures of the bands nearby in the frames of the step.
        # phases: instead of real and imaginary part how far a bin has turned since the frame before, and against the bin below it
        # (train.py, turned). rotor: the filter turns with the voice (chain.py).
        self.heights, self.phases, self.rotor = heights, phases, rotor
        self.names = (["turn, real", "turn, imaginary", "level", "below, real", "below, imaginary"] if phases else ["real", "imaginary", "level"]) + ["height"] * heights + list(range(extra)) + ["guide", "taken"] * guide
        self.guide = guide
        self.channels = len(self.names)
        times = pace + 1
        base = self.LOW * self.channels * times
        self.pitch = pitch  # every part also hears the picture of the pitch (features.py)
        n = base + pace * 3 * BANDS + pitch * PITCHES + fine * FINE + 1
        self.fine, self.law = fine, law
        if fine and self.delay < 8:
            raise ValueError("the fine view of the lows needs eight coming frames")
        mask = torch.zeros(k, n)
        from .features import centres
        c = centres()
        for i, (a, w) in enumerate(self.parts):
            for t in range(times):
                for q in range(self.channels):
                    o = (t * self.channels + q) * self.LOW
                    mask[i, o + max(0, a - 1): o + min(self.LOW, a + w + 1)] = 1
            near = [b for b in range(BANDS) if (a - 2) * 46.875 <= c[b] <= (a + w + 1) * 46.875] or [min(range(BANDS), key=lambda b: abs(c[b] - (a + w / 2) * 46.875))]
            for b in near:
                mask[i, [base + m * BANDS + b for m in range(3 * pace)]] = 1
        for i, g in enumerate(self.groups):
            for b in range(max(0, g[0] - 1), min(BANDS, g[-1] + 2)):
                mask[len(self.parts) + i, [base + m * BANDS + b for m in range(3 * pace)]] = 1
        at = base + pace * 3 * BANDS
        mask[:, at: at + pitch * PITCHES] = 1
        mask[:, -1] = 1
        if fine:
            for i in range(self.DEEP):
                a, w = self.parts[i]
                mask[i, at + pitch * PITCHES + max(0, SPREAD * (a - 1)): at + pitch * PITCHES + min(FINE, SPREAD * (a + w + 1))] = 1
        # Only the inputs a part hears have weights; shorter lists are filled up with places that stay at zero.
        self.heard = [torch.nonzero(m)[:, 0].tolist() for m in mask]
        most = max(map(len, self.heard))
        self.register_buffer("source", torch.tensor([h + [0] * (most - len(h)) for h in self.heard]), persistent=False)
        self.register_buffer("mask", torch.tensor([[1.0] * len(h) + [0.0] * (most - len(h)) for h in self.heard]), persistent=False)
        self.enter = nn.Parameter(torch.randn(k, d, most) * self.mask[:, None] / self.mask.sum(1)[:, None, None].sqrt())
        self.offset = nn.Parameter(torch.zeros(k, d))
        self.norms = nn.ModuleList(nn.LayerNorm(d) for _ in range(2 * blocks))
        self.along = nn.ModuleList(nn.GRU(d, d) for _ in range(blocks))
        self.after = nn.ModuleList(nn.Linear(d, d) for _ in range(blocks))
        self.over = nn.ModuleList(nn.GRU(d, across, bidirectional=True) for _ in range(blocks))
        self.join = nn.ModuleList(nn.Linear(2 * across, d) for _ in range(blocks))
        if look:
            self.ahead = nn.ParameterList(nn.Parameter(torch.cat([torch.ones(1, d), torch.zeros(look, d)]) + 0.02 * torch.randn(look + 1, d)) for _ in range(blocks - plain))
        self.last = nn.LayerNorm(d)
        self.wide = nn.Linear(d, 2 * d)
        w = max(q for _, q in self.parts)
        self.coefficients = nn.Parameter(torch.randn(len(self.parts), w * rows, 2 * d) * 0.02)
        self.shift = nn.Parameter(torch.zeros(len(self.parts), w * rows))
        if fine:  # of every low part: the gains of its 16 lines, and how much they count in its four bins
            self.lines = nn.Parameter(torch.randn(self.DEEP, 20 * pace, 2 * d) * 0.02)
            self.lining = nn.Parameter(torch.tensor([1.0] * 16 + [-1.5] * 4).repeat(self.DEEP, pace))
        # A gain per band, from the two parts nearest to it.
        middle = [(a + q / 2) * 46.875 for a, q in self.parts] + [sum(c[b] for b in g) / len(g) for g in self.groups]
        near = torch.tensor([sorted(range(k), key=lambda i: abs(middle[i] - c[b]))[:2] for b in range(BANDS)])
        for i, g in enumerate(self.groups):
            for b in g:
                near[b, 0], near[b, 1] = len(self.parts) + i, near[b, 1] if near[b, 0] == len(self.parts) + i else near[b, 0]
        self.register_buffer("near", near, persistent=False)
        self.gains = nn.Parameter(torch.randn(BANDS * pace, 2, 2 * d) * 0.05)
        self.level = nn.Parameter(torch.ones(BANDS * pace))
        if self.aid:
            self.shares = nn.Parameter(torch.randn(BANDS * pace, 2, 2 * d) * 0.02)
            self.even = nn.Parameter(torch.full((BANDS * pace,), 2.5))  # at first nearly everything from the first version, which the signal processing has been through
        self.untouched = untouched
        if untouched:
            self.spared = nn.Parameter(torch.randn(BANDS * pace, 2, 2 * d) * 0.02)
            self.sparing = nn.Parameter(torch.full((BANDS * pace,), -2.0))
        self.presence = nn.Linear(2 * d, 1)
        self.config = dict(kind="grid", width=width, blocks=blocks, across=across, look=look, high=high, extra=extra, order=order, still=still, pace=pace, plain=plain, heights=heights, tops=tops, phases=phases, rotor=rotor, pitch=pitch, add=add, untouched=untouched, law=law, fine=fine, guide=guide)

    def forward(self, x, low, state=None, keep=False):
        """x: batch x frames x 121; low: batch x channels x (1 +) frames x 128. Results per frame; with a pace of 2 the first of them is
        for the moment in which the second frame has come, and so on: the last one for the moment after the frames of x."""
        b, whole, r = *x.shape[:2], self.pace
        t = whole // r
        if low.shape[2] == whole:
            low = torch.nn.functional.pad(low, (0, 0, 1, 0))
        # Frames come first, then recordings and parts: the GRUs along time then read the memory as it lies.
        flat = low.permute(2, 0, 1, 3).flatten(2)
        y, m = x.transpose(0, 1), 3 * BANDS
        # The newest frame of a step first.
        v = torch.cat([*(flat[r - i:: r][:t] for i in range(r + 1)), *(y[r - 1 - i:: r, :, :m] for i in range(r)), y[r - 1:: r, :, m:]], 2)
        k, d, n = self.enter.shape
        v = v.reshape(t * b, -1)[:, self.source.reshape(-1)].reshape(t * b, k, n).transpose(0, 1)
        h = (torch.bmm(v, (self.enter * self.mask[:, None]).transpose(1, 2)) + self.offset[:, None]).transpose(0, 1).reshape(t, b * k, d)
        out, above = [], None
        for i, (along, after, over, join) in enumerate(zip(self.along, self.after, self.over, self.join)):
            f, kept = self.look if i >= self.plain else 0, None
            if i == self.tops:  # from here on the lows alone
                all_ = h.reshape(t, b, k, d)
                above, k = all_[:, :, len(self.parts):], len(self.parts)
                if self.wait:
                    past = above.new_zeros(self.wait, *above.shape[1:]) if state is None else state[-1][0]
                    above = torch.cat([past.to(above.dtype), above])
                    waiting, above = above[-self.wait:], above[:t]
                h = all_[:, :, :k].reshape(t, b * k, d)
            z = h
            if f:  # the coming frames are here already: this block answers f frames later than the one before it
                past = h.new_zeros(f, b * k, d) if state is None else state[i][1]
                long = torch.cat([past.to(h.dtype), h])
                kept = long[-f:]
                z = sum(long[j: j + t] * self.ahead[i - self.plain][j] for j in range(f + 1))
                h = long[:t]
            y, s = along(normal(self.norms[2 * i], z), None if state is None else state[i][0])
            out.append([s, kept] if f else [s])
            h = h + after(y)
            y, _ = over(normal(self.norms[2 * i + 1], h).reshape(t * b, k, d).transpose(0, 1).contiguous())
            h = h + join(y).transpose(0, 1).reshape(t, b * k, d)
        if above is not None:
            if self.wait:
                out.append([waiting])
            k = self.count
            h = torch.cat([h.reshape(t, b, len(self.parts), d), above], 2).reshape(t, b * k, d)
        h = torch.tanh(self.wide(normal(self.last, h))).reshape(t * b, k, 2 * d).transpose(0, 1)  # parts x (frames, recordings) x 2 d
        low_parts, order = len(self.parts), self.ORDER + self.aid + self.add
        q = torch.baddbmm(self.shift[:, None], h[:low_parts], self.coefficients.transpose(1, 2))
        w = q.shape[-1] // (2 * order * r)
        q = q.reshape(low_parts, t, b, r, order, 2, w)
        q = torch.cat([q[i, ..., :size] for i, (_, size) in enumerate(self.parts)], 5)  # steps x recordings x frames of a step x order x 2 x 128
        q = q.permute(1, 3, 4, 0, 2, 5).reshape(b, order, 2, whole, self.LOW)
        far = None
        if self.fine:  # recordings x frames x (64 lines, 16 bins)
            far = torch.sigmoid(torch.baddbmm(self.lining[:, None], h[: self.DEEP], self.lines.transpose(1, 2))).reshape(self.DEEP, t, b, r, 20)
            far = far.permute(2, 1, 3, 0, 4).reshape(b, whole, self.DEEP, 20)
            far = torch.cat([far[:, :, :, :16].flatten(2), far[:, :, :, 16:].flatten(2)], 2)
        near = h[self.near.reshape(-1)].reshape(BANDS, 2, t * b, 2 * d)
        value = lambda weights, offset: (torch.einsum("jnfd,rjnd->frj", near, weights.reshape(r, BANDS, 2, -1)) + offset.reshape(r, BANDS)).reshape(t, b, r, BANDS).transpose(0, 1).reshape(b, whole, BANDS)
        g = torch.sigmoid(value(self.gains, self.level))
        p = torch.sigmoid(self.presence(h.mean(0))).reshape(t, b, 1).transpose(0, 1).repeat_interleave(r, 1)
        one = torch.sigmoid(value(self.shares, self.even)) if self.aid else torch.ones_like(p)
        rest = torch.sigmoid(value(self.spared, self.sparing)) if self.untouched else None
        return (g, p, q, one, rest, far, out) if keep else (g, p, q, one, rest, far)


def build(config):
    c = {k: v for k, v in config.items() if k != "long"}  # tried and given up on 27 December 2026
    return {"band": BandNet, "voice": VoiceNet, "grid": Grid}[c.pop("kind")](**c)


def finished(weights):
    """The weights of a network as it is used: without exits that only its training needed."""
    return {k: v for k, v in weights.items() if not k.startswith(("inner.", "factors."))}


def adopt(net, weights, config):
    """Takes the weights of another network of the same width; what it had not (more input channels, more blocks) begins at zero."""
    own = net.state_dict()
    for k, v in own.items():
        w = weights.get(k)
        if w is None:
            if k.startswith(("after.", "join.")):  # a new block adds nothing at first
                v.zero_()
        elif w.shape == v.shape and k != "enter":
            v.copy_(w)
        elif k == "enter" and w.shape[:2] == v.shape[:2]:  # by name, also where the sizes agree: another input may stand in the same place
            # The network before had other channels: the weights go to the inputs they were for.
            before = Grid(**{q: r for q, r in config.items() if q != "kind"})
            if before.enter.shape != w.shape:
                raise ValueError("enter: unknown inputs")

            def name(of, i):  # (measure,) or (frame, what it is, bin)
                first, last = (of.pace + 1) * of.channels * of.LOW, of.pace * 3 * BANDS
                if i < first:
                    return i // of.LOW // of.channels, of.names[i // of.LOW % of.channels], i % of.LOW
                i -= first
                if i < last:
                    return (i,)
                i -= last
                return ("pitch", i) if i < of.pitch * PITCHES else ("flag",) if i == of.pitch * PITCHES + of.fine * FINE else ("fine", i - of.pitch * PITCHES)

            v.zero_()
            for part, (new, old) in enumerate(zip(net.heard, before.heard)):
                place = {name(before, i): j for j, i in enumerate(old)}
                for j, i in enumerate(new):
                    if (at := place.get(name(net, i))) is not None:
                        v[part, :, j] = w[part, :, at]
        elif k in ("coefficients", "shift") and w.shape[1] < v.shape[1]:
            v.zero_()
            a, b = (q.reshape(q.shape[0], net.pace, -1, *q.shape[2:]) for q in (w, v))
            b[:, :, : a.shape[2]] = a
        else:
            raise ValueError(f"{k}: {tuple(w.shape)} does not fit {tuple(v.shape)}")
    net.load_state_dict(own)


def operations(net):
    """Multiplications per step of a Grid in the plug-in."""
    d, k, a = net.enter.shape[1], net.count, net.over[0].hidden_size
    block = 3 * d * 2 * d + d * d + 2 * 3 * a * (a + d) + 2 * a * d
    return int((net.tops * k + (len(net.along) - net.tops) * len(net.parts)) * block + net.mask.sum().item() * d + k * 2 * d * d + net.pace * (net.LOW * (net.ORDER + net.aid + net.add) * 2 * 2 * d + BANDS * 4 * d * (1 + net.aid + net.untouched) + net.fine * net.DEEP * 20 * 2 * d))


def count(net):
    return sum(p.numel() for p in net.parameters())
