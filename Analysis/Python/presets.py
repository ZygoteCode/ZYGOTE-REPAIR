"""Builds and checks the factory presets.

    python Analysis/Python/presets.py build [part/parts] [name=text] [plain | networks]
                                                                        searches the settings, writes Presets/parts/*.json
                                                                        (only those without, or with modules that have a network;
                                                                        only=3,17: these situations, also where they are there already)
    python Analysis/Python/presets.py measure [part/parts]              the settings stay, their figures are taken again on the same
                                                                        recordings (after new networks); says what got worse
    python Analysis/Python/presets.py join                              Presets/factory.json and docs/validation/preset_results.md

Every preset belongs to a situation: a kind of voice with a kind of damage (zr/situations.py). Its settings are searched on
four recordings of that situation and measured on four others, with other voices, noises and rooms. From the settings that
work best come a gentle and a strong version. A preset that does not help on the second set is not written.

Who decides: until 0.2 it was PESQ, which likes a rest of the noise under the voice, and half of the presets left one that people
heard. Since 0.3 it is an estimate of the vote people would give (NISQA 2.0 and UTMOS, models that learned from listening tests) together with how much
of the voice is lost. They only judge and are no part of this project: ZYREPAIR_EARS names the folder with ears.py; without it PESQ
decides as before. They know spoken voices and do not mind a strong S; for singing, whispering and De-Ess alone PESQ stays."""
import json
import os
import sys
import time
import threading
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np

from zr import metrics as ME, situations as S
from zr.render import ROOT, Job, networks, render, table

FS, SECONDS = 48000, 8.0
OUT = Path(os.environ.get("ZYREPAIR_PRESETS", ROOT / "Presets"))
if EARS := os.environ.get("ZYREPAIR_EARS"):
    sys.path.insert(0, EARS)
    import ears
MODULE = {"clip": "De-Clip", "click": "De-Click", "crackle": "De-Crackle", "hum": "De-Hum", "wind": "De-Wind", "plosive": "De-Plosive", "bleed": "De-Bleed", "noise": "De-Noise", "reverb": "De-Reverb",
          "mouth": "Mouth De-Click", "breath": "De-Breath", "ess": "De-Ess"}
NETS = networks()

# What the search may try for a module when a preset says nothing else: (settings, settings, ...), from careful to deep.
GRID = {
    "noise": [dict(noiseReduction=r) for r in (16, 28, 48)],
    "reverb": [dict(reverbAmount=60, reverbTail=t) for t in (20, 30, 40)],
    "click": [dict(clickSensitivity=s) for s in (30, 40, 50, 60)],
    "crackle": [dict(crackleSensitivity=s, crackleDensity=d) for s, d in ((40, 40), (50, 50), (55, 65), (65, 80))],
    "hum": [dict(humReduction=r, humHarmonics=h) for r, h in ((48, 20), (48, 48), (60, 48))],
    "wind": [dict(windReduction=r) for r in (20, 30, 40)],
    "plosive": [dict(plosiveSensitivity=s) for s in (40, 50, 65)],
    "bleed": [dict(bleedStrength=s, bleedLeakage=l) for s, l in ((60, 20), (60, 40), (75, 40))],
    # Nothing to search: the smacks of these recordings are made by a computer. The middle was set on 183 smacks of real people and on their words, which have to stay.
    "mouth": [dict(mouthSensitivity=50)],
    "breath": [dict(breathMode="Natural", breathReduction=r) for r in (10, 18, 26)] + [dict(breathMode="Remove", breathReduction=18)],
    "ess": [dict(essTarget=t) for t in (-6, -9, -12, -15)],
    "clip": [{}],
}
ENGINE = {"noise": ("noiseMode", ("Voice", "Neural", "Hybrid"), "De-Noise"), "reverb": ("reverbEngine", ("DSP", "Neural", "Hybrid"), "De-Reverb"), "wind": ("windEngine", ("DSP", "Neural", "Hybrid"), "De-Wind"), "plosive": ("plosiveEngine", ("Spectral", "Neural"), "De-Plosive"),
          "bleed": ("bleedModel", ("Reference", "Reference + Neural"), "De-Bleed"), "clip": ("clipMethod", ("Autoregressive", "Hybrid", "Neural"), "De-Clip"), "mouth": ("mouthEngine", ("Neural Repair",), "Mouth De-Click")}
# How the gentle and the strong version follow from the best one.
LESS = {"noiseReduction": 0.4, "reverbAmount": 0.7, "reverbTail": 0.45, "windReduction": 0.5, "breathReduction": 0.6, "bleedLeakage": 0.5, "bleedStrength": 0.8, "humReduction": 0.6, "clipStrength": 0.8, "essRange": 0.65, "plosiveReduction": 0.6, "mouthReduction": 0.4}
MORE = {"noiseReduction": 1.4, "reverbAmount": 1.3, "reverbTail": 1.4, "windReduction": 1.4, "breathReduction": 1.6, "bleedLeakage": 1.45, "bleedStrength": 1.25, "essRange": 1.4}
SHIFT = {"clickSensitivity": (-10, 12), "crackleSensitivity": (-10, 12), "mouthSensitivity": (-12, 15), "plosiveSensitivity": (-12, 15), "essTarget": (2.5, -3), "breathSensitivity": (-10, 12)}

