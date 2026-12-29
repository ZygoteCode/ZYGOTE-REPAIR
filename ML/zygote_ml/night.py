"""Trains the networks one after the other. The later ones begin with the weights of an earlier one.

    python -m zygote_ml.night balanced4 live4 studio4           the networks of version 0.4; they begin where those of 0.3 ended. noise4: De-Noise as well
    python -m zygote_ml.night small3 balanced3 live3 studio3    those of version 0.3; they begin with the weights of 0.2.1
    python -m zygote_ml.night balanced3 --hours 6        the same in another time: every run gets its share
    python -m zygote_ml.night balanced3 --rehearsal      all of it with half a minute of training each, under other names, and nothing
                                                        left behind: what would break at three in the morning breaks here
    python -m zygote_ml.night balanced studio look live  those of version 0.2, as they were trained
    python -m zygote_ml.night --status                  how far it is, and when it will be over
    ML/runs/stop (an empty file)                        ends everything at the next step, with everything saved

It starts only by hand. Before the first run every network of the plan goes through preflight.py; if a check fails, nothing begins. The same
command goes on where it was, also after a power cut. A run whose recordings are still being made is put off until they are there. What each
network can do is written to ML/runs/results.txt, next to the network of version 0.1 on the same scenes, with the situations of stress.py."""
from __future__ import annotations

import collections
import json
import shutil
import subprocess
import sys
import threading
import time

from . import guard
from .mixer import CACHE

