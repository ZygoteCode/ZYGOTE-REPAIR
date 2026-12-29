"""Z-BreathNet: breath or not, for every frame of the plug-in's own voice analysis. A few thousand weights, trained in
a minute on the card, evaluated once per frame (5.3 ms).

    python -m zygote_ml.breath data      frames of voices with real breaths and other noises placed in the pauses
    python -m zygote_ml.breath first     the same for short recordings that begin with a breath: nobody has spoken yet
    python -m zygote_ml.breath people    frames of people whose breaths were marked by hand (marks.py)
    python -m zygote_ml.breath train     two versions: without future frames, and with 21 ms of them; writes the header, if they are better than those that are there

Voices: VCTK (CC BY 4.0) with breaths and other noises placed in their pauses: Freesound recordings of the DNS challenge (CC0), one
tenth of the files kept for tests. And readers of LibriVox (public domain), who breathe by themselves: in the dry recording the
present network finds these breaths surely, and the same recording goes on in a measured or computed room, where they have to be
found again. And the people of the HCRC Map Task Corpus (CC BY 4.0) and singers of VocalSet, whose breaths somebody marked by hand. Figures on PTDB-TUG speakers come from scripts outside
this module."""
from __future__ import annotations

import sys
import time
from pathlib import Path

import numpy as np
import torch
from scipy.signal import fftconvolve

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Analysis" / "Python"))
from zr import defects as D, material as M, scenes as SC  # noqa: E402
from zr.render import Job, render  # noqa: E402

FS, HOP = 48000, 256
STORE, FIRST = M.DATA / "breath_frames.npz", M.DATA / "breath_first.npz"
USED = M.DATA / "breath_models.pkl"  # the weights in the header
HEADER = ROOT / "Source" / "DSP" / "Modules" / "BreathModel.h"
INPUTS, INNER, HIDDEN = 37, 48, 96  # 24 and 48 until 0.3
OFFSETS = (-46, -34, -24, -16, -11, -7, -4, -2, 0)
PAST = -min(OFFSETS)
SETTLED = 12  # frames before the module asks its network (BreathNet::now)


def features(f):
    """[frames, 37] from the analysis frames; the same lines are in BreathModel::describe()."""
    c = lambda v, lo, hi, k: np.clip(v, lo, hi) / k
    head = [c(f["level"] - f["speech"], -60, 20, 20), c(f["snr"], 0, 60, 20), f["voicing"], f["sibilance"], f["flatness"],
            np.log2(np.maximum(f["centroid"], 50) / 2000), f["partials"] / 8, c(f["onset"], -20, 40, 10), f["active"]]
    band = c(f["band"] - f["level"][:, None], -60, 10, 20)
    over = c(f["band"] - f["floor"], 0, 50, 20)
    return np.concatenate([np.stack(head, 1), band, over], 1).astype(np.float32)


def other_noises(rng, held_out, count):
    files = [p for part in ("dns5_freesound", "dns5_freesound_1") for p in sorted((M.DATA / part).rglob("*.wav")) if "breath" not in p.name and M.held_out(p) == held_out]
    out = []
    while len(out) < count:
        x = M.load(files[int(rng.integers(len(files)))])
        n = int(rng.uniform(0.08, 0.7) * FS)
        if len(x) < 2 * n:
            continue
        a = int(rng.integers(len(x) - n))
        s = x[a:a + n] * np.minimum(1, np.minimum(np.arange(n), np.arange(n)[::-1]) / (0.01 * FS))
        r = D.rms(s)
        if r > 1e-5:
            out.append((s / r).astype(np.float32))
    return out


