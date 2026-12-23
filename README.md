# ZYGOTE REPAIR

**Restore What Matters. Preserve What Makes It Real.**

Audio restoration in **one VST3 plug-in**: twelve repair modules that share one analysis, one spectral transform and one
latency budget, four neural networks trained for this project, and an assistant that measures a recording and explains what
it proposes. C++20, JUCE, free software (AGPL-3.0). Windows 10/11 x64.

![Overview](docs/images/overview.png)

## Twelve modules

| Module | What it does | Engines |
|---|---|---|
| **De-Noise** | steady and changing noise | statistical, neural, hybrid |
| **De-Reverb** | the tail of a room | linear prediction with a bank of room models, neural, hybrid |
| **De-Wind** | moving air, low rumble | neural, level times shape of the turbulence, hybrid |
| **De-Plosive** | blasts of P, B and T | neural, bank of burst shapes, four-band filter (lowest latency) |
| **De-Bleed** | other sources in the microphone | side-chain reference with a network that cleans the rest; neural, learned spectra or blind gate without a side-chain |
| **De-Clip** | overloaded peaks; finds the level by itself | smooth, autoregressive, sparse, hybrid |
| **De-Click** | clicks, scratches, knocks | standard, digital, vinyl, thump |
| **De-Crackle** | dense ticks | vinyl, voice, music |
| **De-Hum** | mains hum with up to 48 harmonics, tracked | zero latency |
| **Mouth De-Click** | tongue and lips | small network decides where, the repair is signal processing |
| **De-Breath** | natural, controlled, remove | small network decides where |
| **De-Ess** | six functions; two are the complete engine of ZYGOTE DEESS | leveler, adaptive, wide, split, spectral, hybrid |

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

Four networks of 1.5 million weights each were trained from scratch on one RTX 2060 in one night, with openly licensed data only (VCTK, TSP,
VocalSet, the CC0 Freesound part of the DNS Challenge, MOTUS rooms). They run on the processor, inside the common spectral transform,
with 8-bit weights and integer sums: no graphics card, no other program, no internet.

- **Neural** lets the network decide alone. It is the default of De-Noise, De-Wind and De-Plosive.
- **Hybrid** keeps the signal processing beside it, answering the same frame. What is neither a voice nor steady noise (laughter, effects,
  music) is lowered less.
- In **De-Reverb** the two work one on top of the other, by default: a linear prediction takes out what follows from the past, with its phase, and
  the network cleans what no prediction reaches. Neither gets as far alone.
- In **Live** quality both always work together: a network alone would come 8 ms late for the beginning of a sound.
- With **Content: Music** or *Mixed* the signal processing works in their place, and the panel says so. The networks know voices, spoken and sung.

A network takes away what it has never heard. So whispering, breathing, two people at once, robot voices and overdriven microphones were built
into the training, and are [checked separately](docs/validation/voice_results.md).

The MODELS view shows where every network comes from and what it was measured to do. A model is used only after its checksum, its structure and
its own test frames have been verified on your computer.

Mean gain with voices, noises and rooms the networks never heard (24 noisy recordings; 14 in seven measured rooms; 20 with wind or plosives; 16 and 20 with another source):

| | Signal processing alone | With the network (default) |
|---|---|---|
| De-Noise: error / PESQ / ESTOI | +5.4 dB / +0.60 / +0.017 | +7.9 dB / +1.02 / +0.064 |
| De-Reverb: error / PESQ / ESTOI | +2.8 dB / +0.66 / +0.072 | +3.8 dB / +1.11 / +0.105 |
| De-Wind with De-Plosive: error / PESQ / ESTOI | +9.6 dB / +0.52 / +0.002 | +15.6 dB / +1.30 / +0.049 |
| De-Bleed with a side-chain: error / PESQ / ESTOI | +17.4 dB / +2.34 / +0.275 | +18.2 dB / +2.63 / +0.275 |
| De-Bleed without one (*Neural*, not the default) | -0.1 dB / -0.03 / -0.030 | +7.2 dB / +0.92 / +0.104 |

All modules, with latency and load: [module results](docs/validation/module_results.md). Seven defects in one recording, seven modules, factory settings:
+8.0 dB, PESQ +0.95 ([combinations](docs/validation/combination_results.md)).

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
  encoder has blurred; De-Click and De-Crackle work at the rate a call or an old file really has; silence, cuts, offsets, very low levels and empty
  channels do not lead any module astray.
- **Untouched means untouched.** Impulse and voice-event modules return the input bit for bit wherever they find nothing.
- **Nothing is hidden.** Latency is reported to the host and shown per module; figures in the interface are measured, not drawn.

## Latency

| At 48 kHz | Live | Balanced | Studio |
|---|---|---|---|
| De-Noise, De-Reverb, De-Wind, De-Plosive and De-Bleed together, signal processing alone | 5.3 ms | 21.3 ms | 42.7 ms |
| the same modules with one network at work | 5.3 ms | 32 ms | 32 ms |
| every further network | 0 | +10.7 ms | +10.7 ms |
| De-Click / De-Crackle | 3.4 / 2.6 ms | 7.7 / 4.6 ms | 9.7 / 4.6 ms |
| De-Clip / De-Ess | 8 / 5 ms | 8 / 5 ms | 8 / 5 ms |
| Mouth De-Click | 10.7 ms | 15.3 ms | 22.7 ms |
| De-Breath alone (less after other modules, whose delay it uses) | 0 | 51 ms | 126 ms |
| De-Hum | 0 | 0 | 0 |

The Hybrid engine of De-Clip needs a tenth of a second. The exact figure of the present chain stands in the status line and is reported to the host.

## Presets

386 factory presets for 130 situations in ten categories. Each belongs to a situation with recordings of its own: its settings were searched on
some of them and checked on others with different voices, noises and rooms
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
  has been made yet. Voices, noises and the rooms of De-Reverb
  were recordings; wind and plosives came from two models of turbulence, the instruments that bleed from a generator.
- The networks know voices. For music choose *Content: Music*: noise, hum, clicks, crackle and clipping are repaired without them. De-Wind,
  De-Plosive and De-Breath listen for a voice and would take a kick drum for wind; taking a hall away from music hardly works.
- *Neural* in De-Bleed is for a close and dry voice. To that network a voice in a room or on a telephone is another source; with a side-chain it
  acts only where something really leaks.
- Very loud babble, a second voice that should go, and sounds like laughter are cases where a network can be wrong: compare with *Hybrid*.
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