RUNS = guard.RUNS
# What the trials of 23 December 2026 chose (docs/machine_learning/training_strategy.md)
NEW = ["--phases", "1", "--rotor", "1", "--tops", "2", "--untouched", "1", "--muon", "1"]
SHAPE = [*NEW, "--pace", "2", "--width", "96", "--across", "48", "--frames", "1024"]
B = [*SHAPE, "--blocks", "5", "--batch", "8", "--tag=-b"]
S = [*SHAPE, "--blocks", "10", "--look", "1", "--plain", "5", "--batch", "4", "--tag=-s"]  # begins as Balanced and learns to look ahead
# Studio once more: what came trained learns at a tenth of the rate (train.py, --known). At the full rate it was lost and had to be found again.
S2 = [*SHAPE, "--blocks", "10", "--look", "1", "--plain", "5", "--batch", "4", "--known", "5", "--calm", "0.1", "--seed", "7"]
L = [*NEW, "--live", "--blocks", "5", "--batch", "6", "--frames", "1024"]  # four times as many frames of sound: eight scenes do not fit into the card
# run, task, arguments, minutes, first weights, network of version 0.1 to compare with. The first network of each kind learns from nothing, and every doubling
# of its time still gives 0.6 dB; those that begin with its weights gain 0.2 dB by a doubling (logs of version 0.1), so the time belongs to the first.
PILOT = "noise-grid-pilot2"  # what the pilot learned in its 26 minutes is not thrown away: the first network begins there, at the full rate
PLAN = {
    "balanced": [("noise-grid-b", "noise", B, 240, PILOT, "noise-voice-whisper"),
                 ("reverb-grid-b", "reverb", B, 45, "noise-grid-b", "reverb-voice"),
                 ("clip-grid-b", "clip", B, 50, "noise-grid-b", ""),
                 ("bleed-grid-b", "bleed", B, 25, "noise-grid-b", "bleed-voice"),
                 ("wind-grid-b", "wind", B, 35, "noise-grid-b", "wind-voice"),
                 ("mouth-grid-b", "mouth", B, 15, "noise-grid-b", "")],
    "studio": [("noise-grid-s", "noise", S, 40, "noise-grid-b", "noise-grid-b"),
               ("reverb-grid-s", "reverb", S, 20, "reverb-grid-b", "reverb-grid-b"),
               ("music-grid-b", "music", B, 20, "reverb-grid-b", "")],  # De-Reverb for instruments
    "look": [("noise-grid-s2a", "noise", [*S2, "--tag=-s2a"], 10, "noise-grid-b", "noise-grid-b"),  # a short round first: does looking ahead bring anything at all?
             ("noise-grid-s2", "noise", [*S2, "--tag=-s2", "--seed", "8"], 70, "noise-grid-s2a", "noise-grid-b"),
             ("reverb-grid-s2", "reverb", [*S2, "--tag=-s2", "--lr", "7e-4"], 40, "reverb-grid-s", "reverb-grid-b")],  # the one of the night was no worse than Balanced: it goes on
    "live": [("noise-grid-live", "noise", L, 80, "", "noise-voice-whisper"),
             ("reverb-grid-live", "reverb", [*L, "--batch", "5"], 20, "noise-grid-live", "reverb-voice"),  # it hears two recordings
             ("wind-grid-live", "wind", L, 20, "noise-grid-live", "wind-voice"),
             ("bleed-grid-live", "bleed", L, 15, "noise-grid-live", "bleed-voice")],
}
# Version 0.3. What the trials of 27 December 2026 chose: small gains that close (--law), haze and holes counted in decibels, what the filter makes of the voice alone and of the
# defect alone (--parts; where two versions of the recording come in there is no such thing), levels that jump where the voice does not (--flutter), and a critic for the last
# part of the time. Nothing of PESQ any more. Below 750 Hz those of Studio hear and filter through 107 ms (--fine), without a sample of latency more.
# The voice is no part of the bargain (--hold): of what could be heard of it none may lose more than the network of 0.2.1 in its place, in four regions of frequency, words apart from
# laughs and coughs. --of 0.8: a fifth less. The trial with the best votes, v6, knew no such condition: it lost more singing, whispers and laughs than 0.2.1. With it, nine minutes
# later, the votes were the same (4.19, the clean voice 4.24, 0.2.1 3.75) and less was lost than with 0.2.1 (docs/machine_learning/training_strategy.md).
# What the trials learned is not thrown away: the runs begin where those ended.
NEW3 = ["--law", "1", "--haze", "0.5", "--holes", "0.8", "--flutter", "0.8", "--keep", "0.5", "--clear", "0.15", "--ear", "0", "--ratio", "0.08", "--critic", "0.5", "--since", "0.55", "--alone", "300", "--known", "5", "--calm", "1", "--lr", "7e-4", "--memory", "5.3"]
B3 = [*SHAPE, "--blocks", "5", "--batch", "7", *NEW3]
S3 = [*SHAPE, "--blocks", "10", "--look", "1", "--plain", "5", "--batch", "5", *NEW3]  # three took half of the memory only
L3 = [*NEW, "--live", "--blocks", "5", "--batch", "4", "--frames", "1024", *NEW3]  # with five scenes the critic did not fit in beside them, and a step took three times as long
ALONE = ["--parts", "1", "--rest", "1"]  # one recording comes in: what the filter does to the voice and to the defect is counted apart
PLAN.update({
    "balanced3": [("noise-grid-b3", "noise", [*B3, *ALONE, "--hold", "noise-grid-b", "--of", "0.8", "--tag=-b3"], 60, "noise-grid-q1", "noise-grid-b"),
                  ("reverb-grid-b3", "reverb", [*B3, "--hold", "reverb-grid-b", "--tag=-b3"], 60, "reverb-grid-p3", "reverb-grid-b"),
                  ("clip-grid-b3", "clip", [*B3, "--law", "0", "--hold", "clip-grid-b", "--tag=-b3"], 45, "clip-grid-c2", "clip-grid-b"),
                  # The noise network knows what a pause is; begun with it the one for wind leaves -48 dB there instead of -30, begun with its own weights of 0.2 only -38. (Its trials
                  # began with it.)
                  ("wind-grid-b3", "wind", [*B3, *ALONE, "--hold", "wind-grid-b", "--tag=-b3"], 30, "wind-grid-q4", "wind-grid-b"),
                  ("bleed-grid-b3", "bleed", [*B3, *ALONE, "--parts", "0.5", "--hold", "bleed-grid-b", "--tag=-b3"], 20, "bleed-grid-b", "bleed-grid-b")],
    "live3": [("noise-grid-live3", "noise", [*L3, *ALONE, "--hold", "noise-grid-live", "--of", "0.8", "--tag=3"], 45, "noise-grid-live-p3", "noise-grid-live"),
              ("reverb-grid-live3", "reverb", [*L3, "--batch", "5", "--hold", "reverb-grid-live", "--tag=3"], 25, "reverb-grid-live", "reverb-grid-live"),
              # Until 0.2 De-Clip had no network in Live. What is missing of the voice before it is all that may be missing after it.
              ("clip-grid-live3", "clip", [*L3, "--batch", "5", "--law", "0", "--hold", "input", "--tag=3"], 30, "clip-grid-live-p3", ""),
              ("wind-grid-live3", "wind", [*L3, *ALONE, "--hold", "wind-grid-live", "--tag=3"], 30, "noise-grid-live3", "wind-grid-live"),
              ("bleed-grid-live3", "bleed", [*L3, *ALONE, "--parts", "0.5", "--hold", "bleed-grid-live", "--tag=3"], 12, "bleed-grid-live", "bleed-grid-live")],
    "studio3": [("noise-grid-s3", "noise", [*S3, *ALONE, "--fine", "1", "--hold", "noise-grid-s2", "--of", "0.8", "--tag=-s3"], 40, "noise-grid-s2", "noise-grid-s2"),
                ("reverb-grid-s3", "reverb", [*S3, "--fine", "1", "--hold", "reverb-grid-s2", "--tag=-s3"], 40, "reverb-grid-s2", "reverb-grid-s2"),
                # Under wind the lows of a voice are a guess, and 64 ms of what comes help more there than anywhere else.
                ("wind-grid-s3", "wind", [*S3, *ALONE, "--fine", "1", "--hold", "wind-grid-b", "--tag=-s3"], 60, "wind-grid-ps", "wind-grid-b")],
})
# Version 0.4. Tasks where 0.3 stayed far behind the clean voice in the votes: rooms (2.8 of 4.0), bleed (3.5 of 4.1), gusts (3.3 of 4.1; 2.5 at telephones outdoors). What was missing was not
# another loss but what they had heard: 66 measured rooms instead of 36, each as often as the others; four hours of recorded wind instead of one and a half; for De-Bleed what the filter behind the
# side-chain leaves, with the side-chain and what was taken out as guides; takes that begin behind something quieter; and a limit on lost voice that can be kept (train.py, fair): what the network in the plug-in
# loses. What the trials learned is not thrown away: t4, u4 and w4 had eight or nine minutes each. De-Wind and De-Bleed come first, because they changed most: whoever watches sees early whether all is well.
PLAN.update({
    "balanced4": [("wind-grid-b4", "wind", [*B3, *ALONE, "--hold", "wind-grid-b3", "--tag=-b4"], 45, "wind-grid-u4", "wind-grid-b3"),
                  ("bleed-grid-b4", "bleed", [*B3, *ALONE, "--parts", "0.5", "--hold", "bleed-grid-b", "--of", "0.3", "--tag=-b4"], 45, "bleed-grid-w4", "bleed-grid-b"),
                  ("reverb-grid-b4", "reverb", [*B3, "--hold", "reverb-grid-b3", "--tag=-b4"], 110, "reverb-grid-t4", "reverb-grid-b3")],
    "live4": [("reverb-grid-live4", "reverb", [*L3, "--batch", "5", "--hold", "reverb-grid-live3", "--tag=4"], 60, "reverb-grid-live3", "reverb-grid-live3"),
              ("wind-grid-live4", "wind", [*L3, *ALONE, "--hold", "wind-grid-live", "--tag=4"], 45, "wind-grid-live3", "wind-grid-live"),
              ("bleed-grid-live4", "bleed", [*L3, *ALONE, "--parts", "0.5", "--hold", "bleed-grid-live", "--of", "0.3", "--tag=4"], 30, "bleed-grid-live", "bleed-grid-live")],
    "studio4": [("reverb-grid-s4", "reverb", [*S3, "--fine", "1", "--hold", "reverb-grid-s3", "--tag=-s4"], 70, "reverb-grid-s3", "reverb-grid-s3"),
                ("wind-grid-s4", "wind", [*S3, *ALONE, "--fine", "1", "--hold", "wind-grid-s3", "--tag=-s4"], 45, "wind-grid-s3", "wind-grid-s3")],
    # De-Noise was the closest to the clean voice already (3.78 and 3.86 of 4.07), but not because nothing was left to learn: in the night of 0.3 the limit on lost voice was 80 % of what 0.2.1 lost, the
    # price of it went to 8, and after minute 40 of 60 the network got worse. New are also the singers, the songs from next door, the rooms and the takes behind something quieter.
    "noise4": [("noise-grid-b4", "noise", [*B3, *ALONE, "--hold", "noise-grid-b3", "--tag=-b4"], 40, "noise-grid-b3", "noise-grid-b3"),
               ("noise-grid-s4", "noise", [*S3, *ALONE, "--fine", "1", "--hold", "noise-grid-s3", "--tag=-s4"], 40, "noise-grid-s3", "noise-grid-s3"),
               ("noise-grid-live4", "noise", [*L3, *ALONE, "--hold", "noise-grid-live3", "--tag=4"], 30, "noise-grid-live3", "noise-grid-live3")],
})
# The small network that says where a click of the mouth is: (name, command, minutes). It is judged beside the one in the plug-in and takes its place, in the header as well, only if
# it is better. (The one for breaths needs no card: python -m zygote_ml.breath train.)
SMALL = {"small3": [("where", ["zygote_ml.where", "train", "--minutes", "10", "--steps", "100000", "--take"], 10.8)]}
JUDGING = 0.4  # minutes of the card for the figures of one network: 40 s for noise and wind, 6 for the others
PAIRED = ("clip", "reverb", "music", "mouth", "bleed")  # those that learn from recordings the engine has been through (pairs.py)
WAITS = (20, 60, 180, 600, 1200, 1800, 3600)  # seconds before a broken run is started again; the others come first
# keep: what losing voice costs beside the difference as such. 1.5 instead of 0.6 halved the parts of a singing voice that were lost (9.1 to 4.4 %) for 0.4 dB
# of error; the middle of the two.
COMMON = ["--every", "1000", "--ratio", "0.12", "--clear", "0.5", "--ear", "0.05", "--keep", "1.0"]


