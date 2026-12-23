"""Turns the downloaded collections into flat 48 kHz arrays that training can read at random positions.

    python -m zygote_ml.prepare            writes ML/cache/<pool>.<split>.npy (int16) and .json (index, sources, licences)

Only collections whose licence allows training and distribution of the weights are used (ML/datasets/registry.json).
Speakers, singers, noises and rooms of the validation split never appear in training; a tenth of the noises and breaths
(zr.material.held_out), PTDB-TUG, vocadito and the ACE rooms are kept out of this file altogether, for the final figures."""
from __future__ import annotations

import hashlib
import json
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


def main():
    """Names of pools as arguments: only those."""
    only = sys.argv[1:]
    CACHE.mkdir(parents=True, exist_ok=True)
    if not only or "breaths" in only:
        breaths()
        if only == ["breaths"]:
            return
    with ProcessPoolExecutor(5) as ex:
        for name, convert, files, source in pools():
            if only and name not in only:
                continue
            parts = [a for a in ex.map(convert, files, chunksize=16) if a is not None]
            starts = np.cumsum([0] + [len(a) for a in parts])
            x = np.lib.format.open_memmap(CACHE / f"{name}.npy", "w+", np.int16, (int(starts[-1]),))
            for a, s in zip(parts, starts):
                x[s: s + len(a)] = a
            x.flush()
            (CACHE / f"{name}.json").write_text(json.dumps({"source": source, "files": len(parts), "hours": starts[-1] / FS / 3600, "starts": starts.tolist()}))
            print(f"{name}: {len(parts)} files, {starts[-1] / FS / 3600:.2f} h, {source}", flush=True)
    if only:
        return
    r = responses()
    np.save(CACHE / "rooms.train.npy", r[: int(len(r) * 0.92)])
    np.save(CACHE / "rooms.valid.npy", r[int(len(r) * 0.92):])
    print(f"rooms: {len(r)}", flush=True)


if __name__ == "__main__":
    main()