def scenes(voices, rng, held_out):
    out = []
    noises = other_noises(rng, held_out, len(voices))
    for (n, x), s in zip(voices, noises):
        b, l = D.breaths(x, rng, 3, (-34, -8), held_out=held_out)
        ref = D.active_rms(x)
        y = x + b
        seg = D.speech_segments(x)
        gaps = [(p[1], q[0]) for p, q in zip(seg, seg[1:]) if q[0] - p[1] > len(s) + 960]
        gaps = [g for g in gaps if not any(a < g[1] and a + m > g[0] for a, m in l["events"])]
        other = None
        if gaps and rng.random() < 0.7:
            a, e = gaps[int(rng.integers(len(gaps)))]
            p = int(rng.integers(a, e - len(s)))
            y[p:p + len(s)] += s * ref * 10 ** (rng.uniform(-35, -12) / 20)
            other = (p, len(s))
        # Six in ten stand in a room: its tail after every word sounds like a breath, and is none.
        t60 = float(np.exp(rng.uniform(np.log(0.2), np.log(2.2)))) if rng.random() < 0.6 else 0.0
        if t60 and rng.random() < 0.7:
            h, t60 = place("valid" if held_out else "train", rng)
            y = fftconvolve(y, h)[: len(y)]
        elif t60:
            y = D.room(y, rng, t60=t60, drr_db=float(rng.uniform(-6, 10)), early_ms=50.0)[0]
        ref = D.active_rms(y)
        room = M.coloured(len(x), float(rng.uniform(-6, 0)), int(rng.integers(1 << 30)))
        y = y + room / D.rms(room) * ref * 10 ** (rng.uniform(-68, -32) / 20)
        # microphone and level: a tilt of up to 3 dB per octave
        X = np.fft.rfft(y)
        f = np.maximum(np.fft.rfftfreq(len(y), 1 / FS), 60)
        y = np.fft.irfft(X * (f / 1000) ** (rng.uniform(-3, 3) / 6.02), len(y))
        if rng.random() < 0.3:  # calls, old files, encoders
            y = D.narrowed(y, 3400 * 5 ** rng.random())
        y *= 0.06 / D.active_rms(y)
        out.append(((y * 10 ** (rng.uniform(-14, 6) / 20)).astype(np.float32), l["events"], other, t60))
    return out


def label(frames, events, other, t60=0.0, silent=60):
    """1 breath, 0 voice or room, 2 consonant or another noise, -1 unknown (audible in a pause, but part of the recording). silent: frames at the start that teach nothing."""
    n = len(frames["voicing"])
    centre = (np.arange(n) + 1) * HOP - 2 * HOP + HOP // 2
    voiced = (frames["voicing"] > 0.5) & (frames["active"] > 0.5)
    k = np.arange(n)
    before = np.maximum.accumulate(np.where(voiced, k, -10000))
    after = np.minimum.accumulate(np.where(voiced, k, 10 ** 6)[::-1])[::-1]
    inside = after - before < 34
    consonant = inside & ~voiced & (frames["level"] > frames["speech"] - 28)
    y = np.where(inside | voiced | (frames["snr"] < 6), 0, -1)
    y[consonant] = 2  # not a breath either, but the case that matters
    # Irregular voice next to a pause, which the pitch analysis misses: tonal, or too loud for a breath of the recording.
    over = frames["level"] - frames["speech"]
    y[(y == -1) & (((over > -26) & (frames["flatness"] < 0.2)) | (over > -13))] = 2
    if other:
        y[(centre > other[0] - 256) & (centre < other[0] + other[1] + 256)] = 2
    if t60:  # what follows a word is the room
        y[(y == -1) & ((k - before) * HOP / FS < 0.6 * t60)] = 2
    for a, m in events:
        y[(centre > a - 512) & (centre < a + m + 512 + 0.5 * t60 * FS)] = -1
        y[(centre > a + 0.08 * m) & (centre < a + 0.9 * m)] = 1
    y[:silent] = -1
    return y


def opening(y, events, other, rng, seconds=4.0):
    """The piece of a recording that begins up to 0.6 s before one of its breaths, in whole frames of the analysis: (samples, breaths, other noise, frames cut off), or None if it
    has none. Most recordings begin like that; nobody has spoken yet, and there is nothing to compare a breath with."""
    if not events:
        return None
    a, _ = events[int(rng.integers(len(events)))]
    cut = max(0, a - int(rng.uniform(0.02, 0.6) * FS)) // HOP * HOP
    if len(y) - cut < 1.5 * FS:
        return None
    piece = y[cut: cut + int(seconds * FS)]
    inside = lambda v: v is not None and cut <= v[0] < cut + len(piece) - 2 * HOP
    return piece, [(b - cut, m) for b, m in events if inside((b, m))], (other[0] - cut, other[1]) if inside(other) else None, cut // HOP


