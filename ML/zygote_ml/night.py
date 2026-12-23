"""Trains the four networks one after the other. The later ones begin with the weights of the first.

    python -m zygote_ml.night            continues where it was, also after a power cut
    ML/runs/stop (an empty file)         ends everything at the next check, a few minutes later at most"""
from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

RUNS = Path(__file__).resolve().parents[2] / "ML" / "runs"

PLAN = [("noise", 180, "noise-voice-clips"), ("reverb", 170, "noise-voice"), ("wind", 85, "noise-voice"), ("bleed", 40, "noise-voice")]  # minutes


def main():
    for task, minutes, init in PLAN:
        name = f"{task}-voice"
        clock = RUNS / "clock.json"
        done = json.loads(clock.read_text()).get(name, 0) if clock.exists() else 0
        if (RUNS / "stop").exists():
            print("stopped", flush=True)
            return
        if done > minutes * 60 - 30:
            print(f"{name}: done", flush=True)
            continue
        print(f"=== {name}, {minutes} min", flush=True)
        fresh = [] if (RUNS / name / "last.pt").exists() else (["--init", init] if init else [])
        r = subprocess.run([sys.executable, "-u", "-m", "zygote_ml.train", task, "--minutes", str(minutes), "--batch", "28", "--every", "900", *fresh])
        if r.returncode:
            print(f"{name}: ended with code {r.returncode}", flush=True)
            return


if __name__ == "__main__":
    main()
