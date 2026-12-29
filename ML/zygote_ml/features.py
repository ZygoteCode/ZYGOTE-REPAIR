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


def live_windows(half=128, hop=64):
    """Analysis and synthesis window of the Live quality (Source/DSP/Core/Stft.h, Mauler & Martin 2007): the newest sample
    leaves 256 samples after it came."""
    rise = SIZE - half
    i = torch.arange(SIZE, dtype=torch.float64)
    end = i - (SIZE - 2 * half)
    hann = lambda length, k: 0.5 - 0.5 * torch.cos(2 * math.pi * k / length)
    a = torch.where(i < rise, torch.sqrt(hann(2 * rise, i)), torch.sqrt(hann(2 * half, end)))
    product = torch.where(end >= 0, hann(2 * half, end), torch.zeros_like(i))
    return a.float(), torch.where(a > 1e-9, product / a.clamp(min=1e-9) * hop / half, torch.zeros_like(i)).float()


class Front:
    """live: the network hears the long window that ends steeply, as the Live quality of the plug-in does."""

    def __init__(self, device, live=False):
        n = torch.arange(SIZE, dtype=torch.float64)
        self.window = torch.sin(math.pi * n / SIZE).float().to(device) if not live else live_windows()[0].to(device)  # as StftWindow::design
        self.live = live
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

    def features(self, X, low=0):
        """batch x frames x bins (complex) -> batch x frames x 120, and the band powers. low: also the levels of so many of the
        lowest bins against the running loudness, on the scale of the bands, and in self.heights how far each of these bins stands above
        its own running floor: between two harmonics a band of the ear hears the voice, a single bin the noise."""
        P = (X.real ** 2 + X.imag ** 2) / (SIZE * SIZE)
        E = P @ self.gather.T
        L = torch.log10(E + 1e-12)
        f = torch.cat([*self._levels(L), self._memory(X, P)], 2)
        if low:
            t = torch.arange(P.shape[1], device=P.device)
            # Averages over 50 ms, from the first frame on; then the tracker of the bands.
            smooth = torch.log10(exponential(P[:, :, :low], self.memory) / (1 - self.memory ** (t + 1.0))[None, :, None] + 1e-12)
            self.heights = torch.clamp((smooth - self.under(smooth)) / 1.5, 0, 4)
            return f, E, (torch.log10(P[:, :, :low] + 1e-12) - self.loudness) / 1.5
        return f, E

    def _levels(self, L):
        """Running loudness: a short average that falls by no more than 2.5 dB per second. Running floor: a minimum that may
        rise by 1.5 dB per second, faster during the first second. Both in closed form (cumulative maximum and minimum)."""
        t = torch.arange(L.shape[1], device=L.device)
        loud = torch.log10(exponential(torch.pow(10.0, L).mean(2, keepdim=True), self.short) + 1e-12)
        fall = (0.25 * STEP * t)[None, :, None]
        m = self.loudness = torch.cummax(loud + fall, 1).values - fall
        return (L - m) / 1.5, torch.clamp((L - self.under(L)) / 1.5, 0, 4)

    def guide(self, X, low):
        """The lowest bins of another signal, which tells where the unwanted source sounds: level against its own running loudness, since nobody knows how loud a side-chain comes in. That
        loudness is never taken for less than 1e-8: of a side-chain that is silent nothing stands out."""
        P = (X.real ** 2 + X.imag ** 2)[:, :, :low] / (SIZE * SIZE)
        fall = (0.25 * STEP * torch.arange(P.shape[1], device=P.device))[None, :, None]
        loud = torch.log10(exponential(P.mean(2, keepdim=True), self.short) + 1e-12)
        m = (torch.cummax(loud + fall, 1).values - fall).clamp(min=-8.0)
        return ((torch.log10(P + 1e-12) - m) / 1.5).clamp(-4, 2)

    def taken(self, X, low):
        """The lowest bins of what a filter has taken out of the recording before the network heard it: level on the scale of the recording's own (features() has to have heard it). What is
        left of an echo goes with what was taken."""
        return ((torch.log10((X.real ** 2 + X.imag ** 2)[:, :, :low] / (SIZE * SIZE) + 1e-12) - self.loudness) / 1.5).clamp(min=-6)

    @staticmethod
    def under(L):
        """The running floor of levels, batch x frames x any."""
        t = torch.arange(L.shape[1], device=L.device)
        rise = STEP * (0.15 + 1.5 * torch.exp(-t * STEP / 0.7))
        rise = (torch.cumsum(rise, 0) - rise[0])[None, :, None]
        return torch.cummin(L - rise, 1).values + rise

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


PITCHES, SPAN = 64, 8  # values of the picture of the pitch, frames it is taken from


