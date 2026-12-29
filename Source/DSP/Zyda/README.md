# Zyda: the sibilance engine of ZYGOTE DEESS

Copied from [ZYGOTE DEESS](https://github.com/ZygoteCode/ZYGOTE-DEESS) 0.6.0, commit `28631dc` (same author, AGPL-3.0). Only the
include paths differ; the test "The sibilance engine gives the output of ZYGOTE DEESS" compares both, sample by sample.

Z-DEESS uses it for two of its functions:

- **Leveler** gives every sibilant one gain, so that all of them reach the chosen level against the voice.
- **Adaptive** is the threshold engine with its consonant protection.

Three detectors can stand behind both:

- **Classic**, the small network (28 inputs, 16 hidden units, 6 classes) of versions 0.1 to 0.3. Its output is that of 0.5.0, bit for bit.
- **Neural** (`Engine/ZNSE`, `LiveNet.cpp`): a network that says within milliseconds that a sibilant has begun and how loud all of it will be.
- **Studio** (`StudioNet.cpp`): a larger one that hears every sibilant to its end, 0.17 s of latency.

All of them were trained by that project on real speech: on the band levels of PTDB-TUG (ODbL 1.0), VocalSet and CSTR VCTK (CC BY 4.0), the TSP Speech Database (BSD style), LibriVox readings
(public domain) and noises under CC0. The mathematics is described in the `docs` folder of ZYGOTE DEESS. Changes belong there first; then the files are copied again.
