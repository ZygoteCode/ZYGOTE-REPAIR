"""Where a network against noise could do harm: kinds of voices and situations one by one, with material no training has heard.

    python -m zygote_ml.stress noise-voice-whisper noise-grid-b
    python -m zygote_ml.stress --wind wind-grid-b wind-grid-b3        the same voices under recorded wind

A better mean can hide a network that takes whispers for noise: the trial with the best votes of 27 December 2026 lost more of them, of singing and of laughs than the network it was to
replace, and the one for wind twice as much. For every kind: the gain in error (dB); how much of the voice is lost (share of its parts that end up more than 6 dB too low), first of
what could be heard in the recording, 6 dB or more over the defect, then of all; and how much quieter the pauses become (dB). A new network is taken only if it loses no more of what
could be heard than the one before in the mean (to a tenth of a percent), and nowhere a percent more."""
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
def windy(device):
    """The voices of scenes() under recorded wind, its lows raised as a capsule without a shield has them, from 3 dB louder than the voice to 9 dB below it."""
    names, x = scenes(device)
    keep = [i for i, n in enumerate(names) if n not in ("nobody speaks", "noise louder than the voice", "very quiet recording", "telephone")]
    path = CACHE / "stress.wind.npy"
    if not path.exists():
        m, rows = Mixer("wind", "valid", device, 99), []
        for i in keep:
            s = torch.from_numpy(np.array(x[i][1])).to(device)
            w = m.gusts.cut(*s.shape)
            low = m.shaped_like(w, lambda f: 1 / (1 + (f[None] / 120) ** 2))
            w = w / loudness(w)[:, None] + low / loudness(low)[:, None]
            rows.append(torch.stack([s + w / loudness(w)[:, None] * loudness(s)[:, None] * 10 ** (-m.u(-3, 9, len(s), 1) / 20), s]).cpu())
        np.save(path, torch.stack(rows).numpy())
    return [names[i] for i in keep], np.load(path)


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
    """(gain in error, share of the voice that is lost in %: of what could be heard, of all; change of the pauses in dB) of a batch."""
    a = SKIP * FS
    x, s, y = x[:, a:], s[:, a:], y[:, a:]
    P = lambda v: (lambda X: (X.real ** 2 + X.imag ** 2) @ front.gather.T)(front.stft(v))
    px, ps, py, pd = P(x), P(s), P(y), P(x - s)
    whole = ps.sum(2)
    top = whole.amax(1, keepdim=True).clamp(min=1e-9)
    audible = (ps > ps.amax((1, 2), keepdim=True) * 1e-4) & (whole > top * 1e-3)[:, :, None]
    share = lambda there: float(100 * (there & (py < ps * 0.25)).float().sum() / there.sum().clamp(min=1))
    pause = whole < top * 1e-4
    still = 10 * torch.log10((py.sum(2) * pause).sum(1) / (px.sum(2) * pause).sum(1).clamp(min=1e-12) + 1e-6)
    there = pause.sum(1) > 10
    e = lambda v: 10 * torch.log10((v - s).pow(2).sum(1) / s.pow(2).sum(1).clamp(min=1e-12) + 1e-4)
    return float((e(x) - e(y)).mean()) if float(s.abs().max()) > 0 else float("nan"), share(audible & (ps > pd * 4)), share(audible), float(still[there].mean()) if bool(there.any()) else float("nan")


def main():
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    runs = [a for a in sys.argv[1:] if a != "--wind"]
    names, x = (windy if "--wind" in sys.argv else scenes)(device)
    front = Front(device)
    rows = {r: [measure(v[0], v[1], answer(r, v[0], (), device), front) for v in (torch.from_numpy(np.array(q)).to(device) for q in x)] for r in runs}
    print("%-38s" % "gain dB | heard, lost % | all | pauses dB" + "".join("%-40s" % r[-34:] for r in runs))
    for i, n in enumerate(names):
        print("%-38s" % n + "".join("%+6.1f | %5.1f | %5.1f | %+6.1f      " % rows[r][i] for r in runs))
    print("%-38s" % "mean" + "".join("%+6.1f | %5.1f | %5.1f | %+6.1f      " % tuple(np.nanmean(np.array(rows[r]), 0)) for r in runs))
    if len(runs) > 1:
        # `laughing, coughing` comes from 21 short clips, and some of them are no voice at all (somebody eats an apple, a room rumbles): it is shown, but the other laughs decide.
        a, b = (np.array(rows[r])[np.array(names) != "laughing, coughing", 1] for r in (runs[0], runs[-1]))
        print(f"{runs[-1]} loses {b.mean():.1f} % of what could be heard, {runs[0]} {a.mean():.1f} %; a percent more in {int((b > a + 1).sum())} of {len(a)} situations: {'it may take its place' if b.mean() <= a.mean() + 0.1 and not (b > a + 1).any() else 'it may NOT take its place'}")


if __name__ == "__main__":
    main()
