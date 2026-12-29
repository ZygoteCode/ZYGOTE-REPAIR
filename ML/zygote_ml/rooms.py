"""Impulse responses for training: measured rooms from the collections in ML/data/rooms and ML/data/motus, and rooms computed here.

    python -m zygote_ml.rooms [count]        writes ML/cache/spaces.<split>.npy (half precision, 1.4 s, direct sound at sample 48) and .json
    python -m zygote_ml.rooms add            adds the 43 rooms measured for release 0.4 to those files (OK5, TU Ilmenau, K-West) and leaves the others as they are

Computed rooms: image sources of a rectangular room (Allen & Berkley 1979) in seven frequency bands for the first part, then noise
with the decay of every band, then the lows of a measured room (grounded). The ACE rooms are used for the final figures only and never read here."""
from __future__ import annotations

import io
import json
import sys
import zipfile
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

from .prepare import CACHE, DATA, FS, share

LENGTH, LEAD = 48 + int(1.4 * FS), 48
BANDS = np.array([125, 250, 500, 1000, 2000, 4000, 8000.0])


def trimmed(h, fs=FS):
    """The response from 1 ms before the direct sound, largest value 1."""
    h = np.asarray(h, np.float64).ravel()
    if fs != FS:
        g = np.gcd(int(fs), FS)
        h = resample_poly(h, FS // g, int(fs) // g)
    top = np.abs(h).max()
    if not top > 0:
        return None
    first = int(np.argmax(np.abs(h) > 0.4 * top))  # the direct sound, also where a reflection is a little stronger
    first += int(np.argmax(np.abs(h[first: first + 24])))
    h = h[max(0, first - LEAD):][:LENGTH] / np.abs(h[first])
    h = np.pad(h, (max(0, LEAD - first), 0))[:LENGTH]
    h = np.pad(h, (0, LENGTH - len(h)))
    h[:LEAD - 24] = 0
    # The noise of the measurement is no reverberation: the tail ends where the decay meets it.
    e = np.convolve(h ** 2, np.ones(960) / 960, "same")
    floor = np.median(e[int(1.2 * FS):])
    if floor > 0:
        end = int(np.argmax(e[LEAD + 960:] < 2.5 * floor)) + LEAD + 960
        if LEAD + 2400 < end < LENGTH:
            fade = np.arange(LENGTH - end) / FS
            h[end:] *= np.exp(-fade / 0.02)
    return h.astype(np.float32)


EDGES = ((5, 47), (47, 75), (75, 125), (125, 250), (250, 500), (1000, 4000))
FFT = 1 << 17


def lows(h):
    """Level of the lowest five bands against 1 to 4 kHz, dB."""
    P, f = np.abs(np.fft.rfft(np.asarray(h, np.float64), FFT)) ** 2, np.fft.rfftfreq(FFT, 1 / FS)
    v = np.array([10 * np.log10(P[(f >= a) & (f < b)].mean() + 1e-12) for a, b in EDGES])
    return v[:-1] - v[-1]


def grounded(h, wanted):
    """The response with the lows of a measured room. All images of a source in a stiff box add up at low frequencies: the computed rooms had 9.5 dB too
    much between 75 and 125 Hz in the median and 20 dB in the worst tenth, where measured ones have -2 to 6, so every male voice boomed. Real walls give
    way. A filter of least phase: nothing comes before the direct sound."""
    f = np.fft.rfftfreq(FFT, 1 / FS)
    centre = [np.sqrt(a * b) for a, b in EDGES[:-1]]
    want = np.zeros(5)
    for _ in range(3):  # the bands are narrow and the curve between them is smooth: a few steps bring them there
        size = np.fft.rfft(np.asarray(h, np.float64), FFT)
        P = np.abs(size) ** 2 * 10 ** (np.interp(np.log2(np.maximum(f, 1)), np.log2([*centre, 700, 24000]), [*want, 0, 0]) / 10)
        v = np.array([10 * np.log10(P[(f >= a) & (f < b)].mean() + 1e-12) for a, b in EDGES])
        want = np.clip(want + np.asarray(wanted) - (v[:-1] - v[-1]), -40, 6)
    curve = np.interp(np.log2(np.maximum(f, 1)), np.log2([*centre, 700, 24000]), [*want, 0, 0]) * np.log(10) / 20
    c = np.fft.irfft(curve, FFT)
    c[1: FFT // 2] *= 2
    c[FFT // 2 + 1:] = 0
    return np.fft.irfft(np.fft.rfft(np.asarray(h, np.float64), FFT) * np.exp(np.fft.rfft(c)), FFT)[: len(h)]


def measured():
    """(collection, room, response)"""
    root = DATA / "rooms"
    for p in sorted((root / "thk").glob("*.wav")):
        x, fs = sf.read(str(p), always_2d=True)
        yield "thk", p.stem.split("_")[3], x[:, 0], fs
    z = zipfile.ZipFile(root / "homula" / "HOMULA-RIR.zip")
    for n in z.namelist():
        if n.endswith(".wav") and "__MACOSX" not in n:
            x, fs = sf.read(io.BytesIO(z.read(n)), always_2d=True)
            yield "homula", "seminar", x[:, share(n, x.shape[1])], fs
    import h5py
    for p in sorted((root / "mrtd").glob("*.sofa")):
        with h5py.File(p, "r") as f:
            for k in range(0, f["Data.IR"].shape[0], 2):
                yield "mrtd", p.stem.split("_")[0], f["Data.IR"][k, 0], int(f["Data.SamplingRate"][0])
    from scipy.io import loadmat
    for p in (root / "conference").glob("*.zip"):
        z = zipfile.ZipFile(p)
        for n in z.namelist():
            if n.endswith(".mat"):
                d = loadmat(io.BytesIO(z.read(n)))
                for v in d.values():
                    if hasattr(v, "ndim") and v.ndim == 2 and max(v.shape) > 4000 and v.dtype.kind == "f":
                        yield "conference", "conference", v if min(v.shape) == 1 else (v[0] if v.shape[0] < v.shape[1] else v[:, 0]), 48000
    z = zipfile.ZipFile(root / "air" / "air_database_release_1_4.zip")
    for n in z.namelist():
        if n.endswith(".mat"):
            parts = Path(n).stem.split("_")
            d = loadmat(io.BytesIO(z.read(n)))
            if "h_air" in d:
                info = d["air_info"][0, 0]
                yield "air", "_".join(q for q in parts[2:] if not q.lstrip("-").isdigit()), d["h_air"], int(np.ravel(info["fs"])[0])
    for p in sorted((root / "arni").glob("*.wav")):
        x, fs = sf.read(str(p), always_2d=True)
        yield "arni", "arni", x[:, 0], fs
    for p in sorted((DATA / "motus" / "raw_rirs").glob("*.wav")):
        x, fs = sf.read(str(p), dtype="float32", always_2d=True)
        yield "motus", "motus", x[:, share(p.name, x.shape[1])], fs


# Whole rooms that no network ever learns from: the figures of 0.4 are measured in them. And those that decide when a training is good.
FINAL = {"kitchen_akulab", "toilet_second_floor", "stairway_aku_third_floor", "lounge_second_floor", "office_third_floor", "cyclops_meeting_room", "H1520a", "H3523", "K-HS2"}
VALID = {"corridor_second_floor_2", "mermaid_meeting_room", "H2509"}


def newly():
    """(collection, room, response), of release 0.4: 25 rooms of Aalto University (OK5), 17 of TU Ilmenau, and a place between a hall and the open air. Of the arrays two capsules: they are
    a few centimetres apart."""
    import h5py
    from scipy.io import loadmat
    for p in sorted((DATA / "ok5").rglob("*.sofa")):
        with h5py.File(p, "r") as f:
            for m in range(f["Data.IR"].shape[0]):
                for c in (0, 3):
                    yield "ok5", p.stem, f["Data.IR"][m, c], 48000
    for p in sorted((DATA / "ilmenau").rglob("*.mat")):
        r = loadmat(p)["recordings"][0, 0]
        for c in (0, 3):
            yield "ilmenau", p.stem.split("_")[0], r["ir"][:, c], int(np.ravel(r["fs"])[0])
    for p in sorted((DATA / "iot").rglob("*.sofa")):
        with h5py.File(p, "r") as f:
            for m in range(f["Data.IR"].shape[0]):
                for c in (0, 3):
                    yield "kwest", "hall" if int(p.stem[:2]) < 20 else "outside", f["Data.IR"][m, c], int(f["Data.SamplingRate"][0])


def add():
    out = {"train": [], "valid": [], "final": []}
    for collection, room, h, fs in newly():
        h = trimmed(h, fs)
        if h is None or (h[:LEAD + 120].astype(float) ** 2).sum() < 0.1 * (h[LEAD + 120:].astype(float) ** 2).sum():
            continue  # ten decibels more room than voice: nobody records like that
        out["final" if room in FINAL else "valid" if room in VALID else "train"].append((h.astype(np.float16), f"{collection}:{room}"))
    for split, new in out.items():
        path, note = CACHE / f"spaces.{split}.npy", CACHE / f"spaces.{split}.json"
        old = np.load(path) if path.exists() else np.zeros((0, LENGTH), np.float16)
        names = json.loads(note.read_text())["names"] if note.exists() else []
        keep = [i for i, n in enumerate(names) if n.split(":")[0] not in ("ok5", "ilmenau", "kwest")]  # called twice it adds them once
        whole = np.concatenate([old[keep], np.stack([h for h, _ in new])])
        names = [names[i] for i in keep] + [n for _, n in new]
        order = np.random.default_rng(2).permutation(len(whole))
        np.save(path, whole[order])
        note.write_text(json.dumps({"source": "TH Koeln, HOMULA-RIR, MRTD, conference room, Arni, MOTUS, OK5, TU Ilmenau, K-West (CC BY 4.0), AIR (MIT), computed rooms" if split != "final" else "OK5, TU Ilmenau (CC BY 4.0)", "names": [names[i] for i in order]}))
        print(f"spaces.{split}: {len(whole)} responses, {len(new)} new; measured rooms: {len({n for n in names if not n.startswith('computed')})}", flush=True)


def computed(job):
    """One rectangular room: size, walls, places of voice and microphone drawn at random. job: a number, and the lows it is to have."""
    seed, wanted = job
    r = np.random.default_rng(seed)
    kind = r.choice(4, p=(0.45, 0.25, 0.2, 0.1))  # small treated or furnished room, living room or office, large room, bathroom or stairs
    lo, hi = ((1.6, 1.6, 2.0), (4.0, 4.0, 2.8)) if kind == 0 else ((3.0, 3.0, 2.3), (8.0, 6.0, 3.2)) if kind == 1 else ((7, 5, 2.7), (18, 12, 6.0)) if kind == 2 else ((1.4, 1.6, 2.2), (4.0, 3.0, 4.0))
    size = r.uniform(lo, hi)
    volume, area = size.prod(), 2 * (size[0] * size[1] + size[1] * size[2] + size[0] * size[2])
    t = np.exp(r.uniform(*np.log(((0.12, 0.45), (0.25, 0.9), (0.4, 1.6), (0.3, 0.9))[kind])))
    slope = r.uniform(-0.25, 0.02)  # shorter towards high frequencies: carpets, curtains, people
    decay = np.clip(t * (BANDS / 1000) ** slope * np.exp(r.normal(0, 0.12, 7)), 0.08, 2.5)
    mean = np.clip(1 - np.exp(-0.161 * volume / (area * decay)), 0.02, 0.95)  # Eyring
    walls = np.clip(mean[None] * np.exp(r.normal(0, 0.45, (6, 1))) * np.exp(r.normal(0, 0.1, (6, 7))), 0.01, 0.97)
    bounce = np.sqrt(1 - walls)
    d = np.exp(r.uniform(np.log(0.15), np.log(min(6.0, 0.7 * np.linalg.norm(size)))))
    for _ in range(200):
        mic = r.uniform(0.25, size - 0.25)
        v = r.normal(size=3) * (1, 1, 0.3)
        source = mic + v / np.linalg.norm(v) * d
        if (source > 0.2).all() and (source < size - 0.2).all():
            break
    else:
        source = np.clip(source, 0.2, size - 0.2)
        d = np.linalg.norm(source - mic)
    c, reach = 343.0, 0.08 + d / 343.0  # images for the first 80 ms after the direct sound
    count = np.ceil(reach * c / (2 * size)).astype(int) + 1
    n = np.stack(np.meshgrid(*(np.arange(-k, k + 1) for k in count), indexing="ij"), -1).reshape(-1, 1, 3)
    p = np.stack(np.meshgrid((0, 1), (0, 1), (0, 1), indexing="ij"), -1).reshape(1, -1, 3)
    place = (1 - 2 * p) * source + 2 * n * size - mic
    far = np.sqrt((place ** 2).sum(-1)).ravel()
    keep = far < reach * c
    hits = np.concatenate([np.abs(n - p), np.abs(n) + 0 * p], -1).reshape(-1, 6)[keep]
    far = far[keep]
    gain = np.exp(hits @ np.log(bounce[[0, 2, 4, 1, 3, 5]])) / far[:, None]
    gain *= np.exp(-far[:, None] * 1e-3 * (BANDS / 1000) ** 1.6 * 0.6)  # air
    # A mouth sends the high frequencies forward: images behind it are duller (fitted loosely to published directivities).
    angle = np.where(far < d * 1.0001, 1.0, r.uniform(-1, 1, len(far)))  # cosine between the mouth and the way of the sound
    gain *= 10 ** (-(1 - angle[:, None]) * np.array([0.2, 0.5, 1, 1.8, 2.8, 4, 5]) / 20)
    gain *= np.where(far[:, None] > d * 1.0001, r.choice((-1.0, 1.0), (len(far), 1), p=(0.12, 0.88)), 1.0)
    at = (far - d) / c * FS + LEAD
    size_fft = 1 << 17
    f = np.fft.rfftfreq(size_fft, 1 / FS)
    edges = np.log2(np.maximum(f, 20) / BANDS[0])
    total = np.zeros(len(f), complex)
    noise = r.normal(size=(1, LENGTH))
    N = np.fft.rfft(noise, size_fft)
    time = np.arange(LENGTH) / FS
    start = LEAD + int((reach - d / c) * FS)
    whole = np.zeros(LENGTH)
    i = np.floor(at).astype(int)
    part = at - i
    for b in range(7):
        shape = np.clip(1 - np.abs(edges - b), 0, 1)  # triangles over the octaves add up to one
        if b == 0:
            shape[edges < 0] = 1
        if b == 6:
            shape[edges > 6] = 1
        train = np.zeros(LENGTH + 2)
        np.add.at(train, i, gain[:, b] * (1 - part))
        np.add.at(train, i + 1, gain[:, b] * part)
        early = np.fft.irfft(np.fft.rfft(train[:LENGTH], size_fft) * shape, size_fft)[:LENGTH]
        tail = np.fft.irfft(N[0] * shape, size_fft)[:LENGTH] * 10 ** (-3 * time / decay[b])
        # The level of the tail follows from the energy of the images in the last 25 ms before it.
        k = slice(max(LEAD + 240, start - 1200), start)
        tail *= np.sqrt((early[k] ** 2).sum() / max((tail[k] ** 2).sum(), 1e-30))
        ramp = np.clip((np.arange(LENGTH) - (start - 720)) / 720, 0, 1)
        whole += early * np.cos(ramp * np.pi / 2) + tail * np.sin(ramp * np.pi / 2)
    return trimmed(grounded(whole, wanted)), float(np.median(decay)), float(d)


def main():
    from concurrent.futures import ProcessPoolExecutor
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 2400
    rows, names = {"train": [], "valid": []}, {"train": [], "valid": []}
    for collection, room, h, fs in measured():
        h = trimmed(h, fs)
        if h is None:
            continue
        # Whole rooms are kept for validation where a collection has several; of single rooms a tenth of the places.
        valid = room in ("Classroom", "workshops", "lecture") or (collection in ("homula", "conference", "arni", "motus") and share(f"{len(rows['train'])}{room}", 10) == 0)
        split = "valid" if valid else "train"
        rows[split].append(h.astype(np.float16))
        names[split].append(f"{collection}:{room}")
    kinds = {k: len({n for n in v}) for k, v in names.items()}
    print("measured:", {k: len(v) for k, v in rows.items()}, "rooms:", kinds, flush=True)
    # Every computed room gets the lows of a measured one: first a collection is drawn, then a place in it, then up to 2 dB more or less.
    r, by = np.random.default_rng(7), {}
    for h, n in zip(rows["train"], names["train"]):
        by.setdefault(n.split(":")[0], []).append(lows(h))
    draw = [(v := by[r.choice(sorted(by))])[r.integers(len(v))] + r.normal(0, 2, 5) for _ in range(count)]
    with ProcessPoolExecutor(8) as ex:
        for k, (h, t, d) in enumerate(ex.map(computed, enumerate(draw), chunksize=16)):
            split = "valid" if k % 20 == 0 else "train"
            if (h[:LEAD + 2400] ** 2).sum() < 0.2 * (h[LEAD + 2400:] ** 2).sum():
                continue  # nothing of the voice is left there
            rows[split].append(h.astype(np.float16))
            names[split].append(f"computed:{t:.2f} s, {d:.1f} m")
    for split in rows:
        order = np.random.default_rng(1).permutation(len(rows[split]))
        np.save(CACHE / f"spaces.{split}.npy", np.stack([rows[split][k] for k in order]))
        (CACHE / f"spaces.{split}.json").write_text(json.dumps({"source": "TH Koeln, HOMULA-RIR, MRTD, conference room, Arni, MOTUS (CC BY 4.0), AIR (MIT), computed rooms", "names": [names[split][k] for k in order]}))
        print(f"spaces.{split}: {len(rows[split])}", flush=True)


if __name__ == "__main__":
    add() if sys.argv[1:] == ["add"] else main()