V, N, R, C, B, E, L, D_, W, X = "Voice Restoration", "Noise", "De-Reverb", "Click & Mouth", "Breath", "De-Ess", "De-Clip", "De-Bleed", "Wind & Plosive", "Combined"
# category | name | situation | modules, with fixed settings in brackets | what it is for | limits
LIST = f"""
{V} | Clean Studio Voice | any roomtone=42..50 ess=4 breath=3:-30..-22:8 | noise breath ess | Light polish for a voice that is already good. | Do not expect it to repair anything.
{V} | Noisy Home Recording | any computer=20..28 room=.3..5:5..9 hum=50:36..44 | hum noise reverb | A voice recorded at home beside a computer. | Barking dogs and slamming doors stay.
{V} | Bedroom Recording | any roomtone=26..34 room=.25..4:5..9 mouth=2:-34..-22 | noise reverb mouth | Soft room, soft noise, small mouth sounds. | A room with hard walls needs a De-Reverb preset.
{V} | Laptop Microphone | any fan=18..26 room=.35..6:2..6 band=150..9000 | noise reverb | Thin, roomy and noisy sound of a built-in microphone. | What the microphone did not record cannot come back.
{V} | USB Microphone | any hiss=26..34 roomtone=30..36 plosive=2:-6..2 | noise plosive | Hiss of a cheap converter, a few pops. | Whine with a fixed pitch may need more De-Hum harmonics.
{V} | Dynamic Microphone | dark roomtone=30..38 plosive=3:-3..5 | plosive noise | Close speech with pops and a little preamplifier noise. | Tone is not changed: use an equaliser after it.
{V} | Condenser Microphone | bright roomtone=28..36 mouth=3:-34..-20 ess=6 breath=3:-28..-20:8 | noise mouth breath ess | A detailed microphone shows everything: mouth, breath, S. | Not for noisy rooms.
{V} | Broadcast Voice | close roomtone=34..42 breath=4:-26..-16:12 ess=7 plosive=2:-4..3 | plosive noise breath ess | Tight and even, ready for a compressor. | Meant for one speaker.
{V} | Podcast Voice | any roomtone=26..34 room=.25..4:5..9 breath=3:-26..-18:10 plosive=2:-4..4 | plosive noise reverb breath | The usual small problems of a spoken recording. | For strong noise use the Noise presets.
{V} | Audiobook Voice | any roomtone=32..40 mouth=4:-34..-20 breath=3:-28..-18:12 | noise mouth breath[breathMode=Natural] | Quiet pauses, no clicks, soft breaths over hours. | Keep the same preset for the whole book.
{V} | Streaming Voice | any fan=20..28 typing=26..32 | noise[quality=Live] | Low latency for live speech beside a computer. | Single key strokes stay audible.
{V} | Interview Voice | any roomtone=22..30 room=.35..6:3..7 | noise reverb | Two people in an ordinary room. | Every voice gets the same treatment.
{V} | Telephone Voice | any band=300..3400 hiss=18..26 | noise | Narrow telephone sound with line noise. | The missing highs and lows stay missing.
{V} | Video Call Voice | any fan=18..26 room=.3..55:3..7 band=100..8000 | noise[quality=Live] reverb | Speech from a call, low latency. | Drop-outs of the connection are not filled.
{V} | Outdoor Voice | any outdoor=16..24 | wind noise | Speech in the open with distant traffic and some wind. | A passing motorcycle stays.
{V} | Whisper Recording | whisper roomtone=18..26 | noise | Whispering has no pitch: noise is lowered with care. | Strong reduction would eat the whisper itself.
{V} | Spoken Word | any roomtone=28..36 room=.3..5:4..8 breath=3:-26..-18:8 | noise reverb breath[breathMode=Natural] | Stage and poetry: the room is lowered, not removed. | Breaths stay on purpose.
{V} | Male Voice | male roomtone=26..34 hum=50:32..40 plosive=2:-4..4 | hum plosive noise | Low voices hide hum and pops near their pitch. | A bass voice below 70 Hz: check the low end.
{V} | Female Voice | female roomtone=26..34 ess=7 | noise ess | Higher voices show the S first. | Very dark voices do not need the De-Ess part.
{V} | Bright Voice | bright hiss=28..36 ess=7 mouth=2:-34..-22 | noise mouth ess | Keeps the brightness, lowers what makes it sharp. | Does not darken the voice.
{V} | Dark Voice | dark brown=24..32 room=.3..5:4..8 | noise reverb | Rumble and room under a dark voice. | Does not add brightness.
{V} | Intimate Voice | close soft mouth=5:-32..-18 breath=4:-26..-16:8 roomtone=24..30 | noise mouth breath[breathMode=Natural] | Very close and quiet: mouth sounds and breath in front. | Breaths stay audible on purpose.
{V} | Aggressive Voice | any clip=soft:7 plosive=3:0..7 ess=8 | clip[clipShape=Rounded Peaks,clipMethod=Autoregressive] plosive ess | Loud delivery that overloads the microphone a little. | Heavy clipping needs a De-Clip preset.
{V} | Soft Voice | soft roomtone=16..24 hiss=26..32 | noise | A quiet voice close to the noise. | Raise the level after the repair, not before it.
{V} | Compressed Voice | any aircon=30..36 comp=10 breath=3:-26..-18:10 | noise breath | Compression has pulled noise and breaths up. | The compression itself stays.
{N} | Broadband Hiss | any hiss=16..28 | noise | Steady hiss of preamplifiers and converters. | Very bright voices: lower the reduction.
{N} | Fan Noise | any fan=12..26 | noise | Fans of computers, projectors, rooms. | A rattling fan stays partly audible.
{N} | Air Conditioning | any aircon=12..24 | noise | Low rush with a faint tone. | Switching on and off is followed within a second.
{N} | Computer Noise | any computer=12..24 | noise | Fan, drive whine and a high tone together. | Very loud whine: add De-Hum.
{N} | Street Noise | any street=10..20 | wind noise | Distant traffic with passing cars. | Horns and voices stay.
{N} | Traffic Noise | any traffic=8..18 | wind noise | Low rumble of traffic. | Trucks passing close by are only lowered.
{N} | Room Noise | any roomtone=16..28 | noise | The quiet sound every room has. | Some of it is left so that pauses do not sound dead.
{N} | Static Noise | any static=14..24 | crackle noise | Crackling static with changing level. | Single loud cracks: use De-Click.
{N} | Electrical Noise | any electrical=14..24 hum=50:24..34 | hum noise | Buzz of dimmers and power supplies. | Set 60 Hz where the mains has it.
{N} | Background Crowd | any crowd=8..18 | noise | People talking behind the speaker. | Voices next to the microphone cannot be told from the speaker.
{N} | Outdoor Noise | any outdoor=10..20 | wind noise | Traffic, air and distance. | Birds stay.
{N} | Windy Recording | any wind=2..12 roomtone=26..32 | wind noise | Wind and general noise together. | Gusts that overload the microphone need De-Clip first.
{N} | Hum 50 Hz | any hum=50:14..28 | hum[humMode=50 Hz] | Mains hum in Europe, Asia, Africa, Australia. | Not for 60 Hz countries.
{N} | Hum 60 Hz | any hum=60:14..28 | hum[humMode=60 Hz] | Mains hum in the Americas and parts of Asia. | Not for 50 Hz countries.
{N} | Harmonic Hum | any hum=50:14..26:28 | hum[humMode=Auto] | Buzz with many harmonics. | A bass that plays the same notes loses some of them.
{N} | Radio Interference | any radio=14..24 | hum noise | Whistle and pulses of a transmitter. | A radio programme with speech cannot be separated.
{N} | Recording Noise | any tape=16..28 | noise | Tape noise and noise of old recorders. | Wow and flutter are not corrected.
{N} | High Noise Floor | any white=12..20 | noise | Recorded far too low, then turned up. | Below 10 dB of distance the voice suffers as well.
{N} | Low SNR Recording | any pink=4..12 | noise | Voice and noise almost at the same level. | The voice becomes clearer, not natural.
{N} | Extreme Noise | any street=0..6 white=6..12 | wind noise | Last resort to understand what is said. | Expect artefacts.
{R} | Small Room | any room=.25..4:3..7 roomtone=36..44 | reverb | Short, boxy sound of a small room. | Strong colouration of the walls stays.
{R} | Bedroom | any room=.3..45:3..7 roomtone=34..42 | reverb noise | A furnished room at some distance. | Closer is better than any repair.
{R} | Kitchen | any room=.5..75:1..5 roomtone=32..40 | reverb noise | Hard surfaces, much bright tail. | Fridges: add a Noise preset.
{R} | Bathroom | any room=.7..1.1:0..4 roomtone=36..44 | reverb | Tiles all around. | Its strong resonances are only lowered.
{R} | Hall | any room=1.2..1.8:0..5 roomtone=34..42 | reverb | Long, dense tail. | Speech from the back row stays distant.
{R} | Large Room | any room=.8..1.2:0..5 roomtone=34..42 | reverb | Meeting halls, classrooms. | Loudspeaker echoes stay.
{R} | Studio Room | any room=.2..35:6..10 | reverb | A treated room that is still audible. | Little to do, little done.
{R} | Office | any room=.45..7:2..6 aircon=28..36 | reverb noise | Office with ventilation. | Colleagues stay: see Background Crowd.
{R} | Church | any room=2..3:0..5 roomtone=34..42 | reverb | Very long tail. | Overlapping words stay a little blurred.
{R} | Outdoor Reflections | any room=.4..8:7..11 outdoor=24..30 | reverb wind noise | Walls and houses around the speaker. | A clear single echo is not removed.
{R} | Long Reverb | any room=1.5..2.5:1..6 | reverb | For tails above one and a half seconds. | Too strong for small rooms.
{R} | Early Reflection Control | any room=.3..5:0..4:18 | reverb[reverbEarly=60] | Acts sooner after the direct sound: less box. | The voice becomes drier and thinner.
{R} | Late Tail Reduction | any room=.7..1.3:3..8:70 | reverb[reverbEarly=10] | Keeps the room, lowers only its tail. | Not for boxy sound.
{R} | Dialogue Dereverb | any room=.4..8:1..6 roomtone=30..38 | reverb noise | Film dialogue recorded too far away. | Match the room of the other takes afterwards.
{R} | Vocal Dereverb | sing room=.5..1:3..8 | reverb[reverbMode=Voice] | Sung voice, held notes stay whole. | Reverb added on purpose is removed as well.
{C} | Light Clicks | any click=digital:.6:.15 | click | Few, quiet clicks. | Mouth sounds: see Mouth Clicks.
{C} | Heavy Clicks | any click=digital:3:.7 | click | Many loud clicks. | Damage longer than a few milliseconds is only softened.
{C} | Digital Clicks | any click=digital:2:.4 | click[clickMode=Digital] | Clock errors and bad cuts: single wrong samples. | Drop-outs: see Recording Glitches.
{C} | Vinyl Clicks | any click=vinyl:2.5:.4 crackle=20:.12 | click[clickMode=Vinyl] crackle | Dust and scratches of a record. | Groove noise: add Surface Noise.
{C} | Mouth Clicks | any mouth=4:-34..-18 | mouth | Tongue and lips between the words. | Very dry mouths: see Dry Mouth.
{C} | Lip Smacks | any mouth=3:-26..-14 | mouth[mouthSize=26] | Louder, longer sounds when the mouth opens. | Kisses are left alone.
{C} | Tongue Clicks | any mouth=3:-28..-16 | mouth[mouthSize=12] | Short clicks at the start of words. | T and K are protected.
{C} | Dry Mouth | any mouth=8:-34..-18 | mouth | Dense small clicks through the whole take. | Water helps more.
{C} | Repeated Clicks | any click=vinyl:6:.35 | click | A scratch or a cable that clicks all the time. | A regular tick of a clock needs editing.
{C} | Crackle | any crackle=70:.18 | crackle | Constant small ticks. | Strong single clicks: add De-Click.
{C} | Dense Crackle | any crackle=220:.3 | crackle | Heavy crackle of a worn record. | The highs become a little softer.
{C} | Surface Noise | any crackle=60:.12 tape=20..28 | crackle noise | Crackle and groove noise together. | Rumble: add De-Wind.
{C} | Recording Glitches | any glitch=3 click=digital:1:.4 | click | Short drop-outs and jumps of a digital transfer. | Gaps above 3 ms stay audible.
{C} | Transient Repair | any click=thump:1.5:.5 | click[clickMode=Thump,clickSize=20] | Knocks on the table or the stand. | A drum is also a knock: not for music.
{C} | Extreme Click Repair | any click=vinyl:5:.8 crackle=150:.3 click=vinyl:5:.8 | click crackle | Badly scratched material. | Expect losses in the consonants.
{B} | Natural Breath | any breath=4:-28..-16:7 | breath[breathMode=Natural] | Breaths a little lower, still breathing. | Will not make a voice breathless.
{B} | Soft Breath | any breath=4:-32..-22:7 | breath[breathMode=Natural,breathSensitivity=60] | Quiet breaths that a compressor would raise. | Needs a quiet room.
{B} | Strong Breath | any breath=4:-20..-10:14 | breath[breathMode=Controlled] | Loud, close breaths. | Breaths inside words stay.
{B} | Loud Inhalation | any breath=3:-18..-8:14 | breath[breathMode=Controlled] | Gasps before a phrase. | Snorts and sniffs are only lowered.
{B} | Long Exhalation | any breath=3:-24..-14:14 | breath[breathMode=Controlled,breathMax=2500] | Long breaths out after a phrase. | A voice fading into breath is protected.
{B} | Podcast Breath | any breath=4:-26..-14:12 roomtone=32..38 | breath[breathMode=Natural] noise | Even breaths for conversation. | One setting for all speakers.
{B} | Audiobook Breath | any breath=4:-28..-16:16 roomtone=36..42 | breath[breathMode=Natural] noise | Breaths almost gone, pauses stay natural. | Check whispered passages.
{B} | Singing Breath | sing breath=3:-24..-12:9 | breath[breathMode=Natural] | Breaths of a singer, lowered with the phrase. | Breathy singing is protected.
{B} | Breath Control | any breath=5:-30..-10:12 | breath[breathMode=Controlled] | Brings loud and quiet breaths to one level. | Does not remove them.
{B} | Breath Removal | any breath=4:-28..-12 | breath[breathMode=Remove] | No breaths at all. | Sounds artificial in slow speech.
{E} | Natural Sibilance | any ess=5 | ess | Slightly strong S brought in line. | Dull recordings need no De-Ess.
{E} | Aggressive S | any ess=11 | ess | Piercing S and SH. | A lisp cannot be corrected.
{E} | Bright Female S | female bright ess=8 | ess | High, sharp S above 6 kHz. | Not for low voices.
{E} | Bright Male S | male bright ess=8 | ess | S between 4 and 7 kHz. | Not for high voices.
{E} | Long Sibilance | any ess=8 | ess[essRelease=90] | S that lasts and lasts. | Fast speech: use Short Sibilance.
{E} | Short Sibilance | any ess=8 | ess[essAttack=0.5,essRelease=30] | T, TS and short S. | May soften consonants of quiet voices.
{E} | Singing Sibilance | sing ess=8 | ess | S in sung phrases, held notes stay. | Whistles are not S.
{E} | Podcast De-Ess | close ess=7 roomtone=34..40 | ess noise | Close speech for headphones. | Not for telephone sound.
{E} | Extreme Sibilance | any ess=14 | ess | S far above the voice. | Some sharpness stays, or the words would suffer.
{L} | Soft Clipping | any clip=soft:9 | clip[clipShape=Rounded Peaks,clipMethod=Autoregressive] | Rounded peaks of a tape, a tube or a soft limiter. | The curve is learned from the voice: the first second passes as it is.
{L} | Hard Clipping | any clip=hard:9 | clip | Flat peaks. | Lower the output: the peaks come back.
{L} | ADC Clipping | any clip=adc:7 | clip | Overloaded converter. | Rounded peaks before the converter: Soft Clipping.
{L} | Digital Distortion | any clip=hard:13 | clip | Strong overload in the computer. | Data-reduced files clip in another way.
{L} | Vocal Clipping | sing clip=hard:8 | clip | A singer louder than expected. | Distortion of the microphone itself stays.
{L} | Music Clipping | sing music=8 clip=hard:8 | clip[clipMethod=Hybrid] | A mixture that was recorded too loud. | Loudness of a mastered song is not clipping.
{L} | Extreme Clipping | any clip=hard:18 | clip[clipMethod=Hybrid] | Most peaks are gone. | A guess where nothing was recorded.
{D_} | Drum Bleed | any bleed=drums:4..14 | bleed | Drums in the vocal microphone; side-chain: the drums. | Needs the drum signal in the side-chain.
{D_} | Snare Bleed | any bleed=snare:4..14 | bleed | The snare in another microphone; side-chain: the snare. | Needs the side-chain.
{D_} | Cymbal Bleed | any bleed=cymbals:6..16 | bleed | Cymbals over a voice; side-chain: overheads. | Needs the side-chain.
{D_} | Vocal Bleed | any bleed=voice:6..16 | bleed | Another singer; side-chain: the other microphone. | Needs the side-chain.
{D_} | Guitar Bleed | any bleed=guitar:6..16 | bleed | A guitar in the voice; side-chain: the guitar. | Needs the side-chain.
{D_} | Room Microphone Bleed | any bleed=music:4..12 room=.4..7:3..7 | bleed reverb | The band in a distant microphone, and the room with it. | The side-chain should be a dry mix.
{D_} | Instrument Bleed | any bleed=instrument:6..16 | bleed | Any instrument with a microphone of its own. | Needs the side-chain.
{D_} | Dialogue Bleed | any bleed=voice:8..18 roomtone=32..40 | bleed noise | Two speakers, two microphones. | Use one instance per microphone.
{W} | Light Wind | any wind=14..24 | wind | A breeze at the microphone. | A wind shield is better.
{W} | Heavy Wind | any wind=-4..6 | wind | Wind louder than the voice. | The lowest part of the voice is rebuilt only in part.
{W} | Low-Frequency Wind | any wind=4..14 | wind[windFocus=400] | Rumble only; everything above stays as it is. | Rustling stays.
{W} | Outdoor Dialogue | any wind=8..16 outdoor=18..26 | wind noise | Film dialogue outside. | Cloth noise of a lavalier stays.
{W} | Microphone Wind | any wind=2..12 plosive=2:-3..4 | wind plosive | Breath and wind on an open capsule. | Handling noise: Transient Repair.
{W} | Soft Plosives | any plosive=4:-9..-2 | plosive | Small pops of P and B. | Turning the microphone away is better.
{W} | Heavy Plosives | any plosive=5:2..9 | plosive | Strong blasts. | Blasts that clip need De-Clip first.
{W} | P and B Repair | any plosive=5:-4..5 | plosive | Everyday pops of close speech. | -
{W} | Vocal Pop | sing plosive=3:-2..6 | plosive | Pops of a singer close to the microphone. | Kick drums in the same track are blasts as well.
{W} | Extreme Plosive Repair | close plosive=6:4..11 | plosive | No pop shield, lips at the grille. | The first pitch period of the word may suffer.
{X} | Full Podcast Repair | any fan=22..30 room=.3..5:4..8 breath=3:-24..-16:10 plosive=2:-3..4 mouth=2:-32..-20 ess=6 | plosive noise reverb mouth breath ess | Everything a home podcast needs. | Several small steps, about 70 ms of latency.
{X} | Full Voiceover Repair | close roomtone=26..34 mouth=3:-32..-20 breath=3:-26..-16:12 ess=7 plosive=2:-3..4 | plosive noise mouth breath ess | Clean, close, no distractions. | Choose the take first, then repair it.
{X} | Full Audiobook Repair | any roomtone=28..36 hum=50:36..42 mouth=4:-32..-20 breath=4:-28..-16:14 | hum noise mouth breath | For long recordings with the same problems. | Check every chapter.
{X} | Outdoor Interview Repair | any street=16..24 wind=10..18 plosive=2:-3..4 | wind plosive noise | Street interviews. | The interviewer's voice gets the same treatment.
{X} | Home Studio Repair | any computer=24..32 room=.25..4:5..9 hum=50:34..42 ess=5 | hum noise reverb ess | Computer, room and mains in a small studio. | -
{X} | Professional Dialogue Repair | any roomtone=24..32 room=.4..7:3..7 click=digital:.6:.3 | click noise reverb | Location sound for film. | Leaves some room for the mix.
{X} | Noisy Singing Voice | sing roomtone=20..28 breath=2:-24..-14:8 | noise breath | A good performance in a bad room. | Held notes are protected; very soft ones may lose air.
{X} | Damaged Vocal Recording | any clip=hard:7 click=digital:1.5:.4 roomtone=24..32 | clip click noise | Overload, clicks and noise together. | De-Clip needs the original level: put it first.
{X} | Vintage Voice | any band=150..6000 crackle=60:.15 tape=20..26 | crackle noise | Old records and tapes, character kept. | The narrow sound stays.
{X} | Archival Dialogue | any band=120..7000 tape=14..22 hum=50:26..34 click=vinyl:1.5:.3 | click hum noise | Archives: hum, clicks and noise of the medium. | Keep a copy of the untouched transfer.
{X} | Extreme Restoration | any clip=hard:9 street=8..14 room=.5..9:1..5 click=vinyl:1.5:.4 | clip click noise reverb | When nothing else is left of a moment. | Expect artefacts; listen to the difference.
{D_} | Drums Behind Voice | any bleed=drums:6..14 | bleed[bleedModel=Neural] | Drums that a vocal microphone picked up; no side-chain needed. | With a side-chain the other presets go further.
{D_} | Band Behind Voice | any bleed=music:6..14 | bleed[bleedModel=Neural] | Instruments behind a voice; no side-chain needed. | What sounds as near as the voice stays.
{D_} | Guitar Behind Voice | any bleed=guitar:6..14 | bleed[bleedModel=Neural] | A guitar behind a voice; no side-chain needed. | What sounds as near as the voice stays.
{D_} | Speaker Behind Voice | any bleed=voice:10..18 | bleed[bleedModel=Neural] | A second speaker further away; no side-chain needed. | Two voices at the same distance cannot be told apart.
"""
TEXT = {"": "", " - Gentle": " Gentle version: takes away less, changes less.", " - Strong": " Strong version: goes deeper, at the price of more risk.",
        " - Low Latency": " Low latency version: 6 ms.", " - Best Quality": " Best quality version: hears more of the surroundings, more latency."}


