# Zyda: the sibilance engine of ZYGOTE DEESS

Copied from [ZYGOTE DEESS](https://github.com/ZygoteCode/ZYGOTE-DEESS) 0.5.0, commit `e8f2109` (same author, AGPL-3.0). Only the
include paths differ; the test "The sibilance engine gives the output of ZYGOTE DEESS" compares both, sample by sample.

Z-DEESS uses it for two of its functions:

- **Leveler** gives every sibilant one gain, so that all of them reach the chosen level against the voice.
- **Adaptive** is the threshold engine with its consonant protection.

Both rely on a small network (28 inputs, 16 hidden units, 6 classes) trained by that project on real speech. The mathematics is
described in the `docs` folder of ZYGOTE DEESS. Changes belong there first; then the files are copied again.
