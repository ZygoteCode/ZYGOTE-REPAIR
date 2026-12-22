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
    repeat: int = 1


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
            result.append((y, json.loads((d / f"o{k}.json").read_text())) if j.report else y)
        return result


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