def place(split, rng):
    """A measured or computed room: its response from the direct sound on, and the time in which it dies away by 60 dB."""
    from .mixer import CACHE
    rooms = np.load(CACHE / f"spaces.{split}.npy", mmap_mode="r")
    h = np.asarray(rooms[int(rng.integers(len(rooms)))], np.float32)[48:]
    d = 10 * np.log10(np.cumsum(h[::-1].astype(float) ** 2)[::-1] / np.sum(h.astype(float) ** 2) + 1e-12)
    return h, max(0.05, float(np.argmax(d < -25) - np.argmax(d < -5)) / FS * 3)


def readers(count, seconds, seed, split):
    """Cuts of dry, quiet recordings of read books."""
    import json

    from .mixer import CACHE
    x, info = np.load(CACHE / f"books.{split}.npy", mmap_mode="r"), json.loads((CACHE / f"books.{split}.json").read_text())
    rng = np.random.default_rng(seed)
    dry = [i for i, n in enumerate(info["notes"]) if n["decay"] >= 300 and n["range"] >= 48]
    out = []
    for k in range(count):
        i = dry[k % len(dry)]
        a = int(rng.integers(info["starts"][i], info["starts"][i + 1] - int(seconds * FS)))
        out.append((info["notes"][i]["file"], x[a: a + int(seconds * FS)].astype(np.float32) / 32768 * 1.6))
    return out


def natural(job):
    """One share of the cuts with their own breaths: (features, labels, clip number). Many readers cut their breaths out: of the
    recordings without any only a few are of use."""
    voices, split, seed, first, *early = job
    rng = np.random.default_rng(seed)
    dry = render([Job(x, sets=dict(breathOn=1, breathMode=1), report=True, frames=True) for _, x in voices], 1)
    wet, about = [], []
    for (_, x), (_, r) in zip(voices, dry):
        events = [(int(e["start"]), int(e["length"])) for e in r["events"] if e["type"] == 10 and e["confidence"] > 0.75]  # DefectType::Breath
        if not events and rng.random() > 0.1:
            continue
        y, t60 = x, 0.0
        if rng.random() < 0.75:
            h, t60 = place(split, rng)
            y = fftconvolve(x, h)[: len(x)]
        noise = M.coloured(len(x), float(rng.uniform(-6, 0)), int(rng.integers(1 << 30)))
        y = y + noise / D.rms(noise) * D.active_rms(y) * 10 ** (rng.uniform(-72, -36) / 20)
        X, f = np.fft.rfft(y), np.maximum(np.fft.rfftfreq(len(y), 1 / FS), 60)
        y = np.fft.irfft(X * (f / 1000) ** (rng.uniform(-3, 3) / 6.02), len(y))
        if rng.random() < 0.2:
            y = D.narrowed(y, 3400 * 5 ** rng.random())
        y, frames = (y * 0.06 / D.active_rms(y) * 10 ** (rng.uniform(-14, 6) / 20)).astype(np.float32), r["frames"]
        if early:
            piece = opening(y, events, None, rng)
            if piece is None:
                continue
            y, events, _, gone = piece
            frames = {k: v[gone:] for k, v in frames.items()}
        wet.append(y)
        about.append((frames, events, t60, SETTLED if early else 60))
    if not wet:
        return np.zeros((0, INPUTS), np.float32), np.zeros(0, int), np.zeros(0, int)
    out = render([Job(y, report=True, frames=True) for y in wet], 1)
    X = [features(r["frames"]) for _, r in out]
    Y = [again(r["frames"], *a) for (_, r), a in zip(out, about)]
    return np.concatenate(X), np.concatenate(Y), np.concatenate([np.full(len(y), first + i) for i, y in enumerate(Y)])


