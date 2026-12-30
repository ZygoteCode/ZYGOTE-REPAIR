"""Z-SmackNet: where does a mouth make a noise, and where is it over again? One answer every 2.7 ms.

    python -m zygote_ml.smack data        levels of the dialogues with the smacks that people marked (marks.py)
    python -m zygote_ml.smack train       a few minutes on the graphics card, writes ML/runs/smack-Live.pt and smack-Full.pt
    python -m zygote_ml.smack header      Source/DSP/Modules/MouthSmack.h

Real smacks last 74 ms in the median (24 to 199 for eight in ten), come before nearly every sentence, and most of them run into the breath that follows. Z-WhereNet looks for clicks of a few
milliseconds; this one looks for the whole event, with half a second of memory.

What it hears: the levels of thirteen bands, the loudest and the mean of four frames of 2.7 ms (the frames of MouthDeClick), against the loudest moment of the last seconds. Everything that can
happen to a recording on the way is done to the levels themselves: another microphone, noise that covers the rest, no highs, a room."""
from __future__ import annotations

import sys
import time

import numpy as np
import torch

from . import marks as K
from .mixer import CACHE, FS
from .where import EDGES, HOP, ROOT, RUNS, SIZE

POOL, STEP = 4, 4 * HOP  # frames per step; samples
LOWS = ((40, 180), (180, 420), (420, 1050))  # Hz, below the eleven bands of Z-WhereNet
FLOOR, SCALE = -120.0, 2.0  # of the levels as they are stored: half a dB per unit


