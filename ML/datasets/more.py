"""Collections of release 0.2: many readers, more kinds of noise, more rooms. Called by manager.py; each is fetched only when it is named.

    librivox        pieces of three minutes of public-domain audiobooks, one or two per reader, about 900 readers, 12 languages
    fsd50k_cc0      the clips of FSD50K that their authors placed under CC0, in the classes that can disturb a voice, and instruments
    rooms           impulse responses of measured rooms from six collections (CC BY 4.0, MIT)

Everything is read in small parts through HTTP ranges: nothing is downloaded that is not used."""
from __future__ import annotations

import concurrent.futures as cf
import hashlib
import io
import json
import random
import subprocess
import time
import urllib.parse
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parent / "data"

# Readers per language. Italian first: no other free collection has it in full bandwidth.
READERS = {"Italian": 150, "English": 260, "Spanish": 90, "French": 90, "German": 130, "Portuguese": 50, "Dutch": 45, "Russian": 25, "Polish": 20, "Chinese": 20, "Japanese": 20, "Hebrew": 10, "Swedish": 10, "Danish": 8, "Finnish": 8, "Greek": 8, "Hungarian": 8}
PIECE = 3_000_000  # bytes of a 128 kbit/s file: about 185 s


def fetch_librivox(request):
    out = DATA / "librivox"
    out.mkdir(parents=True, exist_ok=True)
    books = out / "books.jsonl"
    if not (out / "books.complete").exists():
        have = {json.loads(l)["offset"] for l in open(books, encoding="utf-8")} if books.exists() else set()

        def page(offset):
            if offset in have:
                return 1
            fields = "{id,language,url_iarchive,sections}"
            u = "https://librivox.org/api/feed/audiobooks/?" + urllib.parse.urlencode({"format": "json", "extended": 1, "limit": 100, "offset": offset, "fields": fields})
            try:
                with request(u, tries=4) as r:
                    d = json.loads(r.read().decode("utf-8", "replace"))
            except Exception as e:
                if "404" in str(e):
                    return 0
                print(f"librivox: page {offset}: {e}", flush=True)
                return -1
            rows = []
            for b in d.get("books", []):
                rows.append({"id": b.get("id"), "language": b.get("language"), "archive": (b.get("url_iarchive") or "").rstrip("/").rsplit("/", 1)[-1],
                             "sections": [[s.get("file_name"), s.get("language"), int(s.get("playtime") or 0), [q["reader_id"] for q in s.get("readers") or []]] for s in b.get("sections") or []]})
            with open(books, "a", encoding="utf-8") as f:
                f.write(json.dumps({"offset": offset, "books": rows}) + "\n")
            return len(rows)

        offset, over = 0, False
        with cf.ThreadPoolExecutor(3) as ex:
            while not over:
                n = list(ex.map(page, range(offset, offset + 1200, 100)))
                offset += 1200
                over = n.count(0) > 1 or offset > 40000
                print(f"librivox: catalogue up to {offset}", flush=True)
        (out / "books.complete").write_text("1")
    rng = random.Random(5)
    readers = {}
    for line in open(books, encoding="utf-8"):
        for b in json.loads(line)["books"]:
            for name, language, seconds, who in b["sections"]:
                if len(who) == 1 and seconds > 230 and name and name.endswith("128kb.mp3") and b["archive"]:
                    readers.setdefault(language or b["language"], {}).setdefault(who[0], []).append((b["archive"], name, seconds))
    jobs = []
    for language, count in READERS.items():
        people = sorted(readers.get(language, {}).items())
        rng.shuffle(people)
        each = 1 if len(people) >= count else min(8 if language == "Italian" else 4, 1 + count // max(1, len(people)))  # few readers: more of each
        for who, sections in people[:count]:
            rng.shuffle(sections)
            seen = {}
            for archive, name, seconds in sorted(sections, key=lambda q: seen.get(q[0], 0)):
                if sum(seen.values()) < each and seen.get(archive, 0) < 3:
                    seen[archive] = seen.get(archive, 0) + 1
                    jobs.append((language, who, archive, name, seconds))
        print(f"librivox: {language}: {len(people)} readers, {min(len(people), count)} chosen, up to {each} pieces each", flush=True)
    done = [0, 0]

    def one(job):
        language, who, archive, name, seconds = job
        p = out / language / f"{who}_{hashlib.md5((archive + name).encode()).hexdigest()[:8]}.mp3"
        if p.exists():
            return
        a = int(16000 * seconds * random.Random(name).uniform(0.25, 0.6))
        a = max(480000, min(a, 16000 * seconds - PIECE - 400000))  # not the announcement at the beginning
        try:
            with request("https://archive.org/download/" + urllib.parse.quote(f"{archive}/{name}"), a, a + PIECE - 1, 3) as r:
                d = r.read()
        except Exception as e:
            print(f"librivox: {archive}/{name}: {e}", flush=True)
            return
        p.parent.mkdir(exist_ok=True)
        t = p.with_suffix(".part")
        t.write_bytes(d)
        t.replace(p)
        done[0] += 1
        done[1] += len(d)
        if done[0] % 50 == 0:
            print(f"librivox: {done[0]} of {len(jobs)} pieces, {done[1] / 1e6:.0f} MB", flush=True)

    with cf.ThreadPoolExecutor(6) as ex:
        list(ex.map(one, jobs))
    (out / "SOURCE.txt").write_text("Pieces of LibriVox recordings (https://librivox.org), public domain, from archive.org.\n")
    print(f"librivox: complete, {sum(1 for _ in out.rglob('*.mp3'))} pieces", flush=True)


# Classes whose clips are noise to a voice, with the largest number of clips of each.
NOISES = {k: 80 for k in """Traffic_noise_and_roadway_noise Car Car_passing_by Idling Engine Accelerating_and_revving_and_vroom Engine_starting Motorcycle Bus Truck Train Subway_and_metro_and_underground Rail_transport
Aircraft Fixed-wing_aircraft_and_airplane Boat_and_Water_vehicle Race_car_and_auto_racing Skateboard Bicycle Siren Vehicle_horn_and_car_horn_and_honking Alarm Ringtone Telephone Doorbell Bell Church_bell
Rain Raindrop Thunderstorm Thunder Wind Ocean Waves_and_surf Stream Water Water_tap_and_faucet Sink_(filling_or_washing) Bathtub_(filling_or_washing) Toilet_flush Trickle_and_dribble Splash_and_splatter Gurgling Boiling Liquid
Fire Crackle Mechanical_fan Microwave_oven Printer Typing Computer_keyboard Typewriter Clock Tick-tock Tick Camera Mechanisms Power_tool Drill Sawing Hammer Tools Ratchet_and_pawl
Dishes_and_pots_and_pans Cutlery_and_silverware Chink_and_clink Glass Frying_(food) Drawer_open_or_close Cupboard_open_or_close Door Sliding_door Slam Knock Squeak Walk_and_footsteps Run Keys_jangling Coin_(dropping) Zipper_(clothing) Crumpling_and_crinkling Tearing Writing Scissors Packing_tape_and_duct_tape Wood Thump_and_thud Rattle Tap Buzz Hiss Boom Explosion Crushing
Crowd Chatter Applause Cheering Clapping Dog Bark Cat Meow Purr Bird Chirp_and_tweet Crow Gull_and_seagull Insect Cricket Frog Chicken_and_rooster Livestock_and_farm_animals_and_working_animals Wind_chime Chime""".split()}
# Never noise: the clips contain what a network must keep, or what it could take for a voice that has to stay.
VOICES = {"Speech", "Singing", "Male_speech_and_man_speaking", "Female_speech_and_woman_speaking", "Child_speech_and_kid_speaking", "Conversation", "Speech_synthesizer", "Whispering", "Male_singing", "Female_singing", "Laughter", "Giggle", "Chuckle_and_chortle", "Shout", "Yell", "Screaming",
          "Crying_and_sobbing", "Breathing", "Cough", "Sneeze", "Sigh", "Gasp", "Respiratory_sounds", "Chewing_and_mastication", "Burping_and_eructation", "Fart", "Finger_snapping", "Human_voice", "Music", "Musical_instrument"}
SOUNDS_OF_A_SPEAKER = {"Laughter": 120, "Giggle": 40, "Chuckle_and_chortle": 40, "Cough": 100, "Sneeze": 40, "Sigh": 60, "Whispering": 60, "Shout": 60, "Yell": 60}
INSTRUMENTS = {"Acoustic_guitar": 110, "Electric_guitar": 110, "Bass_guitar": 80, "Piano": 150, "Drum_kit": 120, "Snare_drum": 60, "Hi-hat": 40, "Bass_drum": 40, "Bowed_string_instrument": 130, "Trumpet": 100, "Brass_instrument": 100, "Wind_instrument_and_woodwind_instrument": 130, "Harp": 60, "Organ": 70, "Accordion": 30,
               "Harmonica": 50, "Mallet_percussion": 60, "Tabla": 30, "Percussion": 60, "Plucked_string_instrument": 100, "Strum": 40}
CROWDS = {"Crowd", "Chatter", "Applause", "Cheering"}


def fetch_fsd50k(request, name="fsd50k_cc0"):
    """name: fsd50k_cc0 takes the clips in the public domain, fsd50k_by those whose authors want to be named (attribution() lists them)."""
    out = DATA / name
    mine = {"fsd50k_cc0": "http://creativecommons.org/publicdomain/zero/1.0/", "fsd50k_by": "http://creativecommons.org/licenses/by/3.0/"}[name]
    called = {"fsd50k_cc0": "CC0 1.0", "fsd50k_by": "CC BY 3.0"}[name]
    out.mkdir(parents=True, exist_ok=True)
    root = "https://zenodo.org/api/records/4060432/files/"
    for n in ("FSD50K.metadata.zip", "FSD50K.ground_truth.zip"):
        if not (out / n).exists():
            with request(root + n + "/content") as r:
                (out / n).write_bytes(r.read())
    import csv
    z, g = zipfile.ZipFile(out / "FSD50K.metadata.zip"), zipfile.ZipFile(out / "FSD50K.ground_truth.zip")
    info, labels = {}, {}
    for part in ("dev", "eval"):
        file = next(q for q in z.namelist() if f"{part}_clips_info" in q)
        info.update({k: dict(v, part=part) for k, v in json.loads(z.read(file)).items()})
        file = next(q for q in g.namelist() if q.endswith(f"{part}.csv"))
        labels.update({r["fname"]: r["labels"].split(",") for r in csv.DictReader(io.StringIO(g.read(file).decode()))})
    free = sorted((k for k, v in info.items() if v["license"] == mine), key=lambda k: hashlib.md5(k.encode()).hexdigest())
    chosen, count = {}, {}

    def take(k, kind, wanted):
        hit = [l for l in labels[k] if l in wanted and count.get((kind, l), 0) < wanted[l]]
        if hit and k not in chosen:
            chosen[k] = kind
            for l in labels[k]:
                count[(kind, l)] = count.get((kind, l), 0) + 1

    for k in free:
        l = set(labels.get(k, []))
        if not l & VOICES or (l & CROWDS and not l & {"Speech", "Singing", "Music", "Musical_instrument", "Conversation"}):
            take(k, "noise", NOISES)
        elif l & set(SOUNDS_OF_A_SPEAKER) and not l & {"Music", "Musical_instrument"}:
            take(k, "speaker", SOUNDS_OF_A_SPEAKER)
        elif l & set(INSTRUMENTS):
            take(k, "instrument", INSTRUMENTS)
    kinds = {t: sum(v == t for v in chosen.values()) for t in ("noise", "speaker", "instrument")}
    print(f"{name}: {len(free)} clips under {called}, chosen {kinds}", flush=True)
    # The clips lie one by one in a mirror; the archive on Zenodo is one spanned file of 24 GB.
    mirror = "https://huggingface.co/datasets/Fhrozen/FSD50k/resolve/main/clips/"
    done, lost = [0, 0], []

    def one(k):
        p = out / chosen[k] / f"{k}.flac"
        if p.exists():
            return
        try:
            with request(mirror + f"{info[k]['part']}/{k}.wav", tries=4) as r:
                d = r.read()
        except Exception as e:
            lost.append(k)
            if len(lost) < 5:
                print(f"{name}: {k}: {e}", flush=True)
            return
        import soundfile as sf
        x, fs = sf.read(io.BytesIO(d), dtype="int16", always_2d=True)
        if len(x) < 1.2 * fs and chosen[k] == "noise":
            x = x[:0]
        p.parent.mkdir(exist_ok=True)
        t = p.with_suffix(".part")
        sf.write(str(t), x[:, 0], fs, format="FLAC", subtype="PCM_16")  # half the size on the disk
        t.replace(p)
        done[0] += 1
        done[1] += len(d)
        if done[0] % 250 == 0:
            print(f"{name}: {done[0]} of {len(chosen)} clips, {done[1] / 1e6:.0f} MB", flush=True)

    with cf.ThreadPoolExecutor(6) as ex:
        list(ex.map(one, list(chosen)))
    (out / "clips.json").write_text(json.dumps({k: {"kind": v, "labels": labels[k], "title": info[k].get("title"), "uploader": info[k].get("uploader"), "licence": called} for k, v in chosen.items()}, indent=0))
    print(f"{name}: complete, {done[0]} clips now, {len(lost)} lost", flush=True)


def fetch_aishell3(request, sentences=50):
    """Some sentences of every speaker, one file at a time from the page of the owners."""
    out, root = DATA / "aishell3", "https://huggingface.co/datasets/AISHELL/AISHELL-3/resolve/main/"
    out.mkdir(parents=True, exist_ok=True)
    with request("https://huggingface.co/api/datasets/AISHELL/AISHELL-3") as r:  # what is there, not what the lists of the collection name
        there = [x["rfilename"].split("/") for x in json.loads(r.read())["siblings"] if x["rfilename"].endswith(".wav")]
    people, jobs = {}, []
    for part, _, who, name in there:
        people.setdefault((part, who), []).append(name)
    for (part, who), files in sorted(people.items()):
        files.sort()
        step = max(1, len(files) // sentences)
        jobs += [(part, who, f) for f in files[::step][:sentences]]
    print(f"aishell3: {len({w for _, w, _ in jobs})} speakers, {len(jobs)} sentences", flush=True)
    done, lost = [0, 0], []

    def one(job):
        part, who, name = job
        p = out / who / (Path(name).stem + ".flac")
        if p.exists():
            return
        try:
            with request(root + f"{part}/wav/{who}/{name}", tries=4) as r:
                d = r.read()
            import soundfile as sf
            x, fs = sf.read(io.BytesIO(d), dtype="int16", always_2d=True)
        except Exception as e:
            lost.append(name)
            if len(lost) < 5:
                print(f"aishell3: {name}: {e}", flush=True)
            return
        p.parent.mkdir(exist_ok=True)
        t = p.with_suffix(".part")
        sf.write(str(t), x[:, 0], fs, format="FLAC", subtype="PCM_16")
        t.replace(p)
        done[0] += 1
        done[1] += len(d)
        if done[0] % 500 == 0:
            print(f"aishell3: {done[0]} of {len(jobs)} sentences, {done[1] / 1e6:.0f} MB", flush=True)

    with cf.ThreadPoolExecutor(8) as ex:
        list(ex.map(one, jobs))
    print(f"aishell3: complete, {done[0]} sentences now, {len(lost)} lost", flush=True)


def attribution(target):
    """The authors of the CC BY clips, as their licence asks: number on Freesound, title, author."""
    clips = json.loads((DATA / "fsd50k_by" / "clips.json").read_text())
    clean = lambda v: " ".join(str(v or "").replace("|", "/").split())
    lines = [f"{k} | {clean(v['title'])} | {clean(v['uploader'])}" for k, v in sorted(clips.items(), key=lambda q: int(q[0]))]
    Path(target).write_text("Sounds from https://freesound.org under CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/), through FSD50K (Fonseca et al., zenodo 4060432).\n"
                            "They were mixed with voices to train the networks. The address of a sound is https://freesound.org/s/<number>/.\n\nnumber | title | author\n" + "\n".join(lines) + "\n", encoding="utf-8")


def fetch_rooms(request, RangeFile):
    out = DATA / "rooms"
    out.mkdir(parents=True, exist_ok=True)

    def files(record):
        with request(f"https://zenodo.org/api/records/{record}") as r:
            return {f["key"]: f["size"] for f in json.loads(r.read())["files"]}

    def get(url, target):
        if target.exists():
            return
        target.parent.mkdir(parents=True, exist_ok=True)
        with request(url) as r:
            t = target.with_name(target.name + ".part")
            with open(t, "wb") as f:
                while b := r.read(1 << 20):
                    f.write(b)
            t.replace(target)
        print(f"rooms: {target.relative_to(out)} {target.stat().st_size / 1e6:.0f} MB", flush=True)

    # Technische Hochschule Koeln: four rooms, omnidirectional responses (CC BY 4.0, zenodo 5031335)
    for n in files(5031335):
        if n.startswith("Omni_ir"):
            get(f"https://zenodo.org/api/records/5031335/files/{n}/content", out / "thk" / n)
    # Politecnico di Milano, HOMULA (CC BY 4.0, zenodo 10479726)
    get("https://zenodo.org/api/records/10479726/files/HOMULA-RIR.zip/content", out / "homula" / "HOMULA-RIR.zip")
    # Multi Room Transition Dataset: offices, workshops, hallways with a lecture hall (CC BY 4.0, zenodo 13341566)
    for n in files(13341566):
        if n in ("offices_zoom_ls_1.sofa", "offices_zoom_ls_3.sofa", "workshops_zoom_ls_1.sofa", "workshops_zoom_ls_3.sofa", "hallways-lecturehall_zoom_ls_1.sofa", "hallways-lecturehall_zoom_ls_3.sofa"):
            get(f"https://zenodo.org/api/records/13341566/files/{n}/content", out / "mrtd" / n)
    # Conference room (CC BY 4.0, zenodo 2593714)
    for n in files(2593714):
        if n.startswith("OmnidirectionalRIRs"):
            get(f"https://zenodo.org/api/records/2593714/files/{urllib.parse.quote(n)}/content", out / "conference" / n)
    # RWTH Aachen, AIR 1.4 (MIT licence in the archive): booth, offices, meeting and lecture rooms, stairs, corridor, bathroom, church
    get("https://www.iks.rwth-aachen.de/fileadmin/user_upload/downloads/forschung/tools-downloads/air_database_release_1_4.zip", out / "air" / "air_database_release_1_4.zip")
    # Aalto, Arni: one room with 55 panels that open and close (CC BY 4.0, zenodo 6985104): some hundred of its 132 000 responses
    target = out / "arni"
    if not (target / "complete").exists():
        target.mkdir(exist_ok=True)
        rng = random.Random(3)
        sizes = files(6985104)
        for n in sorted(k for k in sizes if k.endswith(".zip")):
            f = RangeFile(f"https://zenodo.org/api/records/6985104/files/{n}/content", sizes[n])
            z = zipfile.ZipFile(f)
            names = [i for i in z.infolist() if i.filename.lower().endswith(".wav")]
            for i in rng.sample(names, min(70, len(names))):
                p = target / Path(i.filename).name
                if not p.exists():
                    p.write_bytes(z.read(i))
            print(f"rooms: arni {n}: {len(names)} responses, 70 taken", flush=True)
        (target / "complete").write_text("1")
    print("rooms: complete", flush=True)