def again(frames, dry, events, t60, silent=60):
    """Labels as in label(), from what is known of the dry recording. A breath that the room covers is none: nobody hears it."""
    n = min(len(frames["voicing"]), len(dry["voicing"]))
    y = np.full(len(frames["voicing"]), -1)
    k = np.arange(n)
    voiced = (dry["voicing"][:n] > 0.5) & (dry["active"][:n] > 0.5)
    before = np.maximum.accumulate(np.where(voiced, k, -10000))
    after = np.minimum.accumulate(np.where(voiced, k, 10 ** 6)[::-1])[::-1]
    inside = after - before < 34
    loud = dry["level"][:n] - dry["speech"][:n]
    y[:n] = np.where(inside | voiced | (dry["snr"][:n] < 6), 0, -1)
    y[:n][inside & ~voiced & (loud > -28)] = 2
    y[:n][(y[:n] == -1) & (((loud > -26) & (dry["flatness"][:n] < 0.2)) | (loud > -13))] = 2
    if t60:
        y[:n][(y[:n] == -1) & ((k - before) * HOP / FS < 0.6 * t60)] = 2
    centre = (k + 1) * HOP - 2 * HOP + HOP // 2
    band = frames["band"][:n]
    for a, m in events:
        y[:n][(centre > a - 512) & (centre < a + m + 512 + 0.5 * t60 * FS)] = -1
        i = (centre > a + 0.08 * m) & (centre < a + 0.9 * m)
        # Heard against what the last word left in the room: the level just before the breath, falling on.
        start = max(0, int(a / HOP) - 2)
        left = band[start][None] - np.maximum(0, (k - start) * HOP / FS)[:, None] * 60 / max(t60, 0.15)
        heard = (band - left > 3).mean(1) > 0.25
        y[:n][i & (heard | (t60 < 0.2))] = 1
    y[:silent] = -1
    return y


def tsp(count, seconds):
    """Sentences of the TSP speakers, joined with pauses."""
    rng = np.random.default_rng(5)
    folders = sorted({p.parent for p in (M.DATA / "tsp").rglob("*.wav")})
    out = []
    for d in folders[:count]:
        files = sorted(d.glob("*.wav"))
        x = []
        while sum(map(len, x)) < seconds * FS:
            x += [M.load(files[int(rng.integers(len(files)))]), np.zeros(int(rng.uniform(0.15, 0.6) * FS), np.float32)]
        x = np.concatenate(x)[: int(seconds * FS)]
        out.append((d.name, (x * 0.08 / (np.sqrt(np.mean(x ** 2)) + 1e-9)).astype(np.float32)))
    return out


def part(job):
    """One share of the clips: (features, labels, clip number). Runs in a worker process."""
    voices, held_out, seed, first, *early = job
    rng = np.random.default_rng(seed)
    s = scenes(voices, rng, held_out)
    if early:
        s = [(*p[:3], t60, SETTLED) for y, events, other, t60 in s if (p := opening(y, events, other, rng)) is not None]
    out = render([Job(y, report=True, frames=True) for y, *_ in s], 1)
    X = [features(r["frames"]) for _, r in out]
    Y = [label(r["frames"], *about) for (_, *about), (_, r) in zip(s, out)]
    return np.concatenate(X), np.concatenate(Y), np.concatenate([np.full(len(y), first + i) for i, y in enumerate(Y)])


def make(workers=2):
    from concurrent.futures import ProcessPoolExecutor
    t = time.time()
    speakers = SC.vctk(104, 9.0, seed=71)
    speakers = tsp(20, 9.0) + speakers  # the TSP speakers go into training
    store = {}
    with ProcessPoolExecutor(workers) as pool:
        for name, voices in {"train": speakers[:-16] * 8, "valid": speakers[-16:] * 2}.items():
            jobs = [(voices[i:i + 8], name == "valid", 1000 + i, i) for i in range(0, len(voices), 8)]
            first = len(voices)
            books = readers(3000 if name == "train" else 300, 9.0, 72, name)
            more = [(books[i:i + 8], name, 5000 + i, first + i) for i in range(0, len(books), 8)]
            X, Y, C = (np.concatenate(v) for v in zip(*pool.map(part, jobs), *pool.map(natural, more)))
            store.update({name + "_x": X, name + "_y": Y.astype(np.int8), name + "_c": C.astype(np.int32)})
            print(f"{name}: {len(voices)} + {len(books)} clips, {len(Y)} frames, breath {np.mean(Y == 1):.3f}, consonants and noises {np.mean(Y == 2):.3f}, voice and room {np.mean(Y == 0):.3f}, {time.time() - t:.0f} s", flush=True)
    np.savez_compressed(STORE, **store)


