# Changelog

All notable changes to ZYGOTE REPAIR. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow
[Semantic Versioning](https://semver.org/).

## [0.4.0] - 2026-12-30

Version 0.3 had been measured on defects made by a computer. This one was measured on real ones: lip smacks and breaths that other people had marked by hand, gusts at the microphones of telephones, singers beside their own guitar, forty-three more
rooms. Two modules that had looked finished turned out to miss most of what they were made for, and a third did nothing at all on a track that had been edited.

What listeners would say, estimated: the mean of two published models that learned from listening tests (NISQA 2.0 and UTMOS; they only judge here and are no part of the plug-in). Voices, noises, wind and rooms no network has ever heard, factory settings:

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

### On real people

Two detectors were trained on 48 people who talk to each other (HCRC Map Task Corpus) and measured on others.

| | 0.3.0 | *Balanced* | *Live* |
|---|---|---|---|
| **Mouth De-Click**: 557 lip smacks, lowered by 10 dB or more | 27 % | **79 %** | 74 % (0.3: 2 %) |
| words touched, per minute | 97 | **19** | 20 |
| **De-Breath**: 109 breaths, lowered by 6 dB or more | 51 % | **74 %** | 49 % (0.3: 29 %) |
| what is left of a breath over the room (23 dB before) | 15 dB | **9 dB** | 15 dB (0.3: 19) |
| beginnings of words lowered by 6 dB | 8.6 % | **5.1 %** | 3.9 % (0.3: 7.5) |

### Edited takes

Every test so far had used recordings that begin with the voice and never stop. Tracks are not like that: there is silence in front, pieces are cut out, a gate has closed the pauses. What was wrong with that is fixed:

- **De-Bleed took nothing out any more** once the recording had been silent while the side-chain played on. The filter had learned that nothing arrives, with the certainty of silence, and needed minutes to forget it. Six scenes, what is left of the bleed behind ten seconds of silence, behind a cut, behind a gate:
  0.0 dB, 0.0 dB and 0.0 dB in 0.3; now −27, −25 and −9 dB, and −27 dB where nothing was cut.
- De-Bleed does not believe its filter before it has heard enough. In the first half second it explained everything, the voice as well: the error of 24 whole recordings is 1.7 dB lower, and a voice beside which nothing leaks is touched 19 dB less.
- **Quiet noise in front of a take** (a silent track is never quite silent: the dither of its file lies at −96 dBFS) was taken for the tone of the room. For all of the take that followed De-Wind then erred by up to 6 dB more, De-Noise by up to 5. A take now begins where it begins: what was learned from the faint noise in front of it is forgotten. Behind louder noise the new networks have learned what to do.
- De-Breath takes silence between the words for what it is: 60 % instead of 51 % of the breaths in a gated track go down by 10 dB.
- A long pause of the side-chain does not make De-Bleed forget the way of the sound. Two microphones in one file may be cut and gated each for itself.
- **A voice on one side of a stereo track lost 6 dB in De-Bleed** without its network (*Reference*, *Learned Profile*, *Blind Gate*): the empty side closed its gain, and the closed gain counted half. A side with nothing in it has no say any more.
- **Behind a gate Mouth De-Click finds the smacks, too**: 72 of 100 instead of 27 go down by 10 dB in a gated take (*Live* 63 instead of 2), to silence, because there is no room around them.

### Repair

- **Mouth De-Click** finds whole smacks. A click lasts a millisecond and can be rebuilt; a real smack lasts 74 ms, has two or three bursts and runs into the breath behind it. A second small network says when the lips smack and until when, and as long as they do every band goes down to
  the level the room has when nobody makes a sound, no further. The large network leaves the module, and 8 ms of latency with it: 24 ms instead of 32. *Live* has the same detector now.
- **De-Breath** has learned from people whose breaths somebody marked by hand. It knows that breathing out may be nearly as loud as the voice, and it measures a breath above 300 Hz, where it is heard: the rumble of a room can be as strong as a breath that stands 20 dB over all the rest, and then nothing
  seemed to be there to take away. *Studio* leaves 4 dB over the room.
- **De-Bleed**: the network works directly on what the filter behind the side-chain leaves, and hears two things more: how loud the side-chain is, and what the filter has taken out. The gain between the two is gone; it cost half of the voice that was lost. *Leakage Reduction* is 40 dB from the factory, which means everything. Without a side-chain
  (*Neural*) the module keeps the network of 0.2: the present one was made to hear the side-chain, and without it understands less of a voice (88 recordings: ESTOI 0.867 against 0.882).
- **De-Reverb** has a new control, *Keep Level*, on from the factory: without its room a voice two metres away comes out 5 dB quieter, and now it stays as loud as it came. (In *Dual Mono* each of two microphones for itself.)
- **De-Ess** has the engine of ZYGOTE DEESS 0.6 with a new control, *Detector*. *Neural* knows within milliseconds how loud the whole S will be, so its beginning is treated like the rest, without more latency. *Studio* hears every S to its end (0.17 s). *Classic* is what there was.

### Networks

Eleven of them are new, trained in one night on one RTX 2060. Recordings neither the old nor the new network has ever heard, 0.3.0 → 0.4.0:

| | Recordings | *Live* | *Balanced* | *Studio* | Voice that could be heard and is gone, *Balanced* |
|---|---|---|---|---|---|
| **De-Bleed**, side-chain | 24 | 3.02 → **3.21** | 3.47 → **3.64** | as *Balanced* | 0.38 → **0.13 dB** |
| **De-Wind** | 72 | 2.83 → **2.96** | 3.25 → **3.43** | 3.40 → **3.54** | 0.21 → 0.28 dB |
| **De-Reverb** | 96 | 2.44 → **2.53** | 2.95 → **2.99** | 3.06 → **3.11** | 0.90 → **0.84 dB** |
| **De-Noise** | 48 | 3.42 → 3.42 | 3.66 → 3.67 | 3.74 → 3.74 | 0.45 → **0.43 dB** |

Whoever chooses among candidates by an exam looks a little better in it than he is. So 24 more recordings of each kind were made after the choice and used once, and they say the same: *Balanced*, De-Bleed 3.37 → 3.57, De-Wind 2.64 → 2.99, De-Reverb 2.83 → 2.86, De-Noise 3.47 → 3.46.

- **De-Bleed** on real bleed: 18 singers beside their own guitar, its pick-up in the side-chain: 2.48 as recorded, 3.17 with 0.3, 3.37 now (*Live* 2.93 → 3.12).
- **De-Wind** has heard wind at the microphones of telephones. There 0.3 took out little of it (left: -8 dB, now -14 dB in *Balanced*; -5.6 and -10.4 dB in *Live*), and the votes went from 2.52 to 2.96 and from 2.08 to 2.37. In *Live* the price is 0.11 dB more of the voice, and strong gusts are no better there than before.
- **De-Noise** has not become better, only a little more careful with the voice (*Live*: 0.96 → 0.82 dB). It had the same data as before, and has learned what is in them.
- **Half old, half new.** A network that goes on from the weights of an earlier one learns what is new and gives away a little of what it knew. The mean of both weights keeps both, and it is still one network with the same load. For each of them the share was chosen by a rule that had been written down before
  the figures were seen: the best vote among those that take no more of the voice that could be heard, leave the words as easy to understand and make more recordings better than worse. Three did not pass it and were chosen by hand - De-Wind in *Live* and *Balanced*, De-Noise in *Live* -
  for reasons that are [written down](docs/machine_learning/training_strategy.md) (in Italian).
- **Together they take less of the voice.** De-Wind, De-Plosive and De-Noise in one chain used to hear the same recording, and the smaller answer counted, bin by bin: wherever one of them had taken voice for noise it was gone. Now the next one hears what the one before has left. Seven kinds of recordings with wind and noise,
  both modules on: 0.33 dB of the voice that could be heard goes instead of 0.54, the words stay as easy to understand (ESTOI 0.905 and 0.903), and so do the votes (3.80 and 3.82).

### Assistant

- Counts smacks and clicks of the mouth with the detectors of today, and one that is in both channels of a stereo file once. Everybody smacks a little: it proposes to take them out only where there are clearly more than people make who talk to each other (3 of 20 clean voices).

### Opening

- The plug-in reads its networks when a session needs them, not when it opens. More than half of the files inside are for sessions of earlier versions; until 0.3 the first instance in a host read and checked all of them before it opened, and they stayed in memory as long as
  there was one. On a Ryzen 5 3600 that took 0.59 s; now it takes 0.12 s, and 18 networks are in memory instead of 27.

### Sessions and presets

- Sessions saved with 0.3 open with the networks and rules of 0.3, sample for sample (*SOUND OF 0.3* on the MODELS tab). Those of 0.1 and 0.2 stay what they are.
- Presets of earlier versions mean what they meant: where they say nothing about the new controls, those stand as they worked then.
- 379 factory presets for 134 situations. All were measured again on the recordings they had been checked with, and 47 have other settings now. Against those of 0.3: 73 better by more than 0.05, 11 worse, *Room Microphone Bleed* most of all; 0.27 dB less of the voice is lost in the mean.
  Eight are gone because they were no better than the ones beside them, six of them *Strong* ones of De-Bleed: with *Leakage Reduction* at its end there is nothing stronger.

### Data

- New, all under licences that allow it ([registry](docs/datasets/dataset_registry.md)): people who talk (HCRC Map Task Corpus), 27 singers who scream and growl (EMVD), 65 songs without their band (URSing), 1000 songs of the Free Music Archive as bleed, 4.4 hours of recorded wind instead of 1.4, 43 more measured rooms.
- Rooms are drawn by the room, not by the response: until 0.3 a stairway and a corridor were 156 of 370, and all baths and kitchens together 8.
- Nine whole rooms, 193 recordings of wind, eight people and eleven singers were kept out of every training, for the figures above.

### Not better yet

- One real smack in five is not found, or not lowered by 10 dB, and what the mouth does under a word stays. Now and then the breath of a T at the end of a word is taken for a smack. In *Live* half of the breaths stay: 5 ms are not enough to tell one from an h.
- Behind a gate De-Bleed knows the way of the bleed from the words alone: 9 dB instead of 27.
- The side-chain should hold the band alone. With the singer in it, 10 dB below the band, 9 dB of the bleed go instead of 27; as loud as the band, none. The voice itself stays.
- Far from the microphone in a bare room, and in strong gusts, a voice becomes clear, not natural.
- A band that leaks into a microphone in a room, with De-Bleed and De-Reverb together: the vote is 2.76 where 0.3 had 2.88 (16 scenes). Half as much of the voice is lost (0.45 dB instead of 0.86), and more of the band stays.
- No panel has listened to it yet. The votes are estimates of two models that learned from listening tests.

## [0.3.0] - 2026-12-28

Whoever listened to the examples of 0.2 heard what its tables had not shown: a rest of the defect under the voice, and a voice that had suffered. The tables were right about what they measured and wrong about what matters.
So the question to the networks is another one now, and so is the judge: two published models that learned from listening tests (NISQA 2.0, UTMOS). They only compare versions; nothing of them is in the plug-in.

| Vote from 1 to 5 | Recordings | As recorded | 0.2.1 *Balanced* | *Live* | *Balanced* | *Studio* | Clean voice |
|---|---|---|---|---|---|---|---|
| De-Noise | 24 | 2.61 | 3.59 | 3.55 | **3.78** | 3.86 | 4.07 |
| De-Reverb, measured rooms | 72 | 2.25 | 2.67 | 2.49 | **2.99** | 3.09 | 3.77 |
| De-Wind, recorded and computed wind | 48 | 2.64 | 3.56 | 3.21 | **3.62** | 3.72 | 4.09 |
| De-Clip | 24 | 2.53 | 3.80 | 3.88 | **3.96** | 3.96 | 4.07 |
| De-Plosive | 24 | 3.52 | 4.05 | 3.95 | **4.05** | 4.05 | 4.07 |
| De-Bleed with a side-chain | 24 | 2.38 | 3.47 | 3.02 | **3.47** | 3.47 | 4.07 |
| Mouth De-Click | 24 | 4.04 | 4.07 | 4.07 | **4.07** | 4.07 | 4.07 |

Mean of both, 1 to 5, on recordings with voices, noises, wind and rooms no network was trained on.

### Networks

- **Ten new ones**, out of thirteen that were trained in eight and a half hours on one RTX 2060: De-Noise (Live, Balanced, Studio), De-Reverb (all three), De-Clip (Balanced, and the first one for Live), De-Wind (Balanced, and the first one for Studio).
- What they are asked for: no level above the true voice down to 60 dB below it, and no flutter that the voice does not have. PESQ is no part of the training any more: it likes a rest of the noise under the words, and the networks of 0.2 had learned that. Its figures go down (README), votes go up.
- How much voice may be lost is a condition, not a weight: laughs and cries of people no network had heard lose 3.0 % of what could be heard in noise instead of 5.3 (Live 3.2 instead of 7.6), and singing is lowered by 0.17 dB instead of 0.28.
- **De-Noise**: *Balanced* better in 14, worse in 1 of 24, *Studio* better in 17, worse in 1 of 24, *Live* better in 13, worse in 5 of 24. Pauses at -46 dB instead of -39, and no more of the voice goes with the noise (1.5 dB instead of 1.6).
- **De-Reverb** learns another target. Until 0.2 the first 50 ms of a room were to stay, and that is what still sounded like a room. Now the room dies within 50 ms. *Balanced* better in 58, worse in 7 of 72, *Studio* better in 62, worse in 2 of 72, *Live* better in 22, worse in 14 of 72.
  What is left is quieter, by up to 5 dB in a bare room, and nothing makes up for it. Apart from the level it is closer to the voice than before: error 7.1 dB lower than in the recording instead of 2.1.
- **De-Clip** may change every sample, once the network says that something was bent, so it also repairs what went through a filter, another rate or an encoder after the damage: 3.8 instead of 2.9 after a high-pass, where 0.2.1 did nothing at all. In *Live* its network adds 5.3 ms.
- **De-Wind** takes the noise around the wind as well, and has a network of its own in *Studio* (85 ms). *Balanced* better in 14, worse in 13 of 48, *Studio* better in 24, worse in 8 of 48.
- **The other three are not in**: those of De-Bleed and the one of De-Wind for *Live* did not beat 0.2.1, whose networks stay.
- The networks of *Studio* answer every frame once instead of twice: half the multiplications of 0.2.1.

### Repair

- **De-Clip**: the network and the model of the voice give one answer together instead of one replacing the other, so that no step is left where repaired samples meet untouched ones.
- De-Clip opens for sounds with a pitch only: a breath or the silence before the first word is no evidence of clipping.
- **De-Hum** finds a hum in a quarter of a second where it stands alone, and under a voice that speaks from the first sample on it needs about one second instead of two to four: both mains frequencies are heard from the first sample on, and a hum is what keeps its phase in all of its lines at once. A hum
  that stands still is learned over ten seconds, one that changes is followed as before. 48 harmonics from the factory instead of 16. On 48 voices with a hum, half of which begin at once: -17 dB between 1 and 1.5 s, -25 dB between 2 and 2.5 s, -27 dB later. Of 140 clips of singers without any hum 3 are
  touched; it had been 10.
- **De-Click** leaves voices alone: 27 instead of 47 repairs a minute in voices without any click, 2 dB less change, and on none of the recordings with clicks less is taken out than before. A tick alone in digital silence, after a gate or an edit, goes as well: it used to stay.
- **De-Crackle**: where many ticks come that nobody can doubt, the weak ones between them count as ticks, most of all in the quiet moments where they are heard. 3.94 becomes 4.28 (clean voice 4.50), 3 dB less crackle in the pauses, and a clean voice changes less than before.
- **Mouth De-Click** has two ways instead of one. A small detector says where a click is; one that stands alone is rebuilt from the voice around it, and those that hang together or hide in the voice go to the network of 0.2, which acts nowhere else any more. Of 798 clicks
  those in pauses fall by 16 dB instead of 14, and 84 % of them by more than 10 dB instead of 77; in *Live*, with 638 others, 89 % instead of 83. A repair can never be louder than what was there.
- **De-Breath** removes breaths down to the tone of the room and never below it: 7 dB over the room are left on the average instead of 16, without a hole. It takes the breath before the first word, too. Its network has learned that the f, the s or the h a word begins with is no breath: 2 % of them are taken
  for one instead of 8 %. *Remove* with the tone of the room is the factory setting.
- De-Breath knows that a note that is held is no breath: of sung phrases 0.25 % are lowered instead of 0.62. In *Live* it begins sooner. Whoever chose *Remove* in 0.2 took more of a breath than now, and with it the beginning of one word in seven; *Studio*, which looks a tenth of a second ahead, does both.
- **De-Plosive** tells a burst from noise that wavers. In voices with noise and without a single plosive it had acted for 61 % of the time, now for 10 %, and what it changes there lies 56 dB under the recording. Where a background is heard a burst goes down to it and no further, so no hole is left; and it is no longer blinded for a quarter of a second by something that goes on.
  With De-Noise behind it: 4.16 instead of 3.90.
- Full *Reduction* means everything: nothing of the recording stays under the answer of a network.

### Presets

- Searched again from the start, by the votes instead of PESQ. 387 presets for 134 situations. Each was compared with the one of the same name in 0.2.1, that one in its own version, on the same four recordings: 2.89 as recorded, 3.69 then, 3.81 now; 170 are better, 13 of 324 worse by more than a twentieth of a vote.
- Where the best setting is everything already, a *Best Quality* version with the networks of *Studio* takes the place of *Strong*, if it is better. The *Gentle* versions are searched, too: the least that costs no more than a fifth of a vote.

### Assistant

- Hears overdriven recordings in which no flat top is left: a high-pass, another rate or an encoder after the damage. It asks the network of De-Clip how much it would change.
- The first second no longer counts in the measurement after the repair.
- Asks the networks of today for everything instead of a part, and proposes to take breaths out down to the tone of the room: what was only lowered stayed as a veil under the voice.
- Names strong noise as noise also where the network for wind would take it along.

### Not better yet

- **De-Wind** in strong gusts: a large offline model on a graphics card is still ahead, and *Live* has the network of 0.2.
- **Mouth De-Click** takes 84 to 94 % of the clicks in pauses, but those are clicks made by a computer. Real ones last longer and come in groups, and its networks have never heard one ([study](docs/research/rumori_di_bocca.md), in Italian). That is the next thing to do.
- **De-Bleed** is what it was in 0.2.1.
- **De-Noise** in *Live* cleans more and gives away a little more of the voice than before (2.3 dB instead of 2.1, over noises from soft to louder than the voice).
- The two models that give the votes know spoken voices only. For singing there are only the older measures.
- Whispers in noise lose as much as before (0.6 dB), and one in eight ends 3 dB further from the clean voice than with 0.2.1. *Studio* loses less of them (0.3 to 0.4 dB).
- No listening test with a panel has been made.

### Sessions

- *Networks* has a third choice, *Version 0.2*. Sessions saved with 0.2.0 and 0.2.1 open with it and give the same samples, bit for bit (270 sessions checked in all qualities at 44.1, 48 and 96 kHz, and 34 more in the published plug-ins of 0.1.0 and 0.2.1). Sessions of 0.2.0 in *Studio* sound as they did in 0.2.1, which had given that quality its networks.
- While an earlier version is at work the MODELS tab reads *SOUND OF 0.2* (or 0.1) in a warning colour. Open it and set SOUND OF to *Current* to hear the present networks.
- Five defaults changed: *Reduction* of De-Noise, De-Wind and Mouth De-Click is at its end, which now means everything; De-Hum follows 48 harmonics; De-Breath removes. Presets written before keep the defaults of their time, also where they say nothing (copies of factory presets and exported bundles hold only what differs).
- The file has grown from 56 to 90 MB: the networks of 0.1 and 0.2 stay inside, or old sessions could not sound as they did.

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
