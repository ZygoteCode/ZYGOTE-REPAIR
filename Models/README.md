# Models

The networks inside the plug-in. Each `.zrn` file is embedded when the plug-in is built; without the files the build works and the
modules use their signal processing alone. `ZYGOTE_MODELS_DIR` (CMake) takes them from another folder.

| Files | Module | Task |
|---|---|---|
| `noise-live`, `noise-balanced`, `noise-studio` | De-Noise | voice out of noise |
| `reverb-live`, `reverb-balanced`, `reverb-studio` | De-Reverb | direct sound out of a room, from the recording and from what the linear prediction made of it |
| `music-balanced` | De-Reverb with *Content: Music* | the same for instruments |
| `wind-live`, `wind-balanced` | De-Wind, De-Plosive | voice out of wind and bursts of breath |
| `bleed-live`, `bleed-balanced` | De-Bleed | voice out of another source |
| `clip-balanced` | De-Clip | what was cut off, from the clipped recording and from the autoregressive solution |
| `mouth-balanced` | Mouth De-Click | voice without the sounds of tongue and lips |
| `noise`, `reverb`, `wind`, `bleed` | the same modules | the networks of version 0.1, for sessions that were made with them |

A quality without a network of its own uses the one of Balanced. All of them were trained from scratch by this project (`ML/`), on data whose
licences allow it ([dataset registry](../docs/datasets/dataset_registry.md)); no weights of anyone else are used. Licence: AGPL-3.0, like the
plug-in. Architecture, inputs and losses: [training strategy](../docs/machine_learning/training_strategy.md).

A file holds a description (id, version, data, training time, measured result), the weights (16-bit floats; 8-bit integers in version 0.1), some
frames with the expected answers, and a checksum. The plug-in repeats those frames before it uses a network, and refuses the file with a reason if
the answers differ. Files of your own go into `%APPDATA%\ZygoteCode\ZYGOTE REPAIR\Models` through the Models view, which can also
go back to the built-in version.