class Pitch:
    """A picture of the pitch: how alike the recording is to itself 2 to 15 ms ago, in 64 equal steps
    of the pitch between 500 and 65 Hz. One partial is hard to find in noise, the period that all of them share is not; and it tells every part of the
    spectrum where the partials of this voice lie. Autocorrelation of the compressed spectrum (after Tolonen & Karjalainen 2000), which
    neither formants nor coloured noise dominate, of the last eight frames added up again (59 ms), below 3 kHz."""

    def __init__(self, device):
        w = torch.sin(math.pi * torch.arange(SIZE, dtype=torch.float64) / SIZE) ** 2
        self.length = SIZE + (SPAN - 1) * HOP
        self.window = sum(torch.nn.functional.pad(w, (j * HOP, (SPAN - 1 - j) * HOP)) for j in range(SPAN)).float().to(device) * 0.5
        self.bins = 256  # of 4096: up to 3 kHz
        f = torch.arange(self.bins, dtype=torch.float64) * FS / 4096
        self.weight = (torch.clamp((f - 40) / 40, 0, 1) * torch.clamp((3000 - f) / 600, 0, 1)).float().to(device)
        self.edges = [round(FS / 500 * (500 / 65) ** (i / PITCHES)) for i in range(PITCHES + 1)]
        # Every value is the highest one of its cell.
        lag = torch.arange(self.edges[0], self.edges[-1])
        self.cell = (torch.searchsorted(torch.tensor(self.edges), lag, right=True) - 1).to(device)

    def __call__(self, x):
        """batch x samples -> batch x frames x 64; frame t ends at sample (t + 1) * 256."""
        out = []
        for v in x.split(2):
            v = torch.nn.functional.pad(v, (self.length - HOP, 0)).unfold(1, self.length, HOP)
            X = torch.fft.rfft(v * self.window, 4096)[:, :, : self.bins]
            P = (X.real ** 2 + X.imag ** 2 + 1e-12) ** (1 / 3) * self.weight
            r = torch.fft.irfft(P, 4096)[:, :, : self.edges[-1]]
            r = r[:, :, self.edges[0]:] / r[:, :, :1].clamp(min=1e-9)
            # In noise as loud as the voice the period still stands at a tenth: brought to the scale of the other inputs.
            out.append(5 * torch.full((*r.shape[:2], PITCHES), -1.0, device=r.device).scatter_reduce_(2, self.cell.expand(*r.shape[:2], -1), r, "amax"))
        return torch.cat(out)


FINE, SPREAD, LONG = 64, 4, 16  # lines of the fine view, lines per bin, frames it is taken from


class Fine:
    """The lowest 750 Hz with four times the resolution of a frame: lines 11.7 Hz apart, from sixteen frames. A window of 21 ms cannot tell the fundamental of a voice from the
    wind beside it, and what it measures of the wind jumps by 5 dB from frame to frame; over 100 ms they are two lines, and both stand still. No second transform is needed: a
    partial turns from frame to frame by an angle that belongs to its exact frequency, so the frames of one bin, each turned back by the angle of a line, add up for that
    line only. Level against the running loudness, like the levels of the bins."""

    def __init__(self, device):
        k, j = torch.arange(FINE // SPREAD, dtype=torch.float64), torch.arange(LONG, dtype=torch.float64)
        at = k[:, None] - 0.5 + (torch.arange(SPREAD, dtype=torch.float64)[None] + 0.5) / SPREAD  # place of every line, in bins
        w = torch.sin(math.pi * (j + 0.5) / LONG)
        self.turns = (torch.exp(0.5j * math.pi * at[:, :, None] * j) * w / w.sum()).to(torch.complex64).to(device)  # bin x line x frames back
        self.bins = FINE // SPREAD

    def __call__(self, X, loudness, late=0):
        """X: batch x frames x bins, 256 samples apart -> batch x frames x 64, as it was `late` frames before every frame: the sixteen frames then lie around the one that is
        answered."""
        x = torch.nn.functional.pad(X[:, :, : self.bins], (0, 0, LONG - 1, 0)).unfold(1, LONG, 1).flip(3)  # newest first
        z = torch.einsum("btkj,kdj->btkd", x, self.turns)
        v = (torch.log10((z.real ** 2 + z.imag ** 2).flatten(2) / (SIZE * SIZE) + 1e-12) - loudness) / 1.5
        return torch.nn.functional.pad(v, (0, 0, late, 0), value=-8.0)[:, : v.shape[1]] if late else v


def exponential(x, a, dim=1):
    """y[t] = a y[t-1] + (1 - a) x[t], computed with a cascade of doubling steps (parallel, exact to rounding)."""
    y, k = x * (1 - a), 1
    n = x.shape[dim]
    while k < n and a ** k > 1e-7:
        y = y + (a ** k) * torch.nn.functional.pad(y, (0, 0, k, 0))[:, :-k]
        k *= 2
    return y
