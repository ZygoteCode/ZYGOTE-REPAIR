"""A network between two: the weights of a finished run and of the one it was measured against, mixed.

    python -m zygote_ml.between wind-grid-b3 wind-grid-b4 0.5 0.7        ML/runs/wind-grid-b4-mix50 and -mix70, to be exported like a run

A run that goes on from the weights of an earlier network ends in the same valley, and the straight line between the two stays in it (Wortsman et al. 2022, Robust fine-tuning of
zero-shot models). At its end a network has learned what is new and given away some of what the old one knew; what both know lies in the middle, and there the errors that only one
of them makes are halved. Version 0.4, De-Wind in Balanced on 72 recordings nobody learned from, share of the new network 0, 0.5, 1: votes 3.25, 3.43, 3.45, voice lost where it could
be heard 0.22, 0.28, 0.36 dB; De-Reverb on 96: 2.95, 2.99, 2.97. It costs nothing, in the training or in the plug-in: it is one network as before."""
from __future__ import annotations

import shutil
import sys

import torch

from . import nets
from .guard import RUNS


def mix(before, run, share):
    """Folder like that of a run, whose best state is `share` of `run` and the rest of `before`. Returns its name."""
    name = f"{run}-mix{round(100 * share):02d}"
    a, b = (torch.load(RUNS / r / "best.pt", map_location="cpu", weights_only=True) for r in (before, run))
    old, new = nets.finished(a["mean"]), nets.finished(b["mean"])
    if old.keys() != new.keys() or any(old[k].shape != new[k].shape for k in new) or {k: v for k, v in a["config"].items() if v} != {k: v for k, v in b["config"].items() if v}:
        raise SystemExit(f"{before} and {run} are not the same network: nothing lies between them")
    b["mean"] = {k: (share * v.float() + (1 - share) * old[k].float()).to(v.dtype) if v.is_floating_point() else v for k, v in new.items()}
    b["mixed"] = {before: round(1 - share, 3), run: round(share, 3)}
    (RUNS / name).mkdir(exist_ok=True)
    torch.save(b, RUNS / name / "best.pt")
    shutil.copy(RUNS / run / "config.json", RUNS / name / "config.json")
    return name


if __name__ == "__main__":
    first, second, *shares = sys.argv[1:]
    for s in shares:
        print(mix(first, second, float(s)))