def make_first(workers=2):
    """Recordings that begin with a breath, four seconds each: about four minutes of work."""
    from concurrent.futures import ProcessPoolExecutor
    t, store = time.time(), {}
    speakers = SC.vctk(104, 9.0, seed=73)
    speakers = tsp(20, 9.0) + speakers
    with ProcessPoolExecutor(workers) as pool:
        for name, voices, count in (("train", speakers[:-16] * 4, 600), ("valid", speakers[-16:] * 4, 120)):
            jobs = [(voices[i:i + 8], name == "valid", 9000 + i, i, True) for i in range(0, len(voices), 8)]
            books = readers(count, 9.0, 74, name)
            more = [(books[i:i + 8], name, 13000 + i, len(voices) + i, True) for i in range(0, len(books), 8)]
            X, Y, C = (np.concatenate(v) for v in zip(*pool.map(part, jobs), *pool.map(natural, more)))
            store.update({name + "_x": X, name + "_y": Y.astype(np.int8), name + "_c": C.astype(np.int32)})
            print(f"{name}: {len(np.unique(C))} beginnings, {len(Y)} frames, breath {np.mean(Y == 1):.3f}, consonants and noises {np.mean(Y == 2):.3f}, voice and room {np.mean(Y == 0):.3f}, {time.time() - t:.0f} s", flush=True)
    np.savez_compressed(FIRST, **store)


PEOPLE = M.DATA / "breath_people.npz"
PIECE = 20 * FS  # the render tool gives back at most 4000 frames


def lived(job):
    """Frames of one dialogue, or of some singers: (features, labels, piece). What was marked as a breath and stands out of the room is one; words are none; what the other speaker says is
    heard in the background, and is another noise; what nobody marked and is no silence stays unknown."""
    from . import marks as K
    name, share, seed, first = job
    rng = np.random.default_rng(seed)
    pieces = []
    if name == "singers":
        for i, (clip, path, x, breaths, others) in enumerate(K.singers()):
            if (next(q for q in path.parts if q.rstrip("0123456789") in ("female", "male")) in ("female1", "female2", "male1", "male2")) != (share == "final"):
                continue
            for a in range(0, max(1, len(x) - 2 * FS), PIECE):
                pieces.append((x[a: a + PIECE], K.cut([(s, e, "breath") for s, e, _ in breaths], a / FS, (a + PIECE) / FS), None, [], K.cut(others, a / FS, (a + PIECE) / FS)))
    else:
        for x, noises, words, other in K.load(name):
            for a in range(int(rng.integers(0, 5 * FS)), len(x) - PIECE, PIECE):
                lo, hi = a / FS, (a + PIECE) / FS
                n = K.cut(noises, lo, hi)
                if any(k in K.BREATHS for _, _, k in n) or rng.random() < 0.25:
                    pieces.append((x[a: a + PIECE], n, K.cut(words, lo, hi), K.cut(other, lo, hi), []))
    X, Y, C = [], [], []
    for start in range(0, len(pieces), 24):
        part = pieces[start: start + 24]
        sound = []
        for x, *_ in part:
            y = x / (D.active_rms(x) + 1e-6) * 0.06 * 10 ** (rng.uniform(-14, 6) / 20)
            S, f = np.fft.rfft(y), np.maximum(np.fft.rfftfreq(len(y), 1 / FS), 60)
            sound.append(np.fft.irfft(S * (f / 1000) ** (rng.uniform(-3, 3) / 6.02), len(y)).astype(np.float32))
        for (x, noises, words, other, unlike), (_, r) in zip(part, render([Job(v, report=True, frames=True) for v in sound], 1)):
            f = r["frames"]
            n = len(f["level"])
            at = lambda v, w=0.0: np.any([(centre > (q[0] - w) * FS) & (centre < (q[1] + w) * FS) for q in v] or [np.zeros(n, bool)], 0)
            centre = (np.arange(n) - 1) * HOP + HOP // 2
            y = np.where(f["snr"] < 6, 0, -1)
            if words is not None:
                spoken = at(words)
                y[at(other)] = 2
                y[spoken] = np.where((f["voicing"][spoken] > 0.4) | (f["snr"][spoken] < 6), 0, 2)
            else:
                y[(f["voicing"] > 0.6) & (f["active"] > 0.5)] = 0
            y[at([q for q in noises if q[2] not in K.BREATHS and q[2] not in ("lipsmack", "lowamp", "laugh")])] = 2
            y[at([q for q in noises if q[2] in ("lipsmack", "lowamp", "laugh")], 0.02)] = -1
            y[at(unlike)] = 2
            breaths = [q for q in noises if q[2] in K.BREATHS]
            y[at(breaths, 0.04)] = -1
            y[at([(a + 0.01, b - 0.01) for a, b, _ in breaths if b - a > 0.06]) & (f["snr"] > 5)] = 1
            y[:200] = -1
            X.append(features(f))
            Y.append(y)
            C.append(np.full(n, first + len(C)))
    return (np.concatenate(X), np.concatenate(Y), np.concatenate(C)) if X else (np.zeros((0, INPUTS), np.float32), np.zeros(0, int), np.zeros(0, int))


