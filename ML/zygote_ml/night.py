"""Trains the networks one after the other. The later ones begin with the weights of the first.

    python -m zygote_ml.night            continues where it was, also after a power cut
    ML/runs/stop (an empty file)         ends everything at the next check, a few minutes later at most"""
from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

RUNS = Path(__file__).resolve().parents[2] / "ML" / "runs"

# run, task, minutes, first weights, peak of the learning rate. The second run teaches the first network what no collection
# contains: whispering, breathing, robot and overdriven voices, two people at once.
PLAN = [("noise-voice", "noise", 180, "noise-voice-clips", 1.2e-3), ("noise-voice-whisper", "noise", 45, "noise-voice", 5e-4), ("reverb-voice", "reverb", 150, "noise-voice", 1.2e-3),
        ("wind-voice", "wind", 62, "noise-voice-whisper", 1.2e-3), ("bleed-voice", "bleed", 30, "noise-voice-whisper", 1.2e-3)]


def main():
    for name, task, minutes, init, rate in PLAN:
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
        tag = ["--tag=" + name[len(task + "-voice"):]] if name != f"{task}-voice" else []
        r = subprocess.run([sys.executable, "-u", "-m", "zygote_ml.train", task, "--minutes", str(minutes), "--batch", "28", "--every", "900", "--lr", str(rate), *tag, *fresh])
        if r.returncode:
            print(f"{name}: ended with code {r.returncode}", flush=True)
            return


if __name__ == "__main__":
    main()
