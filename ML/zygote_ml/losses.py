"""What training makes small: all of it measured on the finished sound, after the overlap-add, at several resolutions."""
from __future__ import annotations

import math

import torch

from .features import FS, centres


def compressed(X, c=0.3):
    a = X.abs().clamp(min=1e-6)
    return a ** c, X / a * a ** c


class Kept:
    """What a network takes away of the voice, in bels, in four regions of frequency: under 400 Hz, to 1 kHz, to 2.5 kHz and above. The answer is laid on the voice by least
    squares, in bands and pieces of 64 ms; what the best fit is smaller than one is lost, whatever noise is left beside it. Only where the voice is within 25 dB of its loudest
    band and 40 dB of its loudest moment, and only where it could be heard in the recording: a piece counts from 0 dB over the defect on, and fully from 6 dB on. What lies under
    the defect goes with it whatever a filter does, and until this was left out the condition fought against the cleaning, while a laugh taken for noise, which is a mistake and no
    bargain, hardly showed in the mean. Laughs, coughs and sighs are counted by themselves: beside ten times as much speech a network could buy them off."""
    PIECE, EDGES, CLEAR = 12, (400.0, 1000.0, 2500.0), 6.0
    LEAST = 0.03  # of a share: what is gone altogether has to pull as well, but not without end

    def __init__(self, device, gather):
        c = torch.tensor(centres(), device=device)
        self.gather, self.region = gather, torch.stack([((c >= lo) & (c < hi)).float() for lo, hi in zip((0.0, *self.EDGES), (*self.EDGES, 1e9))])  # regions x bands

    def __call__(self, answer, voice, top, defect, odd=None):
        """answer, voice, defect (what the recording holds beside the voice): batch x frames x bins, one frame per step; top: batch x 1, power of the mean band in the loudest moment of the voice (losses.veil), on the scale of the
        frames; odd: batch x frames, where somebody laughs or coughs. Returns (sum of what is lost, number of places, how many of them are gone: more than 6 dB
        too low) for every region, of words and then of those. The first one has a slope wherever something is lost; the last one is what the condition is judged by: a place cannot be
        more than gone, and one laugh that vanished altogether cannot outweigh the rest."""
        n = answer.shape[1] // self.PIECE * self.PIECE
        fold = lambda v: (v[:, :n] @ self.gather.T).reshape(len(v), n // self.PIECE, self.PIECE, -1).sum(2)
        re, im = fold(voice.real * answer.real + voice.imag * answer.imag), fold(voice.real * answer.imag - voice.imag * answer.real)
        e, d = (fold(v.real ** 2 + v.imag ** 2) for v in (voice, defect))
        heard = (10 / self.CLEAR * torch.log10(e.clamp(min=1e-20) / d.clamp(min=1e-20))).clamp(0, 1)
        loud = ((e > e.amax(2, keepdim=True) * 10 ** -2.5) & (e.mean(2, keepdim=True) > top[:, :, None] * self.PIECE * 1e-4)).float() * heard
        share = torch.sqrt(re ** 2 + im ** 2 + 1e-20) / e.clamp(min=1e-20)
        lost = (math.log10(1 + self.LEAST) - torch.log10(share.clamp(max=1) + self.LEAST)) * loud
        gone = (share < 0.5).float() * loud
        o = lost.new_zeros(lost.shape[:2]) if odd is None else (odd[:, :n].reshape(len(lost), n // self.PIECE, self.PIECE).float().mean(2) > 0.5).float()
        both = lambda v: torch.cat([((v @ self.region.T) * w[:, :, None]).sum((0, 1)) for w in (1 - o, o)])
        return both(lost), both(loud), both(gone)


class Resolutions:
    SIZES = (512, 1024, 2048, 4096)
    HAZE, HOLES, FLUTTER = 6.0, 4.5, 5.5  # floors, bels below the loudest moment of the voice

    def __init__(self, device, keep=0.6, gather=None):
        """keep: how much losing voice counts beside the difference as such. gather: bands x bins of a frame of 1024 samples."""
        self.turn, self.keep, self.gather = 0, keep, gather
        # The bins of a spectrum are equally wide, the bands of hearing are not (Glasberg & Moore 1990). With every bin alike three quarters of the figure came from above 6 kHz,
        # where a voice has next to nothing, and less than a fiftieth from below 400 Hz, where most of the error of a network against wind is. One part in five stays even, so
        # that the highs are not forgotten.
        self.weights = []
        for n in self.SIZES:
            f = torch.arange(n // 2 + 1, device=device) * FS / n
            w = (f / 60).clamp(max=1) / (24.7 * (4.37 * f / 1000 + 1)) * (f < 20000)
            self.weights.append(0.8 * w / w.mean() + 0.2)
        self.windows = [torch.hann_window(n, device=device) for n in self.SIZES]
        self.short = torch.hann_window(1228, device=device)
        f = torch.arange(1025, device=device) * FS / 2048
        c = 150 * 2 ** (torch.arange(15, device=device) / 3)
        self.thirds = ((f[None] >= c[:, None] * 2 ** (-1 / 6)) & (f[None] < c[:, None] * 2 ** (1 / 6))).float()

    def veil(self, Y, S, top):
        """(haze, holes, flutter): how much of what is heard should not be there, how much of what should be there is missing, and how much the levels jump from one
        moment to the next where those of the voice do not, in bels, band by band. Decibels of the error count the loud moments only. Listeners do not: on 48 recordings and five systems their votes (as two models of them
        give them) went with the haze, down to 60 dB below the voice (correlation -0.8 between versions of one recording), and hardly with the error (0.3) or
        with PESQ. The votes for interruptions were a riddle: what is missing of a voice does not explain them (0.0). What does, beside the haze, is flutter: against the votes for
        quality -0.59, as strong as the haze, and -0.33 once the haze is accounted for (four systems, 48 recordings of noise and wind). top: batch x 1, power of the mean band in the
        loudest moment of the voice."""
        a, b = (torch.clamp((v.real ** 2 + v.imag ** 2) @ self.gather.T, min=1e-12) for v in (Y, S))
        level = lambda v, floor: torch.log10(torch.maximum(v, top[:, :, None] * 10 ** -floor))
        e = level(a, self.FLUTTER) - level(b, self.FLUTTER)
        return torch.relu(level(a, self.HAZE) - level(b, self.HAZE)).mean(), torch.relu(level(b, self.HOLES) - level(a, self.HOLES)).mean(), (e[:, 1:] - e[:, :-1]).abs().mean()

    def __call__(self, y, s, scale, usual, top=None):
        """y, s: batch x samples. scale: brings the recording to a common level (batch x 1). usual: power of a sample of the voice
        in the whole scene. top: see veil(). Returns (spectral loss, loss of intelligibility, logarithm of the error, haze, holes, flutter)."""
        grad = y.requires_grad
        whole, haze, holes, flutter = 0.0, y.new_zeros(()), y.new_zeros(()), y.new_zeros(())
        clear = self.clarity(y * scale, s * scale, usual * scale[:, 0] ** 2)
        # In training the short window and the long ones take turns.
        others = [n for n in self.SIZES if n != 1024]
        if grad:
            self.turn = (self.turn + 1) % len(others)
        for n, w, even in zip(self.SIZES, self.windows, self.weights):
            if grad and n not in (1024, others[self.turn]):
                continue
            k = scale / math.sqrt(n * 0.375)
            hop = n // 4 if n == 1024 else n // 2
            Y, S = (torch.fft.rfft((v * k).unfold(1, n, hop) * w) for v in (y, s))
            if n == 1024 and top is not None:
                haze, holes, flutter = self.veil(Y, S, top)
            ym, yc = compressed(Y)
            sm, sc = compressed(S)
            over = torch.relu(sm - ym)  # losing voice is worse than leaving noise
            part = 1 / 3 if n == 1024 else 2 / 3 / (1 if grad else len(others))
            whole = whole + part * ((((ym - sm) ** 2 + 0.35 * (yc - sc).abs().pow(2) + self.keep * over ** 2) @ even) / len(even)).mean()
        e = (y - s).pow(2).sum(1)
        r = torch.log10(e / torch.maximum(s.pow(2).sum(1), 0.1 * usual * s.shape[1]) + 1e-4)
        return whole, clear, r.mean(), haze, holes, flutter

    def clarity(self, y, s, usual, length=30, step=8):
        """1 - extended short-time intelligibility (Jensen & Taal 2016), taken as the official measure takes it: envelopes of 15 third-octave
        bands from 150 Hz on frames of 25.6 ms, frames more than 40 dB below the loudest one left out and the others put together, and the
        correlation over 384 ms after the mean and the size of every band and of every moment are gone. On 160 recordings: correlation
        0.999 with the official figure, 0.99 for the gain of a network. A free version with longer overlaps and the pauses left in had 0.94, and
        0.81 instead of 0.92 between two similar networks. y, s: batch x samples; usual: power of a sample of the voice."""
        n = self.short.shape[0]
        a, b = ((v.unfold(1, n, n // 2) * self.short) for v in (y, s))
        e = b.pow(2).sum(2)
        # In a piece without a voice the loudest frame is no measure.
        keep = e > torch.maximum(e.amax(1), 4 * usual * self.short.pow(2).sum())[:, None] * 1e-4
        a, b = (torch.sqrt((lambda X: X.real ** 2 + X.imag ** 2)(torch.fft.rfft(v, 2048)) @ self.thirds.T + 1e-2) for v in (a, b))
        order = torch.argsort(keep.int(), dim=1, descending=True, stable=True)[:, :, None].expand(-1, -1, a.shape[2])  # those kept first, in their order
        a, b = (torch.gather(v, 1, order).unfold(1, length, step) for v in (a, b))  # batch x segments x 15 x 30
        there = (torch.arange(a.shape[1], device=y.device)[None] * step + length <= keep.sum(1, keepdim=True)).float()

        def normal(v):
            v = v - v.mean(3, keepdim=True)
            v = v / torch.sqrt(v.pow(2).sum(3, keepdim=True) + 1e-4)
            v = v - v.mean(2, keepdim=True)
            return v / torch.sqrt(v.pow(2).sum(2, keepdim=True) + 1e-6)

        c = (normal(a) * normal(b)).sum(2).mean(2)
        # Every recording counts the same, a piece without words not at all.
        some = there.sum(1)
        return 1 - ((c * there).sum(1) / some.clamp(min=1)).sum() / (some > 0).float().sum().clamp(min=1)
