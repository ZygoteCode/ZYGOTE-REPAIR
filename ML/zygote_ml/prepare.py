"""Turns the downloaded collections into flat 48 kHz arrays that training can read at random positions.

    python -m zygote_ml.prepare            writes ML/cache/<pool>.<split>.npy (int16) and .json (index, sources, licences)

Only collections whose licence allows training and distribution of the weights are used (ML/datasets/registry.json).
Speakers, singers, noises and rooms of the validation split never appear in training; a tenth of the noises and breaths
(zr.material.held_out), PTDB-TUG, vocadito and the ACE rooms are kept out of this file altogether, for the final figures."""
from __future__ import annotations

import difflib
import hashlib
import json
import re
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
DATA, CACHE = ROOT / "ML" / "data", ROOT / "ML" / "cache"
SING = ROOT.parent / "ZYGOTE-TUNE" / "Research" / "Datasets" / "VocalSet"
FS = 48000


def share(name, parts=100):
    return int(hashlib.md5(name.encode()).hexdigest(), 16) % parts


def read(path, channel=0):
    x, fs = sf.read(str(path), dtype="float32", always_2d=True)
    x = x[:, channel]
    if fs != FS:
        g = np.gcd(fs, FS)
        x = resample_poly(x, FS // g, fs // g).astype(np.float32)
    return x


def envelope(x, n=960):
    """Mean square over 20 ms around every sample."""
    c = np.cumsum(np.r_[np.zeros(n // 2 + 1), x.astype(np.float64) ** 2, np.zeros(n // 2)])
    return (c[n:] - c[:-n])[: len(x)] / n


def voice(path):
    """One recording, silence at the ends cut to 0.15 s, loud parts at -26 dBFS."""
    try:
        x = read(path)
    except Exception:
        return None
    e = envelope(x)
    on = np.flatnonzero(e > e.max() * 1e-4)
    if len(on) < FS // 2:
        return None
    x = x[max(0, on[0] - 7200): on[-1] + 7200]
    e = envelope(x)
    loud = np.sqrt(np.mean(e[e > e.max() * 1e-3]))
    return np.clip(x * (0.05 / (loud + 1e-9)) * 32768, -32767, 32767).astype(np.int16)


def sound(path):
    try:
        x = read(path)
    except Exception:
        return None
    r = np.sqrt(np.mean(x ** 2))
    if len(x) < FS or r < 1e-4:
        return None
    return np.clip(x * (0.05 / r) * 32768, -32767, 32767).astype(np.int16)


FFMPEG = r"C:\Program Files\FFMPEG\bin\ffmpeg.exe" if sys.platform == "win32" else "ffmpeg"


def decoded(path):
    r = subprocess.run([FFMPEG, "-v", "quiet", "-i", str(path), "-ac", "1", "-ar", str(FS), "-f", "f32le", "-"], capture_output=True, creationflags=0x08000000 if sys.platform == "win32" else 0)
    return np.frombuffer(r.stdout, np.float32)


def quality(x):
    """(range of the level in dB, highest frequency in Hz, decay after words in dB per second)."""
    n = len(x) // 960
    e = 10 * np.log10(np.mean(x[: n * 960].reshape(n, 960) ** 2, 1) + 1e-14)
    loud = np.percentile(e, 90)
    P = (np.abs(np.fft.rfft(x[: len(x) // 4096 * 4096].reshape(-1, 4096) * np.hanning(4096))) ** 2).mean(0)
    edge = np.flatnonzero(10 * np.log10(P / P.max() + 1e-20) > -75)[-1] * FS / 4096
    i = np.arange(3, n - 6)
    i = i[(e[i] > loud - 12) & (e[i + 1] < e[i] - 3) & (e[i + 5] < loud - 25)]
    return loud - np.percentile(e, 5), edge, float(np.median(e[i] - e[i + 4]) / 0.08) if len(i) > 5 else 0.0


def pops(x):
    """Loudest hundredth of the frames of 0.2 s between 12 and 60 Hz, dB against the voice: air bursts of p and b that hit the microphone, or
    rumble. Such a voice is no example of what a network against wind and plosives should leave."""
    n = len(x) // 2400 * 2400
    y = x[:n].reshape(-1, 40).mean(1)  # 1200 values per second
    w = np.hanning(256)
    P = np.abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(y, 256)[::64] * w)) ** 2
    f = np.fft.rfftfreq(256, 1 / 1200)
    return 10 * np.log10(np.percentile(P[:, (f >= 12) & (f < 60)].sum(1) * 2 / (256 * np.sum(w ** 2)), 99) / np.mean(x[:n].astype(np.float64) ** 2) + 1e-9)


def book(path):
    """A piece of a read book: only recordings with a quiet background. Pauses longer than 1.2 s are shortened."""
    x = decoded(path)
    if len(x) < 40 * FS:
        return None
    x = x[FS // 2: -FS // 2]  # the cut ends of the file
    span, edge, decay = quality(x)
    if span < 44 or edge < 9000:
        return None
    n = len(x) // 480
    e = np.sqrt(np.mean(x[: n * 480].reshape(n, 480) ** 2, 1))
    loud = np.sqrt(np.mean(e[e > np.percentile(e, 60)] ** 2))
    quiet = e < loud * 0.02
    run = np.zeros(n, int)
    for k in range(1, n):
        run[k] = run[k - 1] + 1 if quiet[k] else 0
    keep = np.repeat(run < 120, 480)
    y = np.clip(x[: n * 480][keep] * (0.05 / loud) * 32768, -32767, 32767).astype(np.int16)
    return y, dict(range=round(float(span), 1), edge=round(float(edge)), decay=round(decay), pops=round(float(pops(x)), 1))


def reader(folder):
    """All sentences of one reader, one after the other. Only readers in a quiet room."""
    parts = [v for v in map(voice, sorted(folder.glob("*.flac"))) if v is not None]
    if not parts:
        return None
    x = np.concatenate(parts)
    y = x.astype(np.float32) / 32768
    span, edge, decay = quality(y)
    return (x, dict(range=round(float(span), 1), edge=round(float(edge)), decay=round(decay), pops=round(float(pops(y)), 1))) if span >= 42 else None


def clip(path):
    """A clip of a noise, an instrument or a sound of a speaker: silence at the ends cut, repeated edges faded, RMS of the loud half."""
    try:
        x = read(path)
    except Exception:
        return None
    if len(x) < FS // 2 or not np.isfinite(x).all():
        return None
    e = envelope(x)
    if e.max() < 1e-9:
        return None
    on = np.flatnonzero(e > e.max() * 1e-5)
    x = x[on[0]: on[-1] + 1]
    if len(x) < FS // 2:
        return None
    f = min(480, len(x) // 8)
    ramp = np.arange(f) / f
    x = x.copy()
    x[:f] *= ramp
    x[-f:] *= ramp[::-1]
    e = envelope(x)
    return np.clip(x * (0.05 / np.sqrt(np.mean(np.sort(e)[len(e) // 2:]))) * 32768, -32767, 32767).astype(np.int16)


def song(path):
    """Twenty seconds of a song, as they come out of headphones or a radio."""
    x = decoded(path)
    if len(x) < 12 * FS or not np.isfinite(x).all():
        return None
    x = x[max(0, len(x) // 2 - 10 * FS):][: 20 * FS]
    e = envelope(x)
    if e.max() < 1e-8:
        return None
    f = np.arange(480) / 480
    x = x.copy()
    x[:480] *= f
    x[-480:] *= f[::-1]
    return np.clip(x * (0.05 / np.sqrt(np.mean(np.sort(e)[len(e) // 2:]))) * 32768, -32767, 32767).astype(np.int16)


ASIDE = {"08", "12", "23"}  # three of the thirty moods of EmoGator that nobody brings to a repair


def burster(folder):
    """The laughter, sighs, cries and other sounds of one person, with short rests between them. Only who recorded in a quiet room: what is under a
    voice here, a network learns to keep."""
    clips = []
    for p in sorted(Path(folder).glob("*.mp3")):
        try:
            x = read(p) if p.name[:2] not in ASIDE else np.zeros(0, np.float32)
        except Exception:
            continue
        if len(x) >= FS // 3 and np.isfinite(x).all():
            clips.append(x)
    if len(clips) < 20:
        return None
    power = [np.sort((x[: len(x) // 480 * 480].reshape(-1, 480) ** 2).mean(1)) for x in clips]
    floor = np.median([np.percentile(e[e > 1e-12], 4) if (e > 1e-12).any() else 1e-12 for e in power])
    span = 10 * np.log10(np.array([e[int(0.8 * len(e)):].mean() + 1e-13 for e in power]) / floor)
    if np.median(span) < 48:
        return None
    r, out = np.random.default_rng(share(Path(folder).name, 1 << 30)), []
    for x, s in zip(clips, span):
        if s < 45:
            continue
        e = envelope(x)
        on = np.flatnonzero(e > max(e.max() * 1e-4, floor * 10))
        x = x[max(0, on[0] - 480): on[-1] + 480].copy() if len(on) else x[:0]
        if len(x) < FS // 4:
            continue
        ramp = np.arange(480) / 480
        x[:480] *= ramp
        x[-480:] *= ramp[::-1]
        e = envelope(x)
        x = x * (0.05 * 10 ** (r.uniform(-4, 4) / 20) / np.sqrt(np.mean(np.sort(e)[len(e) // 2:])))
        out += [x, np.zeros(int(FS * r.uniform(0.15, 0.9)), np.float32)]
    if not out:
        return None
    y = np.concatenate(out)
    edge = quality(y)[1]
    return (np.clip(y * 32768, -32767, 32767).astype(np.int16), dict(range=round(float(np.median(span)), 1), edge=round(float(edge)), pops=round(float(pops(y)), 1))) if edge >= 9000 else None


def notes(path):
    """A single note as a player would use it: three pieces of it, most of them short, each damped by hand, with little rests between."""
    try:
        x = read(path)
    except Exception:
        return None
    e = envelope(x)
    if len(x) < FS // 4 or not np.isfinite(x).all() or e.max() < 1e-6:
        return None
    x = x[np.flatnonzero(e > e.max() * 0.03)[0]:]
    r, out = np.random.default_rng(share(Path(path).name, 1 << 30)), []
    for _ in range(3):
        n = min(len(x), int(FS * 10 ** r.uniform(-0.85, 0.4)))
        fall = min(n, int(FS * 10 ** r.uniform(-2, -0.9)))
        y = x[:n].copy()
        y[n - fall:] *= np.linspace(1, 0, fall) ** 2
        out += [y / (np.abs(y).max() + 1e-9) * r.uniform(0.3, 1.0), np.zeros(int(FS * r.uniform(0, 0.25)), np.float32)]
    y = np.concatenate(out)
    return np.clip(y * (0.05 / np.sqrt(np.mean(np.sort(envelope(y))[len(envelope(y)) // 2:]))) * 32768, -32767, 32767).astype(np.int16)


def tone(path):
    """Dry instruments: single notes of TinySOL, whole pieces of GuitarSet."""
    return notes(path) if "tinysol" in Path(path).parts else clip(path)


def brothers(clips, part):
    """Clips for the training that are of the same author and carry nearly the same name as one that is kept back: mostly pieces of one recording
    session. A network that had heard them would know the noises of the test."""
    plain = lambda t: re.sub(r"[\d_\-.\s]+", " ", re.sub(r"\.(wav|mp3|aiff?|flac|ogg)$", "", str(t).lower())).strip()
    authors, found = {}, set()
    for k, v in clips.items():
        authors.setdefault(v["uploader"], []).append((k, plain(v["title"])))
    for mine in authors.values():
        kept = [t for k, t in mine if part(k) != "train" and t]
        for k, t in mine:
            if part(k) == "train" and t and any(t == q or t.split()[0] == q.split()[0] and len(t.split()[0]) > 4 or difflib.SequenceMatcher(None, q, t).ratio() > 0.7 for q in kept):
                found.add(k)
    return found


def more_pools():
    """The collections of release 0.2. A twentieth of the readers and clips is kept for validation, another for the final figures."""
    part = lambda n: {3: "valid", 7: "final"}.get(share(n, 20), "train")
    books = sorted((DATA / "librivox").glob("*/*.mp3"))
    clips = {k: v for k, v in json.loads((DATA / "fsd50k_cc0" / "clips.json").read_text()).items()} if (DATA / "fsd50k_cc0" / "clips.json").exists() else {}
    crowd = {"Crowd", "Chatter", "Applause", "Cheering"}
    # Clips whose author wants to be named (docs/datasets/fsd50k_authors.txt) are for the training only, and none of them comes from an
    # author of clips in the other two parts.
    named = json.loads((DATA / "fsd50k_by" / "clips.json").read_text()) if (DATA / "fsd50k_by" / "clips.json").exists() else {}
    theirs = {v["uploader"] for k, v in clips.items() if part(k) != "train"}
    named = {k: v for k, v in named.items() if v["uploader"] not in theirs and k not in clips}
    gone = brothers(clips, part)
    clips = {**{k: v for k, v in clips.items() if k not in gone}, **{k: {**v, "named": True} for k, v in named.items()}}
    file = lambda k: DATA / ("fsd50k_by" if clips[k].get("named") else "fsd50k_cc0") / clips[k]["kind"] / f"{k}.flac"
    # Recordings of a session are cut into pieces of 3 s: the session decides the part.
    phone = sorted((DATA / "tum_wind").rglob("mobilephone_wind_noise/*/*.wav"))
    made = sorted((DATA / "tum_wind").rglob("artifitial_wind_noise/train/*.wav"))
    session = lambda p: p.parent.name + p.name.split("_")[0]
    for split in ("train", "valid", "final"):
        yield f"books.{split}", book, [p for p in books if part(p.stem.split("_")[0]) == split], "LibriVox (public domain)"
        mine = [k for k in sorted(clips) if (split == "train" if clips[k].get("named") else part(k) == split) and file(k).exists()]
        source = "FSD50K, clips under CC0 1.0" + (" and CC BY 3.0" if named and split == "train" else "")
        yield f"events.{split}", clip, [file(k) for k in mine if clips[k]["kind"] == "noise" and not crowd & set(clips[k]["labels"])], source
        yield f"crowds.{split}", clip, [file(k) for k in mine if clips[k]["kind"] == "noise" and crowd & set(clips[k]["labels"])], source
        yield f"speakers.{split}", clip, [file(k) for k in mine if clips[k]["kind"] == "speaker"], source
        yield f"bursts.{split}", burster, [p for p in sorted((DATA / "emogator").glob("*")) if p.is_dir() and part(p.name) == split], "EmoGator (Apache 2.0)"
        yield f"music.{split}", clip, [file(k) for k in mine if clips[k]["kind"] == "instrument"], source
        # Of the six guitar players one is kept for validation and the final figures; of the single notes, a tenth.
        guitar = [p for p in sorted((DATA / "guitarset").rglob("*.wav")) if (split == "train") == (not p.name.startswith("05")) and (split == "train" or (share(p.name, 2) == 0) == (split == "valid"))]
        yield f"tones.{split}", tone, sorted(guitar + [p for p in (DATA / "tinysol").rglob("*.wav") if part(p.name) == split], key=lambda p: share(p.name, 1 << 30)), "GuitarSet, TinySOL (CC BY 4.0)"
        wind = [p for p in phone if part(session(p)) == split] + (made if split == "train" else [])
        # Until 0.3 the recorded wind was 84 minutes, and the networks knew it by heart: of 170 minutes of gusts at the microphones of telephones, which people had carried outside to
        # record birds, those of one collection are for the figures only.
        birds = {"final": sorted((DATA / "outdoor" / "phones").glob("*.flac"))}.get(split) or [p for p in sorted((DATA / "outdoor" / "phones2").glob("*.flac")) if (part(p.stem) == "valid") == (split == "valid")]
        more = sorted((DATA / "aachen_wind").rglob("*.wav")) + sorted((DATA / "kiwi").glob("Z[EGI]*.flac")) if split == "train" else []
        yield f"gusts.{split}", clip, [file(k) for k in mine if "Wind" in clips[k]["labels"]] + wind + birds + more, source + ", TUM wind noise, Warblr (CC BY 4.0)" + (", Aachen wind noise (MIT), kiwi recorders (CC BY 4.0)" if more else "")  # those of FSD50K are also part of the events
        # Singers who scream, growl and shriek (by singer), and singers without their band (by song).
        yield f"screams.{split}", voice, [p for p in sorted((DATA / "emvd").glob("*.flac")) if {"Singer3": "valid", "Singer12": "valid", "Singer7": "final", "Singer16": "final", "Singer21": "final"}.get(p.stem.split("_")[0], "train") == split], "EMVD (CC BY 4.0)"
        yield f"acapella.{split}", voice, [p for p in sorted((DATA / "ursing").glob("*.flac")) if {3: "valid", 7: "final", 11: "final"}.get(share(p.stem, 16), "train") == split], "URSing (CC BY 4.0)"
        songs = json.loads((DATA / "fma" / "chosen.json").read_text(encoding="utf-8")) if (DATA / "fma" / "chosen.json").exists() else []
        yield f"songs.{split}", song, [p for s in songs if part(s["artist"]) == split for p in sorted((DATA / "fma").rglob(f"{s['track']:06d}.mp3"))], "Free Music Archive (CC0 and CC BY, song by song)"
        if split != "final":
            yield f"readers.{split}", reader, [p for p in sorted((DATA / "aishell3").glob("SSB*")) if (share(p.name, 14) == 3) == (split == "valid")], "AISHELL-3 (Apache 2.0)"


def held_out(path):
    return share(Path(path).name, 10) == 0


def singer(path):
    return next((q for q in path.parts if q.rstrip("0123456789") in ("female", "male") and q[-1].isdigit()), "")


def pools():
    vctk = sorted((DATA / "vctk").glob("*/*.flac"))
    speakers = sorted({p.parent.name for p in vctk})
    valid = {s for s in speakers if share(s, 14) == 3}
    yield "speech.train", voice, [p for p in vctk if p.parent.name not in valid] + sorted((DATA / "tsp").rglob("*.wav")), "VCTK (CC BY 4.0), TSP (BSD-style)"
    yield "speech.valid", voice, [p for p in vctk if p.parent.name in valid], "VCTK (CC BY 4.0)"
    # The folder tells the singer (female1 .. male11). Two women and two men are kept for the final figures only.
    sing = sorted(p for p in SING.rglob("*.wav") if singer(p))
    kept, valid = {"female1", "female2", "male1", "male2"}, {"female3", "male3"}
    yield "singing.train", voice, [p for p in sing if singer(p) not in kept | valid], "VocalSet (CC BY 4.0)"
    yield "singing.valid", voice, [p for p in sing if singer(p) in valid][::4], "VocalSet (CC BY 4.0)"
    noise = [p for part in ("dns5_freesound", "dns5_freesound_1") for p in sorted((DATA / part).rglob("*.wav")) if not held_out(p)]
    plain = [p for p in noise if not p.name.startswith(("breath_spit", "munching", "mislabeled"))]
    # The large classes (doors, typing) must not drown the steady ones.
    count, chosen = {}, []
    for p in sorted(plain, key=lambda q: share(q.name, 1 << 30)):
        c = p.name.split("_Freesound")[0].rstrip("0123456789_")
        count[c] = count.get(c, 0) + 1
        if count[c] <= 900:
            chosen.append(p)
    yield "noise.train", sound, [p for p in chosen if share(p.name, 13) != 5], "DNS Challenge 5, Freesound part (CC0 1.0)"
    yield "noise.valid", sound, [p for p in chosen if share(p.name, 13) == 5][:200], "DNS Challenge 5, Freesound part (CC0 1.0)"


def responses():
    """Impulse responses of the MOTUS room: direct sound at sample 48, 1.4 s, every eighth capsule."""
    out = []
    for p in sorted((DATA / "motus" / "raw_rirs").glob("*.wav")):
        x, _ = sf.read(str(p), dtype="float32", always_2d=True)
        for c in range(share(p.name, 8), x.shape[1], 8):
            h = x[:, c]
            d = int(np.argmax(np.abs(h)))
            h = h[max(0, d - 48): d + int(1.4 * FS)]
            out.append(np.pad(h / np.abs(h).max(), (0, 48 + int(1.4 * FS) - len(h))).astype(np.float32))
    return np.stack(out)


def breaths():
    """Single breaths from the CC0 recordings that are not held out, in rows of 1.25 s, RMS 0.05."""
    sys.path.insert(0, str(ROOT / "Analysis" / "Python"))
    from zr import defects as D
    rows = [np.pad(np.clip(s * 0.05 * 32768, -32767, 32767), (0, int(1.25 * FS) - len(s))).astype(np.int16) for s in D.breath_library(False)]
    np.save(CACHE / "breaths.train.npy", np.stack(rows))
    print(f"breaths.train: {len(rows)}", flush=True)


def more_notes():
    """The measure of pops for books that were prepared before there was one."""
    for path in sorted(CACHE.glob("books.*.json")):
        d = json.loads(path.read_text())
        for n, a, b in zip(d["notes"], d["starts"], d["starts"][1:]):
            if "pops" not in n:
                x = np.load(path.with_suffix(".npy"), mmap_mode="r")  # opened for every file: what was read does not stay in the memory
                n["pops"] = round(float(pops(x[a:b].astype(np.float32) / 32768)), 1)
        path.write_text(json.dumps(d))
        v = [n["pops"] for n in d["notes"]]
        print(f"{path.stem}: {len(v)} files, {sum(q < -28 for q in v)} of them without pops", flush=True)


def main():
    """Names of pools as arguments: only those. With --aside they are written next to the present ones (name.new.npy): a training that runs
    keeps its files open. Rename them when it has stopped."""
    aside = ".new" if "--aside" in sys.argv else ""
    only = [a for a in sys.argv[1:] if a != "--aside"]
    if only == ["--notes"]:
        return more_notes()
    CACHE.mkdir(parents=True, exist_ok=True)
    if not only or "breaths" in only:
        breaths()
        if only == ["breaths"]:
            return
    with ProcessPoolExecutor(3) as ex:
        for name, convert, files, source in (*pools(), *more_pools()):
            if only and name not in only and name.split(".")[0] not in only:
                continue
            found = [(p, a) for p, a in zip(files, ex.map(convert, files, chunksize=4)) if a is not None]
            notes = [dict(a[1], file=p.name) for p, a in found if isinstance(a, tuple)]
            parts = [a[0] if isinstance(a, tuple) else a for _, a in found]
            if not parts:
                print(f"{name}: nothing", flush=True)
                continue
            starts = np.cumsum([0] + [len(a) for a in parts])
            x = np.lib.format.open_memmap(CACHE / f"{name}{aside}.npy", "w+", np.int16, (int(starts[-1]),))
            for a, s in zip(parts, starts):
                x[s: s + len(a)] = a
            x.flush()
            (CACHE / f"{name}{aside}.json").write_text(json.dumps({"source": source, "files": len(parts), "hours": starts[-1] / FS / 3600, "starts": starts.tolist(), **({"notes": notes} if notes else {})}))
            print(f"{name}: {len(parts)} files, {starts[-1] / FS / 3600:.2f} h, {source}", flush=True)
    if only:
        return
    r = responses()  # of release 0.1; rooms.py writes those of 0.2
    np.save(CACHE / "rooms.train.npy", r[: int(len(r) * 0.92)])
    np.save(CACHE / "rooms.valid.npy", r[int(len(r) * 0.92):])
    print(f"rooms: {len(r)}", flush=True)


if __name__ == "__main__":
    main()