def parse():
    out = []
    for line in LIST.strip().splitlines():
        c, name, situation, chain, text, limits = (p.strip() for p in line.split(" | "))
        fixed, modules = {}, []
        for token in __import__("re").findall(r"\w+(?:\[[^\]]*\])?", chain):
            m, _, extra = token.partition("[")
            modules.append(m)
            for kv in extra.rstrip("]").split(","):
                if "=" in kv:
                    k, _, v = kv.partition("=")
                    try:
                        fixed[k] = float(v)
                    except ValueError:
                        fixed[k] = v
        out.append(dict(category=c, name=name, situation=situation, modules=modules, fixed=fixed, text=text, limits="" if limits == "-" else limits))
    return out


def score(a):
    """Error, PESQ and ESTOI against the recording as it came, and how much of the voice is lost (dB). Nothing is skipped: the first second is heard, too.
    The last entry: whether PESQ is wanted, which takes most of the time."""
    m, t, y = (np.asarray(v, np.float64) for v in a[:3])
    e = lambda v: 10 * np.log10(np.sum((v * np.dot(v, t) / (np.dot(v, v) + 1e-12) - t) ** 2) + 1e-12)
    try:
        q = ME.pesq_wb(t, y, FS) - ME.pesq_wb(t, m, FS) if a[3] else float("nan")
    except Exception:
        q = float("nan")
    return e(m) - e(y), q, ME.estoi(t, y, FS) - ME.estoi(t, m, FS), ears.lost(t, m, y) if EARS else 0.0


