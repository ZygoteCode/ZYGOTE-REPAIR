"""Every module alone on eight recordings with its own defect.

    python Analysis/Python/modules.py [module ...]      prints the table; without names also writes docs/validation/module_results.md

Error: how much closer to the clean voice (dB), and the worst of the eight. Inside: what is left of the defect where it is, and in
the pauses, where it is heard best (dB). Clean: how far the change of a clean voice lies below the voice (dB). Vote: what people would give from 1 to 5, estimated
(mean of NISQA 2.0 and UTMOS; ZYREPAIR_EARS names the folder with ears.py, without it the column stays empty)."""
import os
import sys

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np

from zr import bench as B, situations as S, trials as T
from zr.render import ROOT, Job, networks, render

RUNS = [
    ("clip", "De-Clip", [("Autoregressive", {"clipMethod": 1}), ("Hybrid", {"clipMethod": 3}), ("Neural", {"clipMethod": 4}), ("Neural, Live", {"clipMethod": 4, "quality": 0})]), ("click", "De-Click", [("", {})]), ("crackle", "De-Crackle", [("", {})]), ("hum", "De-Hum", [("", {})]),
    ("wind", "De-Wind", [("DSP", {"windEngine": 0}), ("Neural", {"windEngine": 1}), ("Neural, Studio", {"windEngine": 1, "quality": 2}), ("Neural, Live", {"windEngine": 1, "quality": 0}), ("Hybrid", {"windEngine": 2})]), ("plosive", "De-Plosive", [("Spectral", {"plosiveEngine": 0}), ("Filter", {"plosiveEngine": 1}), ("Neural", {"plosiveEngine": 2})]),
    ("bleed", "De-Bleed", [("Reference", {"bleedModel": 0}), ("Reference + Neural", {"bleedModel": 4}), ("Neural, no side-chain", {"bleedModel": 3})]), ("noise", "De-Noise", [("DSP", {"noiseReduction": 24, "noiseMode": 1}), ("Neural", {"noiseMode": 4}), ("Neural, Studio", {"noiseMode": 4, "quality": 2}), ("Neural, Live", {"noiseMode": 4, "quality": 0}), ("Hybrid", {"noiseMode": 5})]),
    ("reverb", "De-Reverb", [("DSP", {"reverbEngine": 0}), ("Neural", {"reverbEngine": 1}), ("Hybrid", {"reverbEngine": 2}), ("Hybrid, Studio", {"reverbEngine": 2, "quality": 2}), ("Hybrid, Live", {"reverbEngine": 2, "quality": 0})]), ("mouth", "Mouth De-Click", [("Neural", {"mouthEngine": 0}), ("Neural Repair", {"mouthEngine": 2})]), ("breath", "De-Breath", [("", {})]), ("ess", "De-Ess", [("", {})]),
]
NETS = networks()
if EARS := os.environ.get("ZYREPAIR_EARS"):
    sys.path.insert(0, EARS)
    import ears
KINDS = [("hiss", "fruscio", "14..22"), ("tape", "nastro", "14..22"), ("fan", "ventola", "12..20"), ("aircon", "aria condizionata", "12..20"), ("computer", "computer", "12..20"), ("electrical", "elettrico", "12..20"),
         ("radio", "interferenza radio", "12..20"), ("static", "scariche", "12..20"), ("street", "strada", "8..16"), ("outdoor", "esterno", "8..16"), ("traffic", "traffico", "6..14"), ("crowd", "folla", "6..14"),
         ("wind", "vento", "4..12"), ("pink", "rosa, molto forte", "6..12")]


def _kind(a):
    return S.make(f"any {a[0]}={a[2]}", a[3], 6.0)


def noise_kinds():
    """De-Noise, one kind of noise after the other: four voices each, synthetic noises that the training did not contain."""
    scenes = list(B.pool().map(_kind, [(*k, 900 + 13 * i) for k in KINDS for i in range(4)]))
    modes = [("DSP", 1, 24), ("Neural", 4, 48), ("Hybrid", 5, 48)]
    out = render([Job(s[0], sets={"noiseOn": 1, "noiseReduction": q, "noiseMode": m}, nets=NETS, repeat=2) for _, m, q in modes for s in scenes], 4)
    f = [B.pool().submit(T.score, scenes[i % len(scenes)][0], scenes[i % len(scenes)][1], y) for i, y in enumerate(out)]
    r = np.array([q.result()[:3] for q in f], float).reshape(3, len(KINDS), 4, 3).mean(2)
    d = ["", "## De-Noise per tipo di rumore", "", "Quattro voci per tipo, riduzione 24 dB per il DSP e piena per la rete, voce sopra il rumore di quanto indicato. I rumori vengono da un generatore diverso da quello dell'addestramento, che ne conosceva pochi:",
         "ventole, tastiere, porte, sedie, fotocopiatrici e rumori sintetici stazionari. In ogni casella: errore dB, PESQ, ESTOI.", "", "| Rumore | Rapporto dB | DSP | Neural | Hybrid |", "|---|---|---|---|---|"]
    cell = lambda q: "%+.1f, %+.2f, %+.3f" % tuple(q)
    d += ["| %s | %s | %s | %s | %s |" % (k[1], k[2].replace("..", "–"), *(cell(r[j, i]) for j in range(3))) for i, k in enumerate(KINDS)]
    d += ["| **media** | | %s | %s | %s |" % tuple(cell(r[j].mean(0)) for j in range(3))]
    print("\n".join(d))
    return d


