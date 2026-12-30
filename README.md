# ZYGOTE REPAIR

**Restore What Matters. Preserve What Makes It Real.**

Audio restoration in **one VST3 plug-in**: twelve repair modules that share one analysis, one spectral transform and one
latency budget, eighteen neural networks trained for this project, and an assistant that measures a recording and explains what
it proposes. C++20, JUCE, free software (AGPL-3.0). Windows 10/11 x64.

![Overview](docs/images/overview.png)

## Twelve modules

| Module | What it does | Engines |
|---|---|---|
| **De-Noise** | steady and changing noise | statistical, neural, hybrid |
| **De-Reverb** | the tail of a room, and as loud afterwards as before; a network of its own for music | linear prediction with a bank of room models, neural, hybrid |
| **De-Wind** | moving air, low rumble, and the noise around it | neural, level times shape of the turbulence, hybrid |
| **De-Plosive** | blasts of P, B and T | neural, bank of burst shapes, four-band filter (lowest latency) |
| **De-Bleed** | other sources in the microphone | a filter behind the side-chain, and a network that hears the side-chain, too, and takes what no filter can; neural, learned spectra or blind gate without a side-chain |
| **De-Clip** | overloaded peaks; finds the level by itself | smooth, autoregressive, sparse, hybrid, neural |
| **De-Click** | clicks, scratches, knocks | standard, digital, vinyl, thump |
| **De-Crackle** | dense ticks | vinyl, voice, music |
| **De-Hum** | mains hum with up to 48 harmonics, tracked | zero latency |
| **Mouth De-Click** | tongue and lips | two small networks: a click is rebuilt from the voice around it, a whole smack goes down to the level of the room |
| **De-Breath** | natural, controlled, remove | small network decides where |
| **De-Ess** | six functions; two are the complete engine of ZYGOTE DEESS, with three ways to hear an S: a network without latency, one that hears each S to its end, and rules | leveler, adaptive, wide, split, spectral, hybrid |

Every module can be switched, soloed, bypassed, mixed, reordered, moved into one of two parallel lanes, and played as *only what
it takes away*.

## Repair assistant

Play some seconds and press ANALYSE. The assistant goes through the recording one kind of defect after the other, each measured by
the detector of its own module after the earlier ones have been repaired. It proposes a chain, says why, runs that chain on a copy
and shows what is left of every defect, the latency and the measured load. Nothing changes before you press APPLY; the settings
from before wait in the other A/B slot. It knows a whisper, and it notices when the two sides of a stereo file are two recordings (two people, two
microphones): every module then works on each side by itself. Where nobody speaks or sings it measures as for music and leaves out the modules
that listen for a mouth.

![Assistant](docs/images/assistant.png)

## Networks and signal processing, side by side

Eighteen networks work in the plug-in, all of them trained from scratch for this project on one RTX 2060, with openly licensed data only: 66 hours of voices in 17 languages (LibriVox, VCTK, TSP, AISHELL-3, VocalSet), singers who scream (EMVD) and singers without their band
(URSing), the laughs and sighs of more than two hundred people (EmoGator, FSD50K), 37 hours of noises (FSD50K, the CC0 Freesound part of the DNS Challenge), four hours of wind at the microphones of telephones, instruments and songs (Free Music Archive), and 66 measured rooms.
They run on the processor, inside the common spectral transform: no graphics card, no other program, no internet. Smaller ones find breaths, clicks and smacks of the mouth - two of them have learned from people whose breaths and smacks somebody had marked by hand (HCRC Map Task Corpus) - and sibilants.

- **Nothing stays under the voice.** The networks of 0.2 were first in the usual measures, and people heard a rest of the defect under the words. The measures were to blame: PESQ likes that rest. Since 0.3 it is no part of the training;
  a network is asked for a voice without a veil and without flutter, and how much of the voice it may lose is a condition that no gain can buy.
- **Networks for every quality.** Those of *Live* add no latency. *Balanced* has larger ones, which look 11 ms ahead. *Studio* has its own for De-Noise, De-Reverb and De-Wind, twice as deep: they look 64 ms ahead and hear the lows in lines
  12 Hz apart. The other modules use those of *Balanced* there.
