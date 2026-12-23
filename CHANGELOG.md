# Changelog

All notable changes to ZYGOTE REPAIR. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow
[Semantic Versioning](https://semver.org/).

## [0.1.0] - 2026-12-23

First release.

### Repair

- Twelve modules in one VST3: De-Noise, De-Reverb, De-Wind, De-Plosive, De-Bleed, De-Clip, De-Click, De-Crackle, De-Hum, Mouth De-Click,
  De-Breath, De-Ess. Each with its own switch, bypass, solo, mix, gains, channel mode (linked, dual mono, mid/side) and three ways to
  listen: the repair, what it takes away, what it looks at.
- One voice analysis and one spectral transform for all of them: neighbouring spectral modules add no latency to each other (a network adds 10.7 ms outside Live).
- Free order, two parallel lanes, splits (full signal, bands, mid/side, left/right).
- Three qualities: Live (5.3 ms for all spectral modules together), Balanced, Studio. The latency is reported to the host.
- Side-chain input for De-Bleed. The function "Leveler" of De-Ess is the complete engine of ZYGOTE DEESS.
- 44.1 to 192 kHz, mono and stereo. Digital silence, very quiet recordings, a constant offset and recordings on one side of a stereo
  track are handled like any other.
- Calls, old files and anything that went through an encoder or a resampler: De-Clip finds a clipping level that a filter has blurred, De-Click and
  De-Crackle work at the rate the recording really has.

### Networks

- Four networks of 1.5 million weights, trained from scratch for this plug-in on openly licensed data: noise, reverberation, wind with plosives, bleed. They run
  on the processor, inside the common transform, and never wait for a graphics card.
- Defaults follow the measurements: the network alone in De-Noise, De-Wind and De-Plosive; prediction and network one on top of the other in De-Reverb; reference first, then the
  network where something leaks, in De-Bleed. The signal processing can be chosen everywhere, and works by itself with *Content: Music* or *Mixed*.
- Models view: origin, licence, training data, measured result and checksum of every network; own files can be installed and removed.
  Damaged or foreign files are refused.

### Assistant

- Measures a recording defect by defect, proposes a chain with reasons, tries it on a copy and shows what is left. Nothing changes without
  a click; the settings from before stay in the other A/B slot.
- Recognises whispering, drums without a voice, and two separate recordings on the two sides of a stereo file.

### Interface and presets

- Overview with waveform, defect marks and spectrum, spectrogram, routing, performance, assistant and models; undo, A/B, delta, gain match.
- 386 factory presets for 130 situations. Each was tuned on some recordings and checked on others; one that did not help was left out.

### Known limits

- All figures are automatic measures. No listening test with a panel has been made yet; a blind listening kit is part of the source tree.
- Tested in its own bench host, not yet in every DAW. The binaries are not code-signed.
- Windows 10/11 x64, VST3 only.