def done(run):
    return (RUNS / run / "done").exists()


def there(init):
    """Weights to begin with: of a run of the plan that is done, or of a trial from outside the plan."""
    return done(init) or (init not in {p[0] for part in PLAN.values() for p in part} and (RUNS / init / "best.pt").exists())


def possible(task, init, live=False):
    made = task + "-live" if live and task in ("reverb", "clip", "bleed") else task
    pairs = task not in PAIRED or all((CACHE / f"pairs.{made}.{split}.json").exists() for split in ("train", "valid"))  # begun is enough
    return pairs and (not init or there(init))


def recorded(task, live=False):
    """How much of the recordings a network learns from is there, 0 to 1."""
    if task not in PAIRED:
        return 1.0
    made = task + "-live" if live and task in ("reverb", "clip", "bleed") else task
    try:
        d = json.loads((CACHE / f"pairs.{made}.train.json").read_text())
    except (OSError, ValueError):
        return 0.0
    return d["count"] / max(1, d.get("of", d["count"]))


def checked(plan, say):
    """Every kind of network of the plan once through the checks (it has to be possible to train what comes last, too)."""
    good = True
    for run, task, arguments, _, _, _ in plan:
        if done(run) or (RUNS / run / "last.pt").exists() or (RUNS / run / "checked").exists():
            continue
        if not possible(task, "", "--live" in arguments):
            say(f"{run}: its recordings are still being made, not checked")
            continue
        r = subprocess.run([sys.executable, "-m", "zygote_ml.preflight", task, *COMMON, *arguments], capture_output=True, text=True)
        say(f"{run}: {r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr.strip()[-300:]}")
        if r.returncode:
            print(r.stdout, r.stderr[-1500:], flush=True)
            good = False
        else:
            (RUNS / run).mkdir(exist_ok=True)
            (RUNS / run / "checked").write_text(time.strftime("%Y-%m-%d %H:%M"))
    return good