def make_people(workers=6):
    from concurrent.futures import ProcessPoolExecutor
    from . import marks as K
    t, store = time.time(), {}
    with ProcessPoolExecutor(workers) as pool:
        for part in ("train", "valid", "final"):
            names = K.dialogues(part)
            jobs = [(n, part, 40 + i, 1000 * i) for i, n in enumerate(names)] + ([("singers", part, 39, 1000 * len(names))] if part != "valid" else [])
            X, Y, C = (np.concatenate(v) for v in zip(*pool.map(lived, jobs)))
            store.update({part + "_x": X.astype(np.float16), part + "_y": Y.astype(np.int8), part + "_c": C.astype(np.int32)})
            print(f"{part}: {len(names)} dialogues, {len(np.unique(C))} pieces, {len(Y)} frames, breath {np.mean(Y == 1):.3f}, other noises and consonants {np.mean(Y == 2):.3f}, voice and room {np.mean(Y == 0):.3f}, {time.time() - t:.0f} s", flush=True)
    np.savez(PEOPLE, **store)


class Net(torch.nn.Module):
    def __init__(self, offsets, inner=INNER, hidden=HIDDEN):
        super().__init__()
        self.offsets = offsets
        self.frame = torch.nn.Linear(INPUTS, inner)
        self.join = torch.nn.Linear(inner * len(offsets), hidden)
        self.last = torch.nn.Linear(hidden, 1)

    def forward(self, x, index, begin):
        """begin: of every frame of x the first one of its recording. Before that it had always sounded like this (BreathNet::push)."""
        e = torch.tanh(self.frame(torch.stack([x[torch.maximum(index + o, begin[index])] for o in self.offsets], 1)))
        return self.last(torch.tanh(self.join(e.flatten(1))))[:, 0]


def auc(p, y):
    o = np.argsort(np.argsort(p))
    n = y.sum()
    return (o[y].sum() - n * (n - 1) / 2) / (n * (~y).sum())


def borders(x, y, c, longest=26):
    """The consonants at the edge of a word were `unknown` until 0.2: nobody had ever told the network that the f, the s or the h in front of a vowel is no breath, and it took the
    beginnings of words away. What leads from the level of the room into a vowel, or from a vowel down to it, in less than 140 ms is a consonant (2). What lasts longer may be a
    breath of the recording and stays unknown. Returns the labels and the frames at the beginning of words."""
    y, first = y.copy(), np.zeros(len(y), bool)
    level = x[:, 1] * 20  # over the noise, dB
    voiced, quiet = (x[:, 2] > 0.5) & (x[:, 8] > 0.5), level < 7
    edge = np.r_[True, c[1:] != c[:-1]]
    for way in (-1, 1):
        for a in np.flatnonzero(voiced & ~np.r_[False, voiced[:-1]] if way < 0 else voiced & ~np.r_[voiced[1:], False]):
            k = a + way
            while 0 < k < len(y) - 1 and abs(k - a) <= longest and not quiet[k] and not voiced[k] and y[k] != 1 and not (edge[k + 1] if way < 0 else edge[k]):
                k += way
            if 0 < k < len(y) - 1 and quiet[k] and 2 < abs(k - a) <= longest and y[k] != 1:
                i = slice(k + 1, a) if way < 0 else slice(a + 1, k)
                new = y[i] == -1
                y[i] = np.where(new, 2, y[i])
                if way < 0:
                    first[i] = True
    return y, first


