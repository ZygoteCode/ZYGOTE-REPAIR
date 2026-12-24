"""Voices that a network may never have met: does what should stay still stay?

    python Analysis/Python/voices.py [model.zrn] [part of a name ...]      prints the table; without arguments also writes
                                                                         docs/validation/voice_results.md

A network trained on read sentences can take whispering for noise. Every kind of voice is mixed with four noises; wanted is everything
but the noise: both speakers of a dialogue, the church around a voice, the distortion of an overdriven microphone."""
import os
import sys

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from scipy.signal import butter, fftconvolve, resample_poly, sosfilt

from zr import bench as B, defects as D, situations as S, trials as T
from zr.render import ROOT, Job, networks, render

FS = 48000
KINDS = ["speech", "singing", "whisper", "two speakers at once", "robot, one pitch", "overdriven", "telephone", "church, 2.5 s", "higher by a third", "lower by a third"]
ITALIAN = {"speech": "parlato", "singing": "canto", "whisper": "sussurro", "two speakers at once": "due persone insieme", "robot, one pitch": "robot, altezza fissa", "overdriven": "microfono sovraccarico",
           "telephone": "telefono", "church, 2.5 s": "chiesa, 2,5 s", "higher by a third": "più acuta di un terzo", "lower by a third": "più grave di un terzo"}
NOISES = [("fan", 20), ("computer", 20), ("street", 14), ("hiss", 26)]
MODES = [("DSP", 1, 24), ("Neural", 4, 40), ("Hybrid", 5, 40)]  # name, mode, reduction in dB: what works best for each


def wanted(kind, seed):
    r = np.random.default_rng(seed)
    voice = lambda k, words=("any",): np.asarray(S.voice(list(words), k, 6.0), np.float64)
    if kind == "singing":
        return voice(seed, ["sing"])
    if kind == "whisper":
        return voice(seed, ["whisper"])
    a = voice(seed)
    if kind == "two speakers at once":
        b = voice(seed + 50)
        return a + b * D.active_rms(a) / D.active_rms(b)
    if kind == "telephone":
        return sosfilt(butter(4, [300, 3400], "band", fs=FS, output="sos"), a)
    if kind == "church, 2.5 s":
        n = int(2.5 * FS)
        h = r.standard_normal(n) * np.exp(-6.9 * np.arange(n) / n) * np.minimum(1, np.arange(n) / 900)
        h *= 0.9 / np.sqrt((h ** 2).sum())
        h[0] = 1
        return fftconvolve(a, h)[: len(a)]
    if kind == "higher by a third":
        return resample_poly(a, 3, 4)
    if kind == "lower by a third":
        return resample_poly(a, 4, 3)[: 6 * FS]
    if kind == "overdriven":
        t = 0.15 * np.abs(a).max()
        return t * np.tanh(a / t)
    if kind == "robot, one pitch":  # nine bands of pulses at 120 Hz
        y, p = np.zeros(len(a)), np.zeros(len(a))
        p[::400] = 1
        for lo, hi in ((100, 300), (300, 500), (500, 800), (800, 1200), (1200, 1800), (1800, 2700), (2700, 4000), (4000, 6000), (6000, 9000)):
            y += S.filtered(p, "band", [lo, hi]) * D.envelope(S.filtered(a, "band", [lo, hi]), 0.01)
        return y
    return a


def mixed(a):
    kind, seed, noise, distance = a
    t = wanted(kind, seed)
    t = t * 0.08 / D.active_rms(t)
    n = np.asarray(S.surroundings(noise, len(t), np.random.default_rng(seed + 7)), np.float64)[: len(t)]
    return (t + n * 0.08 * 10 ** (-distance / 20) / D.rms(n)).astype(np.float32), t.astype(np.float32)