def judged(run, task, before, count, results, lock):
    """The figures of a finished network, next to one from before. The card is needed for the first seconds only: this returns when it is free
    again, and the rest goes on beside the next training. The text is written when all of it is there."""
    flag, runs, python = RUNS / run / "answered", [*([before] if before else []), run], [sys.executable, "-u", "-m"]
    flag.unlink(missing_ok=True)
    said, wrong = RUNS / run / "judged.txt", RUNS / run / "judged.err"  # files, not pipes: nobody reads a pipe meanwhile, and a full one stops the program
    with open(said, "w") as a, open(wrong, "w") as b:
        first = subprocess.Popen([*python, "zygote_ml.evaluate", task, *runs, "--count", count, "--keep", "--answered", str(flag)], stdout=a, stderr=b)
    while first.poll() is None and not flag.exists():
        time.sleep(0.5)
    more = ""
    if task in ("noise", "wind"):
        r = subprocess.run([*python, "zygote_ml.stress", *(["--wind"] if task == "wind" else []), *runs], capture_output=True, text=True)
        more = r.stdout if r.returncode == 0 else "no situations: " + r.stderr[-600:]

    def rest():
        first.wait()
        text = said.read_text(errors="replace") if first.returncode == 0 else "no figures: " + wrong.read_text(errors="replace")[-600:]
        with lock, open(results, "a", encoding="utf-8") as out:
            out.write(f"{time.strftime('%d.%m. %H:%M')} {task}\n{text}{more}\n")

    t = threading.Thread(target=rest)
    t.start()
    return t