def frames_of(d, name):
    """(inputs, breath or not, frames that count, consonant or another noise, first frame of every recording, beginnings of words)"""
    x, y, c = (d[f"{name}_{k}"] for k in "xyc")
    y, first = borders(x, y, c)
    k = np.arange(len(y))
    begin = np.maximum.accumulate(np.where(np.r_[True, c[1:] != c[:-1]], k, 0))
    ok = (y >= 0) & (k + 4 < len(y))
    ok[ok] = c[k[ok] + 4] == c[k[ok]]
    return torch.tensor(x), torch.tensor((y == 1).astype(np.float32)), torch.tensor(k[ok]), torch.tensor(y == 2), torch.tensor(begin), torch.tensor(first)


@torch.no_grad()
def figures(answer, data, early=0):
    """What a network finds of breaths at 1 % of false frames, and what it takes of consonants and noises at 0.8, in %. early: only of the first so many frames of every recording."""
    x, y, index, hard, begin, first = data
    if early:
        index = index[index - begin[index] < early]
    p = answer(x, index, begin).numpy()
    t, h, f = y[index].numpy() > 0.5, hard[index].numpy(), first[index].numpy() & hard[index].numpy()
    return dict(auc=auc(p, t), found=100 * float(np.mean(p[t] > np.quantile(p[~t], .99))), sure=100 * float(np.mean(p[t] > .7)), consonants=100 * float(np.mean(p[h] > .8)),
                begins=100 * float(np.mean(p[f] > .5)) if f.any() else 0.0)


def used(model):
    """A network as it is stored: (offsets, layers), with the normalisation in its first layer."""
    offsets, layers = model
    net = Net(offsets, len(layers[0][1]), len(layers[1][1]))
    with torch.no_grad():
        for l, (w, b) in zip((net.frame, net.join, net.last), layers):
            l.weight.copy_(torch.tensor(w))
            l.bias.copy_(torch.tensor(b))
    return lambda x, index, begin: torch.sigmoid(net(x, index, begin))


def stores(part, names=("usual", "first", "people")):
    """The frames of a part of every collection. The people whose breaths were marked by hand teach since 0.4: of theirs the networks of 0.3 found one in ten."""
    out = {}
    for name in names:
        with np.load({"usual": STORE, "first": FIRST, "people": PEOPLE}[name]) as d:
            out[name] = frames_of({f"{part}_{k}": d[f"{part}_{k}"].astype(np.float32) if k == "x" else d[f"{part}_{k}"] for k in "xyc"}, part)
    return out


def train(future, data, epochs=10, batch=8192, seed=1, edges=3.0, inner=INNER, hidden=HIDDEN, most=3_000_000):
    """On the card, some 40 seconds. data: stores("train")."""
    torch.manual_seed(seed)
    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    offsets = OFFSETS + ((2, 4) if future else ())
    at = np.cumsum([0] + [len(d[1]) for d in data.values()])
    x, y, hard, begins = (torch.cat([d[k] for d in data.values()]).to(dev) for k in (0, 1, 3, 5))
    begin = torch.cat([d[4] + int(a) for d, a in zip(data.values(), at)]).to(dev)
    mean, scale = x.mean(0), x.std(0) + 1e-3
    x = (x - mean) / scale
    begins &= hard  # one consonant in nine: they count more, a word without its beginning is the worst that can happen here
    # In every collection breaths, consonants, and the rest (voice, and the room after it) count one, one and a half, and one.
    index, w, count = [], torch.zeros(len(y), device=dev), lambda m: max(1.0, float(m.sum()))
    for (name, d), a in zip(data.items(), at):
        i = (d[2] + int(a)).to(dev)
        # Every beginning is learned from twice: before the first word there are few frames, and there the network is alone.
        index.append(torch.cat([i, i]) if name == "first" else i)
        b, h = y[i] == 1, hard[i]
        w[i] = torch.where(b, 1 / count(b), torch.where(h, 1.5 / count(h), 1 / count(~b & ~h))) * torch.where(begins[i], edges, 1.0) * (0.5 if name == "first" else 1.0) * max(1.0, len(i) / most)
    net = Net(offsets, inner, hidden).to(dev)
    opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
    # No more than so many frames of a collection in every round, others each time: 12 million of people who talk would drown the rest.
    n = sum(min(len(i), most) for i in index) // batch
    mean_w = torch.cat([w[i][: most] for i in index]).mean()
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, 8e-3, total_steps=epochs * n + 1)
    since = time.time()
    for _ in range(epochs):
        turn = torch.cat([i[torch.randperm(len(i), device=dev)[:most]] for i in index])
        for i in turn[torch.randperm(len(turn), device=dev)[: n * batch]].reshape(n, batch):
            l = torch.nn.functional.binary_cross_entropy_with_logits(net(x, i, begin), y[i] * 0.98 + 0.01, weight=w[i] / mean_w)
            opt.zero_grad(set_to_none=True)
            l.backward()
            opt.step()
            sched.step()
    net, mean, scale = net.cpu(), mean.cpu(), scale.cpu()
    # the normalisation goes into the first layer
    w = net.frame.weight.detach() / scale
    b = net.frame.bias.detach() - w @ mean
    model = offsets, [(w.numpy(), b.numpy())] + [(l.weight.detach().numpy(), l.bias.detach().numpy()) for l in (net.join, net.last)]
    return model, f"{epochs * n} steps, {time.time() - since:.0f} s"