def worth(r, spoken=True):
    """One number for a set of recordings: the vote (or PESQ), intelligibility, error, what is lost of the voice, and a penalty for the worst one."""
    quality = r[:, 4] if spoken and np.isfinite(r[:, 4]).all() else r[:, 1]
    return float(np.nanmean(quality) + 3 * np.nanmean(r[:, 2]) + 0.06 * np.nanmean(r[:, 0]) - 0.1 * np.nanmean(r[:, 3]) + 0.02 * min(0.0, float(np.nanmin(r[:, 0]))))


class Bench:
    def __init__(self, pool, ranges, threads):
        self.pool, self.ranges, self.threads = pool, ranges, threads
        self.labels = {r["id"]: r["labels"] for r in ranges}
        self.limits = {r["id"]: (r["min"], r["max"], r["default"]) for r in ranges}
        self.judges, self.turn = ears.Judges() if EARS else None, threading.Lock()

    def number(self, k, v):
        return self.labels[k].index(v) if isinstance(v, str) else v

    def vote(self, x):
        with self.turn:
            v = self.judges(x)
        return (v["quality"] + v["utmos"]) / 2

    def run(self, settings, scenes, came, pesq=True):
        """settings: list of dicts; returns [setting][scene](error, pesq, estoi, voice lost, vote; all but the fourth against the recording as it came), the vote of the recordings as they came (came: kept from one call to the next), and the reports."""
        jobs = [Job(m, sets={k: self.number(k, v) for k, v in s.items()}, nets=NETS, side=side, report=True) for s in settings for m, _, side in scenes]
        out = render(jobs, self.threads)
        r = np.array(list(self.pool.map(score, [(scenes[i % len(scenes)][0], scenes[i % len(scenes)][1], y, pesq) for i, (y, _) in enumerate(out)], chunksize=2)), float)
        for m, _, _ in scenes if EARS else []:
            if id(m) not in came:
                came[id(m)] = self.vote(m)
        before = [came.get(id(m), np.nan) for m, _, _ in scenes]
        votes = [self.vote(y) - before[i % len(scenes)] if EARS else np.nan for i, (y, _) in enumerate(out)]
        return np.column_stack([r, votes]).reshape(len(settings), len(scenes), 5), float(np.mean(before)), [out[i * len(scenes)][1] for i in range(len(settings))]