def small(names, say, results):
    """The small networks, one after the other. A run that breaks costs the others nothing."""
    for name, command, minutes in [p for n in names for p in SMALL.get(n, [])]:
        if (RUNS / f"{name}3.done").exists() or (RUNS / "stop").exists():
            continue
        say(f"{name}, {minutes:.0f} min")
        r = subprocess.run([sys.executable, "-W", "ignore", "-u", "-m", *command], capture_output=True, text=True)
        (RUNS / f"{name}3.txt").write_text(r.stdout + r.stderr, encoding="utf-8")
        if r.returncode:
            say(f"{name}: ended with code {r.returncode}, see ML/runs/{name}3.txt")
            continue
        (RUNS / f"{name}3.done").write_text(time.strftime("%Y-%m-%d %H:%M"))
        with open(results, "a", encoding="utf-8") as out:
            out.write(f"{time.strftime('%d.%m. %H:%M')} {name}\n" + "\n".join(l for l in r.stdout.splitlines() if not l.startswith("step")) + "\n\n")
        say(f"{name}: done")


def rehearsed(plan):
    """The same plan under other names, with half a minute for every network."""
    other = {p[0]: p[0] + "-r" for p in plan}
    out = []
    for run, task, arguments, _, init, before in plan:
        tag = run[len(f"{task}-grid" + ("-live" if "--live" in arguments else "")):]
        out.append((other[run], task, [*arguments, f"--tag={tag}-r", "--every", "40"], 0.5, other.get(init, init), other.get(before, before)))
    return out


def status():
    """One line for every network of the night, and when it will be over."""
    if not (RUNS / "night.json").exists():
        return print("no night has begun")
    n, clocks, left = json.loads((RUNS / "night.json").read_text()), json.loads((RUNS / "clock.json").read_text()), 0.0
    for name, _, minutes in [p for part in n["parts"] for p in SMALL.get(part, [])]:
        there = (RUNS / f"{name}3.done").exists()
        left += 0 if there else minutes
        print(f"{name:18} {'done' if there else f'waits, {minutes:.0f} min':18}")
    for run, _, _, minutes, _, _ in [p for name in n["parts"] for p in PLAN.get(name, [])]:
        minutes, spent = minutes * n["scale"], clocks.get(run, 0) / 60
        lines = (RUNS / run / "log.txt").read_text(encoding="utf-8").strip().splitlines() if (RUNS / run / "log.txt").exists() else []
        if not done(run):
            left += max(0.0, minutes - spent) + JUDGING
        print(f"{run:18} {'done' if done(run) else f'{spent:.0f} of {minutes:.0f} min' if spent else f'waits, {minutes:.0f} min':18} {lines[-1][:150] if lines else ''}")
    print(f"about {left:.0f} minutes left, until {time.strftime('%H:%M', time.localtime(time.time() + 60 * left))}")


def clean(plan):
    for run, *_ in plan:
        shutil.rmtree(RUNS / run, ignore_errors=True)
        (RUNS / f"{run}.txt").unlink(missing_ok=True)


