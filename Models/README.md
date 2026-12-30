# Models

The networks inside the plug-in. Each `.zrn` file is embedded when the plug-in is built; without the files the build works and the
modules use their signal processing alone. `ZYGOTE_MODELS_DIR` (CMake) takes them from another folder.

| Files | Module | Task |
|---|---|---|
| `noise-live`, `noise-balanced`, `noise-studio` | De-Noise | voice out of noise |
| `reverb-live`, `reverb-balanced`, `reverb-studio` | De-Reverb | direct sound out of a room, from the recording and from what the linear prediction made of it |
| `music-balanced` | De-Reverb with *Content: Music* | the same for instruments |
| `wind-live`, `wind-balanced`, `wind-studio` | De-Wind | voice out of wind and the noise around it |
| `wind-live-0.2`, `wind-balanced-0.2` | De-Plosive | voice out of bursts of breath; the noise around them stays |
| `bleed-live`, `bleed-balanced` | De-Bleed with a side-chain | voice out of another source, from what the filter behind the side-chain has left; it hears the side-chain, and what the filter took out, as well |
| `bleed-live-0.2`, `bleed-balanced-0.2` | De-Bleed without a side-chain (*Neural*) | the voice in front out of what sounds behind it |
| `clip-live`, `clip-balanced` | De-Clip | what was cut off or bent, from the clipped recording and from the autoregressive solution |
| `mouth-balanced` | Mouth De-Click, sessions of 0.2 and 0.3 | voice without the sounds of tongue and lips, where clicks hang together or hide in the voice; since 0.4 two small networks inside the module do the work |
| `*-0.2`, `*-0.3` | the same modules | what that version had and a later one has replaced, for sessions that were made with it |
| `noise`, `reverb`, `wind`, `bleed` | the same modules | the networks of version 0.1, for sessions that were made with them |

A quality without a network of its own uses the one of Balanced. The first four letters of a file are its generation: `ZRN4` is new in 0.4, `ZRN3` in 0.3; `music-balanced` is that of 0.2. The best network of a task stays until another one beats it on
recordings neither of them has learned from. Where the description says `mixed`, the weights lie between those of the network of 0.3 and of the one that went on from there: one network, the same load, and it has kept more of what both of them knew
([why](../docs/machine_learning/training_strategy.md), in Italian). All of them were trained from scratch by this project (`ML/`), on data whose licences allow it ([dataset registry](../docs/datasets/dataset_registry.md)); no weights of anyone else are used. Licence: AGPL-3.0, like the
plug-in. Architecture, inputs and losses: [training strategy](../docs/machine_learning/training_strategy.md).

A file holds a description (id, version, data, training time, measured result), the weights (16-bit floats; 8-bit integers in version 0.1), some
frames with the expected answers, and a checksum. The plug-in repeats those frames before it uses a network, and refuses the file with a reason if
the answers differ. Files of your own go into `%APPDATA%\ZygoteCode\ZYGOTE REPAIR\Models` through the Models view, which can also
go back to the built-in version.
