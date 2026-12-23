"""What training makes small: all of it measured on the finished sound, after the overlap-add, at several resolutions."""
from __future__ import annotations

import math

import torch

from .features import FS


def compressed(X, c=0.3):
    a = X.abs().clamp(min=1e-6)
    return a ** c, X / a * a ** c


class Resolutions:
    SIZES = (512, 1024, 2048)

    def __init__(self, device, keep=0.6):
        """keep: how much losing voice counts beside the difference as such."""
        self.turn, self.keep = 0, keep
        self.windows = [torch.hann_window(n, device=device) for n in self.SIZES]
        self.short = torch.hann_window(1228, device=device)
        f = torch.arange(1025, device=device) * FS / 2048
        c = 150 * 2 ** (torch.arange(15, device=device) / 3)
        self.thirds = ((f[None] >= c[:, None] * 2 ** (-1 / 6)) & (f[None] < c[:, None] * 2 ** (1 / 6))).float()

    def __call__(self, y, s, scale, usual):
        """y, s: batch x samples. scale: brings the recording to a common level (batch x 1). usual: power of a sample of the voice
        in the whole scene. Returns (spectral loss, loss of intelligibility, logarithm of the error)."""
        grad = y.requires_grad
        whole = 0.0
        clear = self.clarity(y * scale, s * scale, usual * scale[:, 0] ** 2)
        # In training the short and the long window take turns.
        if grad:
            self.turn = 2 - self.turn
        for n, w in zip(self.SIZES, self.windows):
            if grad and n == self.SIZES[self.turn]:
                continue
            k = scale / math.sqrt(n * 0.375)
            hop = n // 4 if n == 1024 else n // 2
            Y, S = (torch.fft.rfft((v * k).unfold(1, n, hop) * w) for v in (y, s))
            ym, yc = compressed(Y)
            sm, sc = compressed(S)
            over = torch.relu(sm - ym)  # losing voice is worse than leaving noise
            part = 2 / 3 if grad and n != 1024 else 1 / 3
            whole = whole + part * (((ym - sm) ** 2).mean() + 0.35 * (yc - sc).abs().pow(2).mean() + self.keep * (over ** 2).mean())
        e = (y - s).pow(2).sum(1)
        r = torch.log10(e / torch.maximum(s.pow(2).sum(1), 0.1 * usual * s.shape[1]) + 1e-4)
        return whole, clear, r.mean()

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