- **A filter that turns with the voice.** Below 6 kHz a network gives every bin a short filter over five frames. The filter follows the exact frequency of every partial by itself, so the network only has to say how much
  of each frame it wants.
- **Good is left alone.** A network says of every band how much of it passes as it came.
- **One family.** Gusts, bursts of breath and noise are alike, and De-Wind, De-Plosive and De-Noise know each other's. In a chain the next one hears what the one before has left, and lets pass what is good already: together they take
  next to no more of a voice than one of them alone.
- **Neural** lets the network decide alone. It is the default of De-Noise, De-Wind, De-Plosive and De-Clip.
- **Hybrid** keeps the signal processing beside it, answering the same frame. What is neither a voice nor steady noise (laughter, effects,
  music) is lowered less.
- In **De-Reverb** the two work one on top of the other, by default: a linear prediction takes out what follows from the past, with its phase, and
  the network cleans what no prediction reaches. Neither gets as far alone.
- With **Content: Music** De-Reverb uses a network that knows instruments (not in Live); in the other modules the signal processing works in their place, and the panel says so.
- **An update never changes a finished project.** Sessions saved with 0.1, 0.2 or 0.3 open with the networks and rules of that version, sample for sample, and the MODELS tab says so (*SOUND OF 0.3*). Set SOUND OF to *Current* there to hear the present ones.

A network takes away what it has never heard. So whispering, breathing, two people at once, robot voices and overdriven microphones were built
into the training, and are [checked separately](docs/validation/voice_results.md).

The MODELS view shows where every network comes from and what it was measured to do. A model is used only after its checksum, its structure and
its own test frames have been verified on your computer.

![Models](docs/images/models.png)

What listeners would say, estimated: the mean of two published models that learned from listening tests (NISQA 2.0 and UTMOS; they only judge here and are no part of the plug-in). Voices, noises, wind and rooms the networks never heard,
factory settings:

| Vote from 1 to 5 | Recordings | As recorded | 0.3.0 *Balanced* | *Live* | *Balanced* | *Studio* | Clean voice |
|---|---|---|---|---|---|---|---|
| De-Noise | 48 | 2.52 | 3.66 | 3.42 | **3.67** | 3.74 | 3.99 |
| De-Reverb, measured rooms | 72 | 2.25 | 2.99 | 2.58 | **3.03** | 3.15 | 3.77 |
| De-Reverb, nine rooms no network has ever heard | 24 | 1.93 | 2.83 | 2.38 | **2.90** | 3.00 | 3.77 |
| De-Wind, recorded and computed wind | 48 | 2.64 | 3.62 | 3.26 | **3.67** | 3.74 | 4.09 |
| De-Wind, telephones outdoors | 24 | 1.87 | 2.52 | 2.37 | **2.96** | 3.14 | 4.07 |
| De-Bleed with a side-chain | 24 | 2.38 | 3.47 | 3.21 | **3.64** | 3.64 | 4.07 |
| De-Clip | 24 | 2.53 | 3.96 | 3.88 | **3.96** | 3.96 | 4.07 |
| De-Plosive | 24 | 3.52 | 4.05 | 3.95 | **4.05** | 4.05 | 4.07 |

A clean recording has votes of its own: readers at home have a room and a noise floor, and a repaired voice can end above them.

The older measures, *Balanced*. Error: how much closer to the clean voice; PESQ (quality, 1 to 4.6) and ESTOI (intelligibility, 0 to 1):

| Error / PESQ / ESTOI | 0.3.0 | 0.4.0 |
|---|---|---|
| De-Noise | +9.0 dB / +0.86 / +0.071 | +9.0 dB / +0.84 / +0.071 |
| De-Reverb, measured rooms | +7.1 dB / +0.98 / +0.165 | +7.3 dB / +1.03 / +0.171 |
| De-Reverb, nine rooms no network has ever heard | +9.4 dB / +0.85 / +0.228 | +9.8 dB / +0.89 / +0.235 |
| De-Wind, recorded and computed wind | +13.7 dB / +1.01 / +0.109 | +13.9 dB / +1.05 / +0.113 |
| De-Wind, telephones outdoors | +7.3 dB / +0.32 / +0.119 | +11.1 dB / +0.57 / +0.152 |
| De-Bleed with a side-chain | +7.7 dB / +1.42 / +0.173 | +10.0 dB / +1.59 / +0.193 |
| De-Clip | +11.0 dB / +1.68 / +0.086 | +11.0 dB / +1.68 / +0.086 |
| De-Plosive | +23.3 dB / +1.88 / +0.028 | +23.3 dB / +1.90 / +0.028 |

