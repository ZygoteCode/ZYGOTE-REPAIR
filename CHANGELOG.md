# Changelog

All notable changes to ZYGOTE REPAIR. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased] - 0.3.0, without its new networks yet

What a listener heard in the published examples and the tables had not shown: a rest of the defect under the voice, and a voice that had suffered. The tables of 0.2 left the first second out and counted what the ear forgives.

### Repair

- **De-Clip**: the network and the model of the voice give one answer together instead of one replacing the other, so that no step is left where repaired samples meet untouched ones. 24 clipped recordings, voted by a model of listeners (1 to 5): 3.83 with 0.2.1, now 4.19, the clean voice 4.24. No latency
  added, the same network. In Live it has a place for a network of its own.
- **De-Hum** finds a hum in a quarter of a second where it stands alone, and under a voice that speaks from the first sample on it needs about one second instead of two to four: both mains frequencies are heard from the first sample on, and a hum is what keeps its phase in all of its lines at once. A hum
  that stands still is learned over ten seconds, one that changes is followed as before. 48 harmonics from the factory instead of 16. On 48 voices with a hum, half of which begin at once: -17 dB between 1 and 1.5 s, -25 dB between 2 and 2.5 s, -27 dB later. Of 140 clips of singers without any hum 3 are
  touched; it had been 10.
- **De-Click** leaves voices alone: 27 instead of 47 repairs a minute in voices without any click, 2 dB less change, and on none of the recordings with clicks less is taken out than before. A tick alone in digital silence, after a gate or an edit, goes as well: it used to stay.
- **De-Crackle**: where many ticks come that nobody can doubt, the weak ones between them count as ticks, most of all in the quiet moments where they are heard. 3.94 becomes 4.28 (clean voice 4.50), 3 dB less crackle in the pauses, and a clean voice changes less than before.
- **Mouth De-Click** has two ways instead of one. A small detector says where a click is; one that stands alone is rebuilt from the voice around it, and those that hang together or hide in the voice go to the network of 0.2, which acts nowhere else any more. On 798 clicks in pauses -16 dB instead of -14, 83 %
  instead of 77 % of them gone; in Live 89 % instead of 83 %. A repair can never be louder than what was there.
- **De-Breath** removes breaths down to the tone of the room and never below it: 7 dB over the room are left on the average instead of 16, without a hole. It takes the breath before the first word, too. Its network has learned that the f, the s or the h a word begins with is no breath: 2 % of them are taken
  for one instead of 8 %. *Remove* with the tone of the room is the factory setting.
- **De-Plosive** is no longer blinded for a quarter of a second by something that goes on.
- Full *Reduction* means everything: nothing of the recording stays under the answer of a network.

### Assistant

- Hears overdriven recordings in which no flat top is left: a high-pass, another rate or an encoder after the damage. It asks the network of De-Clip how much it would change.
- The first second no longer counts in the measurement after the repair.
- Asks the networks of today for everything instead of a part, and proposes to take breaths out down to the tone of the room: what was only lowered stayed as a veil under the voice.

### Sessions

- *Networks* has a third choice, *Version 0.2*. Sessions saved with 0.2.0 and 0.2.1 open with it and give the same samples, bit for bit (270 sessions checked in all qualities at 44.1, 48 and 96 kHz).
- While an earlier version is at work the MODELS tab reads *SOUND OF 0.2* (or 0.1) in a warning colour. Open it and set SOUND OF to *Current* to hear the present networks.
- Seven defaults changed: *Reduction* of De-Noise, De-Wind, De-Reverb, De-Bleed and Mouth De-Click is at its end, which now means everything; De-Hum follows 48 harmonics; De-Breath removes. Presets written before keep the defaults of their time, also where they say nothing (copies of factory
  presets and exported bundles hold only what differs).

## [0.2.1] - 2026-12-24

*Studio* has networks of its own for De-Noise and De-Reverb. *Live* and *Balanced* give the same samples as in 0.2.0.

| Mean gain on the 24 recordings each of 0.2.0: error / PESQ / ESTOI | Balanced | Studio |
|---|---|---|
| De-Noise | +8.9 dB / +1.45 / +0.082 | +9.2 dB / +1.51 / +0.086 |
| De-Reverb, measured rooms | +4.6 dB / +1.23 / +0.116 | +4.7 dB / +1.31 / +0.121 |

- The two networks are twice as deep as those of *Balanced* and look 64 ms ahead.
- They answer every frame twice, each time with other neighbours, and the mean of the two answers counts.
- What it costs: 85 ms of latency with one of them at work instead of 32 ms, 149 ms with both; and 21 % of one core for De-Noise and 27 % for De-Reverb instead of 6 and 11 % (Ryzen 5 3600). *Studio* is for mixing and rendering,
  *Live* for speaking.
- The other modules use the networks of *Balanced* in *Studio*, as before.
- A session that was saved with *Studio* opens with the new networks and their latency. *Balanced* sounds as its De-Noise and De-Reverb did.

## [0.2.0] - 2026-12-24

All networks are new, there are more of them, and Live has its own.

