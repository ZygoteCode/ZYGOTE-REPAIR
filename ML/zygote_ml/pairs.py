"""Recordings for the networks that hear what the signal processing made of a defect: the clipped voice after the autoregressive
reconstruction, the reverberant one after the linear prediction. The plug-in engine itself makes them, before the training.

    python -m zygote_ml.pairs clip 12              twelve hours -> ML/cache/pairs.clip.<split>.npy
    python -m zygote_ml.pairs reverb 16
    python -m zygote_ml.pairs music 5
    python -m zygote_ml.pairs reverb-live 6        for the networks of Live, and clip-live
    python -m zygote_ml.pairs bleed 5              a third signal goes to the side-chain of the engine; and bleed-live
    python -m zygote_ml.pairs mouth 6              here the first row is the target: the voice without its own clicks
    python -m zygote_ml.pairs music 4 --first 100  only the first hundred scenes of the four hours, the rest another time

Three rows of 16-bit samples: after the signal processing, the target, the recording as it was; for De-Bleed a fourth one, the side-chain. Scenes of 16 s one after the other.
An interrupted run goes on where it was, and what is there already can be used: the .json file says how much that is. While the computer is busy
with other things one thread has to do."""
from __future__ import annotations

import json
import os
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import torch

from .mixer import CACHE, FS, Mixer

ROOT = Path(__file__).resolve().parents[2]
SECONDS = 16
WORK = {"clip": (dict(clipOn=1, clipMethod=1), {}), "reverb": (dict(reverbOn=1, reverbEngine=0, quality=1), {"revLinearOnly": 1, "revLinearDelay": 4}),
        "music": (dict(reverbOn=1, reverbEngine=0, quality=1), {"revLinearOnly": 1}),  # a prediction takes held notes for echoes: the network decides
        "reverb-live": (dict(reverbOn=1, reverbEngine=0, quality=0), {"revLinearOnly": 1, "revLinearDelay": 4}),  # the prediction in the frames of Live comes out a little different
        "clip-live": (dict(clipOn=1, clipMethod=1, quality=0), {}),
        "bleed": (dict(bleedOn=1, bleedModel=0, quality=1), {"bleedLinearOnly": 1}),  # what the filter behind the side-chain leaves, without the gains that follow it
        "bleed-live": (dict(bleedOn=1, bleedModel=0, quality=0), {"bleedLinearOnly": 1}),
        "mouth": (dict(mouthOn=1, mouthEngine=0, mouthReduction=30, mouthRepair=100), {})}  # the small detector and the signal processing


ENCODERS = ((".mp3", "-b:a", "96k"), (".mp3", "-b:a", "128k"), (".mp3", "-b:a", "192k"), (".m4a", "-c:a", "aac", "-b:a", "96k"), (".m4a", "-c:a", "aac", "-b:a", "160k"), (".opus", "-c:a", "libopus", "-b:a", "24k"),
            (".opus", "-c:a", "libopus", "-b:a", "48k"), (".opus", "-c:a", "libopus", "-b:a", "64k"), (".opus", "-c:a", "libopus", "-b:a", "96k"))


