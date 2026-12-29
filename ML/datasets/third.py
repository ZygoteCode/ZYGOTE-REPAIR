"""Collections of release 0.4 (docs/research/verso_la_0.4.0.md). Called by manager.py; each is fetched only when it is named.

    hcrc            HCRC Map Task: dialogues with the lip smacks marked by hand (CC BY 4.0; annotations 1.0: free, with a citation)
    fsd50k_mouth    chewing and other wet sounds of FSD50K (CC0, CC BY)
    ok5 ilmenau iot rooms measured in Espoo and Ilmenau (CC BY 4.0)
    outdoor         ten thousand short recordings that people made outside with their telephones, from DCASE 2018 (CC BY 4.0): only those with gusts at the microphone are kept
    lmssd           singers beside a guitar that leaks into the microphone of the voice (CC BY 4.0): only to judge
    fma             pieces of songs whose authors chose CC0 or CC BY (Free Music Archive)
    ursing          the solo voices of 65 songs (CC BY 4.0)
    emvd            extreme metal vocals of 27 singers (CC BY 4.0)

Archives are read through HTTP ranges: only what is used comes to the disk."""
from __future__ import annotations

import bz2
import concurrent.futures as cf
import csv
import hashlib
import io
import json
import re
import tarfile
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parent / "data"
ZENODO = "https://zenodo.org/api/records/{}/files/{}/content"


def number(name):
    return int(hashlib.md5(name.encode()).hexdigest(), 16)


def flac(path, x, fs, subtype="PCM_16"):
    import soundfile as sf
    path.parent.mkdir(parents=True, exist_ok=True)
    part = path.with_suffix(".part")
    sf.write(str(part), x, fs, format="FLAC", subtype=subtype)
    part.replace(path)


def sound(data):
    import soundfile as sf
    return sf.read(io.BytesIO(data), dtype="float32", always_2d=True)


