# ZYGOTE REPAIR

**Restore What Matters. Preserve What Makes It Real.**

An audio restoration suite in **one VST3 plug-in**: twelve repair modules that share one analysis, one
spectral transform and one latency budget. C++20, JUCE, free software (AGPL-3.0).

> **Status: in development, no release yet.** The engine, the VST3 shell and the signal processing of all twelve
> modules work and are tested; the neural modes and the interface are being built. This page describes what
> exists; planned parts are marked as planned.

## Modules

| Module | State |
|---|---|
| De-Noise | working (statistical engine; neural mode planned) |
| De-Click | working (digital, vinyl and thump modes) |
| De-Crackle | working |
| De-Hum | working |
| De-Plosive | working |
| Mouth De-Click | working (neural detector planned) |
| De-Breath | working: natural, controlled, remove (neural detector planned) |
| De-Ess | working: wide, split, spectral, hybrid |
| De-Clip | working: smooth, autoregressive, sparse, hybrid; finds the clipping level by itself |
| De-Wind | working (neural mode planned) |
| De-Bleed | working: side-chain reference, learned profile, blind gate |
| De-Reverb | working, being tuned: linear prediction, bank of room models, stereo ambience (neural mode planned) |

Every module can be switched, soloed, listened to (what it removes), reordered, mixed and placed in one of two
parallel lanes.

## What is different

- **Shared look-ahead.** The voice analysis runs once, on the input of the engine. A module that comes after a
  delay reads the shared analysis ahead of its own signal and pays for look-ahead only once.
- **Fused spectral modules.** Neighbouring spectral modules (noise, reverb, bleed, wind) work inside the *same*
  short-time transform: four modules cost the latency of one.
- **Impulse repair as estimation.** Under a click the signal is still there, with something added. De-Click
  estimates the size of the disturbance and takes it off, instead of throwing the samples away and guessing them;
  the limits of the damaged region are the ones that maximise the exact likelihood of the model.
- **Noise estimation with a finite memory.** The noise floor is read inside short pauses of dense speech, where
  recursive averages still hear the voice.
- **Untouched means untouched.** De-Click, De-Plosive, De-Ess, De-Breath and Mouth De-Click return the input bit for
  bit (delayed by their latency) wherever they find nothing to repair.
- **Nothing is hidden.** Latency is reported to the host and shown per module; every module can play only what it
  removes.

## Building

Windows 10/11 x64, Visual Studio 2022 (or later) with the C++ workload, CMake 3.25 or later, Ninja.

```powershell
scripts/fetch_dependencies.ps1
cmake -S . -B build/dsp -G Ninja -DCMAKE_BUILD_TYPE=Release -DZYGOTE_BUILD_PLUGIN=OFF
cmake --build build/dsp
build/dsp/Tests/zyrepair_tests.exe
```

The machine-learning lab in `ML/` is a separate Python environment. It is not part of the plug-in; datasets are
downloaded only on an explicit command and are never redistributed (`ML/datasets/registry.json` lists source,
licence and use of each).

## Licence

GNU AGPL-3.0, see [LICENSE](LICENSE). Third-party components: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
VST is a registered trademark of Steinberg Media Technologies GmbH.
