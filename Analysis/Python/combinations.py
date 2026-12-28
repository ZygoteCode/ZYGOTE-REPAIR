"""Two or more defects at once: is the chain at least as good as its best single module?

    python Analysis/Python/combinations.py [scenes] [settings for all, e.g. quality=2] [only=wind+plosive]

Every scene carries all defects of its combination. Columns: error against the clean voice (dB, positive is better, best
gain taken out), wide-band PESQ and ESTOI, all against the unprocessed input, and the vote people would give, estimated (mean of NISQA 2.0 and UTMOS, 1 to 5;
ZYREPAIR_EARS names the folder with ears.py, without it the column stays empty). Voices and noises are not those the
constants were tuned on. All combinations at factory settings also go to docs/validation/combination_results.md."""
import os
import sys

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np

from zr import bench as B, defects as D, material as M, metrics as ME
from zr.render import ROOT, Job, networks, render

FS = 48000
NETS = networks()
if EARS := os.environ.get("ZYREPAIR_EARS"):
    sys.path.insert(0, EARS)
    import ears
SWITCH = {k: k + "On" for k in ("clip", "click", "crackle", "hum", "wind", "plosive", "mouth", "bleed", "noise", "reverb", "breath", "ess")}
SETS = ["noise+reverb", "noise+ess", "noise+breath", "click+mouth", "clip+click", "wind+plosive", "wind+noise", "plosive+noise", "bleed+reverb", "bleed+noise", "hum+noise", "noise+breath+ess+plosive+mouth+click+hum"]


def scene(x, kinds, seed, other):
    """In the order of nature: mouth and breath, the room, the surroundings, the recorder."""
    r = np.random.default_rng(seed)
    ref, y, t, side = D.active_rms(x), x.copy(), x, None
    if "ess" in kinds:
        y = y + D.sibilance(x, 9.0)[0]
    if "mouth" in kinds:
        y = y + D.mouth(x, r, 3.0)[0]
    if "breath" in kinds:
        y = y + D.breaths(x, r, 3, (-24, -12))[0]
    if "plosive" in kinds:
        y = y + D.plosives(x, r, 3)[0]
    if "reverb" in kinds:
        where = dict(t60=(0.4, 0.7, 1.0)[seed % 3], drr_db=(4.0, 0.0)[seed % 2], dying=0.05)
        t = D.room(x, np.random.default_rng(seed + 9), **where)[1]
        y = D.room(y, np.random.default_rng(seed + 9), **where)[0]
    if "bleed" in kinds:
        side = other
        y = y + D.bleed(x, other, r, (-8.0, -14.0)[seed % 2])[0]
    if "noise" in kinds:
        a = D.recorded_noise(len(x), r)[0] if seed % 2 else D.noise(len(x), r)[0]
        y = y + a / D.rms(a) * ref * 10 ** (-(10, 20)[seed % 2] / 20)
    if "wind" in kinds:
        a = D.wind(len(x), r)[0]
        y = y + a / D.rms(a) * ref * 10 ** (-(0, 8)[seed % 2] / 20)
    if "hum" in kinds:
        a = D.hum(len(x), r, (50.0, 60.0)[seed % 2])[0]
        y = y + a / D.rms(a) * ref * 10 ** (-18 / 20)
    if "click" in kinds:
        y = y + D.clicks(len(x), r, 1.5, ("digital", "vinyl")[seed % 2], 0.35)[0]
    if "clip" in kinds:
        top = np.abs(x).max() * (0.35, 0.5)[seed % 2]
        y = np.clip(y, -top, top)
    return np.asarray(y, np.float32), np.asarray(t, np.float32), side


def score(m, t, y):
    a = int(0.75 * FS)
    m, t, y = (np.asarray(v, np.float64)[a:] for v in (m, t, y))
    e = lambda v: 10 * np.log10(np.sum((v * np.dot(v, t) / (np.dot(v, v) + 1e-12) - t) ** 2) + 1e-12)
    if e(m) < 10 * np.log10(np.sum(t ** 2) + 1e-12) - 50:
        return [np.nan] * 3  # the defects lie in the first moments that do not count
    return [e(m) - e(y), ME.pesq_wb(t, y, FS) - ME.pesq_wb(t, m, FS), ME.estoi(t, y, FS) - ME.estoi(t, m, FS)]


