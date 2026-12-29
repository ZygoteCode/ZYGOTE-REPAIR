"""Training scenes, mixed on the GPU. Every task returns (what the network hears, what it should leave).

The defects follow Analysis/Python/zr/defects.py, but the code and the random ranges are separate, so that the final
figures are not measured on the training generator."""
from __future__ import annotations

import collections
import json
import math
import os
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import torch

from .features import BINS, SIZE, Front

FS = 48000
CACHE = Path(os.environ.get("ZYREPAIR_LAB", Path(__file__).resolve().parents[1])) / "cache"  # another copy of this code can use the same data


class Ahead:
    """Reads in the background what will be wanted next: the collections are larger than the memory, and half of the time a scene took the
    graphics card waited for the disk. read(length) gives one row."""
    WORKERS = None

    def __init__(self, read):
        self.read, self.ready, self.known, self.waiting, self.lock = read, {}, {}, {}, threading.Lock()
        if Ahead.WORKERS is None:
            Ahead.WORKERS = ThreadPoolExecutor(2)

    def take(self, count, length):
        q = self.ready.setdefault(length, collections.deque())
        rows = []
        for _ in range(count):
            try:
                rows.append(q.popleft())
            except IndexError:
                rows.append(self.read(length))
        self.known[length] = max(count, self.known.get(length, 0))
        with self.lock:
            more = max(0, self.known[length] + self.known[length] // 4 + 1 - len(q) - self.waiting.get(length, 0))
            self.waiting[length] = self.waiting.get(length, 0) + more
        for _ in range(more):
            Ahead.WORKERS.submit(self.fill, length)
        return rows

    def fill(self, length):
        try:
            self.ready[length].append(self.read(length))
        finally:
            with self.lock:
                self.waiting[length] -= 1


class Row:
    """A row of 16-bit samples in a .npy file. Read like any file: mapped into the memory, the collections would fill all of it with what
    was read once, and the programs of the user would have to make room."""

    def __init__(self, path):
        self.file, self.lock = open(path, "rb"), threading.Lock()
        version = np.lib.format.read_magic(self.file)
        shape, _, kind = (np.lib.format.read_array_header_1_0 if version == (1, 0) else np.lib.format.read_array_header_2_0)(self.file)
        if kind != np.int16:
            raise ValueError(f"{path}: not 16-bit samples")
        self.shape, self.begin = shape, self.file.tell()

    def __len__(self):
        return self.shape[-1]

    def read(self, at, length, row=0):
        with self.lock:
            self.file.seek(self.begin + 2 * (row * self.shape[-1] + at))
            return np.frombuffer(self.file.read(2 * min(length, self.shape[-1] - at)), np.int16)


class Pool:
    """A collection on the disk as one row of 16-bit samples: every cut comes from a random place of the whole of it. where: keeps
    only the files whose notes (prepare.py) pass. ahead: cuts are read in the background, in no fixed order."""

    def __init__(self, name, device, seed=0, where=None, ahead=False):
        self.lock = threading.Lock()
        self.ahead = Ahead(self.one) if ahead else None
        self.x = Row(CACHE / f"{name}.npy")
        self.info = json.loads((CACHE / f"{name}.json").read_text())
        self.rng = np.random.default_rng(seed)
        self.device = device
        self.places = None
        if where is not None and "notes" in self.info:
            starts, notes = self.info["starts"], self.info["notes"]
            self.places = [(starts[i], starts[i + 1]) for i in range(len(notes)) if where(notes[i])]
            self.weights = np.cumsum([b - a for a, b in self.places], dtype=np.float64)
            self.weights /= self.weights[-1]

    def one(self, length):
        with self.lock:
            lo, hi = (0, len(self.x)) if self.places is None else self.places[int(np.searchsorted(self.weights, self.rng.random()))]
            lo, hi = (lo, hi) if hi - lo > length else (max(0, min(lo, len(self.x) - length - 1)), len(self.x))
            i = int(self.rng.integers(lo, max(lo + 1, min(hi, len(self.x)) - length)))
        out = np.zeros(length, np.int16)
        piece = self.x.read(i, length)
        out[: len(piece)] = piece
        return out

    def raw(self, batch, length):
        """batch x length on the graphics card, 16 bits."""
        rows = [self.one(length) for _ in range(batch)] if self.ahead is None else self.ahead.take(batch, length)
        return torch.from_numpy(np.stack(rows) if batch else np.empty((0, length), np.int16)).to(self.device, non_blocking=True)

    def cut(self, batch, length, g=None):
        return self.raw(batch, length).float() / 32768

    def varied(self, batch, length, g, share=0.6, reach=0.27):
        return varied([(self, batch)], length, g, share, reach)


SINC = {}


def varied(rows, length, g, share=0.6, reach=0.27, taps=6, steps=512):
    """Cuts of several collections, [(pool, count), ..], below each other. A share of them runs up to a fifth faster or slower: other
    pitches and other vocal tracts than those of the recorded speakers. Windowed sinc with 2 x taps points from a table."""
    batch, device = sum(n for _, n in rows), rows[0][0].device
    x = torch.cat([p.raw(n, int(length * 2 ** reach) + 2 * taps + 2) for p, n in rows if n]).float() / 32768
    u = lambda: torch.rand(batch, 1, device=device, generator=g)
    r = torch.where(u() < share, 2 ** ((2 * u() - 1) * reach), torch.ones(batch, 1, device=device))
    if device not in SINC:
        d = torch.arange(steps + 1, dtype=torch.float64)[:, None] / steps - torch.arange(1 - taps, taps + 1, dtype=torch.float64)[None]
        SINC[device] = (torch.sinc(d) * torch.cos(0.5 * math.pi * (d / taps).clamp(-1, 1)) ** 2).float().to(device)
    # Position in 1/2^20 of a sample: whole numbers stay exact over the whole cut.
    o = torch.arange(length, device=device)[None] * torch.round(r * 2 ** 20).long()
    k = o >> 20
    w = SINC[device][((o & (2 ** 20 - 1)) + 2 ** 10) >> 11]  # batch x length x 2 taps
    return (x.unfold(1, 2 * taps, 1)[torch.arange(batch, device=device)[:, None], k + 1] * w).sum(2)


def stretched(x, length, r, taps=6, steps=512):
    """x: batch x signals x samples, all signals of a scene at the same speed r (batch x 1); length samples of them."""
    device = x.device
    if device not in SINC:
        varied([(Still(device), 1)], 8, None)
    o = torch.arange(length, device=device)[None] * torch.round(r * 2 ** 20).long()
    k = (o >> 20).clamp(max=x.shape[2] - 2 * taps - 1)
    w = SINC[device][((o & (2 ** 20 - 1)) + 2 ** 10) >> 11]
    y = [(v.unfold(1, 2 * taps, 1)[torch.arange(len(v), device=device)[:, None], k] * w).sum(2) for v in x.unbind(1)]
    return torch.stack(y, 1)


class Still:
    def __init__(self, device):
        self.device = device

    def raw(self, batch, length):
        return torch.zeros(batch, length, dtype=torch.int16, device=self.device)


def convolve(x, h):
    n = x.shape[-1] + h.shape[-1]
    n = 1 << math.ceil(math.log2(n))
    return torch.fft.irfft(torch.fft.rfft(x, n) * torch.fft.rfft(h, n), n)[..., : x.shape[-1]]


def without_rumble(x, low=30.0, high=60.0):
    """Nothing below 30 Hz, everything from 60 Hz on, without phase. No voice is down there, but the rumble of studios and streets is: in a
    third of the clean recordings only 16 to 21 dB below the voice, half as much as a trained network leaves of the noise over all
    frequencies. As a part of the target it taught the networks to keep what they are to take away."""
    n = x.shape[-1]
    f = torch.linspace(0, FS / 2, n // 2 + 1, device=x.device)
    return torch.fft.irfft(torch.fft.rfft(x) * torch.sin(0.5 * math.pi * ((f - low) / (high - low)).clamp(0, 1)) ** 2, n)


def loudness(x, frame=960):
    """RMS of the active parts."""
    e = x.unfold(-1, frame, frame).pow(2).mean(-1)
    top = e.max(-1, keepdim=True).values
    on = (e > top * 1e-3).float()
    return ((e * on).sum(-1) / on.sum(-1).clamp(min=1)).sqrt().clamp(min=1e-5)


def drawn(names, r, share=2):
    """The order in which the rooms come. Every second one is a measured one: they are fewer than the computed ones, and nearer to where the plug-in will be used. A measured one is drawn by
    the room, not by the response: until 0.3 a stairway and a corridor were 156 of 370, and all baths and kitchens together 8."""
    rooms, made = {}, r.permutation([i for i, n in enumerate(names) if n.startswith("computed")])
    for i, n in enumerate(names):
        if not n.startswith("computed"):
            rooms.setdefault(n, []).append(i)
    rooms = [r.permutation(v) for v in rooms.values()]
    if not len(made):
        share = 1
    count = max(share * len(made) // max(1, share - 1), 4 * len(rooms)) if share > 1 else 64 * len(rooms)
    real = []
    for turn in range(count // share // len(rooms) + 1):
        real += [int(rooms[k][turn % len(rooms[k])]) for k in r.permutation(len(rooms))]
    return np.array([real[k // share] if k % share == 0 else made[(k - k // share - 1) % len(made)] for k in range(count)])


class Mixer:
    MORE = {"clip": 1, "reverb": 1, "music": 1}  # task: further signals a network hears beside the first
    GUIDED = ("bleed",)  # what a scene of these returns behind the target is no second version of the recording: the side-chain, and what the filter behind it took out. Only their levels are heard

    def sources(self):
        return {k: v.info["source"] for k, v in vars(self).items() if isinstance(v, Pool)}

    def __init__(self, task, split, device, seed=0, ahead=False, live=False):
        """ahead: reads in the background (training only: the scenes are then not the same every time). live: for a network of Live."""
        self.task, self.split, self.device = task, split, device
        self.g = torch.Generator(device).manual_seed(seed)
        pool = lambda name, k, where=None: Pool(f"{name}.{split}", device, seed + k, where, ahead)
        self.speech, self.singing, self.noise = pool("speech", 0), pool("singing", 1), pool("noise", 2)
        self.more = (CACHE / f"spaces.{split}.npy").exists() and (CACHE / f"crowds.{split}.npy").exists()  # the collections of release 0.2
        if self.more:
            # What is to be freed of a room has to be dry itself: only readers whose words end quickly. And whoever is to learn what the air
            # of a p does to a microphone must not hear it in the voices that are right.
            self.books = pool("books", 3, {"reverb": lambda n: n["decay"] >= 320, "wind": lambda n: n["pops"] < -28}.get(task))
            self.events, self.crowds, self.speakers = pool("events", 4), pool("crowds", 5), pool("speakers", 6)
            # Every one of these readers sits in a room that is heard.
            self.readers = None if task == "reverb" else pool("readers", 10, (lambda n: n["pops"] < -28) if task == "wind" else None)
            # Recorded at home, close to the microphone: a room is heard in them, and with three in five the air of a sigh as well. Against wind the others stay: with the short clips of
            # `speakers` alone, 1.3 hours, the network knew every laugh of the training by heart and took those of anybody else for wind.
            self.outcries = pool("bursts", 11, (lambda n: n["pops"] < -28) if task == "wind" else None) if task != "reverb" and (CACHE / f"bursts.{split}.npy").exists() else None
            if task == "wind":
                self.gusts = pool("gusts", 7)
            # Since 0.4: singers who scream, growl and shriek, and singers of songs without their band. And whole songs, as they leak out of headphones or come from next door.
            there = lambda name: (CACHE / f"{name}.{split}.npy").exists()
            self.screams, self.acapella = (pool(name, 12 + k) if there(name) else None for k, name in enumerate(("screams", "acapella")))
            self.songs = pool("songs", 14) if task in ("bleed", "noise") and there("songs") else None
            if task in ("bleed", "music", "noise"):
                self.music = pool("music", 8)
            if task in ("music", "bleed"):
                self.tones = pool("tones", 9)
            self.spaces = np.load(CACHE / f"spaces.{split}.npy", mmap_mode="r")
            names, r = json.loads((CACHE / f"spaces.{split}.json").read_text())["names"], np.random.default_rng(seed)
            self.order = drawn(names, r)
            self.rooms = torch.from_numpy(np.array(self.spaces[np.sort(self.order[:480])])).to(device)
        else:
            self.rooms = torch.from_numpy(np.load(CACHE / f"rooms.{split}.npy")).to(device)
        self.front = Front(device)
        self.breaths = torch.from_numpy(np.load(CACHE / "breaths.train.npy")).to(device)  # those kept for the figures are not in it
        made = task + "-live" if live and (CACHE / f"pairs.{task}-live.{split}.json").exists() else task
        note = CACHE / f"pairs.{made}.{split}.json"
        self.pairs = Row(CACHE / f"pairs.{made}.{split}.npy") if note.exists() else None
        self.finished = (lambda v: v["count"] * v["seconds"] * FS)(json.loads(note.read_text())) if note.exists() else 0  # the file may still be growing
        self.coming = Ahead(self.pair) if ahead and self.pairs is not None else None
        self.turn = 0

    # ---- random numbers
    def u(self, lo, hi, *shape):
        return lo + (hi - lo) * torch.rand(shape, device=self.device, generator=self.g)

    def n(self, *shape):
        return torch.randn(shape, device=self.device, generator=self.g)

    def chance(self, p, batch):
        return (torch.rand(batch, 1, device=self.device, generator=self.g) < p).float()

    def renew(self):
        """Other rooms, a few at a time."""
        if self.more and len(self.spaces) > len(self.rooms):
            k = self.turn % len(self.rooms)
            self.rooms[k: k + 24] = torch.from_numpy(np.array(self.spaces[np.sort(self.order[[(self.turn + i) % len(self.order) for i in range(min(24, len(self.rooms) - k))]])])).to(self.device)
            self.turn += 24

    # ---- material
    # How loud the noise of a collection can be at most, against the voice, dB: a held note must never pass for it.
    QUIETER = {"speech": -34, "books": -38, "readers": -34, "singing": -44, "speakers": -36, "bursts": -44, "acapella": -42, "screams": -50}

    def quieted(self, x, most):
        """Takes the noise of the recording itself out of voices. The studio recordings have it 42 dB below the voice, the worst tenth 37, the readers 48:
        as a part of the target it taught every network to leave the pauses at -40 dB, and that is what listeners heard. Quieter networks leave -50.
        The noise of a bin is what its quietest moments hold (they come in every scene); gains fall steeply below four times that, and a frame that holds
        nothing else falls altogether. most: batch x 1, dB."""
        n, x = x.shape[1], without_rumble(x)
        X = self.front.stft(torch.nn.functional.pad(x, (0, SIZE)))
        P = X.real ** 2 + X.imag ** 2
        S = torch.nn.functional.avg_pool2d(P[:, None], (7, 5), 1, (3, 2), count_include_pad=False)[:, 0]
        whole = P.sum(2)
        top = whole.amax(1, keepdim=True).clamp(min=1e-9)
        there = whole > top * 1e-8  # digital silence says nothing about the noise
        few = torch.where(there[:, ::4, None], S[:, ::4], torch.full_like(S[:, ::4], 1e12)).sort(1).values
        k = (0.08 * there[:, ::4].sum(1)).long().clamp(min=0, max=few.shape[1] - 1)
        N = 1.64 * few[torch.arange(len(x), device=x.device), k]  # batch x bins; the factor from the quietest twelfth to the mean, measured on noise
        voice = (whole * (whole > top * 1e-3)).sum(1) / (whole > top * 1e-3).sum(1).clamp(min=1)
        N = N * (voice * 10 ** (most[:, 0] / 10) / N.sum(1).clamp(min=1e-12)).clamp(max=1)[:, None]
        r = S / N[:, None].clamp(min=1e-12)
        g = (r / 4).clamp(max=1) ** 2.5
        alone = torch.nn.functional.avg_pool1d(r[:, :, 2:256].clamp(max=8).mean(2)[:, None], 5, 1, 2, count_include_pad=False)
        open_ = torch.nn.functional.max_pool1d(((alone - 1.3) / 0.7).clamp(0, 1), 9, 1, 4)[:, 0]
        return self.front.istft(X * (g * (0.01 + 0.99 * open_[:, :, None])).clamp(min=3e-3), n)

    def voice(self, b, n, singing=0.25, pairs=0.08):
        """A quarter sings: held notes that fade are what a network takes for noise first, and this is a plug-in for music."""
        x = self.spoken(b, n, singing)
        # Laughing, coughing, sighing; where the room is to go they are fewer, because some of them were recorded in one.
        # (With a quarter of the scenes 0.2 lost 2 % of the strong parts of 32 such sounds with nobody speaking beside them.)
        many = 0.35 if self.task != "reverb" else 0.12
        self.odd = torch.zeros(b, n, device=self.device)  # where they are: what a network loses of them is counted by itself (losses.Kept)
        if self.more:  # sometimes nobody says a word, and they are all there is
            some = (self.chance(0.3 * many, b)[:, 0] > 0).nonzero()[:, 0]
            if len(some):
                x = x.index_copy(0, some, self.utterances(len(some), n))
                self.odd[some] = 1.0
        # Whispering, breathy and robot voices. No collection has them, and to a network that never heard them they are noise.
        kind = self.u(0, 1, b, 1)
        some = (kind[:, 0] < 0.17).nonzero()[:, 0]
        if len(some):
            k, y = kind[some], x[some]
            w = self.revoiced(y, k > 0.13)
            x = x.index_copy(0, some, torch.where((k < 0.08) | (k > 0.13), w, y + w * self.u(0.1, 0.8, len(some), 1)))
        # Breaths belong to the speaker. Read sentences have few of them, and a network takes what it does not know away.
        x = x + self.breathing(x) * self.chance(0.4, b)
        if self.more:
            # Mostly nobody speaks meanwhile: standing alone they passed for noise, and two thirds of them were lost.
            y, there = self.uttering(x)
            some = self.chance(many, b)
            x = x * (1 - there * some * self.chance(0.7, b)) + y * some
            self.odd = torch.maximum(self.odd, there * some)
        # Two people at once: both are wanted.
        some = (self.chance(pairs, b)[:, 0] > 0).nonzero()[:, 0]
        if len(some):
            y = self.spoken(len(some), n)
            x = x.index_add(0, some, y / loudness(y)[:, None] * loudness(x[some])[:, None] * 10 ** (self.u(-8, 1, len(some), 1) / 20))
        x = without_rumble(x)
        # An overdriven microphone is no reason to take the voice away either.
        top = x.abs().amax(1, keepdim=True).clamp(min=1e-4) * self.u(0.15, 0.7, b, 1)
        x = torch.where(self.chance(0.05, b) > 0, top * torch.tanh(x / top), x)
        # Sometimes nobody speaks for a while.
        t = torch.arange(n, device=self.device) / FS
        a, long = self.u(0, max(n / FS - 1, 0.1), b, 1), self.u(0.8, 6.0, b, 1)
        pause = torch.clamp((t - a) / 0.03, 0, 1) * torch.clamp((a + long - t) / 0.03, 0, 1) * self.chance(0.35, b)
        return self.colour(x * (1 - pause), 6.0)

    def spoken(self, b, n, singing=0.0):
        # Many kinds of voices weigh more than many hours of one kind: a thousand readers of 17 languages in their own rooms, a hundred in
        # a studio, a hundred of a language with tones, and singers.
        pools = [self.singing, self.books, self.readers, self.speech] if self.more else [self.singing, self.speech]
        share = [singing, 0.45 * (1 - singing), 0.2 * (1 - singing) * (self.readers is not None)] if self.more else [singing]
        names = ("singing", "books", "readers", "speech") if self.more else ("singing", "speech")
        if self.more and self.acapella is not None and self.screams is not None:  # of ten who sing four hold single notes and scales, four sing a song, two scream
            pools, names = [self.acapella, self.screams, *pools], ("acapella", "screams", *names)
            share = [0.4 * singing, 0.2 * singing, 0.4 * singing, *share[1:]]
        kind = np.searchsorted(np.cumsum(share), self.speech.rng.random(b), side="right")
        x = varied([(p, int((kind == i).sum())) for i, p in enumerate(pools) if p is not None], n, self.g)
        most = torch.cat([torch.full((int((kind == i).sum()), 1), float(self.QUIETER[names[i]]), device=self.device) for i, p in enumerate(pools) if p is not None])
        x = self.quieted(x, most)
        return x[torch.randperm(b, device=self.device, generator=self.g)]

    def utterances(self, b, n):
        """Laughing, crying, coughing, sighing: clips from Freesound, which hold all kinds, and bursts of more than two hundred people, which hold many voices.
        With the first ones alone, 832 clips, every network took a long laugh of a person it had not heard for noise."""
        k = b if self.outcries is None else int((self.speakers.rng.random(b) < 0.4).sum())
        x = varied([(self.speakers, k)] + ([(self.outcries, b - k)] if self.outcries is not None else []), n, self.g)
        most = torch.cat([torch.full((c, 1), float(self.QUIETER[q]), device=self.device) for q, c in (("speakers", k), ("bursts", b - k))])
        return self.quieted(x, most)[torch.randperm(b, device=self.device, generator=self.g)]

    def uttering(self, x):
        """Sounds of a speaker that are no words, one or two in a scene, in the same room as the voice, and where they are (0 to 1)."""
        b, n = x.shape
        y = self.utterances(b, n)
        t = torch.arange(n, device=self.device) / FS
        e = torch.zeros_like(y)
        for _ in range(2):
            a, long = self.u(0, max(n / FS - 1, 0.1), b, 1), self.u(0.5, 3.0, b, 1)
            e = torch.maximum(e, torch.clamp((t - a) / 0.05, 0, 1) * torch.clamp((a + long - t) / 0.05, 0, 1) * self.chance(0.7, b))
        return y * e * loudness(x)[:, None] / 0.05 * 10 ** (self.u(-14, 3, b, 1) / 20), e

    def crowd(self, b, n):
        """Many people in a room: recorded, or five to fourteen voices of the collections. Nobody stands out."""
        if self.crowds.rng.random() < 0.4:
            y = self.crowds.cut(b, n)
        else:
            y = torch.zeros(b, n, device=self.device)
            for k in range(int(self.crowds.rng.integers(5, 15))):
                v = self.books.cut(b, n)
                y = y + v * 10 ** (self.u(-6, 2, b, 1) / 20)
            y = convolve(y, self.responses(b)[0])
        return y / y.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4)

    def limited(self, *signals):
        """A share of the recordings has no highs: telephones, old recorders, low rates."""
        b, n = signals[0].shape
        some = (self.chance(0.1, b)[:, 0] > 0).nonzero()[:, 0]
        if not len(some):
            return signals
        k = torch.arange(-255, 256, device=self.device)[None]
        c = 2 * 10 ** self.u(3.53, 4.2, len(some), 1) / FS  # 3.4 to 16 kHz
        h = c * torch.sinc(c * k) * torch.blackman_window(511, periodic=False, device=self.device)
        return tuple(x.index_copy(0, some, convolve(torch.nn.functional.pad(x[some], (0, 255)), h)[:, 255:]) for x in signals)

    def breathing(self, x):
        """Recorded breaths in the gaps between the words, 10 to 32 dB below them."""
        b, n = x.shape
        loud, length = loudness(x)[:, None], self.breaths.shape[1]
        if n <= length:
            return torch.zeros_like(x)
        e = torch.nn.functional.avg_pool1d(x[:, None] ** 2, 960, 480)
        busy = torch.nn.functional.max_pool1d((e > (0.08 * loud[:, None]) ** 2).float(), 5, 1, 2)
        gap = 1 - torch.nn.functional.interpolate(busy, n, mode="linear", align_corners=False)[:, 0]
        y = torch.zeros_like(x)
        for _ in range(max(2, round(0.8 * n / FS))):
            i = torch.randint(0, len(self.breaths), (b,), device=self.device, generator=self.g)
            at = torch.randint(0, n - length, (b, 1), device=self.device, generator=self.g)
            y.scatter_add_(1, at + torch.arange(length, device=self.device), self.breaths[i].float() * (loud * 10 ** (self.u(-32, -10, b, 1) / 20) / (0.05 * 32768)))
        return y * gap

    def revoiced(self, x, robot):
        """The same words with another source: noise that follows the envelope of the voice in time and frequency, with less at
        the bottom, so that vowels are weaker against consonants (whispering), or pulses of one pitch (where robot is true)."""
        b, n = x.shape
        P = self.front.stft(torch.nn.functional.pad(x, (0, SIZE)))
        P = P.real ** 2 + P.imag ** 2
        P[:, :, :3] = 0  # rumble below the voice
        P = (P - 4 * P.kthvalue(max(1, P.shape[1] // 10), 1, keepdim=True).values).clamp(min=0)  # and the noise of the recording
        wide = 2 * int(torch.randint(5, 10, (1,), device=self.device, generator=self.g)) + 1  # 500 to 900 Hz hide every harmonic
        E = torch.nn.functional.avg_pool1d(P, wide, 1, wide // 2, count_include_pad=False)
        f = torch.arange(BINS, device=self.device) * FS / SIZE
        corner = self.u(250, 1400, b, 1, 1)
        E = torch.where(robot[:, :, None], E, E * (f / corner) ** 2 / (1 + (f / corner) ** 2))
        turns = torch.arange(n + SIZE, device=self.device)[None] * self.u(70, 320, b, 1) / FS
        pulses = (turns.floor() > torch.nn.functional.pad(turns, (1, 0))[:, :-1].floor()).float()
        source = torch.where(robot, pulses / pulses.pow(2).mean(1, keepdim=True).sqrt() + 0.1 * self.n(b, 1).abs() * self.n(b, n + SIZE), self.n(b, n + SIZE))
        N = self.front.stft(source) / math.sqrt(SIZE / 2)
        y = self.front.istft(torch.sqrt(E) * N, n)
        return y / loudness(y)[:, None] * loudness(x)[:, None]

    def colour(self, x, db):
        """Random smooth equaliser: other microphones, other distances."""
        b, n = x.shape
        k = 10
        curve = self.n(b, 1, k) * db / 2
        size = 2048
        curve = torch.nn.functional.interpolate(curve, size // 2 + 1, mode="linear", align_corners=True)[:, 0]
        # The knots lie on a logarithmic frequency axis.
        f = torch.linspace(0, 1, size // 2 + 1, device=self.device)
        p = (torch.log2(f * 1000 + 1) / math.log2(1001) * (size // 2)).long()
        h = torch.fft.irfft(10 ** (curve[:, p] / 20), size)
        h = torch.roll(h, size // 2, 1) * torch.hann_window(size, device=self.device)
        return convolve(torch.nn.functional.pad(x, (0, size // 2)), h)[:, size // 2:]

    def shaped(self, b, n, power):
        """Gaussian noise with the given power spectrum (function of the frequency in Hz, batch x bins)."""
        s = torch.fft.rfft(self.n(b, n))
        f = torch.linspace(0, FS / 2, s.shape[1], device=self.device).clamp(min=5.0)
        y = torch.fft.irfft(s * torch.sqrt(power(f)), n)
        return y / y.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-9)

    def clicks(self, s, n):
        """Clicks of tongue and lips, one to three close together, where words begin and end and in between: damped tones, short noise,
        falling tones, and sharp pieces of recorded sounds. The generator of the tests (zr/defects.py) is another one."""
        b, long, most = s.shape[0], 640, max(4, round(7 * n / FS))
        t = torch.arange(long, device=self.device) / FS
        u = lambda lo, hi: self.u(lo, hi, b, most, 1)
        tau = 10 ** u(-3.75, -2.6)
        f, g, slide = 10 ** u(2.85, 4.02), 10 ** u(2.9, 4.1), u(0.4, 1.0)
        phase = lambda hz: 2 * math.pi * hz * t + u(0, 6.28)
        fall = 2 * math.pi * f * (slide * t + (1 - slide) * tau * (1 - torch.exp(-t / tau)))
        kind = u(0, 1)
        noise = self.n(b, most, long)
        noise = noise - torch.roll(noise, 1, 2) * u(0, 0.98)
        y = torch.where(kind < 0.4, torch.sin(phase(f)) + u(0, 1) * torch.sin(phase(g)) + u(0, 0.6) * noise, torch.where(kind < 0.6, torch.sin(fall + u(0, 6.28)) + 0.2 * noise, noise))
        y = y * torch.exp(-t / tau)
        if self.more:
            x = self.events.cut(b, n + long)
            x = x - torch.nn.functional.avg_pool1d(x[:, None], 25, 1, 12)[:, 0]
            p = torch.multinomial(torch.nn.functional.max_pool1d(x[:, None].abs(), 48, 48)[:, 0, : (n - long) // 48] ** 4 + 1e-12, most, True, generator=self.g) * 48
            cut = torch.gather(x[:, None].expand(b, most, -1), 2, p[:, :, None] + torch.arange(long, device=self.device))
            y = torch.where(kind > 0.85, cut * torch.exp(-t / (2 * tau)), y)
        y = y * torch.clamp(t / 10 ** u(-4.6, -3.7), 0, 1)
        y = y / y.abs().amax(2, keepdim=True).clamp(min=1e-6)
        # Where: near the borders of the words, or anywhere; followers a few milliseconds after the one before.
        e = s.unfold(1, 960, 480).pow(2).mean(2) + 1e-9
        step = torch.nn.functional.pad(torch.log10(e[:, 3:] / e[:, :-3]).abs().clamp(0, 3), (1, 2))
        at = torch.multinomial(step ** 2 + 0.05, most, True, generator=self.g) * 480 + (self.u(-0.09, 0.05, b, most) * FS).long()
        follow = self.u(0, 1, b, most) < 0.4
        for k in range(1, most):
            at[:, k] = torch.where(follow[:, k], at[:, k - 1] + (self.u(0.003, 0.03, b) * FS).long(), at[:, k])
        there = self.u(0, 1, b, most) < self.u(0.05, 1, b, 1)
        level = loudness(s)[:, None] * 4 * 10 ** (self.u(-44, -14, b, most) / 20) * there
        out = torch.zeros(b, n + 2 * long, device=self.device)
        i = at.clamp(0, n)[:, :, None] + torch.arange(long, device=self.device)
        return out.scatter_add_(1, i.reshape(b, -1), (y * level[:, :, None]).reshape(b, -1))[:, :n]

    def make_mouth(self, b, n):
        """The voice without the noises of the mouth, in the same room. Every voice has some of its own, 120 to 160 a minute in the collections: the
        small detector of Mouth De-Click has taken them out of the target (pairs.py). Before that the network was told to take the computed
        ones and to leave the real ones."""
        clean, s, _ = self.paired(b, n)
        c = self.clicks(s, n) * (1 - self.chance(0.1, b))
        h, _ = self.responses(b)
        room = self.chance(0.55, b) > 0
        clean, s, c = (torch.where(room, convolve(v, h), v) for v in (clean, s, c))
        back = self.sounds(b, n) * 10 ** (-self.u(26, 60, b, 1) / 20) * self.chance(0.6, b) * loudness(s)[:, None]
        return self.level(s + c + back, clean + back)

    def raw_mouth(self, b, n):
        """Voices as they are: the module takes their own clicks out."""
        s = self.voice(b, n, 0.2, 0.03)
        return self.level(s, s)

    def shaped_like(self, x, power):
        """x through a filter with the given power response (function of the frequency in Hz, batch x bins), without phase."""
        n = x.shape[1]
        f = torch.linspace(0, FS / 2, n // 2 + 1, device=self.device).clamp(min=5.0)
        return torch.fft.irfft(torch.fft.rfft(x) * torch.sqrt(power(f)), n)

    def whistles(self, b, n):
        """Tones that stand still: a coil, a monitor, a charger, a fridge, the mains with their harmonics. The collections of noises hold few of them, and what a network has not met
        it leaves where it is: steady tones under a voice went through every trial of 0.3. A voice is never like that: its partials move, and there are many of them."""
        t = torch.arange(n, device=self.device) / FS
        turn = lambda *shape: self.u(0, 2 * math.pi, *shape)
        y = torch.zeros(b, n, device=self.device)
        for k in range(3):
            f, slow = 10 ** self.u(2.2, 4.2, b, 1), self.u(0.02, 0.5, b, 1)  # 160 Hz to 16 kHz
            far = 10 ** self.u(-4.0, -2.5, b, 1) * self.chance(0.5, b)  # how far it wanders: up to 0.3 %, once in 2 to 50 s
            phase = 2 * math.pi * f * (t - far / (2 * math.pi * slow) * torch.cos(2 * math.pi * slow * t + turn(b, 1))) + turn(b, 1)
            swell = 1 + self.u(0, 0.6, b, 1) * self.chance(0.4, b) * torch.sin(2 * math.pi * self.u(0.1, 6, b, 1) * t + turn(b, 1))
            y = y + torch.sin(phase) * swell * (1.0 if k == 0 else 10 ** (self.u(-16, 0, b, 1) / 20) * self.chance(0.4, b))
        mains = torch.where(self.chance(0.6, b) > 0, 50.0, 60.0) * (1 + self.u(-0.002, 0.002, b, 1))
        h = torch.arange(1, 33, device=self.device)[None]
        size = h ** -self.u(0.2, 1.8, b, 1) * torch.where(h % 2 == 1, torch.ones(b, 1, device=self.device), self.u(0, 1, b, 1)) * 10 ** (self.n(b, 32) * 4 / 20)
        start, z = turn(b, 32), torch.zeros(b, n, device=self.device)
        for i in range(32):
            z = z + size[:, i: i + 1] * torch.sin(2 * math.pi * mains * (i + 1) * t + start[:, i: i + 1])
        size = lambda v: v / v.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4)
        return torch.where(self.chance(0.35, b) > 0, size(z), size(y))

    def sounds(self, b, n):
        """Recorded noise, sometimes two at once, sometimes synthetic hiss or rumble, sometimes a tone that stands still in it."""
        x, y = self.noise.cut(2 * b, n).chunk(2)
        x = x / x.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4)
        y = y / y.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4)
        slope = self.u(-2.2, 0.6, b, 1)
        z = self.shaped(b, n, lambda f: (f[None] / 1000) ** slope)
        w = self.u(0, 1, b, 3)
        w = w * (torch.rand(b, 3, device=self.device, generator=self.g) < torch.tensor([0.8, 0.35, 0.45], device=self.device)) + 1e-3
        x = w[:, :1] * x + w[:, 1:2] * y + w[:, 2:] * z
        if self.more:
            v = self.events.varied(b, n, self.g)
            v = v / v.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4)
            r = x / x.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-5)
            x = torch.where(self.chance(0.55, b) > 0, v + r * self.u(0, 1, b, 1) ** 2, r)
            some = (self.chance(0.12, b)[:, 0] > 0).nonzero()[:, 0]
            if len(some):
                x = x.index_copy(0, some, self.crowd(len(some), n) + x[some] * self.u(0, 0.5, len(some), 1))
            if self.task == "noise":  # a radio, a television, a band next door
                some = (self.chance(0.07, b)[:, 0] > 0).nonzero()[:, 0]
                if len(some):
                    v = self.band(len(some), n)
                    if self.songs is not None:
                        v = torch.where(self.chance(0.5, len(some)) > 0, self.songs.varied(len(some), n, self.g, 0.3, 0.1), v)
                        v = v / loudness(v)[:, None].clamp(min=1e-4)
                    v = convolve(v, self.responses(len(some))[0])
                    x = x.index_copy(0, some, v / v.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-4) + x[some] * self.u(0, 0.5, len(some), 1))
        some = (self.chance(0.12, b)[:, 0] > 0).nonzero()[:, 0]
        if len(some):
            r = x[some] / x[some].pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-5)
            x = x.index_copy(0, some, self.whistles(len(some), n) + r * self.u(0, 2, len(some), 1))
        x = self.colour(x, 6.0)
        return x / x.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-5)

    def responses(self, b, early=0.05, measured=0.45, longest=1.6, dying=0.0, nearer=(-12, 6)):
        """(response, its first 50 ms): measured or computed rooms, and noise with frequency-dependent decay. dying: instead of a cut after 50 ms the room of
        the target falls by 60 dB within so many seconds. nearer: how much louder everything after the direct sound of a measured room may become, dB."""
        measured = 0.75 if self.more else measured
        n = self.rooms.shape[1]
        t = torch.arange(n, device=self.device) / FS
        t60, split = self.u(0.15, longest, b, 1), self.u(0.35, 1.0, b, 1)
        low = self.shaped(b, n, lambda f: 1 / (1 + (f[None] / 2500) ** 4))
        high = self.shaped(b, n, lambda f: (f[None] / 2500) ** 4 / (1 + (f[None] / 2500) ** 4) * 0.5)
        begin = self.u(0.002, 0.02, b, 1)
        tail = (low * torch.exp(-6.908 * t / t60) + high * torch.exp(-6.908 * t / (t60 * split))) * torch.clamp((t - begin) / 0.01, 0, 1)
        k = torch.zeros(b, n, device=self.device)
        i = (self.u(0.001, 0.05, b, 12) * FS).long()
        k.scatter_add_(1, i, self.n(b, 12) * torch.exp(-i / FS / 0.025) * 0.5)
        ratio = self.u(-6, 12, b, 1)
        late = tail / tail.pow(2).sum(1, keepdim=True).sqrt() + 0.6 * k / k.pow(2).sum(1, keepdim=True).sqrt().clamp(min=1e-6)
        h = late / late.pow(2).sum(1, keepdim=True).sqrt() * 10 ** (-ratio / 20)
        h = torch.roll(h, 48, 1)
        h[:, 48] += 1.0
        m = self.rooms[torch.randint(0, len(self.rooms), (b,), device=self.device, generator=self.g)].float()
        # The distance of measured rooms varies through the level of everything after the direct sound.
        m[:, 48 + 120:] *= 10 ** (self.u(*nearer, b, 1) / 20)
        h = torch.where(self.chance(measured, b) > 0, m, h)
        e = h.clone()
        if dying:
            e = e * 10 ** (-3 * (torch.arange(n, device=self.device) - 48).clamp(min=0) / FS / dying)
        else:
            e[:, 48 + int(early * FS):] = 0
        return h, e

    def level(self, mix, target):
        g = 10 ** (self.u(-52, -8, mix.shape[0], 1) / 20) / loudness(mix)[:, None]
        # Of an overdriven recording the target is the louder one.
        g = torch.minimum(g, 0.98 / torch.maximum(mix.abs().amax(1, keepdim=True), target.abs().amax(1, keepdim=True)).clamp(min=1e-6))
        return mix * g, target * g

    # ---- tasks
    def make(self, b, n):
        self.odd = None  # scenes that were made before (pairs.py) do not tell
        signals = getattr(self, "make_" + self.task)(b, n)
        if not self.more or self.task == "clip":  # what is cut off has sharp corners: there the voice is limited before
            return signals
        return self.arriving(*self.limited(*signals))

    def arriving(self, *signals):
        """One take in five begins behind something far quieter: the tone of an empty room, a fader that is still down, another region of the track. The floor of a recording follows downwards at
        once and rises by 1.5 dB a second. Behind eight seconds at -80 dBFS everything in a take stood far above it, and networks that had never met that took wind for a voice: up to 6 dB
        more error, for as long as the take was (2026-12-29). Near silence itself never reaches a network (Features.h). A side-chain does not know about the fader."""
        b, n = signals[0].shape
        t, begin, fade = torch.arange(n, device=self.device)[None], self.u(0.06, 0.45, b, 1) * n, self.u(0.003, 0.1, b, 1) * FS
        up = ((t - begin) / fade).clamp(0, 1)
        if self.task in ("noise", "wind", "bleed"):
            # And one in eight keeps everybody waiting: for up to seven seconds there is nothing but the defect. After a minute of that De-Noise of 0.3 erred by 1.2 dB more, by 5 in one take of six.
            silent = signals[1] * (1 - up) * self.chance(0.125, b)
            signals = (signals[0] - silent, signals[1] - silent, *signals[2:])
        low = 10 ** (-self.u(20, 65, b, 1) / 20 * self.chance(0.2, b))
        g = low + (1 - low) * up
        return tuple(x if self.task == "bleed" and k == 2 else x * g for k, x in enumerate(signals))

    def make_noise(self, b, n):
        s = self.voice(b, n)
        h, _ = self.responses(b)
        s = torch.where(self.chance(0.35, b) > 0, convolve(s, h), s)  # a room is not noise: it stays
        # One in ten is almost clean: the network has to learn to leave a good recording alone.
        # Half of the others are hard cases: that is where a network can still learn something about being understood.
        snr = torch.where(self.chance(0.1, b) > 0, self.u(32, 70, b, 1), torch.where(self.chance(0.5, b) > 0, self.u(-6, 14, b, 1), self.u(-5, 32, b, 1)))
        v = self.sounds(b, n) * loudness(s)[:, None] * 10 ** (-snr / 20)
        return self.level(s + v, s)

    def pair(self, long):
        with self.speech.lock:
            i = int(self.speech.rng.integers(0, self.finished - long))
        return np.stack([self.pairs.read(i, long, k) for k in range(self.pairs.shape[0])])

    def paired(self, b, n):
        """(after the signal processing, target, recording, what else there is) of finished scenes (pairs.py), some of them at another speed."""
        if self.pairs is None:  # none were made: the recording takes the place of the result
            x, s, *more = getattr(self, "raw_" + self.task)(b, n)
            return x, s, x, *more
        long = int(n * 1.2) + 16
        x = torch.from_numpy(np.stack([self.pair(long) for _ in range(b)] if self.coming is None else self.coming.take(b, long))).to(self.device).float() / 32768
        if self.task == "reverb":  # clipping is compared sample by sample, and instruments go lower than voices
            x = without_rumble(x)
        # Corners are smeared at another speed, and no recording comes to De-Clip like that.
        y = x[:, :, 8: 8 + n] if self.task == "clip" else stretched(x, n, torch.where(self.chance(0.5, b) > 0, self.u(0.85, 1.19, b, 1), torch.ones(b, 1, device=self.device)))
        y = y * torch.where(self.chance(0.5, b) > 0, 1.0, -1.0)[:, :, None]
        return tuple(y.unbind(1))

    def make_reverb(self, b, n):
        return self.alone(*self.paired(b, n))

    def alone(self, first, target, came, *guide):
        """With the engine Neural there is no prediction: the network hears the recording twice, and nothing of a side-chain. It has to know that, too."""
        some = self.chance(0.15, len(first)) > 0
        return torch.where(some, came, first), target, came, *(torch.where(some, torch.zeros_like(g), g) for g in guide)

    def make_clip(self, b, n):
        """One in eight was never cut: a network that may change every sample has to know what a good recording is."""
        first, target, came = self.paired(b, n)
        good = self.chance(0.125, b) > 0
        return torch.where(good, target, first), target, torch.where(good, target, came)

    def raw_clip(self, b, n):
        """(overdriven, whole), as recordings are met. A curve bends the voice: hard like a converter, soft like a preamplifier, or anything between them, on both sides
        alike, unevenly, or on one side only. Then it goes on through a chain, and that is what 0.2 had never heard: after nothing but a high-pass at 80 Hz not one
        plateau is flat, and De-Clip did nothing at all. The target goes through the same chain, but for the curve. (Encoders: pairs.py.)
        What was cut may be anything that was in front of the microphone: a network that had met quiet rooms only took loud noise for the traces of clipping and
        doubled it. One scene in six was never bent, and three in ten are cut and left like that: with one in ten a network lost a little on clean cuts, where 0.2 was at home."""
        s = self.voice(b, n, 0.2, 0.04)
        h, _ = self.responses(b)
        s = torch.where(self.chance(0.35, b) > 0, convolve(s, h), s)
        loud = torch.where(self.chance(0.45, b) > 0, self.u(-6, 22, b, 1), self.u(22, 60, b, 1))
        s = s + self.sounds(b, n) * loudness(s)[:, None] * 10 ** (-loud / 20) * self.chance(0.8, b)
        some = (self.chance(0.12, b)[:, 0] > 0).nonzero()[:, 0]  # instruments, with a voice or without
        if len(some):
            v = self.instruments(len(some), n)
            s = s.index_copy(0, some, v + s[some] / loudness(s[some])[:, None] * self.u(0, 1.5, len(some), 1) * self.chance(0.6, len(some)))
        s, = self.limited(s)
        s = s / s.abs().amax(1, keepdim=True).clamp(min=1e-5)
        want = self.u(1.5, 22, b, 1)  # ratio of the voice to what is cut off, dB
        plain = self.chance(0.3, b)
        hard = (self.chance(0.55, b) + plain) > 0
        knee = 2 ** self.u(0.6, 4.0, b, 1)  # 1.5 (tape) to 16 (nearly hard)
        kind = self.u(0, 1, b, 1)
        side = torch.where(kind < 0.15, self.u(1.0, 2.0, b, 1), torch.where(kind < 0.27, torch.full((b, 1), 1e3, device=self.device), torch.ones(b, 1, device=self.device)))  # the lower side against the upper one
        lean = self.u(-0.15, 0.15, b, 1) * self.chance(0.15, b)  # an offset in front of the curve

        def bent(t):
            x = s + lean
            top = torch.where(x > 0, t, t * side)
            soft = x / (1 + (x.abs() / top) ** knee) ** (1 / knee)
            return torch.where(hard, torch.minimum(torch.maximum(x, -t * side), t), soft) - lean
        lo, hi = torch.full((b, 1), 1e-3, device=self.device), torch.full((b, 1), 4.0, device=self.device)
        for _ in range(18):
            t = torch.sqrt(lo * hi)
            y = bent(t)
            g = (y * s).sum(1, keepdim=True) / y.pow(2).sum(1, keepdim=True).clamp(min=1e-9)  # a soft curve makes everything a little quieter: that is no distortion
            r = 10 * torch.log10(s.pow(2).sum(1, keepdim=True) / ((g * y - s).pow(2).sum(1, keepdim=True) + 1e-9))
            r = torch.where(hard, 10 * torch.log10(s.pow(2).sum(1, keepdim=True) / ((y - s).pow(2).sum(1, keepdim=True) + 1e-9)), r)
            lo, hi = torch.where(r < want, t, lo), torch.where(r < want, hi, t)
        x = torch.where(self.chance(0.16, b) > 0, s, bent(t))
        # The chain behind it, for both.
        cut = self.chance(0.5, b) * (1 - plain) * 10 ** self.u(1.15, 2.15, b, 1)  # high-pass from 14 to 140 Hz, of first or second order, with its phase
        order = torch.where(self.chance(0.6, b) > 0, 2, 1)
        f = torch.linspace(0, FS / 2, n // 2 + 1, device=self.device)[None].clamp(min=0.01)
        z = 1j * f / cut.clamp(min=1e-3)
        H = torch.where(cut > 0, torch.where(order == 2, z ** 2 / (z ** 2 + 1.4142 * z + 1), z / (z + 1)), torch.ones_like(z))
        x, s = (torch.fft.irfft(torch.fft.rfft(v) * H, n) for v in (x, s))
        some = (self.chance(0.25, b)[:, 0] * (1 - plain[:, 0]) > 0).nonzero()[:, 0]  # another rate, another microphone cable: no highs behind the curve
        if len(some):
            k = torch.arange(-255, 256, device=self.device)[None]
            c = 2 * 10 ** self.u(3.85, 4.32, len(some), 1) / FS  # 7 to 21 kHz
            h = c * torch.sinc(c * k) * torch.blackman_window(511, periodic=False, device=self.device)
            x, s = (v.index_copy(0, some, convolve(torch.nn.functional.pad(v[some], (0, 255)), h)[:, 255:]) for v in (x, s))
        hiss = self.n(b, n) * 10 ** (self.u(-75, -50, b, 1) / 20) * self.chance(0.25, b) * (1 - plain)
        x, s = x + hiss, s + hiss  # it is not for De-Clip to take it away
        top = torch.maximum(x.abs().amax(1, keepdim=True), s.abs().amax(1, keepdim=True)).clamp(min=1e-5)
        g = 0.8 / top * 10 ** (self.u(-14, 0, b, 1) / 20)  # with room above the peaks for a reconstruction that goes too far
        return x * g, s * g

    def raw_reverb(self, b, n):
        s = self.voice(b, n)
        # What a listener calls dry (judged by a model of listeners' votes on 14 voices in measured rooms, 1 to 5): the voice itself 4.30, the room dying within
        # 20 ms 4.25, 50 ms 4.18, 100 ms 3.89, 300 ms 3.11; the first 50 ms kept as they are, which was the target until 0.2: 2.59, and the whole room 2.46.
        # (Two decibels more room than until 0.3: where somebody stands two metres from the microphone is where the votes were lowest.)
        h, e = self.responses(b, dying=0.05, nearer=(-10, 8))
        dry = self.chance(0.12, b)
        wet, near = convolve(s, h), convolve(s, e)
        wet = torch.where(dry > 0, s, wet)
        near = torch.where(dry > 0, s, near)
        v = self.sounds(b, n) * loudness(wet)[:, None] * 10 ** (-self.u(18, 45, b, 1) / 20) * self.chance(0.6, b)
        return self.level(wet + v, near + v)

    def make_music(self, b, n):
        return self.alone(*self.paired(b, n))

    def raw_music(self, b, n):
        """Instruments in rooms and halls, a quarter of them with a singer. The target keeps what comes within 50 ms of the direct sound."""
        y = torch.zeros(b, n, device=self.device)
        for k in range(4):
            kind = self.u(0, 1, b, 1)
            # Dry notes and pieces, sounds of many instruments (some of them with a little room), computed ones.
            v = torch.where(kind < 0.65, self.tones.varied(b, n, self.g), torch.where(kind < 0.85, self.music.varied(b, n, self.g), 0.05 * self.instruments(b, n)))
            y = y + v / loudness(v)[:, None].clamp(min=1e-4) * 10 ** (self.u(-12, 0, b, 1) / 20) * (1.0 if k == 0 else self.chance((0.6, 0.45, 0.3)[k - 1], b))
        s = self.spoken(b, n, 1.0)
        y = y / loudness(y)[:, None] + s / loudness(s)[:, None].clamp(min=1e-4) * 10 ** (self.u(-6, 8, b, 1) / 20) * self.chance(0.25, b)
        y = self.colour(y, 6.0)
        h, e = self.responses(b, measured=0.6, longest=3.0)
        dry = self.chance(0.1, b)
        wet, near = torch.where(dry > 0, y, convolve(y, h)), torch.where(dry > 0, y, convolve(y, e))
        v = self.sounds(b, n) * loudness(wet)[:, None] * 10 ** (-self.u(30, 60, b, 1) / 20) * self.chance(0.5, b)
        return self.level(wet + v, near + v)

    def bursts(self, s, n):
        """Air bursts of p, b and t: low-passed turbulence with a fast rise, 15 - 120 ms long, mostly where the voice begins."""
        b = s.shape[0]
        t = torch.arange(n, device=self.device) / FS
        corner, steep = self.u(35, 220, b, 1), self.u(3.0, 6.0, b, 1)
        y = self.shaped(b, n, lambda f: 1 / (1 + (f[None] / corner) ** steep))
        y = y + self.u(0, 2, b, 1) * torch.cos(2 * math.pi * (self.u(8, 45, b, 1) * t + self.u(0, 1, b, 1)))
        e = s.unfold(1, 960, 480).pow(2).mean(2) + 1e-9
        rise = torch.nn.functional.pad(torch.log10(e[:, 3:] / e[:, :-3]).clamp(0, 3), (0, 3))
        env = torch.zeros(b, n, device=self.device)
        for _ in range(max(1, round(1.25 * n / FS))):
            at = torch.multinomial(rise ** 2 + 0.02, 1, generator=self.g).float() * 480 / FS + self.u(-0.03, 0.03, b, 1)
            up, down = 10 ** self.u(-3.0, -1.9, b, 1), 10 ** self.u(-1.9, -0.95, b, 1)
            d = t - at
            env = torch.maximum(env, torch.where(d < 0, torch.clamp(1 + d / up, min=0), torch.exp(-d / down)) * 10 ** (self.u(-16, 4, b, 1) / 20) * self.chance(0.6, b))
        y = y * env
        peak = lambda v: v.abs().amax(1, keepdim=True).clamp(min=1e-6)
        return y / peak(y) * peak(s) * 10 ** (self.u(-10, 9, b, 1) / 20)

    def make_wind(self, b, n):
        """Turbulence at the microphone: wind, the air bursts of plosives, or both. The noise around goes with it: recorded wind hisses and rustles over the whole band, and a
        network that had to keep every other noise kept that as well (0.2: pauses at -30 dB, the network of De-Noise at -47 on the same recordings)."""
        s = self.voice(b, n)
        h, _ = self.responses(b)
        s = torch.where(self.chance(0.3, b) > 0, convolve(s, h), s)
        corner, slope = self.u(12, 90, b, 1), self.u(1.8, 4.4, b, 1)
        w = self.shaped(b, n, lambda f: 1 / (1 + (f[None] / corner) ** 2) ** (slope / 2))
        k = max(2, round(2.5 * n / FS))
        gust = torch.nn.functional.interpolate(self.u(-28, 6, b, 1, k), n, mode="linear", align_corners=True)[:, 0]
        flutter = torch.nn.functional.interpolate(self.n(b, 1, max(2, round(16 * n / FS))) * 3.0, n, mode="linear", align_corners=True)[:, 0]
        w = w * 10 ** ((gust + flutter) / 20)
        if self.more:  # recorded wind alone or on top of the computed one, with its lows raised as a capsule without a shield has them
            r = self.gusts.varied(b, n, self.g)
            low = self.shaped_like(r, lambda f: 1 / (1 + (f[None] / self.u(40, 400, b, 1)) ** 2))
            r = r / loudness(r)[:, None] + low / loudness(low)[:, None] * self.u(0, 3, b, 1)
            # Seven scenes of ten, half of them until 0.3: the network of version 0.1 knew the computed wind only, and left most recorded wind alone.
            w = torch.where(self.chance(0.7, b) > 0, r + w / loudness(w)[:, None] * self.u(0, 0.7, b, 1), w)
        w = w / loudness(w)[:, None] * loudness(s)[:, None] * 10 ** (-self.u(-14, 22, b, 1) / 20)
        kind = self.u(0, 1, b, 1)  # an eighth without any wind
        w = w * ((kind > 0.125) & (kind < 0.75)).float() + self.bursts(s, n) * (kind > 0.55).float()
        back = self.sounds(b, n) * 10 ** (-self.u(8, 45, b, 1) / 20) * self.chance(0.6, b) * loudness(s)[:, None]
        # Strong wind drives the microphone or its converter over the edge, softly or hard: the voice is bent with it.
        x = s + w + back
        top = x.abs().amax(1, keepdim=True).clamp(min=1e-6) * self.u(0.25, 0.9, b, 1)
        kind = self.u(0, 1, b, 1)
        loud = w.abs().amax(1, keepdim=True) > 0.3 * s.abs().amax(1, keepdim=True)
        x = torch.where((kind < 0.12) & loud, top * torch.tanh(x / top), torch.where((kind > 0.12) & (kind < 0.24) & loud, torch.minimum(torch.maximum(x, -top), top), x))
        return self.level(x, s)

    def instruments(self, b, n):
        """Notes with harmonics and plucked or held envelopes, and drums: enough to teach what is not a voice."""
        t = torch.arange(n, device=self.device) / FS
        y = torch.zeros(b, n, device=self.device)
        for _ in range(3):
            step = self.u(0.12, 0.7, b, 1)
            index = (t[None] / step).long()
            notes = 55 * 2 ** (torch.randint(0, 48, (b, 256), device=self.device, generator=self.g) / 12)
            f = torch.gather(notes, 1, index.clamp(max=255))
            local = t[None] - index * step
            env = torch.exp(-local / self.u(0.06, 1.2, b, 1)) * torch.clamp(local / self.u(0.002, 0.03, b, 1), 0, 1)
            phase = 2 * math.pi * f * local
            bright = self.u(0.6, 2.2, b, 1)
            tone = sum(torch.sin(h * phase) * h ** -bright * (f * h < 14000) for h in range(1, 13))
            y = y + tone * env * self.u(0, 1, b, 1)
        beat = self.u(0.2, 0.6, b, 1)
        local = torch.remainder(t[None], beat)
        kick = torch.sin(2 * math.pi * (55 * local + 3 * (1 - torch.exp(-local * 30)))) * torch.exp(-local / 0.09)
        snare = self.shaped(b, n, lambda f: 1 / (1 + (1200 / f[None]) ** 2)) * torch.exp(-torch.remainder(t[None] + beat / 2, beat) / 0.07)
        hat = self.shaped(b, n, lambda f: (f[None] / 8000).clamp(max=1) ** 4) * torch.exp(-torch.remainder(t[None], beat / 4) / 0.025)
        y = y + self.chance(0.6, b) * (2 * kick + snare * self.u(0, 1, b, 1) + hat * self.u(0, 0.5, b, 1))
        return y / loudness(y)[:, None]

    def band(self, b, n):
        """One to three recorded instruments at once, or the computed ones."""
        y = self.instruments(b, n)
        z = torch.zeros(b, n, device=self.device)
        for k in range(3):
            v = self.music.varied(b, n, self.g)
            z = z + v * 10 ** (self.u(-10, 0, b, 1) / 20) * (1.0 if k == 0 else self.chance(0.5, b))
        return torch.where(self.chance(0.6, b) > 0, z / loudness(z)[:, None], y)

    def make_bleed(self, b, n):
        first, target, came, side = self.alone(*self.paired(b, n))
        return first, target, side, came - first

    def leaking(self, v):
        """How another source gets into the microphone: out of headphones, near and thin, or across the room."""
        b, n = v.shape
        h, _ = self.responses(b)
        far = h.clone()
        far[:, 48: 60] *= self.u(0.05, 0.5, b, 1)  # it comes from further away: more room, less of the direct sound
        near = h.clone()
        near[:, 60:] *= 10 ** (self.u(-30, -10, b, 1) / 20)
        phones = self.chance(0.35, b)
        path = torch.where(phones > 0, near, far)
        y = convolve(v, path)
        # Whoever sings moves the head, and the way of the sound changes: a filter that has learned the old one leaves more for a while.
        other = path.roll(1, 0).clone()
        other[:, 60:] = 0.5 * other[:, 60:] + 0.5 * path[:, 60:].roll(37, 1)
        x = torch.nn.functional.interpolate(self.u(-1.5, 1.5, b, 1, max(2, round(n / FS / 2))), n, mode="linear", align_corners=True)[:, 0].clamp(-0.5, 0.5) + 0.5
        moving = self.chance(0.3, b) * x
        y = self.colour(y + moving * (convolve(v, torch.where(phones > 0, torch.where(torch.arange(path.shape[1], device=self.device) < 60, path * 0.6, path.roll(23, 1)), other)) - y), 8.0)
        # Out of headphones: no lows, little treble.
        thin = self.shaped_like(y, lambda f: 1 / (1 + (self.u(250, 1500, b, 1) / f[None]) ** 4) / (1 + (f[None] / self.u(3000, 12000, b, 1)) ** 4))
        y = torch.where(phones > 0, thin, y)
        # Up to four metres of air, or none: the reference is there first.
        late = (self.u(0, 0.012, b, 1) * (1 - phones) * FS).long()
        k = torch.arange(n, device=self.device)[None] - late
        y = torch.gather(y, 1, k.clamp(min=0)) * (k >= 0)
        # A small loudspeaker bends what it plays, and no filter follows that.
        top = y.abs().amax(1, keepdim=True).clamp(min=1e-6) * self.u(0.15, 0.8, b, 1)
        return torch.where(self.chance(0.2, b) > 0, top * torch.tanh(y / top), y)

    def otherwise(self, v, how):
        """The same source through another ear. The pick-up of a guitar hears its strings, the microphone in front of the singer what its body makes of them: every partial of every note is
        stronger or weaker there, and turned, and no filter leads from one to the other. (18 takes of singers beside their own guitar: the best filter of 24 frames per bin, computed
        afterwards from the pauses alone, leaves -5 dB in the median, between -2 and -12.) A gain and an angle for every 100 Hz and every few tenths of a second; how: 0 (none) to 1, batch x 1."""
        b, n = v.shape
        X = self.front.stft(torch.nn.functional.pad(v, (0, SIZE)))
        t, k = X.shape[1], X.shape[2]
        turns = max(3, round(t * 256 / FS / float(self.u(0.25, 1.2, 1))))
        field = torch.nn.functional.interpolate(self.n(b, 2, k // 2, turns), (k, t), mode="bilinear", align_corners=True).permute(0, 1, 3, 2) * how[:, :, None, None]
        size = 10 ** ((7.0 * field[:, 0]).clamp(-18, 18) / 20)
        return self.front.istft(X * torch.polar(size, 1.6 * field[:, 1]), n)

    def raw_bleed(self, b, n):
        """(microphone, wanted voice, the signal at the side-chain). The engine takes out with its filter what follows from the side-chain (pairs.py); the network works on what that left, and hears
        how loud the side-chain is and what was taken out. Until 0.3 it was trained on the microphone alone and met what a filter leaves for the first time in the plug-in. In three scenes of
        ten there is no side-chain: then nothing has been taken out, and it has to tell near from far by itself."""
        s = self.voice(b, n, 0.35, 0.0)
        # The wanted voice may stand in a room, too: near is not the same as dry. In release 0.1 the network never heard that, and took
        # voices in rooms for bleed.
        h, _ = self.responses(b)
        room = self.chance(0.4, b)
        s = torch.where(room > 0, convolve(s, h), s)
        kind = self.u(0, 1, b, 1)
        size = lambda v: v / loudness(v)[:, None].clamp(min=1e-4)
        # One source, or up to three with a way of their own each, of which the side-chain may hear only some: a guitar, but not the drums behind it.
        y, side = torch.zeros(b, n, device=self.device), torch.zeros(b, n, device=self.device)
        strange = self.u(0, 1, b, 1) * self.chance(0.6, b)
        for k in range(3):
            some = self.chance(1.0 if k == 0 else 0.3, b) * (1.0 if k == 0 else (kind >= 0.55).float())
            if k == 0:
                other, songs = size(self.spoken(b, n, 0.3)), size(self.songs.varied(b, n, self.g, 0.3, 0.1)) if self.songs is not None else size(self.band(b, n))
                v = torch.where(kind < 0.25, other, torch.where(kind < 0.55, songs, torch.where(kind < 0.93, size(self.tone(b, n)), size(self.sounds(b, n)))))
            else:
                v = size(self.tone(b, n))
            y = y + size(self.leaking(v)) * some * 10 ** (self.u(-10, 0, b, 1) / 20)
            # A file that is played back is the same everywhere; what stands in the room is not.
            heard = self.otherwise(v, strange * (kind >= 0.55).float() + 0.25 * strange * (kind < 0.55).float())
            side = side + size(heard) * some * (1.0 if k == 0 else self.chance(0.6, b)) * 10 ** (self.u(-8, 0, b, 1) / 20)
        y, side = size(y), size(side)
        # Against a voice in a room, an equally loud one from the next room is not to be told apart.
        distance = self.u(-3, 24, b, 1) + 3 * room
        # A quarter of the scenes holds the wanted voice alone, in its room: whoever takes that away loses more than bleed is worth.
        y = y * loudness(s)[:, None] * 10 ** (-distance / 20) * (1 - self.chance(0.25, b))
        back = self.sounds(b, n) * 10 ** (-self.u(30, 60, b, 1) / 20) * self.chance(0.5, b) * loudness(s)[:, None]
        # What stands in front of the other microphone is heard there, but so is the wanted voice; a song from a file knows nothing of it.
        open_ = (((kind < 0.25) | (kind > 0.55)).float() * self.chance(0.7, b))
        g, _ = self.responses(b)
        g = g.clone()
        g[:, 48: 60] *= 0.4
        side = side + size(convolve(s, g)) * 10 ** (-self.u(10, 40, b, 1) / 20) * open_ + self.n(b, n) * 10 ** (self.u(-80, -55, b, 1) / 20) * open_
        side = side * 10 ** (self.u(-20, 6, b, 1) / 20) * self.chance(0.7, b)
        mic, target = self.level(s + y + back, s + back)
        return mic, target, side.clamp(-4, 4) * 0.2

    def tone(self, b, n):
        """One recorded instrument, dry or with a little room."""
        a, c = self.music.varied(b, n, self.g), self.tones.varied(b, n, self.g)
        return torch.where(self.chance(0.6, b) > 0, c / loudness(c)[:, None].clamp(min=1e-4), a / loudness(a)[:, None].clamp(min=1e-4))
