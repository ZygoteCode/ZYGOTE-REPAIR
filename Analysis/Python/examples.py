"""Recordings before and after, for people who want to hear before they install.

    python Analysis/Python/examples.py [folder]        default: dist/audio-examples

Voices: speakers of the VCTK corpus that no network was trained on. Every example is the first one that comes out of its seed, with the
factory settings of the modules it names; nothing was chosen by ear. The last two are people who talk to each other (HCRC Map Task Corpus),
with the smacks and breaths they made themselves: the first ten seconds, among speakers nobody learned from, that hold three of them."""
import json
import os
import sys
from pathlib import Path

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "ML"))
import numpy as np
import soundfile as sf

from zr import defects as D, material as M, situations as S
from zr.render import ROOT, Job, networks, render

FS = 48000


def speakers():
    from zygote_ml.prepare import DATA, share
    files = {}
    for p in sorted((DATA / "vctk").glob("*/*.flac")):
        if share(p.parent.name, 14) == 3:
            files.setdefault(p.parent.name, []).append(p)
    return files


def wind(n):
    """Wind recorded outdoors: a CC0 clip of FSD50K that was kept out of every training."""
    folder = ROOT / "ML" / "cache"
    at = json.loads((folder / "gusts.final.json").read_text(encoding="utf-8"))["starts"]
    k = next(i for i in range(len(at) - 1) if at[i + 1] - at[i] >= n)  # the clips of FSD50K come first; those of the other collection last 3 s
    return np.asarray(np.load(folder / "gusts.final.npy", mmap_mode="r")[at[k]: at[k] + n], np.float64) / 32768


def people_talking(kinds, count=3, seconds=10.0):
    """(name of the dialogue, samples): the first piece in which `count` such noises were marked by hand."""
    from zygote_ml import marks
    for name in marks.dialogues("final"):
        for x, noises, _, _ in marks.load(name):
            at = [s for s, _, k in noises if k in kinds and s > 2.0]
            for a, b in zip(at, at[count - 1:]):
                lo = a - 2.0
                if b - lo < seconds - 0.5 and lo + seconds < len(x) / FS:
                    y = np.asarray(x[int(lo * FS): int((lo + seconds) * FS)], np.float64)
                    return name, y * 0.09 / D.active_rms(y)
    raise SystemExit("no such piece")