def main():
    names = sys.argv[1:]
    rows = []
    judges = ears.Judges() if EARS else None
    votes = lambda ys: float(np.mean([(v["quality"] + v["utmos"]) / 2 for v in map(judges, ys)])) if EARS else float("nan")
    for key, name, variants in RUNS:
        if names and key not in names:
            continue
        scenes = T.make(key, 8)
        cleans = [s[1] for s in scenes[:3]]
        jobs = [Job(s[0], sets={key + "On": 1, **v}, nets=NETS, side=s[2], report=True, repeat=2) for _, v in variants for s in scenes] + [Job(c, sets={key + "On": 1, **v}, nets=NETS, side=scenes[k][2]) for _, v in variants for k, c in enumerate(cleans)]
        out = render(jobs, 4)
        came = votes([np.float64(s[0]) for s in scenes])
        f = [B.pool().submit(T.score, scenes[i % 8][0], scenes[i % 8][1], out[i][0]) for i in range(8 * len(variants))]
        for k, (label, _) in enumerate(variants):
            a = np.array([q.result() for q in f[8 * k: 8 * k + 8]], float)
            c = np.median([T.clean_score(x, out[8 * len(variants) + 3 * k + j]) for j, x in enumerate(cleans)])
            r = [out[8 * k + j][1] for j in range(8)]
            m = np.nanmean(a, 0)
            rows.append((name, label, m[0], a[:, 0].min(), m[1], m[2], m[3], m[5], min(140.0, c), 1000 * r[0]["latency"] / 48000, came, votes([np.float64(out[8 * k + j][0]) for j in range(8)])))
            print("%-15s %-22s error %+6.1f dB (worst %+5.1f)  PESQ %+.2f  ESTOI %+.3f  inside %5.1f  pauses %5.1f  clean %4.0f  latency %5.1f ms  vote %.2f > %.2f" % rows[-1], flush=True)
    if names:
        if "noise" in names:
            noise_kinds()
        return
    d = ["# Ogni modulo da solo: misure", "", "Otto registrazioni per modulo con il suo difetto, impostazioni di fabbrica (De-Noise con il solo DSP: riduzione 24 dB); voci PTDB-TUG, rumori e stanze mai usati né per la taratura né per",
         "l'addestramento (`Analysis/Python/modules.py`). *Errore*: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore delle otto. *Dentro* e *pause*: quanto resta del difetto dove c'è, e nelle",
         "pause. *Pulita*: quanto sta sotto la voce il cambiamento di una voce senza difetto (140 = intatta). *Voto*: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS).",
         "Sono misure automatiche: non sostituiscono l'ascolto. Per De-Reverb il riferimento è la voce in una stanza che muore di 60 dB in 50 ms; per De-Breath la voce com'è registrata, con i respiri propri del lettore: toglierli conta come errore. Il carico si legge nel plug-in: qui non è stato misurato.", "",
         "| Modulo | Motore | Errore dB | PESQ | ESTOI | Dentro dB | Pause dB | Pulita dB | Latenza ms | Voto |", "|---|---|---|---|---|---|---|---|---|---|"]
    n = lambda v, f: "–" if not np.isfinite(v) else f % v
    d += ["| %s | %s | %+.1f (%+.1f) | %+.2f | %+.3f | %s | %s | %.0f | %.1f | %s |" % (q[0], q[1], q[2], q[3], q[4], q[5], n(q[6], "%.1f"), n(q[7], "%.1f"), q[8], q[9], "%.2f → %.2f" % q[10:] if EARS else "–") for q in rows]
    d += noise_kinds()
    page = ROOT / "docs" / "validation" / "module_results.md"
    before = page.read_text(encoding="utf-8")
    real = before.find("\n## Schiocchi e respiri di persone vere")  # from here on: recordings that are not made here, measured by other scripts
    page.write_text("\n".join(d) + "\n" + (before[real:] if real > 0 else ""), encoding="utf-8")


if __name__ == "__main__":
    main()
