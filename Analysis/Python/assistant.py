"""Does the repair assistant find what is wrong, leave good voices alone, and do its proposals help?

    python Analysis/Python/assistant.py [voices per grade] [file to keep the readings]

Clean voices, then every defect in three grades. For each kind: severity read before and after the proposed chain, how often it
is proposed for clean voices and for other defects, and what the proposal for this defect does to the recording: error against
the clean voice (dB, positive is better) and wide-band PESQ, both against the unrepaired input. For clean voices: how much the
whole proposal changes them."""
import os
import pickle
import sys
import time

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np

from zr import bench as B, defects as D, material as M, metrics as ME, scenes as SC
from zr.render import ROOT, Job, assist, networks, render

FS, SECONDS = 48000, 9.0
KINDS = ["De-Clip", "De-Click", "De-Crackle", "De-Hum", "De-Wind", "De-Plosive", "De-Bleed", "De-Noise", "De-Reverb", "Mouth De-Click", "De-Breath", "De-Ess"]


def voices(n, seed):
    a = [x for _, x in SC.vctk((n + 1) // 2, SECONDS, seed=seed)]
    b = [x for _, x in M.speech(n // 2, SECONDS, seed=seed + 1)]
    return [v for p in zip(a, b) for v in p] + a[len(b):]


def clipped(x, sdr):
    lo, hi = 0.0, float(np.abs(x).max())
    for _ in range(40):
        t = 0.5 * (lo + hi)
        e = np.sum((x - np.clip(x, -t, t)) ** 2)
        lo, hi = (t, hi) if 10 * np.log10(np.sum(x ** 2) / (e + 1e-30)) < sdr else (lo, t)
    return np.clip(x, -t, t)


def damage(kind, g, x, r, other):
    """(damaged voice, what it should become)"""
    ref = D.active_rms(x)
    at = lambda a, db: x + a / (D.rms(a) + 1e-12) * ref * 10 ** (-db / 20)
    if kind == "De-Clip":
        return clipped(x, (25, 14, 7)[g]), x
    if kind == "De-Click":
        return x + D.clicks(len(x), r, (0.4, 1.2, 3.0)[g], ("digital", "vinyl")[r.integers(2)], (0.15, 0.3, 0.5)[g])[0], x
    if kind == "De-Crackle":
        return x + D.crackle(len(x), r, (25, 80, 200)[g], ref * (0.12, 0.25, 0.45)[g])[0], x
    if kind == "De-Hum":
        return at(D.hum(len(x), r, (50.0, 60.0)[r.integers(2)])[0], (45, 32, 18)[g]), x
    if kind == "De-Plosive":
        return x + D.plosives(x, r, (1, 3, 5)[g], ((-8, -2), (-3, 4), (3, 9))[g])[0], x
    if kind == "De-Wind":
        return at(D.wind(len(x), r)[0], (22, 10, -2)[g]), x
    if kind == "De-Noise":
        return at(D.recorded_noise(len(x), r)[0] if r.integers(2) else D.noise(len(x), r)[0], (38, 27, 14)[g]), x
    if kind == "De-Reverb":
        return D.room(x, r, t60=(0.3, 0.6, 1.1)[g], drr_db=(8.0, 2.0, -3.0)[g], early_ms=40.0)[:2]
    if kind == "Mouth De-Click":
        return x + D.mouth(x, r, (1.5, 3.0, 6.0)[g], ((-38, -26), (-32, -20), (-26, -14))[g])[0], x
    if kind == "De-Breath":
        return x + D.breaths(x, r, 3, ((-34, -28), (-26, -20), (-18, -10))[g])[0], x
    if kind == "De-Ess":
        return x + D.sibilance(x, (4.0, 8.0, 12.0)[g])[0], x
    return x + D.bleed(x, other, r, (-24.0, -15.0, -7.0)[g])[0], x


def score(m, t, y):
    a = FS
    m, t, y = (np.asarray(v, np.float64)[a:] for v in (m, t, y))
    e = lambda v: 10 * np.log10(np.sum((v * np.dot(v, t) / (np.dot(v, v) + 1e-12) - t) ** 2) + 1e-12)
    return [e(m) - e(y), ME.pesq_wb(t, y, FS) - ME.pesq_wb(t, m, FS)]


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 4
    t0 = time.time()
    items = [("clean", 0, x, x, None) for x in voices(5 * count, 31)]
    base, others = voices(count, 77), voices(count, 99)
    for k in KINDS:
        for g in range(3):
            for i, x in enumerate(base):
                y, t = damage(k, g, x, np.random.default_rng(100 * g + i + 7), others[i])
                items.append((k, g, np.float32(y), np.float32(t), others[i] if k == "De-Bleed" else None))
    nets = networks()
    reports = assist([(y, side) if side is not None else y for _, _, y, _, side in items], 4, nets=nets)
    if len(sys.argv) > 2:
        pickle.dump([(k, g, o) for (k, g, *_), o in zip(items, reports)], open(sys.argv[2], "wb"))
    jobs = []
    for (kind, _, y, _, side), o in zip(items, reports):
        # The voices have noise, breaths and S of their own. On a damaged voice only the proposal for its own defect is applied:
        # taking those away as well would count as an error.
        s = {}
        for q in o["suggestions"]:
            if q["use"] and kind in ("clean", q["module"]):
                s[{"Mouth De-Click": "mouth"}.get(q["module"], q["module"].replace("De-", "").lower()) + "On"] = 1
                s.update(q["settings"])
        jobs.append(Job(y, sets=s, side=side, nets=nets))
    out = render(jobs, 4)
    f = [B.pool().submit(score, y, t, z) if k != "clean" else None for (k, _, y, t, _), z in zip(items, out)]
    q = [v.result() if v else None for v in f]
    severity = lambda o, m, when="before": o[when][m]["severity"]
    used = lambda o, m: any(s["module"] == m and s["use"] for s in o["suggestions"])
    clean = [o for (k, *_), o in zip(items, reports) if k == "clean"]
    change = [10 * np.log10(np.sum((z - y) ** 2) / np.sum(y ** 2) + 1e-20) for (k, _, y, _, _), z in zip(items, out) if k == "clean"]
    head = [f"{len(items)} registrazioni di {SECONDS:.0f} s; un'analisi costa {np.mean([o['seconds'] for o in reports]):.1f} s di processore.",
            f"Voci pulite: in media {np.mean([sum(q['use'] for q in o['suggestions']) for o in clean]):.1f} moduli proposti; l'intera proposta cambia la voce di {np.median(change):.0f} dB (mediana), {max(change):.0f} dB al massimo."]
    print("\n".join(head))
    d = ["# Assistente: trova i difetti, e le sue proposte servono?", "", *head, "", "Per ogni difetto tre gradi. *Trovato*: quante volte propone il modulo giusto. *Gravità*: letta prima e dopo la catena proposta. *Effetto*: errore contro la voce",
         "pulita (dB) e PESQ, con la sola proposta per quel difetto. *Voci pulite* e *altri difetti*: quante volte propone il modulo senza che quel difetto sia stato aggiunto (rumore, respiri e S",
         "le voci li hanno davvero). Generato da `Analysis/Python/assistant.py`.", "", "| Modulo | Grado | Trovato | Gravità | Errore dB | PESQ | Voci pulite | Altri difetti |", "|---|---|---|---|---|---|---|---|"]
    for m in KINDS:
        other = sum(used(o, m) for (k, *_), o in zip(items, reports) if k not in ("clean", m))
        for g in range(3):
            own = [(o, v) for (k, j, *_), o, v in zip(items, reports, q) if k == m and j == g]
            row = (m, ("lieve", "chiaro", "forte")[g], sum(used(o, m) for o, _ in own), len(own), np.mean([severity(o, m) for o, _ in own]), np.mean([severity(o, m, "after") for o, _ in own]), np.mean([v[0] for _, v in own]),
                   np.nanmean([v[1] for _, v in own]), sum(used(o, m) for o in clean), len(clean), other, len(items) - len(clean) - 3 * count)
            print("%-15s %-6s %d/%d  %.2f > %.2f  %+5.1f dB  PESQ %+.2f   clean %d/%d  other %d/%d" % row, flush=True)
            d.append("| %s | %s | %d/%d | %.2f → %.2f | %+.1f | %+.2f | %d/%d | %d/%d |" % row)
    if count >= 4:
        (ROOT / "docs" / "validation" / "assistant_results.md").write_text("\n".join(d) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