def voice(name, files, seconds=8.0, seed=0):
    r, x = np.random.default_rng(seed), [np.zeros(int(0.5 * FS))]
    while sum(map(len, x)) < seconds * FS:
        y = np.asarray(M.load(files[int(r.integers(len(files)))]), np.float64)
        e = D.envelope(y, 0.02)
        on = np.flatnonzero(e > 0.03 * e.max())
        x += [y[max(0, on[0] - 2400): on[-1] + 4800], np.zeros(int(0.45 * FS))]
    x = np.concatenate(x)[: int(seconds * FS)]
    x = S.filtered(x, "high", 60)
    return x * 0.09 / D.active_rms(x)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist" / "audio-examples"
    out.mkdir(parents=True, exist_ok=True)
    people = speakers()
    names = sorted(people)
    noise = lambda kind, x, r, db: np.asarray(S.surroundings(kind, len(x), r), np.float64)[: len(x)] * 1.0
    under = lambda n, x, db: n / D.rms(n) * D.active_rms(x) * 10 ** (-db / 20)
    room = lambda x, k, t60, drr: np.asarray(D.room(x.astype(np.float32), np.random.default_rng(k), t60=t60, drr_db=drr, early_ms=50.0)[0], np.float64)

    heard = {}  # where the voices of the last two come from

    def example(k):
        if k in (11, 12):
            heard[k], y = people_talking(("lipsmack",) if k == 11 else ("inbreath", "outbreath", "breath"))
            return ("lip smacks of a real speaker", y, {"mouthOn": 1}, "Mouth De-Click") if k == 11 else ("breaths of a real speaker", y, {"breathOn": 1}, "De-Breath")
        r = np.random.default_rng(k)
        x = voice(names[k % len(names)], people[names[k % len(names)]], seed=k)
        f = x.astype(np.float32)
        if k == 0:
            return "street noise", x + under(noise("street", x, r, 0), x, 9), {"noiseOn": 1}, "De-Noise"
        if k == 1:
            return "keyboard and fan", x + under(noise("typing", x, r, 0), x, 12) + under(noise("fan", x, r, 0), x, 16), {"noiseOn": 1}, "De-Noise"
        if k == 2:
            return "bare room", room(x, k, 0.8, -1.0), {"reverbOn": 1}, "De-Reverb"
        if k == 3:
            return "recorded wind", x + under(wind(len(x)), x, 2), {"windOn": 1}, "De-Wind"
        if k == 4:
            return "plosives", x + D.plosives(f, r, 5, (0, 6))[0], {"plosiveOn": 1}, "De-Plosive"
        if k == 5:
            top = 0.28 * np.abs(x).max()
            return "clipping", np.clip(x, -top, top) * 0.25 / top, {"clipOn": 1}, "De-Clip"  # room for the peaks that come back
        if k == 6:
            return "clicks and crackle", x + D.clicks(len(x), r, 3.0)[0] * D.active_rms(x) / 0.08 + D.crackle(len(x), r)[0] * D.active_rms(x) / 0.08, {"clickOn": 1, "crackleOn": 1}, "De-Click, De-Crackle"
        if k == 7:
            return "mains hum", x + under(D.hum(len(x), r, 50.02, 24)[0], x, 12), {"humOn": 1}, "De-Hum"
        if k == 8:
            return "mouth clicks and breaths", x + D.mouth(f, r, 4.0)[0] + D.breaths(f, r, 3, (-18, -12))[0], {"mouthOn": 1, "breathOn": 1}, "Mouth De-Click, De-Breath"
        if k == 9:
            return "band behind the voice", x + under(np.asarray(S.band(len(x), r, "music"), np.float64), x, 9), {"bleedOn": 1, "bleedModel": 3}, "De-Bleed, Neural, without a side-chain"
        y = room(x + D.plosives(f, r, 3, (-2, 4))[0], k, 0.5, 2.0)
        y = y + under(noise("computer", y, r, 0), y, 16) + under(D.hum(len(y), r, 50.0, 16)[0], y, 20)
        return "home recording: room, computer, hum, plosives", y, {"humOn": 1, "plosiveOn": 1, "noiseOn": 1, "reverbOn": 1}, "De-Hum, De-Plosive, De-Noise, De-Reverb"

    items = [example(k) for k in range(13)]
    deeper = [k for k, (_, _, s, _) in enumerate(items) if {"noiseOn", "reverbOn", "windOn"} & set(s)]  # Studio has networks of its own for these three
    job = lambda k, **more: Job(np.asarray(items[k][1] * min(1.0, 0.9 / np.abs(items[k][1]).max()), np.float32), sets={**items[k][2], **more}, nets=networks())
    done = render([job(k) for k in range(len(items))] + [job(k, quality=2) for k in deeper], 3)
    studio = dict(zip(deeper, done[len(items):]))
    text = ["ZYGOTE REPAIR, audio examples", "", "Factory settings of the modules named, one instance, Balanced quality; De-Noise, De-Reverb and De-Wind also in Studio.", "The defects were added to clean recordings, but for the last two;", "speakers and defects are the first that came out of the generator, not the best.", ""]
    for k, ((name, y, _, modules), z) in enumerate(zip(items, done)):
        y = y * min(1.0, 0.9 / np.abs(y).max())
        stem = f"{k + 1:02d} {name.split(':')[0]}"
        sf.write(out / f"{stem} - before.wav", y, FS, subtype="PCM_16")
        sf.write(out / f"{stem} - after.wav", np.clip(z, -1, 1), FS, subtype="PCM_16")
        if k in studio:
            sf.write(out / f"{stem} - after, Studio.wav", np.clip(studio[k], -1, 1), FS, subtype="PCM_16")
        text.append(f"{k + 1:02d}  {name}: {modules}. Voice: " + (f"HCRC Map Task Corpus, dialogue {heard[k]}" if k in heard else f"VCTK {names[k % len(names)]}"))
    text += ["", "Voices: CSTR VCTK Corpus 0.92, J. Yamagishi, C. Veaux, K. MacDonald, University of Edinburgh, CSTR, CC BY 4.0,", "https://doi.org/10.7488/ds/2645, cut, joined and mixed with defects. Noises, breaths and mouth clicks: partly recordings of",
             "Freesound contributors (CC0), partly synthetic.", "12 and 13: HCRC Map Task Corpus, A. H. Anderson et al. 1991, Universities of Edinburgh and Glasgow, CC BY 4.0,", "https://groups.inf.ed.ac.uk/maptask/, ten seconds each, resampled and brought to the same level."]
    (out / "CREDITS.txt").write_text("\n".join(text) + "\n", encoding="utf-8", newline="\r\n")
    print("\n".join(text[6:6 + len(items)]))


if __name__ == "__main__":
    main()