def gather(device):
    f = torch.arange(SIZE // 2 + 1, device=device) * FS / SIZE
    e = [min(max(round(min(q, 0.47 * FS) * SIZE / FS), 2), SIZE // 2) for q in EDGES]
    for i in range(1, len(e)):
        e[i] = max(e[i], min(e[i - 1] + 1, SIZE // 2))
    g = torch.zeros(SIZE // 2 + 1, len(e) - 1 + 1, device=device)
    for b, (lo, hi) in enumerate(zip(e, e[1:])):
        g[lo:hi, b] = 1
    g[1: e[0], -1] = 1  # 375 Hz to 1 kHz: a frame of 2.7 ms has no more to say about the lows
    return g


BANDS = len(EDGES)  # eleven above 1 kHz and one below
UNKNOWN, ROOM, SMACK, BREATH, WORD, START = -1, 0, 1, 2, 3, 4


def levels(x, g=None):
    """batch x samples -> batch x steps x (loudest of four frames, their mean) of every band, dB. Step t holds the samples from t * 128 on."""
    g = gather(x.device) if g is None else g
    w = torch.sin(np.pi * (torch.arange(SIZE, device=x.device) + 0.5) / SIZE)
    X = torch.fft.rfft(x.unfold(1, SIZE, HOP) * w)
    P = (X.real ** 2 + X.imag ** 2) @ g * 4 / SIZE ** 2 + 1e-12
    n = P.shape[1] // POOL * POOL
    P = P[:, :n].reshape(len(x), n // POOL, POOL, -1)
    return torch.cat([10 * torch.log10(P.amax(2)), 10 * torch.log10(P.mean(2))], 2)


def stored(L):
    return ((L - FLOOR) * SCALE).round().clamp(0, 255).to(torch.uint8)


@torch.no_grad()
def data():
    """For every speaker: levels, and of every step what is known: SMACK, ROOM (nobody makes a sound, or the other speaker does), BREATH, WORD, START (the first 60 ms of a word and
    the 20 before it), UNKNOWN."""
    dev, t = torch.device("cuda" if torch.cuda.is_available() else "cpu"), time.time()
    g = gather(dev)
    for part in ("train", "valid", "final"):
        rows, labels, starts, about, at = [], [], [], [], 0
        for name in K.dialogues(part):
            for x, noises, words, other in K.load(name):
                v = torch.from_numpy(np.array(x)).to(dev)
                L = torch.cat([levels(c[None], g)[0] for c in torch.nn.functional.pad(v, (0, SIZE)).unfold(0, 60 * FS + SIZE, 60 * FS)] + [levels(v[len(v) // (60 * FS) * 60 * FS:][None], g)[0]]) if len(v) > 61 * FS else levels(v[None], g)[0]
                n = len(L)
                s = (torch.arange(n, device=dev) + 0.5) * STEP / FS
                inside = lambda q, w=0.0: torch.stack([(s > a[0] - w) & (s < a[1] + w) for a in q]).any(0) if q else torch.zeros(n, dtype=torch.bool, device=dev)
                high = 10 * torch.log10((10 ** (L[:, : BANDS - 1] / 10)).sum(1))  # the loudest frame of the step above 1 kHz
                spoken, breath, theirs = inside(words), inside([q for q in noises if q[2] in K.BREATHS]), inside(other)
                marked = inside(noises, 0.02)
                quiet = ~spoken & ~marked & ~theirs
                room = float(high[quiet].median()) if quiet.sum() > 100 else float(high.quantile(0.1))
                y = torch.full((n,), ROOM, dtype=torch.int8, device=dev)
                y[quiet & (high > room + 10)] = UNKNOWN  # nobody marked it, and it is no silence
                y[spoken] = WORD
                y[breath] = BREATH
                y[inside([(a - 0.02, a + 0.06) for a, _ in words]) & ~breath] = START
                y[inside([q for q in noises if q[2] not in (*K.BREATHS, "lipsmack")], 0.02)] = UNKNOWN
                y[inside([q for q in noises if q[2] == "lipsmack"], 0.012)] = UNKNOWN
                for a, b, k in noises:
                    if k == "lipsmack":
                        i = torch.nonzero((s > a - 0.004) & (s < b + 0.004))[:, 0]
                        if len(i) and float(high[i].max()) > room + 10:
                            y[i[high[i] > torch.maximum(high[i].max() - 25, torch.tensor(room + 8, device=dev))]] = SMACK
                            about.append((len(starts), round(a, 4), round(b, 4), round(float(high[i].max()) - room, 1)))
                rows.append(stored(L).cpu().numpy())
                labels.append(y.cpu().numpy())
                starts.append(at)
                at += n
        starts.append(at)
        L, y = np.concatenate(rows), np.concatenate(labels)
        np.savez(CACHE / f"smack.{part}.npz", levels=L, labels=y, starts=np.array(starts), events=np.array(about))
        print(f"{part}: {len(starts) - 1} speakers, {at * STEP / FS / 3600:.1f} h, {len(about)} smacks that can be heard, steps: smack {np.mean(y == SMACK):.4f}, breath {np.mean(y == BREATH):.3f}, word {np.mean(y >= WORD):.3f}, unknown {np.mean(y == UNKNOWN):.3f}, {time.time() - t:.0f} s", flush=True)


KERNEL, DILATIONS, UNITS = 3, (1, 2, 4, 8, 16, 32), 48  # sees 127 steps, 339 ms
USED = [0, 1, 2, 3, 4, 5, 6, 7, BANDS - 1]  # up to 9 kHz: the dialogues end at 10, and what it has never heard it shall not hear in the plug-in either
INPUTS = 2 * len(USED)
AHEAD = {"Live": 2, "Full": 6}  # steps between the newest one and the one that is judged: 5 and 16 ms. (64 ms found 82 of 100 instead of 80: not worth the latency.)
RELEASE = 5.0  # dB per second at which the loudest moment is forgotten
FAINT = 35.0  # dB below it, all bands together: the room that the network hears under everything. All dialogues have one; behind a gate there is none, and in silence it missed two smacks of three.
# The networks in MouthSmack.h were trained before it was there; with it they find as many as before in the dialogues, and 63 of 100 instead of 33 in gated ones.


class Smack(torch.nn.Module):
    def __init__(self, units=UNITS, dilations=DILATIONS):
        super().__init__()
        sizes = [INPUTS] + [units] * len(dilations)
        self.layers = torch.nn.ModuleList(torch.nn.Conv1d(a, b, KERNEL, dilation=d) for a, b, d in zip(sizes, sizes[1:], dilations))
        self.last = torch.nn.Conv1d(units, 1, 1)

    def forward(self, x):
        """batch x steps x inputs -> log-odds of every step."""
        y, past = x.transpose(1, 2), None
        for i, l in enumerate(self.layers):
            z = torch.relu(l(torch.nn.functional.pad(y, (l.dilation[0] * (KERNEL - 1), 0), value=-3.0 if i == 0 else 0.0)))
            y = z if i == 0 else y + z
        return self.last(y)[:, 0]


def heard(L):
    """Levels in dB -> what the network hears: against the loudest moment of the last seconds, with a faint room under everything."""
    whole = 10 * torch.log10((10 ** (L[:, :, [BANDS + b for b in USED]] / 10)).sum(2))
    t = torch.arange(whole.shape[1], device=L.device) * RELEASE * STEP / FS
    loud = (torch.cummax(whole + t, 1).values - t).clamp(min=-90)[:, :, None]
    P = 10 ** (L[:, :, USED + [BANDS + b for b in USED]] / 10) + 10 ** ((loud - FAINT) / 10) / BANDS
    return ((10 * torch.log10(P) - loud) / 20).clamp(-4, 1.5)


class Lives:
    """The dialogues on the card, and cuts of them as other microphones, rooms and noises would have given them."""

    def __init__(self, part, device, seed=0):
        d = np.load(CACHE / f"smack.{part}.npz")
        self.L, self.y = torch.from_numpy(d["levels"]).to(device), torch.from_numpy(d["labels"]).to(device)
        self.starts, self.events, self.device = d["starts"], d["events"], device
        self.unmarked = self.overheard()
        self.g = torch.Generator(device).manual_seed(seed)
        self.rng = np.random.default_rng(seed)
        self.at = torch.nonzero(self.y == SMACK)[:, 0].cpu().numpy()

    @torch.no_grad()
    def overheard(self):
        """Whoever marked these dialogues left out many smacks: of the two hundred events of which a first network was most certain and that nobody had marked, nearly all show the
        same line across all frequencies just before a breath or a word. What jumps up by 10 dB and is gone again within 20 ms is such a spike. At the beginning of a breath, and before a word if
        there is silence again behind it, it stays open what it is. Within a word it is the release of a consonant. Returns those steps, and marks them unknown."""
        out = torch.zeros(len(self.y), dtype=torch.bool, device=self.device)
        for a, b in zip(self.starts, self.starts[1:]):
            P = 10 ** ((self.L[a:b, :8].float() / SCALE + FLOOR) / 10)
            h, y = 10 * torch.log10(P.sum(1)), self.y[a:b]
            before = torch.stack([torch.roll(h, k) for k in range(3, 9)]).amax(0)
            after = torch.stack([torch.roll(h, -k) for k in range(4, 11)])
            room = h[y == ROOM].median() if bool((y == ROOM).any()) else h.quantile(0.1)
            spike = (h > before + 10) & (h > after.median(0).values + 9)
            silent = after.amin(0) < room + 8
            out[a:b] = spike & ((y == BREATH) | (y == ROOM) | ((y == START) & silent))
        wide = torch.nn.functional.max_pool1d(out.float()[None, None], 7, 1, 3)[0, 0] > 0
        self.y[wide & (self.y != SMACK) & (self.y != WORD)] = UNKNOWN
        return out

    @torch.no_grad()
    def taught(self, net, late, sure):
        """What a first network is sure of among the spikes that nobody marked are smacks, too: they are as many again as the marked ones."""
        z = answers(net, self, late)
        top = torch.nn.functional.max_pool1d(z[None, None], 5, 1, 2)[0, 0]
        new = self.unmarked & (top > sure) & (self.y != WORD)
        self.y[new] = SMACK
        self.at = torch.nonzero(self.y == SMACK)[:, 0].cpu().numpy()
        n = int((new & ~torch.nn.functional.pad(new, (1, 0))[:-1]).sum())
        print(f"{n} more from the first network; ", end="")

    def u(self, lo, hi, *shape):
        return lo + (hi - lo) * torch.rand(shape, device=self.device, generator=self.g)

    def cut(self, batch, long, share=0.7):
        """share: of the cuts that hold a smack for certain."""
        i = np.where(self.rng.random(batch) < share, self.at[self.rng.integers(0, len(self.at), batch)] - self.rng.integers(long // 4, long, batch), self.rng.integers(0, len(self.L) - long, batch))
        i = torch.from_numpy(np.clip(i, 0, len(self.L) - long)).to(self.device)[:, None] + torch.arange(long, device=self.device)
        return self.L[i].float() / SCALE + FLOOR, self.y[i].clone()

    def other(self, L, y):
        """The same as another recording would hold it."""
        b, n, _ = L.shape
        two = lambda v: torch.cat([v, v], 2)
        tilt = torch.cumsum(self.u(-1, 1, b, 1, BANDS) * self.u(0, 3.0, b, 1, 1), 2)  # an equaliser that wanders from band to band
        L = L + two(tilt - tilt.mean(2, keepdim=True)) + self.u(-14, 10, b, 1, 1)
        P = 10 ** (L / 10)
        some = (self.u(0, 1, b, 1, 1) < 0.35).float()  # a room: what was loud dies away by 60 dB in 0.1 to 1 s
        keep = 10 ** (-6 * STEP / FS / torch.exp(self.u(-2.3, 0.0, b, 1, 1)))
        tail, size = torch.zeros_like(P), 10 ** (self.u(-30, -10, b, 1, 1) / 10)
        t = torch.arange(96, device=self.device)[None, :, None]
        h = (keep ** t * size)[:, :, 0]
        k = torch.nn.functional.conv1d(torch.nn.functional.pad(P.transpose(1, 2).reshape(1, b * 2 * BANDS, n), (96, 0))[:, :, :-1], h.flip(1).repeat_interleave(2 * BANDS, 0)[:, None], groups=b * 2 * BANDS)
        P = P + some * k.reshape(b, 2 * BANDS, n).transpose(1, 2)
        top = P[:, :, BANDS:].sum(2).amax(1)[:, None, None]  # noise that covers the rest
        noise = top / BANDS * 10 ** ((self.u(-75, -30, b, 1, 1) + torch.cumsum(self.u(-2, 2, b, 1, BANDS), 2)) / 10)
        ripple = torch.log(self.u(1e-6, 1, b, n, BANDS)).neg()
        P = P + torch.cat([noise * (0.5 + ripple), noise * (0.75 + 0.25 * ripple)], 2) * (self.u(0, 1, b, 1, 1) < 0.6)
        edge = torch.randint(4, 8, (b, 1, 1), device=self.device, generator=self.g)  # no highs: telephones, old files
        index = torch.arange(BANDS, device=self.device)[None, None]
        gone = (index >= torch.where(self.u(0, 1, b, 1, 1) < 0.2, edge, torch.full_like(edge, 8))) & (index < BANDS - 1)
        P = torch.where(two(gone.expand(b, 1, -1)), top * 1e-9, P)
        return 10 * torch.log10(P + 1e-12), y


def loss(z, y, late, skip=140):
    """Every smack counts one, however long it is, and so does every stretch of 0.17 s without one: what is trained is what will be counted, events."""
    z, y = z[:, late + skip:], y[:, skip: y.shape[1] - late]
    yes, no = y == SMACK, (y == ROOM) | (y >= BREATH)
    bce = torch.nn.functional.softplus
    # smacks: steps in a row
    first = yes & ~torch.nn.functional.pad(yes, (1, 0))[:, :-1]
    number = torch.cumsum(first.flatten().long(), 0).reshape(y.shape) * yes
    count = int(first.sum())
    if count:
        i = number[yes] - 1
        size = torch.zeros(count, device=z.device).index_add_(0, i, torch.ones_like(z[yes]))
        inside = torch.zeros(count, device=z.device).index_add_(0, i, bce(-z[yes])) / size  # every step of it
        soft = torch.zeros(count, device=z.device).index_add_(0, i, torch.exp(z[yes].clamp(max=20)))
        any_ = bce(-torch.log(soft / size + 1e-6))  # at least the best ones
        hit = (0.8 * inside + 0.2 * any_).mean()  # all of it has to go: with one half each the network was sure of the loudest burst and let go of the others
    else:
        hit = z.sum() * 0
    n = z.shape[1] // 64 * 64
    q, m = (v[:, :n].reshape(-1, 64) for v in (z, no.float()))
    worst = torch.log((torch.exp(q.clamp(max=20)) * m).sum(1) / 64 + 1e-6)
    wrong = bce(worst + 2.0)[m.sum(1) > 20]
    even = (bce(z) * no * (1 + 2 * (y >= BREATH))).sum() / no.sum().clamp(min=1)
    return hit + (wrong.mean() if len(wrong) else 0) + 2.0 * even


@torch.no_grad()
def answers(net, lives, late):
    """Log-odds of every step of a collection, speaker by speaker, in its place."""
    out = torch.full((len(lives.L),), -20.0, device=lives.device)
    for a, b in zip(lives.starts, lives.starts[1:]):
        z = net(heard(lives.L[a:b][None].float() / SCALE + FLOOR))[0]
        out[a: b - late] = z[late:]
    return out


@torch.no_grad()
def figures(net, lives, late, rates=(0.5, 1.0, 2.0, 4.0)):
    """Share of the marked smacks that are found, %, at so many false events per minute of everything that is known to be none."""
    z = answers(net, lives, late)
    known = (lives.y == ROOM) | (lives.y >= BREATH)
    near = torch.nn.functional.max_pool1d((lives.y == SMACK).float()[None, None], 31, 1, 15)[0, 0] > 0
    known &= ~near
    peaks = known & (z >= torch.nn.functional.max_pool1d(torch.where(known, z, torch.full_like(z, -99))[None, None], 75, 1, 37)[0, 0])  # one event within 0.2 s
    minutes = float(known.sum()) * STEP / FS / 60
    wrong = z[peaks].sort(descending=True).values
    inner = z[peaks & (lives.y == WORD)]
    spoken = float((lives.y == WORD).sum()) * STEP / FS / 60
    best = []
    for s, a, b, _ in lives.events:
        o = int(lives.starts[int(s)])
        i, j = o + int(a * FS / STEP) - 2, o + int(b * FS / STEP) + 3
        best.append(z[i:j].max())
    best = torch.stack(best)
    limit = {r: wrong[int(r * minutes)] for r in rates}
    return {r: (100 * float((best > w).float().mean()), float(w), float((inner > w).sum()) / spoken) for r, w in limit.items()}


def fit(late, minutes=2.0, units=UNITS, dilations=DILATIONS, batch=64, long=1500, seed=1, device="cuda", say=print, teacher=None):
    dev = torch.device(device)
    torch.manual_seed(seed)
    T, V = Lives("train", dev, seed), Lives("valid", dev, 9)
    if teacher is not None:
        T.taught(*teacher)
    net = Smack(units, dilations).to(dev)
    opt, t0, step = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3), time.time(), 0
    while (gone := (time.time() - t0) / 60 / minutes) < 1:
        opt.param_groups[0]["lr"] = 4e-3 * min(1, (step + 1) / 100) * (0.02 + 0.98 * 0.5 * (1 + np.cos(np.pi * gone)))
        with torch.no_grad():
            x, y = T.other(*T.cut(batch, long))
        l = loss(net(heard(x)), y, late)
        opt.zero_grad(set_to_none=True)
        l.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        step += 1
    f = figures(net, V, late)
    say(f"{sum(p.numel() for p in net.parameters())} weights, {late} steps ahead, {step} steps in {time.time() - t0:.0f} s | " + ", ".join(f"{r:g} wrong a minute: {q[0]:.1f} % found (in words {q[2]:.1f})" for r, q in f.items()))
    return net, V


def header():
    from .tiny import array
    n = len(DILATIONS)
    out = ["#pragma once\n", "// Written by ML/zygote_ml/smack.py. Weights of Z-SmackNet, trained by this project on the HCRC Map Task dialogues (CC BY 4.0) with the lip smacks",
           "// that were marked in them by hand.", f"// {INPUTS} levels in, {n} layers of {UNITS} units over {KERNEL} steps, one output (log-odds).\n", "namespace zygote::repair::mouthsmack", "{",
           f"inline constexpr int kUnits = {UNITS}, kKernel = {KERNEL}, kLayers = {n}, kInputs = {INPUTS}, kPool = {POOL};",
           f"inline constexpr int kDilation[{n}] {{ {', '.join(map(str, DILATIONS))} }};", f"inline constexpr int kBand[{len(USED)}] {{ {', '.join(map(str, USED))} }}; // of the twelve of MouthDeClick"]
    for name in AHEAD:
        s = torch.load(RUNS / f"smack-{name}.pt", map_location="cpu", weights_only=True)
        out.append(f"inline constexpr int k{name}Ahead = {s['ahead']};")
        for i in range(n):  # units x kernel (oldest step first) x inputs
            out += [array(f"k{name}{i}", s["net"][f"layers.{i}.weight"].permute(0, 2, 1).numpy()), array(f"k{name}{i}Bias", s["net"][f"layers.{i}.bias"].numpy())]
        out += [array(f"k{name}Last", s["net"]["last.weight"].numpy()), array(f"k{name}LastBias", s["net"]["last.bias"].numpy())]
    (ROOT / "Source" / "DSP" / "Modules" / "MouthSmack.h").write_text("\n".join(out + ["} // namespace zygote::repair::mouthsmack\n"]), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    if sys.argv[1] == "data":
        data()
    elif sys.argv[1] == "train":
        minutes = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
        first, V = fit(24, minutes / 2)
        sure = figures(first, V, 24)[1.0][1]
        RUNS.mkdir(exist_ok=True)
        for name, late in AHEAD.items():
            print(f"{name}: ", end="", flush=True)
            net, V = fit(late, minutes, teacher=(first, 24, sure))
            # Zero is where one event a minute is wrong with people it has never heard.
            with torch.no_grad():
                net.last.bias -= figures(net, V, late)[1.0][1]
            judged = Lives("final", V.device, 3)
            print("   people who decided nothing: " + ", ".join(f"{r:g} wrong a minute: {q[0]:.1f} % found (in words {q[2]:.1f}, at {q[1]:.1f})" for r, q in figures(net, judged, late).items()), flush=True)
            torch.save({"net": net.state_dict(), "ahead": late}, RUNS / f"smack-{name}.pt")
        header()
    elif sys.argv[1] == "header":
        header()