| Mean gain on 24 recordings each, none of them used for training: error / PESQ / ESTOI | 0.1.0 | 0.2.0 |
|---|---|---|
| De-Noise | +7.3 dB / +1.03 / +0.053 | +8.9 dB / +1.45 / +0.082 |
| De-Reverb, measured rooms | +4.1 dB / +1.07 / +0.102 | +4.6 dB / +1.23 / +0.116 |
| De-Wind, recorded wind | +1.2 dB / +0.10 / +0.017 | +7.6 dB / +1.11 / +0.172 |
| De-Plosive | +17.2 dB / +1.28 / +0.024 | +18.0 dB / +1.57 / +0.028 |
| De-Bleed with a side-chain | +13.2 dB / +2.16 / +0.206 | +15.8 dB / +2.31 / +0.218 |
| De-Bleed without one (*Neural*) | +1.8 dB / +0.43 / +0.046 | +3.5 dB / +0.63 / +0.078 |
| De-Clip (0.1.0: *Hybrid*, its best method) | +8.1 dB / +1.63 / +0.075 | +10.2 dB / +1.80 / +0.089 |
| Mouth De-Click | -0.6 dB / +0.26 / -0.001 | +0.7 dB / +0.37 / 0.000 |
| De-Reverb, instruments (*Content: Music*) | 0.0 dB / +0.01 / -0.010 | +0.4 dB / +0.22 / +0.025 |
| **Live:** De-Noise | +3.7 dB / +0.48 / +0.021 | +6.8 dB / +0.99 / +0.058 |
| **Live:** De-Reverb | +2.9 dB / +0.73 / +0.081 | +3.3 dB / +0.89 / +0.094 |
| **Live:** De-Wind, recorded wind | +1.0 dB / +0.13 / +0.014 | +5.4 dB / +0.70 / +0.106 |
| **Live:** De-Plosive | +11.7 dB / +0.82 / +0.018 | +15.0 dB / +1.37 / +0.024 |
| **Live:** De-Bleed with a side-chain | +4.3 dB / +1.25 / +0.136 | +9.7 dB / +1.46 / +0.179 |

### Networks

- Eleven networks, trained in one night on 66 hours of voices in 17 languages, 37 hours of noises, recorded wind, instruments, and measured rooms of seven collections. The clean voices were
  cleaned first: rumble, air bursts of plosives and rooms that they carried had taught the networks of 0.1 to keep them.
- Live has networks of its own, without added latency. Balanced and Studio share the larger ones, which think once for two frames. Two more that look 64 ms ahead were trained for Studio;
  they gained nothing over those of Balanced and stayed out.
- A new structure: two paths, one through time and one through frequency, with the same small recurrent network for every part of the spectrum.
- The filter of a network turns with the voice: it follows the exact frequency of every partial, and knows phases only against each other.
- A network says of every band how much of it passes as it came, so that good recordings stay as they are.
- The networks work as well at 44.1, 88.2, 96, 176.4 and 192 kHz as at 48 kHz: a transform of 960 samples instead of 1024 at 44.1 kHz, bands that keep the bins they were trained with, and no
  ultrasound in what a network hears. Those of 0.1 lose up to 0.8 dB at 44.1 kHz.
- Networks take turns, so that a chain of them needs half the peak load.

### Repair

- De-Clip has a network, and it is the default: it hears the autoregressive reconstruction and the clipped recording, changes only samples that were cut off and never goes below their level.
  Latency 45 ms; *Autoregressive*, the default of 0.1, is still there with 8 ms.
- Mouth De-Click: *Neural Repair*, the default, knows what the voice was like without the click. Latency 32 ms; the small detector (15 ms) is still there.
- De-Wind, De-Plosive and De-Noise work as one family: in a chain each of them hears the recording as it was, and their answers are joined bin by bin. Wind and noise at once: PESQ +1.35 instead of +1.09.
- De-Reverb: a network for instruments with *Content: Music* (Balanced and Studio).
- De-Breath: a larger detector that also finds breaths in rooms. Of 53 real breaths it lowers 38 instead of 30 in measured rooms, and 51 in dry recordings as before; the next word begins untouched.
- De-Noise, De-Reverb, De-Wind, De-Plosive and De-Bleed go deeper by default (40, 30, 36, 40 and 36 dB): the new networks leave the voice alone there.

### Presets and assistant

- 395 presets for 134 situations. All were searched again; on the same recordings they gain +8.7 dB and PESQ +1.02, those of 0.1.0 +7.5 dB and +0.87. New: a band, a guitar, drums or a loudspeaker behind the
  voice, without a side-chain. The strong versions of three wind presets are gone: the normal ones already take all that the module can.
- The assistant proposes De-Wind where there is no wind in 4 of 132 recordings instead of 36, asks for more where the networks can give more, and repairs light noise that it left alone before.
- Seven defects in one recording, seven modules, factory settings: +8.9 dB and PESQ +1.18 instead of +8.0 dB and +0.95.

### Interface

- Models page: one column per quality, and beside the table where a network comes from, what it was trained on and what it was measured to do.

### Sessions of 0.1

- They sound as before, bit for bit: the networks of 0.1 are still part of the plug-in, and sessions and presets that were saved with them use them (*Networks: Version 0.1*, also a switch on the Models page).
  New instances begin with the new ones.

### Fixed

- *Neural* in De-Bleed took a voice in a room for something that leaks in: 17 dB of it. Now it stays as it is.
- De-Noise made recordings with very quiet noise worse (by 5 dB at 45 dB below the voice). Now they gain one.
- Natural breaths beside a voice survive De-Noise: -0.5 dB instead of -10 at noise 35 dB below the voice.
- Laughing, coughing and sighing with nobody speaking passed for noise: two thirds of them were lost, now half.

### Known

- No listening test with a panel yet, and none in commercial hosts.
- At heavy clipping (6 dB) intelligibility gains less than quality does. Mouth De-Click helps half as much in rooms as in dry recordings.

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
