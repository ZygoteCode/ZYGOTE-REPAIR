# Models

The networks inside the plug-in. Each `.zrn` file is embedded when the plug-in is built; without the files the build works and the
modules use their signal processing alone.

| File | Module | Task |
|---|---|---|
| `noise.zrn` | De-Noise | voice out of noise |
| `reverb.zrn` | De-Reverb | direct sound out of a room |
| `wind.zrn` | De-Wind, De-Plosive | voice out of wind and bursts of breath |
| `bleed.zrn` | De-Bleed | voice out of another source |

All of them were trained from scratch by this project (`ML/`), on data whose licences allow it
([dataset registry](../docs/datasets/dataset_registry.md)); no weights of anyone else are used. Licence: AGPL-3.0, like the
plug-in. Architecture, inputs and losses: [training strategy](../docs/machine_learning/training_strategy.md).

A file holds a description (id, version, data, training time, measured result), the weights as 8-bit integers, forty frames with the
expected answers, and a checksum. The plug-in repeats the forty frames before it uses a network, and refuses the file with a reason if
the answers differ. Files of your own go into `%APPDATA%\ZygoteCode\ZYGOTE REPAIR\Models` through the Models view, which can also
go back to the built-in version.
