"""Writes Tests/Support/ZydaGolden.h: output of the ZYGOTE DEESS renderer for a signal that the unit test builds itself.

    python zyda_golden.py path/to/zygote_render.exe"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import soundfile as sf

FS, N, STEP = 48000, 96000, 251
SETTINGS = "range=12,maxReduction=12,attack=1,release=50,vocalBrightness=40,intelligibilityGuard=50,consonantProtection=50,fricativeProtection=50,transientProtection=50,lookahead=8,lookaheadCustom=5,ratio=4,threshold=-12,sensitivity=50"
CASES = {"Leveler": (240, ",leveler=1,levelerLift=0,levelerTarget=-12,performance=2"), "Adaptive": (512, ",performance=3")}  # latency, settings


def signal():
    """Vowels of 0.3 s at 130 Hz and hisses of 0.12 s; the same arithmetic as in the test."""
    state, x, before = 12345, np.zeros(N), 0.0
    for i in range(N):
        state = (state * 1103515245 + 12345) % 2 ** 31
        noise = state / 2 ** 30 - 1.0
        t = i / FS
        u = t % 0.45
        v = sum(np.sin(2 * np.pi * 130 * k * t) / k for k in range(1, 21)) if u < 0.3 else 0.0
        x[i] = 0.08 * v * np.sin(np.pi * u / 0.3) if u < 0.3 else (0.16 * (noise - before) * np.sin(np.pi * (u - 0.31) / 0.12) if 0.31 < u < 0.43 else 0.0)
        before = noise
    return x.astype(np.float32)


x = signal()
out = ["#pragma once\n", "// Written by Analysis/Python/zyda_golden.py: every 251st sample of what ZYGOTE DEESS 0.5.0 makes of the test signal.\n", "namespace zygote::test", "{"]
with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    sf.write(d / "i.wav", x, FS, subtype="FLOAT")
    for name, (latency, more) in CASES.items():
        c = [sys.argv[1], str(d / "i.wav"), str(d / "o.wav")]
        for kv in (SETTINGS + more).split(","):
            c += ["--set", kv]
        subprocess.run(c, check=True, capture_output=True)
        y, _ = sf.read(d / "o.wav", dtype="float32")
        y = y[latency:]
        v = y[::STEP]
        print(name, len(y), "change", 10 * np.log10(np.sum((y - x[:len(y)]) ** 2) / np.sum(x ** 2)))
        rows = [", ".join("%.9gf" % s if "." in "%.9g" % s or "e" in "%.9g" % s else "%.9g.0f" % s for s in v[i:i + 8]) for i in range(0, len(v), 8)]
        out.append(f"inline constexpr float kZyda{name}[{len(v)}] {{\n    " + ",\n    ".join(rows) + "\n};")
out.append("} // namespace zygote::test\n")
(Path(__file__).resolve().parents[2] / "Tests" / "Support" / "ZydaGolden.h").write_text("\n".join(out), encoding="utf-8", newline="\n")
