"""The transforms of the plug-in as the networks meet them: from the frames and the answers of a network to the sound.

Balanced and Studio: frames every 256 samples through a symmetric window; the answer belongs to a frame `delay` steps before the
newest one. Live: frames every 64 samples through a long window with a steep end; the answer comes once per 256 samples and
holds for four frames, beginning with the newest."""
from __future__ import annotations

import torch

from .features import BINS, HOP, SIZE, Front, live_windows

LOW = 128


def first_tap(delay, order):
    """Steps between the newest frame and the first one the filter of a network takes."""
    return max(0, delay - order // 2)


def unclipped(y, first, came):
    """What De-Clip makes of the answer of its network: only samples that were cut off change, and none falls below its level. first:
    after the signal processing, which changes just those samples; came: the clipped recording."""
    beyond = torch.where(came >= 0, torch.maximum(y, came), torch.minimum(y, came))
    return torch.where(first != came, beyond, came)


class Chain:
    def __init__(self, device, live=False):
        self.live = live
        self.front = Front(device, live)
        self.hop = 64 if live else HOP
        self.every = HOP // self.hop  # frames per step of the network
        self.synthesis = live_windows()[1].to(device) if live else self.front.window * 0.5
        self.latency = 256 if live else SIZE

    def frames(self, x, first, count, before):
        """Spectra of `count` steps from step `first`, with `before` steps of context in front: batch x (before + count) * every x
        bins. Step t ends at sample (t + 1) * 256 of x (its first frame does, in Live)."""
        start = first - before
        a = (start + 1) * HOP - SIZE
        n = (before + count) * self.every
        need = a + (n - 1) * self.hop + SIZE
        x = x[:, max(0, a): need]
        x = torch.nn.functional.pad(x, (max(0, -a), max(0, need - max(0, a) - x.shape[1])))
        return torch.fft.rfft(x.unfold(1, SIZE, self.hop) * self.front.window)

    def apply(self, X, gains, q, before, delay, other=None, share=None):
        """X: frames(...) with `before` steps of context; gains: batch x steps x 40; q: batch x order x 2 x steps x LOW: a filter over
        `order` frames with the answered one in the middle, or beginning with the newest frame if that is nearer. other: the same
        frames of a second version of the recording; the last coefficient is for its answered frame, and share (batch x steps x
        40) says how much of the first version goes into the bands above. The frames after the network, batch x steps * every x
        bins."""
        e, t = self.every, gains.shape[1]
        hold = (lambda v, d: v.repeat_interleave(e, d)) if e > 1 else (lambda v, d: v)
        at = lambda i, V=X: V[:, (before - i) * e: (before - i + t) * e]
        above = at(delay)[:, :, LOW:]
        order = q.shape[1] if other is None else q.shape[1] - 1
        if other is not None:
            w = hold(share @ self.front.spread.T[:, LOW:], 1)
            above = w * above + (1 - w) * at(delay, other)[:, :, LOW:]
        high = above * hold(gains @ self.front.spread.T[:, LOW:], 1)
        low = 0
        for i in range(q.shape[1]):
            frame = at(first_tap(delay, order) + i) if i < order else at(delay, other)
            low = low + torch.complex(hold(q[:, i, 0], 1), hold(q[:, i, 1], 1)) * frame[:, :, :LOW]
        return torch.cat([low, high], 2)

    def sound(self, Y):
        """Overlap-add. Sample j of the result is sample j + (first + 1 - delay) * 256 - 1024 of the scene; the first 1024 - hop
        samples of it are incomplete."""
        y = torch.fft.irfft(Y, SIZE) * self.synthesis
        b, n, _ = y.shape
        return torch.nn.functional.fold(y.transpose(1, 2), (1, (n - 1) * self.hop + SIZE), (1, SIZE), stride=(1, self.hop))[:, 0, 0]