PESQ likes a rest of the defect under the voice, so it is no part of the training and does not decide; the votes, the words that can be understood and the voice that is lost do. For De-Reverb the reference is the voice in a room that dies within 50 ms.
Where a network of 0.4 lies between those of 0.3 and the ones trained after it, and why: [training](docs/machine_learning/training_strategy.md) (in Italian).

On real people, marked by hand and never heard in training:

| *Balanced* | 0.3.0 | 0.4.0 |
|---|---|---|
| 557 lip smacks, lowered by 10 dB or more | 27 % | **79 %** |
| 109 breaths, lowered by 6 dB or more | 51 % | **74 %** |
| what is left of a breath over the tone of the room | 15 dB | **9 dB** |
| bleed left behind the side-chain filter, take with silence in front | 0 dB: nothing taken out | **-27 dB** |

All modules: [module results](docs/validation/module_results.md). Several defects in one recording: [combinations](docs/validation/combination_results.md).

![Spectrogram with the defects that were found](docs/images/spectrogram.png)

## What is different

- **Shared look-ahead.** The voice analysis runs once, on the input. A module that comes after a delay reads it ahead of its own
  signal and pays for look-ahead only once.
- **Fused spectral modules.** Neighbouring spectral modules work inside the same transform: four of them cost the latency of one.
- **Impulse repair as estimation.** Under a click the signal is still there with something added. De-Click estimates the
  disturbance and takes it off instead of guessing the samples; and it knows the release of a P, T or K from a click.
- **Two reconstructions check each other.** Hybrid De-Clip rebuilds the peaks twice, with nothing in common but the known samples. Where
  the two disagree they are wrong, and that much is taken out.
- **Wind is a level times a shape.** Below 60 Hz there is no voice, so the level of a gust is always heard there; the shape of its
  spectrum hardly changes, and an unsteady problem becomes a steady one.
- **Real files.** Hardly any recording that needs repair comes straight from a converter. De-Clip finds a clipping level that resampling or an
  encoder has blurred; De-Click and De-Crackle work at the rate a call or an old file really has. Takes are cut, faded and gated before they get here: no module learns anything from silence, or from the dither of a silent track.
- **Untouched means untouched.** Impulse and voice-event modules return the input bit for bit wherever they find nothing.
- **Nothing is hidden.** Latency is reported to the host and shown per module; figures in the interface are measured, not drawn.

## Latency

| At 48 kHz | Live | Balanced | Studio |
|---|---|---|---|
| De-Noise, De-Reverb, De-Wind, De-Plosive and De-Bleed together, signal processing alone | 5.3 ms | 21.3 ms | 42.7 ms |
| the same modules with one network at work | 5.3 ms | 32 ms | 32 ms; De-Noise, De-Reverb or De-Wind 85 ms |
| every further network | 0 | +10.7 ms | +10.7 ms; De-Noise, De-Reverb or De-Wind +64 ms |
| De-Click / De-Crackle | 3.4 / 2.6 ms | 7.7 / 4.6 ms | 9.7 / 4.6 ms |
| De-Clip, with its network / Autoregressive | 13.3 / 8 ms | 45 / 8 ms | 45 / 8 ms |
| De-Ess, with *Neural* or *Classic* / *Studio* | 5 / 166 ms | 5 / 166 ms | 5 / 166 ms |
| Mouth De-Click | 14 ms | 24 ms | 24 ms |
| De-Breath alone (less after other modules, whose delay it uses) | 0 | 51 ms | 126 ms |
| De-Hum | 0 | 0 | 0 |