def breaths(nets):
    """Natural breaths 16 to 26 dB below the voice: how much does the module lower them? (dB, median of eight voices)"""
    items = []
    for k in range(8):
        x = np.asarray(S.voice(["any"], 300 + k, 6.0, breathless=True), np.float64)
        r = np.random.default_rng(k)
        b = np.asarray(D.breaths(x, r, 3, (-26, -16))[0], np.float64)
        n = np.asarray(S.surroundings("roomtone", len(x), r), np.float64)[: len(x)]
        items.append((x, b, n * D.active_rms(x) / D.rms(n)))
    rows = []
    for distance in (50, 35, 25):
        cells = []
        for _, m, depth in MODES:
            mixes = [(x + b + n * 10 ** (-distance / 20)).astype(np.float32) for x, b, n in items]
            out, q = render([Job(y, sets={"noiseOn": 1, "noiseReduction": depth, "noiseMode": m}, nets=nets, repeat=2) for y in mixes], 3), []
            for (x, b, n), y, o in zip(items, mixes, out):
                e = np.convolve(b ** 2, np.ones(2400) / 2400, "same")
                on = e > 0.05 * e.max()
                q.append(10 * np.log10(np.sum(o[on].astype(float) ** 2) / np.sum(y[on].astype(float) ** 2)))
            cells.append(float(np.median(q)))
        rows.append((distance, cells))
        print("breaths, noise %2d dB below the voice: " % distance + "   ".join("%s %+.1f dB" % (m, c) for (m, *_), c in zip(MODES, cells)), flush=True)
    return rows


def main():
    own = [a for a in sys.argv[1:] if a.endswith(".zrn")]
    parts = [a for a in sys.argv[1:] if not a.endswith(".zrn")]
    nets = {"De-Noise": own[0]} if own else networks()
    kinds = [k for k in KINDS if not parts or any(p in k for p in parts)]
    scenes = list(B.pool().map(mixed, [(k, 700 + 17 * i, n, s) for k in kinds for i, (n, s) in enumerate(NOISES)]))
    out = render([Job(s[0], sets={"noiseOn": 1, "noiseReduction": depth, "noiseMode": m}, nets=nets, repeat=2) for _, m, depth in MODES for s in scenes], 3)
    f = [B.pool().submit(T.score, scenes[i % len(scenes)][0], scenes[i % len(scenes)][1], y) for i, y in enumerate(out)]
    r = np.array([q.result()[:3] for q in f], float).reshape(len(MODES), len(kinds), len(NOISES), 3)
    rows = []
    for i, k in enumerate(kinds):
        cells = [(r[j, i, :, 0].mean(), r[j, i, :, 0].min(), np.nanmean(r[j, i, :, 1]), np.nanmean(r[j, i, :, 2])) for j in range(len(MODES))]
        rows.append((k, cells))
        print("%-22s" % k, "   ".join("%s %+5.1f (%+5.1f) %+.2f %+.3f" % (m, *c) for (m, *_), c in zip(MODES, cells)), flush=True)
    if parts:
        return
    kept = breaths(nets)
    if own:
        return
    d = ["# De-Noise con voci insolite", "", "Una rete addestrata su frasi lette può scambiare un sussurro per rumore. Qui ogni tipo di voce è mescolato con quattro rumori (ventola e computer 20 dB sotto, strada 14, fruscio 26);",
         "deve restare tutto tranne il rumore: entrambe le persone, la chiesa attorno alla voce, la distorsione del microfono. Riduzione 24 dB per il DSP, 40 dB (il valore predefinito) per la rete (`Analysis/Python/voices.py`).",
         "In ogni casella: errore dB, fra parentesi il peggiore dei quattro, poi PESQ ed ESTOI.", "", "| Voce | DSP | Neural | Hybrid |", "|---|---|---|---|"]
    d += ["| %s | %s |" % (ITALIAN[k], " | ".join("%+.1f (%+.1f), %+.2f, %+.3f" % c for c in cells)) for k, cells in rows]
    d += ["", "## Respiri", "", "I respiri naturali appartengono a chi parla: abbassarli è compito di De-Breath, non di De-Noise. Quanto scendono (dB, mediana di otto voci, respiri 16-26 dB sotto la voce):", "",
          "| Rumore sotto la voce | DSP | Neural | Hybrid |", "|---|---|---|---|"]
    d += ["| %d dB | %s |" % (k, " | ".join("%+.1f" % c for c in cells)) for k, cells in kept]
    (ROOT / "docs" / "validation" / "voice_results.md").write_text("\n".join(d) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