class Far:
    """An archive on a server: its list, and single members of it, neighbours in one request."""

    def __init__(self, m, url):
        self.m = m
        with m.request(url, 0, 0) as r:
            self.size = int(r.headers["Content-Range"].split("/")[1])
            self.url = r.geturl()  # behind a redirection: every request would pay for it again
        self.zip = zipfile.ZipFile(m.RangeFile(self.url, self.size))
        self.members = [i for i in self.zip.infolist() if not i.is_dir() and "__MACOSX" not in i.filename]
        self.ranges = m.Ranges(self.url)

    def take(self, wanted, use, workers=6, block=16_000_000, name=""):
        """use(info, bytes) for every member of `wanted`. Members that lie next to each other come in one piece."""
        wanted = sorted(wanted, key=lambda i: i.header_offset)
        end = lambda i: i.header_offset + 30 + len(i.filename.encode()) + 1024 + i.compress_size
        pieces = []
        for i in wanted:
            if pieces and end(i) - pieces[-1][0].header_offset <= block and i.header_offset - end(pieces[-1][-1]) < 400_000:
                pieces[-1].append(i)
            else:
                pieces.append([i])
        print(f"{name}: {len(wanted)} files, {sum(i.compress_size for i in wanted) / 1e6:.0f} MB in {len(pieces)} pieces", flush=True)
        done, wrong = [0], []

        def one(piece):
            a = piece[0].header_offset
            data = self.ranges.read(a, min(end(piece[-1]), self.size) - a)
            for i in piece:
                b = data[i.header_offset - a:]
                k = 30 + int.from_bytes(b[26:28], "little") + int.from_bytes(b[28:30], "little")
                d = b[k: k + i.compress_size]
                d = zlib.decompress(d, -15) if i.compress_type == zipfile.ZIP_DEFLATED else bz2.decompress(d) if i.compress_type == zipfile.ZIP_BZIP2 else bytes(d)
                if zlib.crc32(d) != i.CRC:
                    wrong.append(i.filename)  # one song or room less; more than a few would mean that something else is wrong
                    if len(wrong) > max(3, len(wanted) // 50):
                        raise RuntimeError(f"{len(wrong)} members do not have their checksum, the last one is {i.filename}")
                    continue
                use(i, d)
            done[0] += 1
            if done[0] % max(1, len(pieces) // 8) == 0:
                print(f"{name}: {done[0]}/{len(pieces)}", flush=True)

        with cf.ThreadPoolExecutor(workers) as ex:
            for f in cf.as_completed([ex.submit(one, p) for p in pieces]):
                f.result()
        if wrong:
            print(f"{name}: left out, wrong checksum: {', '.join(wrong)}", flush=True)


# Two groups of four speakers each are for the figures only (q1ec, q5nc); the first eight dialogues come from them.
JUDGED = ("q1ec", "q5nc")


def fetch_hcrc(m, count):
    """Two speakers, one on each channel, close microphones, 20 kHz."""
    out, root = DATA / "hcrc", "https://groups.inf.ed.ac.uk/maptask/"
    out.mkdir(parents=True, exist_ok=True)
    a = m.download("hcrc annotations", root + "maptask-2001-6.tar.gz", out / "maptask-2001-6.tar.gz", 9939887)
    if not (out / "annotations").exists():
        with tarfile.open(a) as t:
            for x in t:
                if x.isfile() and list(m.safe_members([x.name], out / "annotations")):
                    t.extract(x, out / "annotations", filter="data")
    with m.request(root + "signals/dialogues/") as r:
        names = sorted(set(re.findall(r'href="(q\d[en]c\d\.mix\.wav)"', r.read().decode("utf-8", "replace"))))
    first = [n for q in JUDGED for n in names if n.startswith(q)][::2]
    rest = [n for n in sorted(names, key=number) if n not in first]
    jobs = [n for n in (first + rest)[:count] if not (out / "signals" / n.replace(".mix.wav", ".flac")).exists()]
    print(f"hcrc: {len(names)} dialogues there, {len(jobs)} to fetch", flush=True)

    def one(n):
        with m.request(root + "signals/dialogues/" + n) as r:
            x, fs = sound(r.read())
        flac(out / "signals" / n.replace(".mix.wav", ".flac"), x, fs)
        print(f"hcrc: {n} {len(x) / fs / 60:.1f} min, {x.shape[1]} channels, {fs} Hz", flush=True)

    with cf.ThreadPoolExecutor(3) as ex:
        list(ex.map(one, jobs))


MOUTH = {"Chewing_and_mastication"}


def fetch_fsd50k_mouth(m, count):
    out, there = DATA / "fsd50k_mouth", DATA / "fsd50k_cc0"
    z, g = zipfile.ZipFile(there / "FSD50K.metadata.zip"), zipfile.ZipFile(there / "FSD50K.ground_truth.zip")
    free = {"http://creativecommons.org/publicdomain/zero/1.0/": "CC0 1.0", "http://creativecommons.org/licenses/by/3.0/": "CC BY 3.0"}
    jobs = {}
    for part in ("dev", "eval"):
        info = json.loads(z.read(next(q for q in z.namelist() if f"{part}_clips_info" in q)))
        for r in csv.DictReader(io.StringIO(g.read(next(q for q in g.namelist() if q.endswith(f"{part}.csv"))).decode())):
            v = info[r["fname"]]
            if set(r["labels"].split(",")) & MOUTH and v["license"] in free:
                jobs[r["fname"]] = {"part": part, "labels": r["labels"].split(","), "title": v.get("title"), "uploader": v.get("uploader"), "licence": free[v["license"]]}
    mirror = "https://huggingface.co/datasets/Fhrozen/FSD50k/resolve/main/clips/"

    def one(k):
        if not (out / f"{k}.flac").exists():
            with m.request(mirror + f"{jobs[k]['part']}/{k}.wav") as r:
                x, fs = sound(r.read())
            flac(out / f"{k}.flac", x[:, 0], fs)

    with cf.ThreadPoolExecutor(6) as ex:
        list(ex.map(one, jobs))
    (out / "clips.json").write_text(json.dumps(jobs, indent=0))
    print(f"fsd50k_mouth: complete, {len(jobs)} clips", flush=True)


def fetch_rooms(m, name):
    out = DATA / name
    record, archive, choose = {
        "ok5": (18622201, "measurements.zip", lambda k, n: n.endswith(".sofa")),
        "ilmenau": (6541444, "srir_dataset_tu_ilmenau_v1.0.zip", lambda k, n: n.startswith("measurements/") and n.endswith(".mat")),
        "iot": (24275634, "TUIL-Kirchhoff-West-Indoor-Outdoor-2024.zip", lambda k, n: n.endswith(".sofa") and k % 5 == 0)}[name]
    f = Far(m, ZENODO.format(record, archive))
    names = sorted(i.filename for i in f.members)
    wanted = [i for i in f.members if choose(names.index(i.filename), i.filename) and not (out / Path(i.filename).name).exists()]
    out.mkdir(parents=True, exist_ok=True)

    def use(i, d):
        p = out / Path(i.filename).name
        p.with_suffix(".part").write_bytes(d)
        p.with_suffix(".part").replace(p)

    f.take(wanted, use, workers=3, block=48_000_000, name=name)


def gusts(x, fs, span=9.0, over=9.0, flat=0.2, jump=1.7):
    """Whether wind blows at the microphone: bursts between 60 and 500 Hz that stand out of what comes before and after them, far above the middle of the spectrum, and that are noise and
    no voice. (The recorders of the same collection, Chernobyl and the Baltic coast, have next to none: 1 of 200 pieces.)"""
    import numpy as np
    n = 2048 if fs > 30000 else 1024 if fs > 20000 else 768
    if len(x) < 12 * n:
        return False
    P = np.abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(x, n)[:: n // 2] * np.hanning(n))) ** 2 + 1e-13
    f = np.fft.rfftfreq(n, 1 / fs)
    low, middle = P[:, (f >= 60) & (f < 500)], P[:, (f >= 1000) & (f < 4000)]
    a, b = 10 * np.log10(low.mean(1)), 10 * np.log10(middle.mean(1))
    top = a > np.percentile(a, 88)
    return bool(np.percentile(a, 93) - np.percentile(a, 12) > span and np.median((a - b)[top]) > over and np.median((np.exp(np.log(low).mean(1)) / low.mean(1))[top]) > flat
                and np.median(np.abs(np.diff(a))) > jump)


def fetch_outdoor(m, count):
    for name, url in (("phones", ZENODO.format(1298604, "wabrlrb10k_test_wav.zip")), ("phones2", "https://archive.org/download/warblrb10k_public/warblrb10k_public_wav.zip")):
        f, out = Far(m, url), DATA / "outdoor" / name
        out.mkdir(parents=True, exist_ok=True)
        seen = out / "seen.txt"
        old = set(seen.read_text().split()) if seen.exists() else set()
        wanted = [i for i in f.members if i.filename.endswith(".wav") and Path(i.filename).stem not in old]
        kept, log = [0], open(seen, "a")

        def use(i, d):
            x, fs = sound(d)
            if gusts(x[:, 0], fs):
                flac(out / f"{Path(i.filename).stem}.flac", x[:, 0], fs)
                kept[0] += 1
            log.write(Path(i.filename).stem + "\n")

        f.take(wanted, use, workers=6, name=f"outdoor {name}")
        log.close()
        print(f"outdoor {name}: {kept[0]} of {len(wanted)} with gusts", flush=True)


def fetch_lmssd(m, count):
    """The takes sung beside the guitar: close microphone, microphone at the throat (hears the voice alone), pick-up of the guitar (the side-chain)."""
    f, out = Far(m, ZENODO.format(20287765, "lm-ssd_v1.zip")), DATA / "lmssd"
    key = lambda i: re.match(r".*/SSD(\d+)_([A-Z]{2})_(CM|LM|GP)_C1_", i.filename)
    takes = {key(i)[1] for i in f.members if key(i) and key(i)[3] == "GP"}
    wanted = [i for i in f.members if key(i) and key(i)[1] in takes and not (out / f"{Path(i.filename).stem}.flac").exists()]
    f.take(wanted, lambda i, d: flac(out / f"{Path(i.filename).stem}.flac", *(lambda x, fs: (x[:, 0], fs))(*sound(d))), workers=4, block=40_000_000, name="lmssd")
    for i in f.members:
        if i.filename.endswith((".md", ".csv")):
            (out / Path(i.filename).name).write_bytes(f.zip.read(i))


def fetch_ursing(m, count):
    f, out = Far(m, ZENODO.format(6404999, "data.zip")), DATA / "ursing"
    song = lambda i: Path(i.filename).parent.name
    wanted = [i for i in f.members if i.filename.endswith("/Vocal.wav") and i.file_size > 1e6 and not (out / f"{song(i)}.flac").exists()]

    def use(i, d):
        x, fs = sound(d)
        flac(out / f"{song(i)}.flac", x.mean(1) if x.shape[1] > 1 else x[:, 0], fs)

    f.take(wanted, use, workers=4, block=40_000_000, name="ursing")


def fetch_emvd(m, count):
    out = DATA / "emvd"
    if (out / "complete").exists():
        return
    for n in ("metadata_files.csv", "metadata_singers.csv"):
        with m.request(ZENODO.format(17813678, n)) as r:
            out.mkdir(parents=True, exist_ok=True)
            (out / n).write_bytes(r.read())
    a = m.download("emvd", ZENODO.format(17813678, "audio.tar.xz"), DATA / "archives" / "emvd.tar.xz")
    n = 0
    with tarfile.open(a, "r:xz") as t:
        for x in t:
            if x.isfile() and x.name.lower().endswith(".wav"):
                y, fs = sound(t.extractfile(x).read())
                flac(out / f"{Path(x.name).stem}.flac", y[:, 0], fs, "PCM_24")
                n += 1
    (out / "complete").write_text(str(n))
    a.unlink()  # everything of it lies next to this file now, half as large
    print(f"emvd: complete, {n} recordings", flush=True)


def free(licence):
    """CC0 or CC BY, and nothing that asks for more (non-commercial, no derivatives, share alike)."""
    t = licence.lower()
    return not re.search(r"non-?commercial|no-?deriv|share-?alike|sampling|\bnc\b|\bnd\b|\bsa\b", t) and bool(re.search(r"^attribution( |$|:)|creative commons attribution|cc0|public domain dedication", t))


def fetch_fma(m, count):
    """Pieces of 30 s from the middle of songs, at most three of an artist."""
    out = DATA / "fma"
    out.mkdir(parents=True, exist_ok=True)
    if not (out / "chosen.json").exists():
        a = m.download("fma metadata", "https://os.unil.cloud.switch.ch/fma/fma_metadata.zip", DATA / "archives" / "fma_metadata.zip", 358412441)
        with zipfile.ZipFile(a) as z, z.open("fma_metadata/tracks.csv") as f:
            rows = csv.reader(io.TextIOWrapper(f, "utf-8"))
            one, two = next(rows), next(rows)
            next(rows)
            at = {(p, q): k for k, (p, q) in enumerate(zip(one, two))}
            c = {k: at[k] for k in (("track", "license"), ("track", "title"), ("artist", "name"), ("track", "genre_top"), ("track", "duration"))}
            every = [(int(r[0]), *(r[c[k]] for k in c)) for r in rows]
        seen, chosen = {}, []
        for t in sorted((t for t in every if free(t[1]) and float(t[5] or 0) > 60), key=lambda t: number(str(t[0]))):
            if seen.get(t[3], 0) < 3:
                seen[t[3]] = seen.get(t[3], 0) + 1
                chosen.append(dict(zip(("track", "licence", "title", "artist", "genre", "seconds"), t)))
        print(f"fma: {len(every)} songs, {sum(free(t[1]) for t in every)} under CC0 or CC BY, {len(chosen)} with at most three of an artist", flush=True)
        (out / "chosen.json").write_text(json.dumps(chosen))
    chosen = json.loads((out / "chosen.json").read_text())[:count]
    f = Far(m, "https://os.unil.cloud.switch.ch/fma/fma_large.zip")
    where = {Path(i.filename).stem: i for i in f.members if i.filename.endswith(".mp3")}
    wanted = [where[k] for t in chosen if (k := f"{t['track']:06d}") in where and not (out / f"{k}.mp3").exists()]

    def use(i, d):
        (out / f"{Path(i.filename).stem}.mp3").write_bytes(d)

    f.take(wanted, use, workers=6, name="fma")


FETCH = {"hcrc": fetch_hcrc, "fsd50k_mouth": fetch_fsd50k_mouth, "outdoor": fetch_outdoor, "lmssd": fetch_lmssd, "fma": fetch_fma, "ursing": fetch_ursing, "emvd": fetch_emvd,
         **{n: (lambda m, count, n=n: fetch_rooms(m, n)) for n in ("ok5", "ilmenau", "iot")}}
COUNT = {"hcrc": 128, "fma": 1000}


def fetch(m, name, count=None):
    FETCH[name](m, count or COUNT.get(name, 0))
    print(f"{name}: done", flush=True)