The Hybrid method of De-Clip needs a tenth of a second. The exact figure of the present chain stands in the status line and is reported to the host.

## Presets

379 factory presets for 134 situations in ten categories. Each belongs to a situation with recordings of its own: its settings were searched on
some of them and checked on others with different voices, noises and rooms, by the same estimate of what listeners would say
([figures](docs/validation/preset_results.md)). A preset that did not help was not written.

## Installing

1. Download the ZIP of the [latest release](https://github.com/ZygoteCode/ZYGOTE-REPAIR/releases/latest).
2. Copy the whole `ZYGOTE REPAIR.vst3` folder to `C:\Program Files\Common Files\VST3\` (needs administrator rights).
3. Rescan the plug-ins of your host.

The binaries are not code-signed. No Visual C++ redistributable is needed. Mono, stereo, mono to stereo; 44.1 to 192 kHz; optional
side-chain for De-Bleed.

## Limits

- What was not recorded cannot come back. Where a repair is a guess, the documentation says so.
- The figures are automatic measures on speech with known damage. They do not replace listening, and no listening test with a panel
  has been made yet. Voices, noises, wind and the rooms of De-Reverb
  were recordings, and so were the smacks, the breaths and the guitars that bleed; plosives came from two models of turbulence.
- The networks know voices. For music choose *Content: Music*: noise, hum, clicks, crackle and clipping are repaired without them. De-Wind,
  De-Plosive and De-Breath listen for a voice and would take a kick drum for wind; taking a room away from music gains little (+0.4 dB, PESQ +0.22; the network of 0.2).
- *Neural* in De-Bleed, for work without a side-chain, keeps the voice in front and takes what sounds behind it, with the network of 0.2: the new one is better only where it hears the side-chain. Two voices at the same distance cannot be told apart
  without one.
- Very loud babble and a second voice that should go are cases where a network can be wrong: compare with *Hybrid*.
- Smacks and breaths *under* a word stay: only what stands alone or in front of a word is lowered. One in five of the real smacks between words is not found, or not lowered by 10 dB.
- In strong gusts of wind, and in bare rooms at a distance, the voice becomes clear, not natural. In *Live*, with 5 ms, less is possible than in *Balanced*.
- The models that estimate the votes know spoken voices. What they say about a preset for singing would mean nothing, so those are judged by the older measures.
- Windows VST3 only.

## Building

Visual Studio 2022 or later with the C++ workload, CMake 3.25 or later, Ninja.

```powershell
scripts/fetch_dependencies.ps1
scripts/build.ps1
```

The signal-processing library alone, with its tests and the offline renderer, needs no JUCE:

```powershell
cmake -S . -B build/dsp -G Ninja -DCMAKE_BUILD_TYPE=Release -DZYGOTE_BUILD_PLUGIN=OFF
cmake --build build/dsp
build/dsp/Tests/zyrepair_tests.exe
```

The training environment in `ML/` is separate and never part of the plug-in. Datasets are downloaded only on an explicit command and are
not redistributed.

## Documentation

Mathematics of every module: [docs/mathematics](docs/mathematics/dsp_formulation.md). Architecture:
[core](docs/architecture/zcore_architecture.md), [coordination](docs/architecture/module_coordination.md),
[routing](docs/architecture/routing_engine.md), [real time](docs/architecture/realtime_engine.md),
[inference](docs/architecture/neural_inference.md). Networks: [training](docs/machine_learning/training_strategy.md),
[export](docs/machine_learning/onnx_pipeline.md), [data and licences](docs/datasets/dataset_registry.md). Validation:
[method](docs/validation/benchmark_strategy.md), [modules](docs/validation/module_results.md),
[combinations](docs/validation/combination_results.md), [assistant](docs/validation/assistant_results.md), [unusual voices](docs/validation/voice_results.md),
[presets](docs/validation/preset_results.md), [listening tests](docs/validation/listening_tests.md). The documents are in Italian.

## Licence

GNU Affero General Public License v3.0 or later ([LICENSE](LICENSE)). Third-party components:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The trained weights are part of the project and carry the same licence; the sources of
their training data are listed in the MODELS view and in the dataset registry.
