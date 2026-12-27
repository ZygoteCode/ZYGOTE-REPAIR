"""The transforms of the plug-in as the networks meet them: from the frames and the answers of a network to the sound.

Balanced and Studio: frames every 256 samples through a symmetric window; the answer belongs to a frame `delay` steps before the
newest one. Live: frames every 64 samples through a long window with a steep end; the answer comes once per 256 samples and
holds for four frames, beginning with the newest."""
from __future__ import annotations

import math

import torch

from .features import BINS, HOP, SIZE, Front, Pitch, live_windows

LOW = 128


def first_tap(delay, order):
    """Steps between the newest frame and the first one the filter of a network takes."""
    return max(0, delay - order // 2)


KNEE = 0.3  # a gain of -10 dB


def closing(gain):
    """What the gain of a band lets through once more: all of it above -10 dB, below that the square, so that a band the network makes 20 dB quieter ends up 40 dB
    quieter. A network that is not sure says a little of everything: the mean of `voice` and `nothing`. That mean is what listeners hear as a veil that stays
    under and after the words; and nobody misses a voice that is 20 dB below what surrounds it."""
    return (gain / KNEE).clamp(max=1) ** 2


def reach(net):
    """Steps of context the filters of a network want in front of the answered one."""
    return first_tap(net.delay, net.ORDER) + net.ORDER - 1 + net.rotor


def cut_off(first, came):
    """The samples De-Clip takes for cut off: those the signal processing changed, and those it left where they were because its solution did
    not reach the level. (Only the first ones were given to the network at the beginning: in heavily clipped recordings a sixth to a third of what was
    missing could not be repaired by anybody.) first: after the signal processing; came: the clipped recordings, batch x samples."""
    cut = first != came
    for row, a, b in zip(cut, first, came):
        for side in (1, -1):
            raised = row & (b * side > 0) & ((a - b) * side > 0)
            if bool(raised.any()):
                # The level is where most of them lie; not all do, since some scenes were played faster or slower.
                v = (b * side)[raised]
                row |= b * side >= 0.98 * (torch.histc(v, 256, 0, float(v.max())).argmax() + 0.5) / 256 * v.max()
    return cut


def intact(cut, came):
    """True for a recording whose plateaus are as they were cut, on both sides nothing is larger than they are (DeClip.cpp, Level::passed): there every sample tells whether
    it is wrong. After a high-pass, another rate or an encoder none does any more, and in a recording without plateaus nothing was ever cut like that. batch x 1."""
    out = torch.zeros(len(came), 1, dtype=torch.bool, device=came.device)
    for i, (c, x) in enumerate(zip(cut, came)):
        found, passed = False, False
        for side in (1, -1):
            v = x * side
            at = v[c & (v > 0)]
            if not len(at):
                continue
            level = at.median()
            near, over = (v > 0.966 * level).sum(), (v > 1.0058 * level).sum()
            passed |= bool(over > 0.002 * near)
            found |= bool(((v > 0.9943 * level) & (v <= 1.0058 * level)).sum() > 0.5 * near)  # most of what is near the top lies right on it
        out[i] = found and not passed
    return out


def unclipped(y, cut, came, whole=None):
    """What De-Clip makes of the answer of its network. Where the plateaus are intact only samples that were cut off change, and none falls below its level;
    in all other recordings (whole is false: batch x 1) every sample is the network's."""
    beyond = torch.where(came >= 0, torch.maximum(y, came), torch.minimum(y, came))
    if y.requires_grad:
        # The level holds the result, not the learning: a sample that the network puts below it has to feel that it is too small.
        beyond = y + (beyond - y).detach()
    out = torch.where(cut, beyond, came)
    return out if whole is None else torch.where(whole, out, y)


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

    def apply(self, X, gains, q, before, delay, other=None, share=None, rotor=0, add=0, rest=None, law=0):
        """X: frames(...) with `before` steps of context; gains: batch x steps x 40; q: batch x order x 2 x steps x LOW: a filter over
        `order` frames with the answered one in the middle, or beginning with the newest frame if that is nearer. other: the same
        frames of a second version of the recording; the last coefficient is for its answered frame, and share (batch x steps x
        40) says how much of the first version goes into the bands above. The frames after the network, batch x steps * every x
        bins.

        rotor: the filter turns with the voice. A partial of a voice goes on turning from frame to frame, by an angle that depends on
        its exact frequency; the frames of the filter only add up when each of them is turned back by it. The angle comes from the
        frames themselves (turns): the phase of the sum of all products of a frame with the one before it, which is the best estimate for
        one partial in noise (one bin holds no more than one). It may be given, when the same filter is to work on another signal. What the network has to say is then how much of every frame it wants, and
        no longer where the voice will be. Needs one more step of context.

        rest: batch x steps x 40, how much of every band passes as it came: of the recording, or of the mixture of both versions that share says.

        law: the closing of small gains."""
        e, t = self.every, gains.shape[1]
        hold = (lambda v, d: v.repeat_interleave(e, d)) if e > 1 else (lambda v, d: v)
        at = lambda i, V=X: V[:, (before - i) * e: (before - i + t) * e]
        above = at(delay)[:, :, LOW:]
        order = q.shape[1] - (other is not None) - add
        if other is not None:
            w = hold(share @ self.front.spread.T[:, LOW:], 1)
            above = w * above + (1 - w) * at(delay, other)[:, :, LOW:]
        gain = hold(gains @ self.front.spread.T, 1)
        shut, gain = closing(gain) if law else None, gain[:, :, LOW:]
        if rest is not None:  # up here what passes untouched only makes the gain larger, which needs no memory
            passed = hold(rest @ self.front.spread.T, 1)
            gain = passed[:, :, LOW:] + (1 - passed[:, :, LOW:]) * gain
        high = above * gain
        low, first = 0, first_tap(delay, order)
        turning = torch.is_tensor(rotor) or rotor > 0
        if turning:
            u = rotor if torch.is_tensor(rotor) else self.turns(X, t, before, delay, order)
        together = 0
        for i in range(q.shape[1] - add):
            frame = (at(first + i) if i < order else at(delay, other))[:, :, :LOW]
            if turning and i < order:
                for _ in range(abs(first + i - delay)):
                    frame = frame * (u if first + i > delay else u.conj())
            low = low + torch.complex(hold(q[:, i, 0], 1), hold(q[:, i, 1], 1)) * frame
            if add and turning and i < order:
                together = together + frame
        if add:
            # What no filter can make of the frames: a part that is new, on the scale of the frames the filter hears. A network that knows
            # phases only against each other gives it against the phase of these frames, turned to the answered one and added up.
            size = torch.sqrt(sum(at(first + i)[:, :, :LOW].abs().pow(2) for i in range(order)) / order + 1e-9)
            if turning:
                size = size * together / together.abs().clamp(min=1e-9)
            low = low + torch.complex(hold(q[:, -1, 0], 1), hold(q[:, -1, 1], 1)) * size
        if rest is not None:
            good = at(delay)[:, :, :LOW]
            if other is not None:
                w = hold(share @ self.front.spread.T[:, :LOW], 1)
                good = w * good + (1 - w) * at(delay, other)[:, :, :LOW]
            low = low + passed[:, :, :LOW] * (good - low)
        y = torch.cat([low, high], 2)
        return y * shut if law else y

    def turns(self, X, t, before, delay, order):
        """How far the partial in every low bin turns from step to step, as a number of size one: batch x steps * every x LOW."""
        e, first = self.every, first_tap(delay, order)
        at = lambda i: X[:, (before - i) * e: (before - i + t) * e, :LOW]
        u = sum(at(i) * at(i + 1).conj() for i in range(first, first + order))
        return u / u.abs().clamp(min=1e-9)

    def sound(self, Y):
        """Overlap-add. Sample j of the result is sample j + (first + 1 - delay) * 256 - 1024 of the scene; the first 1024 - hop
        samples of it are incomplete."""
        y = torch.fft.irfft(Y, SIZE) * self.synthesis
        b, n, _ = y.shape
        return torch.nn.functional.fold(y.transpose(1, 2), (1, (n - 1) * self.hop + SIZE), (1, SIZE), stride=(1, self.hop))[:, 0, 0]
