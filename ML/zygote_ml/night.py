"""Trains the networks one after the other. The later ones begin with the weights of an earlier one.

    python -m zygote_ml.night balanced             the six networks of Balanced
    python -m zygote_ml.night balanced live studio
    ML/runs/stop (an empty file)                   ends everything at the next step, with everything saved

The same command goes on where it was, also after a power cut. A run that is not possible yet (its recordings are still being
made, or the network it begins with is not finished) is put off until it is. What each network can do is written to
ML/runs/results.txt, next to the network of version 0.1 on the same scenes."""
from __future__ import annotations

import subprocess
import sys
import time

from . import guard
from .mixer import CACHE

RUNS = guard.RUNS
B = ["--width", "96", "--blocks", "4", "--across", "48", "--pace", "2", "--batch", "16", "--tag=-b"]
L = ["--live", "--batch", "12"]
S = ["--width", "96", "--blocks", "8", "--across", "48", "--pace", "2", "--look", "1", "--plain", "4", "--batch", "8", "--tag=-s"]  # begins as Balanced, and learns to look ahead
# run, task, arguments, minutes, first weights, network of version 0.1 to compare with
# Eight hours in all. In Studio wind, plosives, and mouth noises use the networks of Balanced.
PLAN = {
    "balanced": [("noise-grid-b", "noise", B, 150, "", "noise-voice-whisper"),
                 ("reverb-grid-b", "reverb", B, 60, "noise-grid-b", "reverb-voice"),
                 ("clip-grid-b", "clip", B, 40, "noise-grid-b", ""),
                 ("bleed-grid-b", "bleed", B, 40, "noise-grid-b", "bleed-voice"),
                 ("wind-grid-b", "wind", B, 30, "noise-grid-b", "wind-voice"),
                 ("mouth-grid-b", "mouth", B, 25, "noise-grid-b", "")],
    "live": [("noise-grid-live", "noise", L, 40, "noise-grid", "noise-voice-whisper"),
             ("reverb-grid-live", "reverb", L, 25, "noise-grid-live", "reverb-voice"),
             ("wind-grid-live", "wind", L, 15, "noise-grid-live", "wind-voice"),
             ("bleed-grid-live", "bleed", L, 15, "noise-grid-live", "bleed-voice")],
    "studio": [("noise-grid-s", "noise", S, 30, "noise-grid-b", "noise-voice-whisper"),
               ("reverb-grid-s", "reverb", S, 25, "reverb-grid-b", "reverb-voice"),
               ("clip-grid-s", "clip", S, 10, "clip-grid-b", ""),
               ("bleed-grid-s", "bleed", S, 10, "bleed-grid-b", "bleed-voice")],
}


def done(run):
    return (RUNS / run / "done").exists()


def possible(task, init):
    pairs = task not in ("clip", "reverb") or all((CACHE / f"pairs.{task}.{split}.json").exists() for split in ("train", "valid"))
    return pairs and (not init or done(init) or init == "noise-grid")


def main():
    plan = [p for name in sys.argv[1:] or ["balanced"] for p in PLAN[name]]
    say = lambda *a: print(time.strftime("%d.%m. %H:%M"), *a, flush=True)
    while not (RUNS / "stop").exists():
        left = [p for p in plan if not done(p[0])]
        if not left:
            say("all done")
            return
        ready = [p for p in left if possible(p[1], p[4])]
        if not ready:
            time.sleep(30)
            continue
        run, task, arguments, minutes, init, before = ready[0]
        fresh = ["--init", init] if init and not (RUNS / run / "last.pt").exists() else []
        say(f"{run}, {minutes} min")
        with open(RUNS / f"{run}.txt", "a", encoding="utf-8") as log:
            r = subprocess.run([sys.executable, "-u", "-m", "zygote_ml.train", task, "--minutes", str(minutes), "--every", "500", "--ratio", "0.12", "--clear", "0.5", "--ear", "0.06", "--lr", "1.5e-3" if not init else "1.2e-3", *arguments, *fresh], stdout=log, stderr=log)
        if r.returncode == guard.PAUSED:
            say(f"{run}: paused")
            return
        if r.returncode:
            say(f"{run}: ended with code {r.returncode}, see ML/runs/{run}.txt")
            return
        (RUNS / run / "done").write_text(time.strftime("%Y-%m-%d %H:%M"))
        with open(RUNS / "results.txt", "a", encoding="utf-8") as out:
            out.write(f"{time.strftime('%d.%m. %H:%M')} {task}\n")
            out.flush()
            subprocess.run([sys.executable, "-u", "-m", "zygote_ml.evaluate", task, *([before] if before else []), run, "--count", "80", "--keep"], stdout=out, stderr=subprocess.DEVNULL)
        say(f"{run}: done")


if __name__ == "__main__":
    main()
