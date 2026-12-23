"""Every module alone on eight recordings with its own defect.

    python Analysis/Python/modules.py [module ...]      prints the table; without names also writes docs/validation/module_results.md

Error: how much closer to the clean voice (dB), and the worst of the eight. Inside: what is left of the defect where it is, and in
the pauses, where it is heard best (dB). Clean: how far the change of a clean voice lies below the voice (dB)."""
import os
import sys

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np

from zr import bench as B, trials as T
from zr.render import ROOT, Job, render

RUNS = [
    ("clip", "De-Clip", [("Autoregressive", {}), ("Hybrid", {"clipMethod": 3})]), ("click", "De-Click", [("", {})]), ("crackle", "De-Crackle", [("", {})]), ("hum", "De-Hum", [("", {})]),
    ("wind", "De-Wind", [("DSP", {}), ("Hybrid", {"windEngine": 2})]), ("plosive", "De-Plosive", [("Spectral", {}), ("Filter", {"plosiveEngine": 1}), ("Neural", {"plosiveEngine": 2})]),
    ("bleed", "De-Bleed", [("Reference", {}), ("Neural, no side-chain", {"bleedModel": 3})]), ("noise", "De-Noise", [("DSP", {"noiseReduction": 24}), ("Hybrid", {"noiseReduction": 24, "noiseMode": 5})]),
    ("reverb", "De-Reverb", [("DSP", {}), ("Hybrid", {"reverbEngine": 2})]), ("mouth", "Mouth De-Click", [("", {})]), ("breath", "De-Breath", [("", {})]), ("ess", "De-Ess", [("", {})]),
]
NETS = {m: str(ROOT / "Models" / f) for m, f in (("De-Noise", "noise.zrn"), ("De-Reverb", "reverb.zrn"), ("De-Wind", "wind.zrn"), ("De-Plosive", "wind.zrn"), ("De-Bleed", "bleed.zrn")) if (ROOT / "Models" / f).exists()}


def main():
    names = sys.argv[1:]
    rows = []
    for key, name, variants in RUNS:
        if names and key not in names:
            continue
        scenes = T.make(key, 8)
        cleans = [s[1] for s in scenes[:3]]
        jobs = [Job(s[0], sets={key + "On": 1, **v}, nets=NETS, side=s[2], report=True, repeat=2) for _, v in variants for s in scenes] + [Job(c, sets={key + "On": 1, **v}, nets=NETS, side=scenes[k][2]) for _, v in variants for k, c in enumerate(cleans)]
        out = render(jobs, 4)
        f = [B.pool().submit(T.score, scenes[i % 8][0], scenes[i % 8][1], out[i][0]) for i in range(8 * len(variants))]
        for k, (label, _) in enumerate(variants):
            a = np.array([q.result() for q in f[8 * k: 8 * k + 8]], float)
            c = np.median([T.clean_score(x, out[8 * len(variants) + 3 * k + j]) for j, x in enumerate(cleans)])
            r = [out[8 * k + j][1] for j in range(8)]
            m = np.nanmean(a, 0)
            rows.append((name, label, m[0], a[:, 0].min(), m[1], m[2], m[3], m[5], min(140.0, c), 1000 * r[0]["latency"] / 48000, 100 * np.mean([q["load"] for q in r])))
            print("%-15s %-22s error %+6.1f dB (worst %+5.1f)  PESQ %+.2f  ESTOI %+.3f  inside %5.1f  pauses %5.1f  clean %4.0f  latency %5.1f ms  load %.1f %%" % rows[-1], flush=True)
    if names:
        return
    d = ["# Ogni modulo da solo: misure", "", "Otto registrazioni per modulo con il suo difetto, impostazioni di fabbrica (De-Noise: riduzione 24 dB); voci PTDB-TUG, rumori e stanze mai usati né per la taratura né per",
         "l'addestramento (`Analysis/Python/modules.py`). *Errore*: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore delle otto. *Dentro* e *pause*: quanto resta del difetto dove c'è, e nelle",
         "pause. *Pulita*: quanto sta sotto la voce il cambiamento di una voce senza difetto (140 = intatta). Sono misure automatiche: non sostituiscono l'ascolto.", "",
         "| Modulo | Motore | Errore dB | PESQ | ESTOI | Dentro dB | Pause dB | Pulita dB | Latenza ms | Carico % |", "|---|---|---|---|---|---|---|---|---|---|"]
    n = lambda v, f: "–" if not np.isfinite(v) else f % v
    d += ["| %s | %s | %+.1f (%+.1f) | %+.2f | %+.3f | %s | %s | %.0f | %.1f | %.1f |" % (q[0], q[1], q[2], q[3], q[4], q[5], n(q[6], "%.1f"), n(q[7], "%.1f"), q[8], q[9], q[10]) for q in rows]
    (ROOT / "docs" / "validation" / "module_results.md").write_text("\n".join(d) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