def main():
    count, more, sets = 8, {}, SETS
    for a in sys.argv[1:]:
        if a.isdigit():
            count = int(a)
        elif a.startswith("only="):
            sets = a[5:].split(",")
        else:
            more.update(v.split("=") for v in a.split(","))
    voices = [x for _, x in M.speech(count, 6.0, 555)]
    others = [x for _, x in M.speech(count, 6.0, 556)]
    jobs, rows = [], []
    for s in sets:
        kinds = s.split("+")
        sc = [scene(x, kinds, k, o) for k, (x, o) in enumerate(zip(voices, others))]
        variants = ([[k] for k in kinds] if len(kinds) < 4 else []) + [kinds]
        for v in variants:
            rows.append((s, "+".join(v) if len(v) < 4 else "all", len(jobs)))
            jobs += [(Job(y, nets=NETS, sets=dict({SWITCH[k]: 1 for k in v}, **more), side=side, repeat=2), y, t) for y, t, side in sc]
    out = render([j for j, _, _ in jobs], 6)
    done = [B.pool().submit(score, y, t, o) for (_, y, t), o in zip(jobs, out)]
    judges = ears.Judges() if EARS else None
    vote = lambda x: (lambda q: (q["quality"] + q["utmos"]) / 2)(judges(np.float64(x))) if EARS else float("nan")
    given, came = [vote(y) for y in out], {}
    table = []
    for s, v, at in rows:
        a = np.array([f.result() for f in done[at : at + count]], float)
        m = np.nanmean(a, 0)
        if s not in came:
            came[s] = float(np.mean([vote(y) for _, y, _ in jobs[at : at + count]]))
        table.append((s, v, m[0], np.nanmin(a[:, 0]), m[1], m[2], came[s], float(np.mean(given[at : at + count]))))
        print("%-42s %-16s error %+6.2f (worst %+5.1f)  PESQ %+.3f  ESTOI %+.3f  vote %.2f > %.2f" % (s, v, m[0], np.nanmin(a[:, 0]), m[1], m[2], *table[-1][6:]), flush=True)
    if sets is SETS and not more:
        names = {"clip": "De-Clip", "click": "De-Click", "crackle": "De-Crackle", "hum": "De-Hum", "wind": "De-Wind", "plosive": "De-Plosive", "mouth": "Mouth De-Click", "bleed": "De-Bleed", "noise": "De-Noise", "reverb": "De-Reverb", "breath": "De-Breath", "ess": "De-Ess"}
        words = {"clip": "taglio", "click": "click", "crackle": "crackle", "hum": "ronzio", "wind": "vento", "plosive": "esplosive", "mouth": "bocca", "bleed": "rientri", "noise": "rumore", "reverb": "stanza", "breath": "respiri", "ess": "S forti"}
        say = lambda v: "**tutti e sette**" if v == "all" else " + ".join(names[k] for k in v.split("+"))
        d = ["# Più difetti insieme: misure", "", f"Ogni scena porta tutti i difetti della sua combinazione, {count} voci mai usate per tarare o addestrare, moduli alle impostazioni di fabbrica (`Analysis/Python/combinations.py`).",
             "Una catena deve fare almeno quanto il migliore dei suoi moduli da solo. Voto: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS). Errore: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore.", "",
             "| Difetti | Moduli accesi | Voto | Errore dB | PESQ | ESTOI |", "|---|---|---|---|---|---|"]
        last = None
        for q, v, e, w, a, b, f, g in table:
            whole = v == "all" or v == q
            d.append("| %s | %s | %s | %s | %+.2f | %+.3f |" % ("" if q == last else ", ".join(words[k] for k in q.split("+")), f"**{say(v).strip('*')}**" if whole else say(v), "%.2f → %.2f" % (f, g) if EARS else "–", "%+.1f (%+.1f)" % (e, w), a, b))
            last = q
        (ROOT / "docs" / "validation" / "combination_results.md").write_text("\n".join(d) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
