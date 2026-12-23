"""How disturbing the difference between two voices is to the ear, as a loss: both go through the bands and the loudness of hearing, small
differences are masked, and what was added counts more than what is missing. After the model of ITU-T P.862 (Rix, Beerends, Hollier,
Hekstra 2001), written anew from its description, with simple formulas in place of its tables; the idea to train with it: Martin-
Donas et al. 2018. The unit is that of the raw score: 4.5 less for nothing."""
from __future__ import annotations

import math

import torch

from .features import FS

SIZE, HOP = 1536, 768  # 32 ms, 50 % overlap
BANDS, TOP = 49, 7800.0


class Ear:
    def __init__(self, device):
        f = torch.arange(SIZE // 2 + 1, dtype=torch.float64) * FS / SIZE
        bark = lambda v: 7 * torch.asinh(v / 650)
        edge = torch.linspace(float(bark(torch.tensor(60.0))), float(bark(torch.tensor(TOP))), BANDS + 1, dtype=torch.float64)
        # Every bin is shared between the bands its width of 31 Hz touches, so that no band stays empty at the bottom.
        lo, hi = bark((f - 15.6).clamp(min=0)), bark(f + 15.6)
        part = (torch.minimum(hi[None], edge[1:, None]) - torch.maximum(lo[None], edge[:-1, None])).clamp(min=0) / (hi - lo)[None]
        self.gather = part.float().to(device)[:, : int(TOP / 31.25) + 8]
        self.bins = self.gather.shape[1]
        centre = 650 * torch.sinh((edge[1:] + edge[:-1]) / 14) / 1000
        quiet = 3.64 * centre ** -0.8 - 6.5 * torch.exp(-0.6 * (centre - 3.3) ** 2) + 1e-3 * centre ** 4  # threshold of hearing, dB
        self.least = (10 ** (quiet.clamp(max=75) / 10)).float().to(device)
        self.exponent = torch.where(centre < 0.4, 0.23 * (1 + 0.15 * (0.4 - centre) / 0.3), torch.full_like(centre, 0.23)).float().to(device)
        self.width = float(edge[1] - edge[0])
        self.window = torch.hann_window(SIZE, device=device)
        self.unit = 1e4 / (29.54 * SIZE / 4) ** 2  # a tone of 1 kHz with this amplitude is 40 dB loud

    def power(self, x):
        X = torch.fft.rfft(x.unfold(1, SIZE, HOP) * self.window)[:, :, : self.bins]
        return ((X.real ** 2 + X.imag ** 2) @ self.gather.T) * self.unit

    def loudness(self, p):
        e = self.exponent
        return 0.1866 * (self.least / 0.5) ** e * ((0.5 + 0.5 * p / self.least).clamp(min=1.0) ** e - 1)

    def __call__(self, y, s, scale):
        """y, s: batch x samples; scale: batch x 1, brings the voice to an RMS of one."""
        k = 3162.0 * scale
        a, b = self.power(s * k), self.power(y * k)
        total = a.sum(2, keepdim=True)
        with torch.no_grad():  # a steady colour is forgiven, up to 20 dB
            active = (total > 1e7 * 10 ** -3.0).float()
            mean = lambda p: (p * active).sum(1, keepdim=True) / active.sum(1, keepdim=True).clamp(min=1)
            colour = ((mean(b) + 1e3) / (mean(a) + 1e3)).clamp(0.01, 100)
        a = a * colour
        la, lb = self.loudness(a), self.loudness(b)
        masked = 0.25 * torch.minimum(la, lb)
        d = lb - la
        d = torch.sign(d) * torch.relu(d.abs() - masked)
        h = ((b + 50) / (a + 50)) ** 1.2
        h = torch.where(h < 3, torch.zeros_like(h), h.clamp(max=12)).detach()
        # Over the bands, then with less weight in loud frames.
        w = self.width
        both = (d ** 2).sum(2).add(1e-6).sqrt() * w * math.sqrt(w * BANDS)
        more = (w * d.abs() * h).sum(2)
        g = ((total[:, :, 0] + 1e5) / 1e7) ** 0.04
        both, more = (both / g).clamp(max=45), (more / g).clamp(max=45)
        return both, more


def score(both, more):
    """The raw score of a recording from its frames: the worst moments of every third of a second count, then their mean square."""
    def over(d):
        n = min(20, d.shape[1])
        c = d.unfold(1, n, max(1, n // 2))
        return ((c.pow(6).mean(2) + 1e-6) ** (1 / 6)).pow(2).mean(1).sqrt()  # the constant keeps the slope finite where nothing disturbs
    return 4.5 - 0.1 * over(both) - 0.0309 * over(more)
