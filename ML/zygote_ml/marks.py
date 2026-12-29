"""What people marked by hand: the noises of the mouth, the breaths and the words of the HCRC Map Task dialogues (64 speakers, close microphones, 20 kHz), and the breaths of singers in
VocalSet. Until release 0.3 the detectors of mouth noises and breaths had learned from sounds we made or chose ourselves, and their tests came from the same place: on 29 December 2026,
on 229 smacks marked in these dialogues, Mouth De-Click took 10 dB off one in four (Live: one in fifty), against five in six of the computed ones.

Two groups of four speakers each (JUDGED) are for the figures only, two more (VALID) decide when a training is good; nothing of either is ever learned from."""
from __future__ import annotations

import json
import re

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

from .prepare import DATA, FS, SING

ROOT = DATA / "hcrc"
JUDGED, VALID = ("q1ec", "q5nc"), ("q3nc", "q7ec")
BREATHS = ("inbreath", "outbreath", "breath")


def split(name):
    return "final" if name[:4] in JUDGED else "valid" if name[:4] in VALID else "train"


def dialogues(part=None):
    return [p.stem for p in sorted((ROOT / "signals").glob("*.flac")) if part is None or split(p.stem) == part]


def marked(name, who):
    """([(start, end, kind)], [(start, end)] of the words), seconds."""
    t = (ROOT / f"annotations/xml/{name}.{who}.timed-units.xml").read_text(encoding="latin-1")
    at = lambda a, k: float(re.search(k + r'="([\d.]+)"', a)[1])
    noises = [(at(a, "start"), at(a, "end"), re.search(r'type="([^"]+)"', a)[1]) for a in re.findall(r"<noi [^>]*>", t) if 'start="' in a and 'type="' in a]
    return noises, [(at(a, "start"), at(a, "end")) for a in re.findall(r"<tu [^>]*>", t) if 'start="' in a]


def load(name, rate=FS):
    """Both speakers: (samples, noises, words, words of the other one, who can be heard in the background)."""
    x, fs = sf.read(ROOT / f"signals/{name}.flac", dtype="float32", always_2d=True)
    m = {w: marked(name, w) for w in "gf"}
    level = lambda c, words: float(np.mean([np.mean(x[int(a * fs): int(b * fs), c] ** 2) for a, b in words if b > a + 0.02] or [0.0]))
    g = 0 if level(0, m["g"][1]) * level(1, m["f"][1]) > level(1, m["g"][1]) * level(0, m["f"][1]) else 1  # which channel is whose
    d = np.gcd(rate, fs)
    y = [resample_poly(x[:, c], rate // d, fs // d).astype(np.float32) if fs != rate else x[:, c] for c in range(x.shape[1])]
    return [(y[g], *m["g"], m["f"][1]), (y[1 - g], *m["f"], m["g"][1])]


def cut(v, a, b):
    """Marks between a and b seconds, from a on."""
    return [(max(0.0, q[0] - a), min(b, q[1]) - a, *q[2:]) for q in v if q[1] > a and q[0] < b]


def singers():
    """(samples, breaths, sounds that are like a breath and are none) of the clips of VocalSet that were labelled by hand (Kahunla 2026, CC BY 4.0)."""
    root = DATA / "vocalset_breath"
    clips = {}
    for line in open(root / "breaths.jsonl", encoding="utf-8"):
        r = json.loads(line)
        clips.setdefault(r["clip_id"], []).append((float(r["start_sec"]), float(r["end_sec"]), r["kind"]))
    files = {p.stem: p for p in SING.rglob("*.wav")}
    for k, v in sorted(clips.items()):
        if k in files:
            x, fs = sf.read(files[k], dtype="float32", always_2d=True)
            d = np.gcd(FS, fs)
            yield k, files[k], resample_poly(x[:, 0], FS // d, fs // d).astype(np.float32) if fs != FS else x[:, 0], [q for q in v if q[2] == "breath"], [q for q in v if q[2] != "breath"]
