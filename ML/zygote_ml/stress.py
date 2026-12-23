"""Where a network against noise could do harm: kinds of voices and situations one by one, with material no training has heard.

    python -m zygote_ml.stress noise-voice-whisper noise-grid-b

A better mean can hide a network that takes whispers for noise. For every kind: the gain in error (dB), how much of the voice is lost (share
of its audible parts that end up more than 6 dB too low), and how much quieter the pauses become (dB). A new network is taken only if it
loses no more than the one before in any row."""
from __future__ import annotations

import sys

import numpy as np
import torch

from . import nets
from .evaluate import SKIP, answer
from .features import Front
from .mixer import CACHE, FS, Mixer, convolve, loudness, without_rumble

SECONDS, COUNT = 8, 8


def kinds(m):
    """name: function that returns (recording, voice)."""
    b, n = COUNT, SECONDS * FS
    noise = lambda s, lo, hi: m.sounds(b, n) * loudness(s)[:, None] * 10 ** (-m.u(lo, hi, b, 1) / 20)
    plain = lambda pool: pool.cut(b, n)
    true = torch.ones(b, 1, dtype=torch.bool, device=m.device)

    def mixed(s, lo=5, hi=15):
        s = without_rumble(s)  # as the targets of the training: whoever takes the rumble of a studio away has not lost any voice
        return m.level(s + noise(s, lo, hi), s)

    def two():
        x, y = plain(m.books), plain(m.speech)
        return mixed(x + y / loudness(y)[:, None] * loudness(x)[:, None] * 0.7)

    def laughing():
        x = plain(m.speakers)
        return mixed(x / loudness(x)[:, None] * 0.05)

    def bursting():
        x = plain(m.outcries)
        return mixed(x / loudness(x)[:, None] * 0.05)

    def breathing():
        s = plain(m.books)
        return mixed(s + 2.0 * m.breathing(s), 15, 25)

    def telephone():
        x, s = mixed(plain(m.books))
        k = torch.arange(-255, 256, device=m.device)[None]
        c = 2 * 3400 / FS
        h = (c * torch.sinc(c * k) * torch.blackman_window(511, periodic=False, device=m.device)).expand(b, -1)
        return tuple(convolve(torch.nn.functional.pad(v, (0, 255)), h)[:, 255:] for v in (x, s))

    def room():
        s = plain(m.books)
        return mixed(convolve(s, m.responses(b)[0]))

    def quiet():
        x, s = mixed(plain(m.speech))
        g = 10 ** (-55 / 20) / loudness(x)[:, None]
        return x * g, s * g

    def nobody():
        x = m.sounds(b, n) * 0.03
        return x, torch.zeros_like(x)

    return {"readers": lambda: mixed(plain(m.books)), "studio voices": lambda: mixed(plain(m.speech)), "Mandarin": lambda: mixed(plain(m.readers)), "in a room": room,
            "whispering": lambda: mixed(m.revoiced(plain(m.books), ~true), 8, 18), "robot voice": lambda: mixed(m.revoiced(plain(m.books), true)), "singing": lambda: mixed(plain(m.singing)),
            "two people": two, "laughing, coughing": laughing, "laughs and cries of others": bursting, "breaths": breathing, "telephone": telephone, "very quiet recording": quiet,
            "noise louder than the voice": lambda: mixed(plain(m.books), -6, 0), "clean recording": lambda: mixed(plain(m.speech), 50, 60), "nobody speaks": nobody}


@torch.no_grad()
def scenes(device):
    path = CACHE / "stress.noise.npy"
    m = Mixer("noise", "valid", device, 4321)
    names = list(kinds(m))
    if not path.exists():
        rows = [torch.stack(make()) for make in kinds(m).values()]
        np.save(path, torch.stack(rows).cpu().numpy())
    return names, np.load(path)


@torch.no_grad()
def measure(x, s, y, front):
    """(gain in error, share of the voice that is lost in %, change of the pauses in dB) of a batch."""
    a = SKIP * FS
    x, s, y = x[:, a:], s[:, a:], y[:, a:]
    P = lambda v: (lambda X: (X.real ** 2 + X.imag ** 2) @ front.gather.T)(front.stft(v))
    px, ps, py = P(x), P(s), P(y)
    whole = ps.sum(2)
    top = whole.amax(1, keepdim=True).clamp(min=1e-9)
    audible = (ps > ps.amax((1, 2), keepdim=True) * 1e-4) & (whole > top * 1e-3)[:, :, None]
    lost = 100 * (audible & (py < ps * 0.25)).float().sum() / audible.sum().clamp(min=1)
    pause = whole < top * 1e-4
    still = 10 * torch.log10((py.sum(2) * pause).sum(1) / (px.sum(2) * pause).sum(1).clamp(min=1e-12) + 1e-6)
    there = pause.sum(1) > 10
    e = lambda v: 10 * torch.log10((v - s).pow(2).sum(1) / s.pow(2).sum(1).clamp(min=1e-12) + 1e-4)
    return float((e(x) - e(y)).mean()) if float(s.abs().max()) > 0 else float("nan"), float(lost), float(still[there].mean()) if bool(there.any()) else float("nan")


def main():
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    names, x = scenes(device)
    x = torch.from_numpy(x).to(device)
    front = Front(device)
    runs = sys.argv[1:]
    rows = {r: [measure(v[0], v[1], answer(r, v[0], (), device), front) for v in x] for r in runs}
    print("%-30s" % "gain dB | voice lost % | pauses dB" + "".join("%-30s" % r[-28:] for r in runs))
    worse = 0
    for i, n in enumerate(names):
        print("%-34s" % n + "".join("%+6.1f | %5.1f | %+6.1f      " % rows[r][i] for r in runs))
        worse += len(runs) > 1 and rows[runs[-1]][i][1] > rows[runs[0]][i][1] + 0.5
    if len(runs) > 1:
        print(f"{runs[-1]} loses more of the voice than {runs[0]} in {worse} of {len(names)} situations")


if __name__ == "__main__":
    main()