def better(tag, new, old, data):
    """True if the new network finds more of the breaths of real people and of those before the first word, and loses hardly anything elsewhere. data: stores("valid")."""
    out = {}
    for name, model in (("new", new), ("now", old)):
        f_ = used(model)
        answer = lambda x, index, begin: torch.cat([f_(x, i, begin) for i in index.split(400000)])
        out[name] = {k: figures(answer, d, 190 if k == "first" else 0) for k, d in data.items()}
        for where, f in out[name].items():
            print(f"{tag} {name}, {where}: AUC {f['auc']:.4f} | breaths found at 1 % false {f['found']:.1f} %, above 0.7 {f['sure']:.1f} % | consonants and noises above 0.8: {f['consonants']:.2f} %, beginnings of words above 0.5: {f['begins']:.1f} %", flush=True)
    a, b = out["new"], out["now"]
    return a["people"]["found"] > b["people"]["found"] and a["first"]["found"] > b["first"]["found"] - 1 and a["usual"]["found"] > b["usual"]["found"] - 4 and all(a[k]["consonants"] <= b[k]["consonants"] + 0.5 for k in a)


def header(models):
    from .tiny import array
    out = ["#pragma once\n", "// Written by ML/zygote_ml/breath.py. Weights of Z-BreathNet, trained by this project on VCTK voices (CC BY 4.0) with",
           "// breaths and noises from Freesound (CC0), on readers of LibriVox (public domain), and on people and singers whose breaths were marked by hand", "// (HCRC Map Task Corpus and VocalSet, CC BY 4.0).", f"// Layers: 37 values of a frame -> {INNER}, frames side by side -> {HIDDEN} -> 1.\n", "namespace zygote::repair::breathmodel", "{",
           f"inline constexpr int kInputs = {INPUTS}, kInner = {INNER}, kHidden = {HIDDEN};\n"]
    for tag, (offsets, layers) in models.items():
        out.append(f"inline constexpr int k{tag}Offsets[{len(offsets)}] {{ {', '.join(map(str, offsets))} }};")
        for n, (w, b) in zip(("Frame", "Join", "Last"), layers):
            out += [array(f"k{tag}{n}", w), array(f"k{tag}{n}Bias", b)]
    out.append("} // namespace zygote::repair::breathmodel\n")
    HEADER.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(HEADER.name, "%.0f KB" % (HEADER.stat().st_size / 1024))


if __name__ == "__main__":
    if sys.argv[1] == "data":
        make()
    elif sys.argv[1] == "first":
        make_first()
    elif sys.argv[1] == "people":
        make_people()
    else:
        import pickle
        now = pickle.loads(USED.read_bytes())
        taken, data, valid = dict(now), stores("train"), stores("valid")
        for tag, future in (("Now", False), ("Ahead", True)):
            model, text = train(future, data)
            print(tag, text)
            if better(tag, model, now[tag], valid):
                taken[tag] = model
            print(f"{tag}: {'the new one is taken' if taken[tag] is model else 'the one that is there stays'}", flush=True)
        if any(taken[t] is not now[t] for t in taken):
            USED.write_bytes(pickle.dumps(taken))
            header(taken)