# From careful to nearly everything: the gentle version is the first of these that is not worse than the best one by more than a fifth of a vote and loses less of the voice. A fixed share of
# the best amount left a rest that people hear: 31 of 114 gentle presets were worse than those of 0.2.1.
GENTLE = (0.35, 0.5, 0.65, 0.8)
# Less than this repairs nothing. (dB; no more than the best amount, of course.)
LEAST = {"noiseReduction": 12, "reverbTail": 12, "windReduction": 14, "bleedLeakage": 12, "breathReduction": 8, "mouthReduction": 14, "plosiveReduction": 16}


def build(p, bench, seed, known=None):
    """known: the best settings of an earlier search, to look for the other versions alone."""
    scenes = list(bench.pool.map(_scene, [(p["situation"], seed + 13 * i) for i in range(8)]))
    search, check = scenes[:4], scenes[4:]
    votes = {}
    spoken = is_spoken(p)
    base = {**{m + "On": 1 for m in p["modules"]}, **p["fixed"]}
    # The usual middle first, then one module after the other: its amounts, then its engine.
    for m in p["modules"]:
        base.update({k: v for k, v in GRID[m][len(GRID[m]) // 2 - (len(GRID[m]) > 3)].items() if k not in p["fixed"]})
    for m in p["modules"] if known is None else []:
        options = [dict(base, **{k: v for k, v in g.items() if k not in p["fixed"]}) for g in GRID[m]]
        if m in ENGINE and ENGINE[m][0] not in p["fixed"]:
            modes = ENGINE[m][1] if ENGINE[m][2] in NETS else ENGINE[m][1][:1]
            # Without a network a deep reduction eats the voice: the signal processing is only asked for the least.
            options = [dict(o, **{ENGINE[m][0]: mode}) for mode in modes for o in (options[:1] if len(modes) > 1 and m in ("noise", "reverb", "wind") and mode == modes[0] else options)]
        options = [o for i, o in enumerate(options) if o not in options[:i]]
        if len(options) > 1:
            r, _, _ = bench.run(options, search, votes, pesq=not (EARS and spoken))
            base = options[int(np.argmax([worth(q, spoken) for q in r]))]
        else:
            base = options[0]
    base = dict(known) if known is not None else base
    if base.get("breathMode") == "Remove":
        base.pop("breathReduction", None)  # has no effect there

    def version(scale, side, share=None):
        s = dict(base)
        scale = scale if share is None else {k: min(0.95, share + 0.25) if k in ("reverbAmount", "bleedStrength", "clipStrength") else share for k in scale}
        for k, v in base.items():
            if k in p["fixed"] or isinstance(v, str):
                continue
            if k in scale:
                v = max(v * scale[k], min(v, LEAST.get(k, 0.0)))
            elif k in SHIFT:
                v = v + SHIFT[k][side]
            else:
                continue
            lo, hi, _ = bench.limits[k]
            s[k] = round(float(min(hi, max(lo, v))), 1)
        for m in p["modules"]:
            for k, f in scale.items():  # amounts the search did not touch
                if k in bench.limits and k.startswith(m) and k not in s and m in ("ess", "mouth", "plosive"):
                    lo, hi, d = bench.limits[k]
                    s[k] = round(float(min(hi, max(lo, d * f))), 1)
        return s

    versions = [("", base), (" - Gentle", version(LESS, 0)), (" - Strong", version(MORE, 1))]
    amounts = [k for k in base if k in LESS and k not in p["fixed"]] + [k for k in ("plosiveReduction", "mouthReduction") if k[:5] in "".join(p["modules"])]
    if EARS and spoken and amounts:
        tries = [version(LESS, 0, share) for share in GENTLE]
        r, _, _ = bench.run([base, *tries], search, votes, pesq=False)
        best = float(np.mean(r[0][:, 4]))
        versions[1] = (" - Gentle", next((s for s, q in zip(tries, r[1:]) if np.mean(q[:, 4]) > best - 0.2), tries[-1]))
    if base.get("breathMode") == "Remove" and "breathMode" not in p["fixed"]:
        versions[1][1].update(breathMode="Natural", breathReduction=14)
    if p["modules"] == ["clip"] and base.get("clipShape") == "Rounded Peaks":
        versions[1:] = [(" - Gentle", dict(base, clipSeverity=25)), (" - Strong", dict(base, clipSeverity=75))]
    elif p["modules"] == ["clip"]:  # rebuilt or not rebuilt: what differs is how much of the surroundings is used
        versions[1:] = [(" - Low Latency", dict(base, clipMethod="Autoregressive", clipLookahead="Short")), (" - Best Quality", dict(base, clipMethod="Neural" if base.get("clipMethod") == "Neural" else "Hybrid", clipLookahead="Long"))]
    elif p["modules"] == ["hum"]:
        versions[1:] = [(" - Gentle", dict(base, humReduction=24)), (" - Strong", dict(base, humReduction=60, humHarmonics=48))]
    # Where the best is everything already there is nothing stronger, but there is something that hears more: the networks of Studio.
    deep = any(base.get(ENGINE[m][0]) in ("Neural", "Hybrid") for m in ("noise", "reverb", "wind") if m in p["modules"]) and "quality" not in base
    if deep and versions[2][0] == " - Strong" and all(versions[2][1].get(k) == base.get(k) for k in set(versions[2][1]) | set(base)):
        versions[2] = (" - Best Quality", dict(base, quality="Studio"))
    return figures(p, versions, spoken, *bench.run([v for _, v in versions], check, votes))


def figures(p, versions, spoken, r, came, reports):
    """What a preset file holds of the settings of one situation (versions: suffix of the name, settings; the first one is the best) and of their measures (Bench.run)."""
    base, best, out = versions[0][1], worth(r[0], spoken), []
    for (suffix, s), q, rep in zip(versions, r, reports):
        e, pq, es, lost, vote = (float(np.nanmean(q[:, k])) if np.isfinite(q[:, k]).any() else float("nan") for k in range(5))
        judged = spoken and np.isfinite(vote)
        helps = (e > 0.2 or pq > 0.03 or (judged and vote > 0.05)) and es > -0.06 and not (judged and vote < -0.05) and (suffix in ("", " - Gentle", " - Low Latency") or worth(q, spoken) > best - 0.6)
        if p["modules"] == ["mouth"] and judged:  # readers smack their lips, too, and those smacks go as well: the distance from their clean recording grows, and says nothing
            helps = es > -0.06 and vote > -0.05
        if suffix == " - Best Quality" and p["modules"] != ["clip"]:
            helps = helps and worth(q, spoken) > best
        same = suffix and (all(s.get(k) == base.get(k) for k in set(s) | set(base)) or np.allclose(q, r[0], atol=1e-3, equal_nan=True))  # other numbers, the same sound
        out.append(dict(name=p["name"] + suffix, category=p["category"], description=p["text"] + TEXT[suffix],
                        limitations=p["limits"], situation=p["situation"], modules=[MODULE[m] for m in p["modules"]], parameters=s, error=round(e, 2), pesq=round(pq, 3), estoi=round(es, 3), worst=round(float(np.nanmin(q[:, 0])), 2),
                        lost=round(lost, 2), vote=[round(came, 2), round(came + vote, 2)] if judged else None,
                        latencyMs=round(1000 * rep["latency"] / FS, 1), load=round(100 * rep["load"], 1), helps=bool(helps), same=bool(same)))
    return out


def is_spoken(p):
    """An S that is too strong costs no votes (4.47 of 5, as much as the clean voice): De-Ess alone is judged by PESQ, like singing and whispering, which the judges do not know."""
    return not {"sing", "whisper"} & set(p["situation"].split()) and p["modules"] != ["ess"]


def measured(p, bench, seed, rows):
    """The settings of `rows` once more on the four recordings they were measured on."""
    scenes = list(bench.pool.map(_scene, [(p["situation"], seed + 13 * i) for i in range(4, 8)]))
    return figures(p, [(q["name"][len(p["name"]):], q["parameters"]) for q in rows], is_spoken(p), *bench.run([q["parameters"] for q in rows], scenes, {}))


def compared(before, now):
    """What a second look says about settings that stayed as they were: a line for each that got worse."""
    out = []
    for a, b in zip(before, now):
        if not a["helps"] or a["same"]:
            continue
        why = []
        if a["vote"] and b["vote"] and b["vote"][1] < a["vote"][1] - 0.05:
            why.append(f"vote {a['vote'][1]:.2f} -> {b['vote'][1]:.2f}")
        if not b["vote"] and b["pesq"] < a["pesq"] - 0.05:
            why.append(f"PESQ {a['pesq']:+.2f} -> {b['pesq']:+.2f}")
        if b["error"] < a["error"] - 0.5:
            why.append(f"error {a['error']:+.1f} -> {b['error']:+.1f} dB")
        if b["lost"] > a["lost"] + 0.2:
            why.append(f"voice lost {a['lost']:.2f} -> {b['lost']:.2f} dB")
        if not b["helps"]:
            why.append("no help any more")
        if why:
            out.append(f"{b['name']}: {', '.join(why)}")
    return out


def _scene(a):
    return S.make(a[0], a[1], SECONDS)


def main():
    if sys.argv[1] == "join":
        return join()
    part, parts, name, kind, ready, again, only, look = 0, 1, None, None, None, None, None, sys.argv[1] == "measure"
    for a in sys.argv[2:]:
        if a.startswith("name="):
            name = a[5:].lower()
        elif a in ("plain", "networks"):
            kind = a
        elif a.startswith("nets="):  # only situations whose networks are among these: nets=noise,reverb
            ready = set(a[5:].split(","))
        elif a.startswith("again="):  # numbers of situations whose best settings stay: their other versions are looked for again
            again = {int(v) for v in a[6:].split(",")}
        elif a.startswith("only="):
            only = {int(v) for v in a[5:].split(",")}
        elif "/" in a:
            part, parts = (int(v) for v in a.split("/"))
    (OUT / "parts").mkdir(parents=True, exist_ok=True)
    todo = [(i, p) for i, p in enumerate(parse()) if (name is None or name in p["name"].lower()) and i % parts == part and (only is None or i in only)
            and (kind is None or any(m in ENGINE for m in p["modules"]) == (kind == "networks"))
            and (ready is None or set() < {m for m in p["modules"] if m in ENGINE} <= ready)]
    with ProcessPoolExecutor(int(os.environ.get("ZYREPAIR_WORKERS", "3"))) as pool:
        bench = Bench(pool, table(), int(os.environ.get("ZYREPAIR_THREADS", "3")))

        def one(a):
            i, p = a
            file = OUT / "parts" / f"{i:03d}.json"
            t0 = time.time()
            if look:
                if file.exists():
                    before = json.loads(file.read_text())
                    r = measured(p, bench, 5000 + 211 * i, before)
                    file.write_text(json.dumps(r, indent=1))
                    print(f"{i:3d} {p['name']:28s} " + " | ".join(f"{a['vote'][1]:.2f} -> {b['vote'][1]:.2f}" if a["vote"] and b["vote"] else f"PESQ {a['pesq']:+.2f} -> {b['pesq']:+.2f}" for a, b in zip(before, r)) + "".join(f"\n    WORSE {v}" for v in compared(before, r)), flush=True)
                return
            if file.exists() and name is None and again is None and only is None or again is not None and i not in again:
                return
            r = build(p, bench, 5000 + 211 * i, json.loads(file.read_text())[0]["parameters"] if again and file.exists() else None)
            file.write_text(json.dumps(r, indent=1))
            print(f"{i:3d} {p['name']:28s} " + " | ".join((f"{q['vote'][0]:.2f} -> {q['vote'][1]:.2f} " if q["vote"] else "") + f"{q['error']:+5.1f} dB {q['pesq']:+.2f}{'' if q['helps'] else ' NO HELP'}{' same' if q['same'] else ''}" for q in r) + f"  {time.time() - t0:.0f} s", flush=True)

        # Two at a time: while the judges listen to one the engine works on the other.
        with ThreadPoolExecutor(int(os.environ.get("ZYREPAIR_SITUATIONS", "2"))) as two:
            list(two.map(one, todo))


def join():
    """All presets that help into one bundle, and the figures into a document."""
    rows, presets, left = [], [], []
    for f in sorted((OUT / "parts").glob("*.json")):
        for q in json.loads(f.read_text()):
            if not q["helps"] or q["same"]:
                left.append(q["name"])
                continue
            rows.append(q)
            heard = f"estimated vote of listeners {q['vote'][0]:.1f} before, {q['vote'][1]:.1f} after (of 5), " if q.get("vote") else f"quality (PESQ) {q['pesq']:+.2f}, "
            heard += "smacks of the readers themselves gone as well" if q["modules"] == ["Mouth De-Click"] else f"{abs(q['error']):.1f} dB {'closer to' if q['error'] >= 0 else 'further from'} the clean voice"
            presets.append({"schema": "zygote-repair-preset", "schemaVersion": 3, "name": q["name"], "category": q["category"], "description": q["description"], "intendedSource": q["situation"],
                            "expectedBehavior": f"On four recordings of this kind that were not used to find the settings: {heard}. Latency {q['latencyMs']:.0f} ms at 48 kHz.",
                            "limitations": q["limitations"], "author": "ZYGOTE REPAIR", "version": "1.0.0", "parameters": q["parameters"]})
    (OUT / "factory.json").write_text(json.dumps({"schema": "zygote-repair-bundle", "schemaVersion": 1, "presets": presets}, indent=1), encoding="utf-8")
    d = ["# Preset di fabbrica: misure", "", f"{len(presets)} preset. Per ogni situazione le impostazioni sono cercate su quattro registrazioni e misurate su altre quattro, con voci, rumori e stanze diversi",
         "(`Analysis/Python/presets.py`). Voto: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS, modelli che hanno imparato da prove d'ascolto; conoscono solo il parlato). Errore: quanto si",
         "riduce la distanza dalla voce pulita (dB, positivo è meglio); PESQ ed ESTOI: variazione rispetto all'ingresso; voce persa: attenuazione media dove la voce è forte. Fino alla 0.2 decideva PESQ, a cui piace un resto di rumore sotto la voce.",
         "Sono misure automatiche: dicono che un preset fa il suo lavoro, non che suoni bene a tutti. Un preset che non aiuta non viene scritto.",
         "Il carico di ogni modulo sta in [module_results](module_results.md): quello dei preset si misurava mentre il computer faceva altro.", ""]
    for c in dict.fromkeys(r["category"] for r in rows):
        d += [f"## {c}", "", "| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |", "|---|---|---|---|---|---|---|---|"]
        d += [f"| {r['name']} | {', '.join(r['modules'])} | {'%.2f → %.2f' % tuple(r['vote']) if r.get('vote') else '-'} | {r['error']:+.1f} ({r['worst']:+.1f}) | {r['pesq']:+.2f} | {r['estoi']:+.3f} | {r.get('lost', 0):.1f} | {r['latencyMs']:.0f} |" for r in rows if r["category"] == c] + [""]
    (ROOT / "docs" / "validation" / "preset_results.md").write_text("\n".join(d), encoding="utf-8")
    print(f"{len(presets)} presets written, {len(left)} left out: {', '.join(left)}")


if __name__ == "__main__":
    main()
