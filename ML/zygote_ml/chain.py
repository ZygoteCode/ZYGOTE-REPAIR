"""The transforms of the plug-in as the networks meet them: from the frames and the answers of a network to the sound.

Balanced and Studio: frames every 256 samples through a symmetric window; the answer belongs to a frame `delay` steps before the
newest one. Live: frames every 64 samples through a long window with a steep end; the answer comes once per 256 samples and
holds for four frames, beginning with the newest."""
from __future__ import annotations

import torch

from .features import BINS, HOP, SIZE, Front, Pitch, live_windows

LOW = 128


def first_tap(delay, order):
    """Steps between the newest frame and the first one the filter of a network takes."""
    return max(0, delay - order // 2)


REACH = 0.0  # samples over which the error of a network against clipping stays about the same; 0: the seams stay as they are


def seams(y, came, cut, reach=REACH):
    """The error of the network inside the pieces that were cut off, estimated from what is known of it. Right before and right after such
    a piece the recording is whole: there the error of the answer is known exactly, and errors of neighbouring samples are alike, the more
    so the nearer they are: r(d) = (1 + d / reach) exp(-d / reach). The best linear estimate from the two known values (Krige, Kolmogorov) takes
    [r(a), r(b)] times the inverse of [[1, r(a + b)], [r(a + b), 1]] at the distances a and b from the two ends. It leaves no step at the seams."""
    n = torch.arange(y.shape[1], device=y.device)[None].expand(y.shape)
    last = torch.cummax(torch.where(cut, torch.full_like(n, -1), n), 1).values
    after = torch.flip(torch.cummin(torch.flip(torch.where(cut, torch.full_like(n, y.shape[1]), n), (1,)), 1).values, (1,))
    error = came - y
    r = lambda d: (1 + d / reach) * torch.exp(-d / reach)
    a, b, c = r((n - last).float()), r((after - n).float()), r((after - last).float())
    known = lambda i: torch.where((i >= 0) & (i < y.shape[1]), torch.gather(error, 1, i.clamp(0, y.shape[1] - 1)), torch.zeros_like(error))
    return ((a - b * c) * known(last) + (b - a * c) * known(after)) / (1.01 - c * c)


def unclipped(y, first, came, reach=REACH):
    """What De-Clip makes of the answer of its network: only samples that were cut off change, their ends fit to what is whole, and none
    falls below its level. first: after the signal processing, which changes just those samples; came: the clipped recording."""
    cut = first != came
    if reach:
        y = y + seams(y, came, cut, reach)
    beyond = torch.where(came >= 0, torch.maximum(y, came), torch.minimum(y, came))
    return torch.where(cut, beyond, came)


class Chain:
    def __init__(self, device, live=False):
        self.live = live
        self.front = Front(device, live)
        self.front.pitch = Pitch(device)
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

    def apply(self, X, gains, q, before, delay, other=None, share=None, rotor=0):
        """X: frames(...) with `before` steps of context; gains: batch x steps x 40; q: batch x order x 2 x steps x LOW: a filter over
        `order` frames with the answered one in the middle, or beginning with the newest frame if that is nearer. other: the same
        frames of a second version of the recording; the last coefficient is for its answered frame, and share (batch x steps x
        40) says how much of the first version goes into the bands above. The frames after the network, batch x steps * every x
        bins.

        rotor: the filter turns with the voice. A partial of a voice goes on turning from frame to frame, by an angle that depends on
        its exact frequency; the frames of the filter only add up when each of them is turned back by it. The angle comes from the
        frames themselves: the phase of the sum of all products of a frame with the one before it, which is the best estimate for one
        partial in noise (one bin holds no more than one). What the network has to say is then how much of every frame it wants, and
        no longer where the voice will be. Needs one more step of context."""
        e, t = self.every, gains.shape[1]
        hold = (lambda v, d: v.repeat_interleave(e, d)) if e > 1 else (lambda v, d: v)
        at = lambda i, V=X: V[:, (before - i) * e: (before - i + t) * e]
        above = at(delay)[:, :, LOW:]
        order = q.shape[1] if other is None else q.shape[1] - 1
        if other is not None:
            w = hold(share @ self.front.spread.T[:, LOW:], 1)
            above = w * above + (1 - w) * at(delay, other)[:, :, LOW:]
        high = above * hold(gains @ self.front.spread.T[:, LOW:], 1)
        low, first = 0, first_tap(delay, order)
        if rotor:
            u = sum(at(i)[:, :, :LOW] * at(i + 1)[:, :, :LOW].conj() for i in range(first, first + order))
            u = u / u.abs().clamp(min=1e-9)
        for i in range(q.shape[1]):
            frame = (at(first + i) if i < order else at(delay, other))[:, :, :LOW]
            if rotor and i < order:
                for _ in range(abs(first + i - delay)):
                    frame = frame * (u if first + i > delay else u.conj())
            low = low + torch.complex(hold(q[:, i, 0], 1), hold(q[:, i, 1], 1)) * frame
        return torch.cat([low, high], 2)

    def sound(self, Y):
        """Overlap-add. Sample j of the result is sample j + (first + 1 - delay) * 256 - 1024 of the scene; the first 1024 - hop
        samples of it are incomplete."""
        y = torch.fft.irfft(Y, SIZE) * self.synthesis
        b, n, _ = y.shape
        return torch.nn.functional.fold(y.transpose(1, 2), (1, (n - 1) * self.hop + SIZE), (1, SIZE), stride=(1, self.hop))[:, 0, 0]