def main():
    words = sys.argv[1:]
    if "--status" in words:
        return status()
    rehearsal = "--rehearsal" in words
    hours = float(words[words.index("--hours") + 1]) if "--hours" in words else 0.0
    names = [w for w in words if w in PLAN or w in SMALL]
    if not names:
        sys.exit("which part of the plan? " + ", ".join([*PLAN, *SMALL]))
    plan = [p for name in names for p in PLAN.get(name, [])]
    if rehearsal:
        plan, hours = rehearsed(plan), 0.0
        clean(plan)
    results, count = RUNS / ("results-rehearsal.txt" if rehearsal else "results.txt"), "4" if rehearsal else "80"
    scale = hours * 60 / max(1, sum(p[3] for p in plan)) if hours else 1.0
    say = lambda *a: print(time.strftime("%d.%m. %H:%M"), *a, flush=True)
    to_do = [p for p in plan if not done(p[0])]
    minutes, judging = scale * sum(p[3] for p in to_do), JUDGING * len(to_do)
    little = 0 if rehearsal else sum(p[2] for n in names for p in SMALL.get(n, []) if not (RUNS / f"{p[0]}3.done").exists())
    say(f"{len(to_do)} networks, {minutes:.0f} minutes of training and {judging:.0f} of judging, small ones {little:.0f}: until {time.strftime('%d.%m. %H:%M', time.localtime(time.time() + 60 * (minutes + judging + little)))}")
    if not rehearsal:
        if not checked(plan, say):
            sys.exit("nothing was started")
        (RUNS / "night.json").write_text(json.dumps({"parts": names, "scale": scale, "begun": time.strftime("%Y-%m-%d %H:%M")}))
        small(names, say, results)
    failed, judges, lock = collections.Counter(), [], threading.Lock()
    for run, task, _, _, _, before in plan:  # finished before a stop, but never judged
        if done(run) and not (RUNS / run / "judged.json").exists():
            judges.append(judged(run, task, before, count, results, lock))
    while not (RUNS / "stop").exists():
        # A run that breaks (a driver that starts anew, a game that takes the memory of the card) goes on where it was after a while. One that keeps
        # breaking must not cost the others their night.
        lost = {p[0] for p in plan if failed[p[0]] > len(WAITS)}
        for _ in range(3):  # and those that would have begun with its weights
            lost |= {p[0] for p in plan if p[4] in lost and not done(p[0])}
        left = [p for p in plan if not done(p[0]) and p[0] not in lost]
        if not left:
            for t in judges:
                t.join()
            say("all done" + (f", but not {', '.join(sorted(lost))}" if lost else ""))
            if rehearsal:
                print(results.read_text(encoding="utf-8"), flush=True)
                results.unlink()
                clean(plan)
            return
        ready = [p for p in left if possible(p[1], p[4], "--live" in p[2])]
        if not ready:
            time.sleep(30)
            continue
        # Rather one that has not broken yet, then one whose recordings are all there, then the next one of the plan.
        run, task, arguments, minutes, init, before = min(ready, key=lambda p: (failed[p[0]], recorded(p[1], "--live" in p[2]) < 1))
        if failed[run]:
            time.sleep(WAITS[failed[run] - 1])
        if (there := recorded(task, "--live" in arguments)) < 1:
            say(f"{run} learns from {100 * there:.0f} % of its recordings, the others are not made yet")
        fresh = ["--init", init] if init and not (RUNS / run / "last.pt").exists() else []
        say(f"{run}, {scale * minutes:.0f} min")
        with open(RUNS / f"{run}.txt", "a", encoding="utf-8") as log:
            r = subprocess.run([sys.executable, "-u", "-m", "zygote_ml.train", task, "--minutes", str(round(scale * minutes, 1)), *COMMON, "--lr", "1.0e-3" if init and init != PILOT else "1.5e-3", *arguments, *fresh], stdout=log, stderr=log)
        if r.returncode == guard.PAUSED:
            say(f"{run}: paused")
            return
        if r.returncode:
            failed[run] += 1
            say(f"{run}: ended with code {r.returncode}, see ML/runs/{run}.txt")
            continue
        (RUNS / run / "done").write_text(time.strftime("%Y-%m-%d %H:%M"))
        judges.append(judged(run, task, before, count, results, lock))
        say(f"{run}: done")


if __name__ == "__main__":
    main()
