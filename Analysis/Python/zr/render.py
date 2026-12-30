"""Offline rendering through zyrepair_render, many short jobs in one process."""
from __future__ import annotations

import json
import os
import subprocess
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
EXE = Path(os.environ.get("ZYREPAIR_RENDER", ROOT / "build" / "dsp" / "Tools" / "zyrepair_render.exe"))
WORK = Path(os.environ.get("ZYREPAIR_WORK", Path(tempfile.gettempdir()) / "zyrepair"))

# Scalars of one analysis frame (VoiceAnalyzer.h); frame i is centred on (i - 1) * hop samples.
FRAME = ("level", "speech", "noise", "snr", "voicing", "f0", "centroid", "flatness", "sibilance", "breath", "active", "onset", "lowratio", "coherence", "partials", "whisper")


@dataclass
class Job:
    audio: np.ndarray                       # samples, or samples x channels
    fs: int = 48000
    sets: dict = field(default_factory=dict)
    tune: dict = field(default_factory=dict)
    side: np.ndarray | None = None
    learn: tuple | None = None
    block: int = 512
    align: bool = True
    report: bool = False
    frames: bool = False                    # with report: adds the shared analysis as report["frames"]
    repeat: int = 1
    nets: dict = field(default_factory=dict) # module name -> file with the weights of its network
    dump: int = 0                           # with report: columns of the detector rows returned as report["dump"]


def render(jobs: list[Job], threads: int = 5) -> list:
    """Returns the outputs (same shape as the inputs); with report=True a tuple (output, report)."""
    WORK.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        d = Path(d)
        lines, cache = [], {}

        def write(a, fs):
            key = (id(a), fs)
            if key not in cache:
                p = d / f"i{len(cache)}.wav"
                sf.write(p, np.asarray(a, dtype=np.float32), fs, subtype="FLOAT")
                cache[key] = p
            return cache[key]

        for k, j in enumerate(jobs):
            a = ["--in", str(write(j.audio, j.fs)), "--out", str(d / f"o{k}.wav"), "--block", str(j.block)]
            if j.align:
                a.append("--align")
            if j.side is not None:
                a += ["--side", str(write(j.side, j.fs))]
            if j.learn is not None:
                a += ["--learn", f"{j.learn[0]},{j.learn[1]}"]
            if j.repeat > 1:
                a += ["--repeat", str(j.repeat)]
            if j.report:
                a += ["--json", str(d / f"o{k}.json")]
            if j.frames:
                a += ["--frames", str(d / f"f{k}.bin")]
            if j.dump:
                a += ["--dump", str(d / f"d{k}.bin")]
            for n, v in j.nets.items():
                for f in [v] if isinstance(v, (str, Path)) else v:
                    a += ["--net", f"{n}={f}"]
            for n, v in j.sets.items():
                a += ["--set", f"{n}={v}"]
            for n, v in j.tune.items():
                a += ["--tune", f"{n}={v}"]
            lines.append("\t".join(a))
        (d / "jobs.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
        subprocess.run([str(EXE), "--batch", str(d / "jobs.txt"), "--threads", str(threads)], check=True)
        result = []
        for k, j in enumerate(jobs):
            y, _ = sf.read(d / f"o{k}.wav", dtype="float32", always_2d=True)
            y = y[:, 0] if np.ndim(j.audio) == 1 else y
            if not j.report:
                result.append(y)
                continue
            r = json.loads((d / f"o{k}.json").read_text())
            if j.frames:
                f = np.fromfile(d / f"f{k}.bin", np.float32).reshape(-1, len(FRAME) + 29)
                r["frames"] = {n: f[:, i] for i, n in enumerate(FRAME)}
                r["frames"]["heard"] = f[:, -1]
                r["frames"]["band"], r["frames"]["floor"] = f[:, len(FRAME): len(FRAME) + 14], f[:, len(FRAME) + 14: len(FRAME) + 28]
            if j.dump:
                r["dump"] = np.fromfile(d / f"d{k}.bin", np.float32).reshape(-1, j.dump)
            result.append((y, r))
        return result


def assist(recordings: list, threads: int = 4, fs: int = 48000, sets: dict | None = None, nets: dict | None = None) -> list[dict]:
    """What the repair assistant measures and proposes. recordings: samples, or (samples, side-chain)."""
    WORK.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        d = Path(d)
        lines = []
        for k, r in enumerate(recordings):
            x, side = r if isinstance(r, tuple) else (r, None)
            sf.write(d / f"i{k}.wav", np.asarray(x, np.float32), fs, subtype="FLOAT")
            a = ["--in", str(d / f"i{k}.wav"), "--assist", str(d / f"o{k}.json")]
            if side is not None:
                sf.write(d / f"s{k}.wav", np.asarray(side, np.float32), fs, subtype="FLOAT")
                a += ["--side", str(d / f"s{k}.wav")]
            for n, v in (sets or {}).items():
                a += ["--set", f"{n}={v}"]
            for n, v in (nets or {}).items():
                for f in [v] if isinstance(v, (str, Path)) else v:
                    a += ["--net", f"{n}={f}"]
            lines.append("\t".join(a))
        (d / "jobs.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
        subprocess.run([str(EXE), "--batch", str(d / "jobs.txt"), "--threads", str(threads)], check=True)
        return [json.loads((d / f"o{k}.json").read_text()) for k in range(len(recordings))]


def networks(classic: bool = False) -> dict:
    """The networks that ship with the plug-in, by module, in the places ModelStore::networks gives them: one for every quality, the one of
    version 0.1 where a quality has none, and one for instruments in De-Reverb. classic: version 0.1 alone.
    ZYREPAIR_MODELS: another folder than Models."""
    folder, out = Path(os.environ.get("ZYREPAIR_MODELS", ROOT / "Models")), {}
    for module, task in (("De-Noise", "noise"), ("De-Reverb", "reverb"), ("De-Wind", "wind"), ("De-Plosive", "wind"), ("De-Bleed", "bleed"), ("De-Clip", "clip"), ("Mouth De-Click", "mouth")):
        own = {q: folder / f"{task}-{q}.zrn" for q in ("live", "balanced", "studio")}
        if module == "De-Plosive":  # keeps the networks that version 0.2 had for wind (ModelStore::networks)
            own = {q: g if (g := folder / f"{task}-{q}-0.2.zrn").exists() or q == "studio" else f for q, f in own.items()}
        own = {} if classic else {q: str(f) for q, f in own.items() if f.exists()}
        old, music = folder / f"{task}.zrn", folder / "music-balanced.zrn"
        files = list(own.values())
        if old.exists():
            files += [str(old)] if "balanced" not in own else []
            files += ["-" + str(old)] if own and "live" not in own else []
        if module == "De-Reverb" and music.exists() and not classic:
            files.append("*" + str(music))
        if module == "De-Bleed" and not classic:  # without a side-chain it keeps those of version 0.2
            files += ["~" + str(f) for q in ("live", "balanced") if (f := folder / f"bleed-{q}-0.2.zrn").exists()]
        if files:
            out[module] = files
    return out


def table() -> list[dict]:
    """Parameter table of the engine."""
    out = subprocess.run([str(EXE), "--list"], capture_output=True, text=True, check=True).stdout
    keys = ("id", "module", "name", "min", "max", "default", "labels")
    rows = [dict(zip(keys, l.split("\t"))) for l in out.splitlines() if l]
    for r in rows:
        for k in ("min", "max", "default"):
            r[k] = float(r[k])
        r["labels"] = [x for x in r["labels"].split("|") if x]
    return rows
