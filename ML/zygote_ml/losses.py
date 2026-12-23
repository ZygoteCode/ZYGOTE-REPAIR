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
        # Fifteen third-octave bands from 150 Hz, as in the measure of intelligibility (Jensen & Taal 2016), on frames of 1024 / 256.
        f = torch.arange(513, device=device) * FS / 1024
        c = 150 * 2 ** (torch.arange(15, device=device) / 3)
        self.thirds = ((f[None] >= c[:, None] * 2 ** (-1 / 6)) & (f[None] < c[:, None] * 2 ** (1 / 6))).float()

    def __call__(self, y, s, scale, usual):
        """y, s: batch x samples. scale: brings the recording to a common level (batch x 1). usual: power of a sample of the voice
        in the whole scene. Returns (spectral loss, loss of intelligibility, logarithm of the error)."""
        grad = y.requires_grad
        whole, clear = 0.0, 0.0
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
            if n == 1024:
                clear = self.clarity(Y, S)
        e = (y - s).pow(2).sum(1)
        r = torch.log10(e / torch.maximum(s.pow(2).sum(1), 0.1 * usual * s.shape[1]) + 1e-4)
        return whole, clear, r.mean()

    def clarity(self, Y, S, length=72, step=24):
        """1 - correlation of the band envelopes over 384 ms, as the extended intelligibility measure takes it."""
        a, b = (torch.sqrt((v.real ** 2 + v.imag ** 2) @ self.thirds.T + 1e-6).unfold(1, length, step) for v in (Y, S))  # batch x segments x 15 x 72
        voiced = (b.pow(2).sum((2, 3)) > 0.02 * b.pow(2).sum((2, 3)).amax(1, keepdim=True)).float()

        def normal(v):
            v = v - v.mean(3, keepdim=True)
            v = v / torch.sqrt(v.pow(2).sum(3, keepdim=True) + 1e-4)
            v = v - v.mean(2, keepdim=True)
            return v / torch.sqrt(v.pow(2).sum(2, keepdim=True) + 1e-6)

        c = (normal(a) * normal(b)).sum(2).mean(2)
        return 1 - (c * voiced).sum() / voiced.sum().clamp(min=1)
