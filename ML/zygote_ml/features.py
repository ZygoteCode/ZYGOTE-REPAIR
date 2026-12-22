"""Input of the networks. Every line here has its counterpart in Source/DSP/Neural/Features.h; the parity test compares
the two on the same audio, so change both or none.

Frames: 1024 samples at 48 kHz, square root of a Hann window, 256 samples apart. 40 bands (Source/DSP/Spectral/BandMap.h).
Per band: level against the running loudness, height above the running floor, and how much of it keeps its phase from one
window to the next (voices and notes do, noise does not)."""
from __future__ import annotations

import math

import torch

FS, SIZE, HOP, BINS, BANDS = 48000, 1024, 256, 513, 40
STEP = HOP / FS
FEATURES = 3 * BANDS


def centres():
    def build(q):
        v = [46.875]
        for _ in range(BANDS - 1):
            v.append(v[-1] + max(46.875, q * 24.7 * (1 + 0.00437 * v[-1])))
        return v
    lo, hi = 0.2, 4.0
    for _ in range(60):
        q = 0.5 * (lo + hi)
        lo, hi = (q, hi) if build(q)[-1] < 20000.0 else (lo, q)
    return build(0.5 * (lo + hi))


def band_matrices(device):
    """(gather: bands x bins, spread: bins x bands)"""
    c = torch.tensor(centres(), dtype=torch.float64)
    f = torch.arange(BINS, dtype=torch.float64) * FS / SIZE
    b = torch.clamp(torch.searchsorted(c, f, right=True) - 1, 0, BANDS - 2)
    t = torch.clamp((f - c[b]) / (c[b + 1] - c[b]), 0, 1)
    spread = torch.zeros(BINS, BANDS, dtype=torch.float64)
    spread[torch.arange(BINS), b] = 1 - t
    spread[torch.arange(BINS), b + 1] += t
    g = spread.T.clone()
    g[:, 0] = 0
    g = g / g.sum(1, keepdim=True).clamp(min=1e-6)
    return g.float().to(device), spread.float().to(device)


class Front:
    def __init__(self, device):
        n = torch.arange(SIZE, dtype=torch.float64)
        self.window = torch.sin(math.pi * (n + 0.5) / SIZE).float().to(device)
        self.gather, self.spread = band_matrices(device)
        self.memory = math.exp(-STEP / 0.050)
        self.short = math.exp(-STEP / 0.150)

    def stft(self, x):
        """batch x samples -> batch x frames x bins; frame t ends at sample (t + 1) * 256 of x after 768 zeros in front."""
        x = torch.nn.functional.pad(x, (SIZE - HOP, 0))
        return torch.fft.rfft(x.unfold(1, SIZE, HOP) * self.window)

    def istft(self, X, length):
        y = torch.fft.irfft(X, SIZE) * self.window * 0.5
        b, t, _ = y.shape
        out = torch.nn.functional.fold(y.transpose(1, 2), (1, (t - 1) * HOP + SIZE), (1, SIZE), stride=(1, HOP))[:, 0, 0]
        return out[:, SIZE - HOP: SIZE - HOP + length]

    def features(self, X):
        """batch x frames x bins (complex) -> batch x frames x 120, and the band powers."""
        P = (X.real ** 2 + X.imag ** 2) / (SIZE * SIZE)
        E = P @ self.gather.T
        L = torch.log10(E + 1e-12)
        return torch.cat([*self._levels(L), self._memory(X, P)], 2), E

    def _levels(self, L):
        """Running loudness: a short average that falls by no more than 2.5 dB per second. Running floor: a minimum that may
        rise by 1.5 dB per second, faster during the first second. Both in closed form (cumulative maximum and minimum)."""
        t = torch.arange(L.shape[1], device=L.device)
        loud = torch.log10(exponential(torch.pow(10.0, L).mean(2, keepdim=True), self.short) + 1e-12)
        fall = (0.25 * STEP * t)[None, :, None]
        m = torch.cummax(loud + fall, 1).values - fall
        rise = STEP * (0.15 + 1.5 * torch.exp(-t * STEP / 0.7))
        rise = (torch.cumsum(rise, 0) - rise[0])[None, :, None]
        f = torch.cummin(L - rise, 1).values + rise
        return (L - m) / 1.5, torch.clamp((L - f) / 1.5, 0, 4)

    def _memory(self, X, P):
        """Coherence of every bin with itself four frames earlier, averaged over the band by power."""
        S = SIZE * SIZE
        prev = torch.nn.functional.pad(X, (0, 0, 4, 0))[:, :-4]
        c = X * prev.conj() / S
        pp = (prev.real ** 2 + prev.imag ** 2) / S
        a = self.memory
        cr, ci, p0, p1 = (exponential(v, a) for v in (c.real, c.imag, P, pp))
        r = (cr ** 2 + ci ** 2) / (p0 * p1 + 1e-24)
        num, den = (r * P) @ self.gather.T, P @ self.gather.T
        return 2 * torch.clamp(num / (den + 1e-16), 0, 1) - 1


def exponential(x, a, dim=1):
    """y[t] = a y[t-1] + (1 - a) x[t], computed with a cascade of doubling steps (parallel, exact to rounding)."""
    y, k = x * (1 - a), 1
    n = x.shape[dim]
    while k < n and a ** k > 1e-7:
        y = y + (a ** k) * torch.nn.functional.pad(y, (0, 0, k, 0))[:, :-k]
        k *= 2
    return y