def encoded(x, how, folder):
    """A recording as it comes back from an encoder, in its old place."""
    import subprocess
    import soundfile as sf
    a, b, c = folder / "a.wav", folder / f"b{how[0]}", folder / "c.wav"
    sf.write(a, x, FS, subtype="FLOAT")
    for source, target, more in ((a, b, how[1:]), (b, c, ("-ar", str(FS), "-c:a", "pcm_f32le"))):
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-threads", "1", "-i", str(source), *more, str(target)], check=True)
    y = sf.read(c, dtype="float32", always_2d=True)[0][:, 0]
    n, m = len(x), 1 << 17  # the place from the middle of the recording
    k = max(0, (min(n, len(y)) - m) // 2)
    r = np.fft.irfft(np.fft.rfft(y[k: k + m], 2 * m) * np.conj(np.fft.rfft(x[k: k + m], 2 * m)))
    late = int(np.argmax(np.concatenate([r[:4800], r[-4800:]])))
    late = late if late < 4800 else late - 9600
    y = y[late:] if late >= 0 else np.concatenate([np.zeros(-late, np.float32), y])
    return np.concatenate([y, np.zeros(max(0, n - len(y)), np.float32)])[:n]


def threads() -> int:
    """What the processor has to spare; with ZYREPAIR_STEADY=1 always the number in ZYREPAIR_THREADS."""
    most = int(os.environ.get("ZYREPAIR_THREADS", 3))
    if sys.platform != "win32" or os.environ.get("ZYREPAIR_STEADY") == "1":
        return most
    import ctypes

    def times():
        v = [ctypes.c_ulonglong() for _ in range(3)]
        ctypes.windll.kernel32.GetSystemTimes(*(ctypes.byref(x) for x in v))
        return [x.value for x in v]

    a = times()
    time.sleep(1.0)
    b = times()
    idle, total = b[0] - a[0], (b[1] - a[1]) + (b[2] - a[2])
    return max(1, min(most, int(idle / max(total, 1) * os.cpu_count()) - 1))


def main():
    sys.path.insert(0, str(ROOT / "Analysis" / "Python"))
    from zr.render import Job, render
    task, hours = sys.argv[1], float(sys.argv[2])
    first_ones = int(sys.argv[4]) if len(sys.argv) > 4 and sys.argv[3] == "--first" else 10 ** 9
    torch.set_num_threads(int(os.environ.get("ZYREPAIR_MIXERS", 1)))
    sets, tune = WORK[task]
    n = SECONDS * FS
    for split, share in (("valid", 0.04), ("train", 1.0)):
        count = max(16, int(hours * share * 3600 / SECONDS))
        path, note = CACHE / f"pairs.{task}.{split}.npy", CACHE / f"pairs.{task}.{split}.json"
        ready = json.loads(note.read_text())["count"] if note.exists() and path.exists() else 0
        if ready >= count:
            print(f"{split}: made already", flush=True)
            continue
        rows = 4 if task.split("-")[0] in Mixer.GUIDED else 3
        at = ready if ready and np.load(path, mmap_mode="r").shape == (rows, count * n) else 0
        if at >= first_ones:
            continue
        out = np.lib.format.open_memmap(path, "r+" if at else "w+", np.int16, (rows, count * n))
        # Mixing is the work of the graphics card if there is one; the processor renders. After a stop: other cuts than the first ones.
        m = Mixer(task.split("-")[0], split, torch.device("cuda" if torch.cuda.is_available() else "cpu"), (20 if split == "train" else 21) + 2 * at)
        t0, first = time.time(), at
        m.g.manual_seed(1000 + at)

        def noted():
            out.flush()
            new = note.with_suffix(".tmp")  # a training that starts at this moment must not read half a file
            new.write_text(json.dumps({"source": "; ".join(sorted(set(m.sources().values()))), "seconds": SECONDS, "count": at, "of": count}))
            for _ in range(50):
                try:
                    new.replace(note)
                    break
                except PermissionError:  # somebody is reading it
                    time.sleep(0.1)

        def mixed(b):
            """b recordings and their targets, or None if there are none left to make."""
            if b <= 0:
                return None
            with torch.no_grad():
                # One at a time: a training may be using the card, and where its memory does not hold both, both crawl.
                x, s, *side = (np.concatenate(v) for v in zip(*([w.cpu().numpy() for w in getattr(m, "raw_" + task.split("-")[0])(1, n)] for _ in range(b))))
            torch.cuda.empty_cache()  # while the processor renders, the card belongs to others
            m.renew()
            if task.startswith("clip"):  # a third of them went through an encoder after the damage was done
                def one(k):
                    q = np.random.default_rng(7 * at + 100003 * k + (split == "valid"))
                    loud = np.abs(x[k])[np.abs(x[k]) > 0.966 * np.abs(x[k]).max()]
                    if q.random() > (0.12 if np.mean(loud > 0.9977 * loud.max()) > 0.5 else 0.42):  # most recordings that were cut and left like that stay so
                        return
                    whole = np.array_equal(x[k], s[k])
                    with tempfile.TemporaryDirectory() as d:
                        x[k] = encoded(x[k], ENCODERS[int(q.integers(len(ENCODERS)))], Path(d))
                    if whole:  # an encoder alone is no clipping: what it leaves is a good recording to De-Clip
                        s[k] = x[k]
                with ThreadPoolExecutor(3) as ex:
                    list(ex.map(one, range(b)))
            return x, s, (side[0] if side else [None] * b)

        coming, renderer = mixed(min(24, count - at)), ThreadPoolExecutor(1)
        while at < min(count, first_ones):
            (x, s, side), free = coming, threads()
            b = len(x)
            # A side-chain that is silent is none: without one the engine leaves the recording as it is.
            work = renderer.submit(render, [Job(v, sets=sets, tune=tune, side=q if q is not None and np.abs(q).max() > 1e-6 else None) for v, q in zip(x, side)], free)
            coming = mixed(min(24, count - at - b) if at + b < first_ones else 0)  # the next ones, meanwhile
            z = work.result()
            for k in range(b):
                y = np.zeros(n, np.float32)
                y[: min(n, len(z[k]))] = np.asarray(z[k])[:n]
                for row, v in enumerate((y, s[k], x[k], *([side[k]] if rows == 4 else []))):
                    out[row, (at + k) * n: (at + k + 1) * n] = np.clip(np.round(v * 32767), -32767, 32767)
            del x, s, z, side  # other programs need the memory
            at += b
            if at % 96 < 24:
                noted()
                print(f"{split}: {at * SECONDS / 3600:.2f} h of {count * SECONDS / 3600:.1f}, {(at - first) * SECONDS / (time.time() - t0):.0f} times faster than it plays, {free} threads", flush=True)
        noted()


if __name__ == "__main__":
    main()
