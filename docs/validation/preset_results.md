# Preset di fabbrica: misure

395 preset. Per ogni situazione le impostazioni sono cercate su quattro registrazioni e misurate su altre quattro, con voci, rumori e stanze diversi
(`Analysis/Python/presets.py`). Errore: quanto si riduce la distanza dalla voce pulita (dB, positivo è meglio); PESQ ed ESTOI: variazione rispetto all'ingresso.
Sono misure automatiche: dicono che un preset fa il suo lavoro, non che suoni bene a tutti. Un preset che non aiuta non viene scritto.
Il carico di ogni modulo sta in [module_results](module_results.md): quello dei preset si misurava mentre il computer faceva altro.

## Voice Restoration

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Clean Studio Voice | De-Noise, De-Breath, De-Ess | +1.9 (+0.1) | +0.17 | +0.003 | 56 |
| Clean Studio Voice - Gentle | De-Noise, De-Breath, De-Ess | +1.3 (+0.1) | +0.18 | +0.006 | 56 |
| Clean Studio Voice - Strong | De-Noise, De-Breath, De-Ess | +1.6 (+0.4) | +0.14 | +0.000 | 56 |
| Noisy Home Recording | De-Hum, De-Noise, De-Reverb | +5.0 (+4.3) | +1.30 | +0.140 | 43 |
| Noisy Home Recording - Gentle | De-Hum, De-Noise, De-Reverb | +4.9 (+4.3) | +1.25 | +0.139 | 43 |
| Noisy Home Recording - Strong | De-Hum, De-Noise, De-Reverb | +5.0 (+4.3) | +1.29 | +0.139 | 43 |
| Bedroom Recording | De-Noise, De-Reverb, Mouth De-Click | +4.6 (+3.4) | +1.03 | +0.123 | 75 |
| Bedroom Recording - Gentle | De-Noise, De-Reverb, Mouth De-Click | +4.5 (+3.3) | +1.02 | +0.123 | 75 |
| Bedroom Recording - Strong | De-Noise, De-Reverb, Mouth De-Click | +4.6 (+3.4) | +1.03 | +0.123 | 75 |
| Laptop Microphone | De-Noise, De-Reverb | +4.3 (+4.0) | +1.07 | +0.167 | 43 |
| Laptop Microphone - Gentle | De-Noise, De-Reverb | +4.2 (+3.9) | +1.02 | +0.166 | 43 |
| Laptop Microphone - Strong | De-Noise, De-Reverb | +4.3 (+3.9) | +1.07 | +0.167 | 43 |
| USB Microphone | De-Noise, De-Plosive | +19.6 (+15.7) | +1.24 | +0.007 | 43 |
| USB Microphone - Gentle | De-Noise, De-Plosive | +19.0 (+15.2) | +1.11 | +0.006 | 43 |
| USB Microphone - Strong | De-Noise, De-Plosive | +19.6 (+15.7) | +1.21 | +0.007 | 43 |
| Dynamic Microphone | De-Plosive, De-Noise | +18.3 (+16.0) | +1.79 | +0.017 | 43 |
| Dynamic Microphone - Gentle | De-Plosive, De-Noise | +17.8 (+15.7) | +1.65 | +0.017 | 43 |
| Dynamic Microphone - Strong | De-Plosive, De-Noise | +18.3 (+16.0) | +1.79 | +0.017 | 43 |
| Condenser Microphone | De-Noise, Mouth De-Click, De-Breath, De-Ess | +1.9 (+0.5) | +0.56 | +0.014 | 69 |
| Condenser Microphone - Gentle | De-Noise, Mouth De-Click, De-Breath, De-Ess | +1.8 (+0.3) | +0.56 | +0.017 | 69 |
| Condenser Microphone - Strong | De-Noise, Mouth De-Click, De-Breath, De-Ess | +2.1 (+1.0) | +0.49 | +0.012 | 69 |
| Broadcast Voice | De-Plosive, De-Noise, De-Breath, De-Ess | +12.3 (+10.8) | +2.18 | +0.040 | 56 |
| Broadcast Voice - Gentle | De-Plosive, De-Noise, De-Breath, De-Ess | +11.6 (+9.6) | +2.07 | +0.033 | 56 |
| Broadcast Voice - Strong | De-Plosive, De-Noise, De-Breath, De-Ess | +12.9 (+11.9) | +2.14 | +0.039 | 56 |
| Podcast Voice | De-Plosive, De-Noise, De-Reverb, De-Breath | +6.9 (+5.7) | +1.30 | +0.176 | 53 |
| Podcast Voice - Gentle | De-Plosive, De-Noise, De-Reverb, De-Breath | +6.8 (+5.6) | +1.24 | +0.177 | 53 |
| Podcast Voice - Strong | De-Plosive, De-Noise, De-Reverb, De-Breath | +6.9 (+5.7) | +1.32 | +0.176 | 53 |
| Audiobook Voice | De-Noise, Mouth De-Click, De-Breath | +5.7 (+3.6) | +0.66 | +0.019 | 64 |
| Audiobook Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | +5.6 (+3.7) | +0.61 | +0.017 | 64 |
| Audiobook Voice - Strong | De-Noise, Mouth De-Click, De-Breath | +5.7 (+3.6) | +0.66 | +0.018 | 64 |
| Streaming Voice | De-Noise | +4.5 (+1.0) | +0.89 | +0.009 | 5 |
| Streaming Voice - Gentle | De-Noise | +4.5 (+1.1) | +0.95 | +0.010 | 5 |
| Streaming Voice - Strong | De-Noise | +4.5 (+0.9) | +0.87 | +0.009 | 5 |
| Interview Voice | De-Noise, De-Reverb | +4.2 (+2.3) | +0.95 | +0.193 | 43 |
| Interview Voice - Gentle | De-Noise, De-Reverb | +4.2 (+2.3) | +0.96 | +0.193 | 43 |
| Interview Voice - Strong | De-Noise, De-Reverb | +4.1 (+2.3) | +0.92 | +0.192 | 43 |
| Telephone Voice | De-Noise | +2.9 (+1.6) | +1.19 | +0.001 | 32 |
| Telephone Voice - Gentle | De-Noise | +2.9 (+1.7) | +1.14 | +0.001 | 32 |
| Telephone Voice - Strong | De-Noise | +2.9 (+1.6) | +1.19 | +0.001 | 32 |
| Video Call Voice | De-Noise, De-Reverb | +3.6 (+2.6) | +0.46 | +0.083 | 5 |
| Video Call Voice - Gentle | De-Noise, De-Reverb | +3.6 (+2.6) | +0.50 | +0.083 | 5 |
| Video Call Voice - Strong | De-Noise, De-Reverb | +3.6 (+2.6) | +0.41 | +0.082 | 5 |
| Outdoor Voice | De-Wind, De-Noise | +9.2 (+6.9) | +0.73 | +0.005 | 43 |
| Outdoor Voice - Gentle | De-Wind, De-Noise | +8.7 (+6.7) | +0.69 | +0.005 | 43 |
| Outdoor Voice - Strong | De-Wind, De-Noise | +9.2 (+6.9) | +0.69 | +0.005 | 43 |
| Whisper Recording | De-Noise | +7.5 (+6.5) | +1.16 | +0.008 | 32 |
| Whisper Recording - Gentle | De-Noise | +7.5 (+6.4) | +0.94 | +0.008 | 32 |
| Whisper Recording - Strong | De-Noise | +7.5 (+6.5) | +1.15 | +0.008 | 32 |
| Spoken Word | De-Noise, De-Reverb, De-Breath | +3.9 (+2.1) | +1.25 | +0.108 | 51 |
| Spoken Word - Gentle | De-Noise, De-Reverb, De-Breath | +3.9 (+2.1) | +1.18 | +0.107 | 51 |
| Spoken Word - Strong | De-Noise, De-Reverb, De-Breath | +3.9 (+2.1) | +1.25 | +0.107 | 51 |
| Male Voice | De-Hum, De-Plosive, De-Noise | +18.3 (+14.1) | +1.23 | +0.013 | 43 |
| Male Voice - Gentle | De-Hum, De-Plosive, De-Noise | +17.4 (+13.7) | +1.09 | +0.013 | 43 |
| Male Voice - Strong | De-Hum, De-Plosive, De-Noise | +18.4 (+14.2) | +1.28 | +0.013 | 43 |
| Female Voice | De-Noise, De-Ess | +2.1 (+0.5) | +0.29 | -0.004 | 37 |
| Female Voice - Gentle | De-Noise, De-Ess | +2.1 (+0.5) | +0.39 | -0.002 | 37 |
| Female Voice - Strong | De-Noise, De-Ess | +2.1 (+0.4) | +0.12 | -0.008 | 37 |
| Bright Voice | De-Noise, Mouth De-Click, De-Ess | +2.1 (-0.7) | +0.18 | -0.010 | 69 |
| Bright Voice - Gentle | De-Noise, Mouth De-Click, De-Ess | +1.7 (-0.3) | +0.27 | -0.005 | 69 |
| Bright Voice - Strong | De-Noise, Mouth De-Click, De-Ess | +2.2 (-1.0) | +0.09 | -0.014 | 69 |
| Dark Voice | De-Noise, De-Reverb | +4.9 (+3.3) | +0.90 | +0.154 | 32 |
| Dark Voice - Gentle | De-Noise, De-Reverb | +4.8 (+3.2) | +0.87 | +0.153 | 32 |
| Dark Voice - Strong | De-Noise, De-Reverb | +4.9 (+3.3) | +0.89 | +0.154 | 32 |
| Intimate Voice | De-Noise, Mouth De-Click, De-Breath | +5.9 (+5.1) | +1.10 | +0.021 | 64 |
| Intimate Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | +5.9 (+5.1) | +0.97 | +0.024 | 64 |
| Intimate Voice - Strong | De-Noise, Mouth De-Click, De-Breath | +5.9 (+5.1) | +1.10 | +0.019 | 64 |
| Aggressive Voice | De-Clip, De-Plosive, De-Ess | +10.4 (+9.1) | +1.49 | +0.025 | 37 |
| Aggressive Voice - Gentle | De-Clip, De-Plosive, De-Ess | +9.4 (+7.2) | +1.38 | +0.026 | 37 |
| Aggressive Voice - Strong | De-Clip, De-Plosive, De-Ess | +10.9 (+9.9) | +1.46 | +0.022 | 37 |
| Soft Voice | De-Noise | +9.3 (+8.2) | +0.90 | +0.008 | 32 |
| Soft Voice - Gentle | De-Noise | +8.7 (+7.7) | +0.83 | +0.008 | 32 |
| Soft Voice - Strong | De-Noise | +9.4 (+8.2) | +0.80 | +0.008 | 32 |
| Compressed Voice | De-Noise, De-Breath | +6.5 (+4.0) | +0.52 | +0.019 | 51 |
| Compressed Voice - Gentle | De-Noise, De-Breath | +6.5 (+4.1) | +0.54 | +0.020 | 51 |
| Compressed Voice - Strong | De-Noise, De-Breath | +6.5 (+3.9) | +0.51 | +0.019 | 51 |

## Noise

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Broadband Hiss | De-Noise | +12.1 (+10.4) | +1.51 | +0.000 | 32 |
| Broadband Hiss - Gentle | De-Noise | +11.7 (+10.1) | +1.47 | +0.000 | 32 |
| Broadband Hiss - Strong | De-Noise | +12.1 (+10.4) | +1.50 | +0.000 | 32 |
| Fan Noise | De-Noise | +9.3 (+6.2) | +1.13 | +0.062 | 32 |
| Fan Noise - Gentle | De-Noise | +8.9 (+6.1) | +1.05 | +0.060 | 32 |
| Fan Noise - Strong | De-Noise | +9.4 (+6.2) | +1.13 | +0.063 | 32 |
| Air Conditioning | De-Noise | +11.6 (+7.1) | +1.15 | +0.020 | 32 |
| Air Conditioning - Gentle | De-Noise | +11.4 (+7.2) | +1.22 | +0.020 | 32 |
| Air Conditioning - Strong | De-Noise | +11.6 (+7.1) | +1.10 | +0.020 | 32 |
| Computer Noise | De-Noise | +6.8 (+4.3) | +1.17 | +0.017 | 32 |
| Computer Noise - Gentle | De-Noise | +6.7 (+4.3) | +1.14 | +0.017 | 32 |
| Computer Noise - Strong | De-Noise | +6.8 (+4.3) | +1.15 | +0.017 | 32 |
| Street Noise | De-Wind, De-Noise | +10.4 (+8.0) | +1.33 | +0.013 | 43 |
| Street Noise - Gentle | De-Wind, De-Noise | +9.9 (+7.6) | +1.23 | +0.013 | 43 |
| Street Noise - Strong | De-Wind, De-Noise | +10.5 (+8.0) | +1.31 | +0.013 | 43 |
| Traffic Noise | De-Wind, De-Noise | +17.1 (+14.2) | +1.21 | +0.011 | 32 |
| Traffic Noise - Gentle | De-Wind, De-Noise | +16.7 (+14.1) | +1.19 | +0.011 | 32 |
| Traffic Noise - Strong | De-Wind, De-Noise | +17.1 (+14.2) | +1.17 | +0.011 | 32 |
| Room Noise | De-Noise | +6.0 (+5.0) | +0.70 | +0.003 | 32 |
| Room Noise - Gentle | De-Noise | +5.9 (+5.0) | +0.69 | +0.003 | 32 |
| Room Noise - Strong | De-Noise | +6.0 (+5.0) | +0.69 | +0.003 | 32 |
| Static Noise | De-Crackle, De-Noise | +9.5 (+8.6) | +1.55 | +0.034 | 37 |
| Static Noise - Gentle | De-Crackle, De-Noise | +8.9 (+8.1) | +1.28 | +0.033 | 37 |
| Static Noise - Strong | De-Crackle, De-Noise | +9.6 (+8.7) | +1.59 | +0.034 | 37 |
| Electrical Noise | De-Hum, De-Noise | +11.1 (+7.1) | +1.34 | +0.023 | 32 |
| Electrical Noise - Gentle | De-Hum, De-Noise | +10.8 (+7.0) | +1.07 | +0.023 | 32 |
| Electrical Noise - Strong | De-Hum, De-Noise | +11.1 (+7.2) | +1.30 | +0.023 | 32 |
| Background Crowd | De-Noise | +5.8 (+4.8) | +1.06 | +0.123 | 32 |
| Background Crowd - Gentle | De-Noise | +5.7 (+4.8) | +0.99 | +0.121 | 32 |
| Background Crowd - Strong | De-Noise | +5.8 (+4.8) | +1.06 | +0.123 | 32 |
| Outdoor Noise | De-Wind, De-Noise | +9.9 (+7.0) | +1.28 | +0.030 | 43 |
| Outdoor Noise - Gentle | De-Wind, De-Noise | +9.4 (+6.7) | +1.15 | +0.030 | 43 |
| Outdoor Noise - Strong | De-Wind, De-Noise | +10.0 (+7.1) | +1.26 | +0.030 | 43 |
| Windy Recording | De-Wind, De-Noise | +14.4 (+12.1) | +1.25 | +0.047 | 32 |
| Windy Recording - Gentle | De-Wind, De-Noise | +14.0 (+11.8) | +1.22 | +0.047 | 32 |
| Windy Recording - Strong | De-Wind, De-Noise | +14.4 (+12.1) | +1.20 | +0.047 | 32 |
| Hum 50 Hz | De-Hum | +6.8 (+1.1) | +0.44 | -0.008 | 0 |
| Hum 50 Hz - Gentle | De-Hum | +6.9 (+1.3) | +0.43 | -0.007 | 0 |
| Hum 50 Hz - Strong | De-Hum | +7.1 (+1.1) | +0.46 | -0.008 | 0 |
| Hum 60 Hz | De-Hum | +6.1 (-0.0) | +0.54 | +0.000 | 0 |
| Hum 60 Hz - Gentle | De-Hum | +6.2 (+0.2) | +0.50 | +0.001 | 0 |
| Hum 60 Hz - Strong | De-Hum | +6.1 (-0.0) | +0.55 | +0.000 | 0 |
| Harmonic Hum | De-Hum | +14.2 (+8.8) | +1.11 | +0.026 | 0 |
| Harmonic Hum - Gentle | De-Hum | +13.7 (+8.9) | +1.09 | +0.026 | 0 |
| Harmonic Hum - Strong | De-Hum | +14.2 (+8.8) | +1.11 | +0.026 | 0 |
| Radio Interference | De-Hum, De-Noise | +9.0 (+8.0) | +1.53 | +0.031 | 32 |
| Radio Interference - Gentle | De-Hum, De-Noise | +8.9 (+7.9) | +1.36 | +0.031 | 32 |
| Radio Interference - Strong | De-Hum, De-Noise | +9.0 (+8.0) | +1.50 | +0.031 | 32 |
| Recording Noise | De-Noise | +7.0 (+5.9) | +1.11 | +0.002 | 32 |
| Recording Noise - Gentle | De-Noise | +6.8 (+5.3) | +1.04 | +0.002 | 32 |
| Recording Noise - Strong | De-Noise | +7.1 (+5.8) | +1.15 | +0.002 | 32 |
| High Noise Floor | De-Noise | +10.3 (+9.6) | +1.77 | +0.025 | 32 |
| High Noise Floor - Gentle | De-Noise | +10.2 (+9.5) | +1.54 | +0.025 | 32 |
| High Noise Floor - Strong | De-Noise | +10.3 (+9.6) | +1.74 | +0.025 | 32 |
| Low SNR Recording | De-Noise | +9.1 (+8.2) | +1.44 | +0.174 | 32 |
| Low SNR Recording - Gentle | De-Noise | +8.9 (+8.0) | +1.25 | +0.171 | 32 |
| Low SNR Recording - Strong | De-Noise | +9.2 (+8.2) | +1.43 | +0.174 | 32 |
| Extreme Noise | De-Wind, De-Noise | +11.9 (+10.1) | +1.03 | +0.183 | 43 |
| Extreme Noise - Gentle | De-Wind, De-Noise | +11.5 (+9.9) | +0.91 | +0.182 | 43 |
| Extreme Noise - Strong | De-Wind, De-Noise | +11.9 (+10.1) | +1.03 | +0.182 | 43 |

## De-Reverb

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Small Room | De-Reverb | +4.9 (+3.5) | +1.30 | +0.122 | 32 |
| Small Room - Gentle | De-Reverb | +4.8 (+3.4) | +1.27 | +0.122 | 32 |
| Small Room - Strong | De-Reverb | +4.8 (+3.5) | +1.29 | +0.122 | 32 |
| Bedroom | De-Reverb, De-Noise | +4.1 (+2.6) | +0.70 | +0.161 | 43 |
| Bedroom - Gentle | De-Reverb, De-Noise | +3.9 (+2.7) | +0.63 | +0.156 | 43 |
| Bedroom - Strong | De-Reverb, De-Noise | +4.1 (+2.7) | +0.70 | +0.161 | 43 |
| Kitchen | De-Reverb, De-Noise | +3.9 (+2.5) | +0.70 | +0.099 | 43 |
| Kitchen - Gentle | De-Reverb, De-Noise | +3.7 (+2.5) | +0.69 | +0.098 | 43 |
| Kitchen - Strong | De-Reverb, De-Noise | +3.9 (+2.5) | +0.69 | +0.099 | 43 |
| Bathroom | De-Reverb | +3.1 (+2.7) | +0.89 | +0.166 | 32 |
| Bathroom - Gentle | De-Reverb | +3.0 (+2.6) | +0.86 | +0.165 | 32 |
| Bathroom - Strong | De-Reverb | +3.1 (+2.7) | +0.90 | +0.165 | 32 |
| Hall | De-Reverb | +3.8 (+2.8) | +1.05 | +0.212 | 32 |
| Hall - Gentle | De-Reverb | +3.7 (+2.9) | +0.99 | +0.210 | 32 |
| Hall - Strong | De-Reverb | +3.7 (+2.8) | +1.05 | +0.211 | 32 |
| Large Room | De-Reverb | +3.7 (+2.9) | +1.16 | +0.187 | 32 |
| Large Room - Gentle | De-Reverb | +3.6 (+2.9) | +1.11 | +0.185 | 32 |
| Large Room - Strong | De-Reverb | +3.7 (+2.9) | +1.16 | +0.187 | 32 |
| Studio Room | De-Reverb | +2.5 (+1.4) | +0.66 | +0.079 | 32 |
| Studio Room - Gentle | De-Reverb | +2.4 (+1.4) | +0.63 | +0.078 | 32 |
| Studio Room - Strong | De-Reverb | +2.5 (+1.4) | +0.66 | +0.079 | 32 |
| Office | De-Reverb, De-Noise | +4.7 (+4.5) | +1.11 | +0.193 | 43 |
| Office - Gentle | De-Reverb, De-Noise | +4.6 (+4.4) | +1.08 | +0.194 | 43 |
| Office - Strong | De-Reverb, De-Noise | +4.7 (+4.5) | +1.11 | +0.192 | 43 |
| Church | De-Reverb | +4.8 (+4.0) | +1.06 | +0.228 | 32 |
| Church - Gentle | De-Reverb | +4.7 (+3.9) | +1.00 | +0.224 | 32 |
| Church - Strong | De-Reverb | +4.8 (+3.9) | +1.06 | +0.227 | 32 |
| Outdoor Reflections | De-Reverb, De-Wind, De-Noise | +4.4 (+2.9) | +1.12 | +0.097 | 53 |
| Outdoor Reflections - Gentle | De-Reverb, De-Wind, De-Noise | +4.4 (+2.9) | +1.13 | +0.099 | 53 |
| Outdoor Reflections - Strong | De-Reverb, De-Wind, De-Noise | +4.4 (+2.9) | +1.09 | +0.097 | 53 |
| Long Reverb | De-Reverb | +4.7 (+3.7) | +1.13 | +0.202 | 32 |
| Long Reverb - Gentle | De-Reverb | +4.7 (+3.6) | +1.06 | +0.200 | 32 |
| Long Reverb - Strong | De-Reverb | +4.7 (+3.6) | +1.12 | +0.201 | 32 |
| Early Reflection Control | De-Reverb | +3.3 (+2.5) | +0.71 | +0.194 | 32 |
| Early Reflection Control - Gentle | De-Reverb | +3.2 (+2.5) | +0.68 | +0.192 | 32 |
| Early Reflection Control - Strong | De-Reverb | +3.2 (+2.5) | +0.71 | +0.193 | 32 |
| Late Tail Reduction | De-Reverb | +3.5 (+2.9) | +1.05 | +0.103 | 32 |
| Late Tail Reduction - Gentle | De-Reverb | +3.6 (+3.1) | +0.99 | +0.105 | 32 |
| Late Tail Reduction - Strong | De-Reverb | +3.4 (+2.9) | +1.02 | +0.102 | 32 |
| Dialogue Dereverb | De-Reverb, De-Noise | +3.9 (+3.2) | +0.92 | +0.181 | 32 |
| Dialogue Dereverb - Gentle | De-Reverb, De-Noise | +3.9 (+3.2) | +0.88 | +0.180 | 32 |
| Dialogue Dereverb - Strong | De-Reverb, De-Noise | +3.9 (+3.2) | +0.92 | +0.180 | 32 |
| Vocal Dereverb | De-Reverb | +3.5 (+2.7) | +1.34 | +0.094 | 32 |
| Vocal Dereverb - Gentle | De-Reverb | +3.4 (+2.6) | +1.27 | +0.094 | 32 |
| Vocal Dereverb - Strong | De-Reverb | +3.5 (+2.7) | +1.34 | +0.093 | 32 |

## Click & Mouth

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Light Clicks | De-Click | +7.3 (-9.0) | +0.12 | -0.000 | 8 |
| Light Clicks - Gentle | De-Click | +14.7 (-7.8) | +0.14 | -0.000 | 8 |
| Heavy Clicks | De-Click | +18.1 (+8.7) | +1.43 | +0.003 | 8 |
| Heavy Clicks - Gentle | De-Click | +18.0 (+8.2) | +1.40 | +0.003 | 8 |
| Heavy Clicks - Strong | De-Click | +18.6 (+8.7) | +1.43 | +0.003 | 8 |
| Digital Clicks | De-Click | +21.8 (+11.0) | +1.13 | +0.003 | 8 |
| Digital Clicks - Gentle | De-Click | +28.5 (+10.3) | +1.15 | +0.003 | 8 |
| Vinyl Clicks | De-Click, De-Crackle | +4.6 (+0.8) | +1.66 | +0.014 | 46 |
| Vinyl Clicks - Gentle | De-Click, De-Crackle | +3.9 (+0.9) | +1.57 | +0.014 | 46 |
| Vinyl Clicks - Strong | De-Click, De-Crackle | +4.0 (+0.7) | +1.66 | +0.014 | 46 |
| Mouth Clicks | Mouth De-Click | +4.2 (+1.1) | +0.61 | +0.002 | 32 |
| Mouth Clicks - Gentle | Mouth De-Click | +4.0 (+1.6) | +0.46 | +0.002 | 32 |
| Mouth Clicks - Strong | Mouth De-Click | +4.2 (+1.1) | +0.62 | +0.002 | 32 |
| Lip Smacks | Mouth De-Click | +2.8 (-3.8) | +0.33 | +0.001 | 32 |
| Lip Smacks - Gentle | Mouth De-Click | +2.9 (-2.7) | +0.30 | +0.001 | 32 |
| Lip Smacks - Strong | Mouth De-Click | +2.8 (-3.8) | +0.33 | +0.001 | 32 |
| Tongue Clicks | Mouth De-Click | +3.4 (-0.1) | +0.65 | +0.000 | 32 |
| Tongue Clicks - Gentle | Mouth De-Click | +3.7 (+1.0) | +0.53 | +0.001 | 32 |
| Tongue Clicks - Strong | Mouth De-Click | +3.4 (-0.1) | +0.65 | +0.000 | 32 |
| Dry Mouth | Mouth De-Click | +2.2 (-0.2) | +0.54 | -0.001 | 32 |
| Dry Mouth - Gentle | Mouth De-Click | +2.4 (+0.5) | +0.45 | -0.000 | 32 |
| Dry Mouth - Strong | Mouth De-Click | +2.2 (-0.2) | +0.54 | -0.001 | 32 |
| Repeated Clicks | De-Click | +6.9 (+3.2) | +1.80 | +0.020 | 8 |
| Repeated Clicks - Gentle | De-Click | +6.9 (+3.2) | +1.81 | +0.020 | 8 |
| Repeated Clicks - Strong | De-Click | +6.7 (+3.2) | +1.80 | +0.020 | 8 |
| Crackle | De-Crackle | +6.1 (+2.1) | +1.16 | +0.006 | 5 |
| Crackle - Gentle | De-Crackle | +6.7 (+3.2) | +1.13 | +0.006 | 5 |
| Crackle - Strong | De-Crackle | +4.7 (+1.8) | +1.17 | +0.005 | 5 |
| Dense Crackle | De-Crackle | +9.8 (+6.7) | +1.61 | +0.038 | 5 |
| Dense Crackle - Gentle | De-Crackle | +10.7 (+7.6) | +1.58 | +0.038 | 5 |
| Dense Crackle - Strong | De-Crackle | +9.8 (+6.6) | +1.64 | +0.038 | 5 |
| Surface Noise | De-Crackle, De-Noise | +9.1 (+8.2) | +1.23 | +0.002 | 37 |
| Surface Noise - Gentle | De-Crackle, De-Noise | +9.1 (+8.2) | +1.21 | +0.002 | 37 |
| Surface Noise - Strong | De-Crackle, De-Noise | +9.0 (+8.1) | +1.18 | +0.002 | 37 |
| Recording Glitches | De-Click | -0.0 (-0.2) | +0.19 | +0.000 | 8 |
| Recording Glitches - Gentle | De-Click | -0.1 (-0.2) | +0.19 | -0.000 | 8 |
| Recording Glitches - Strong | De-Click | -0.2 (-0.6) | +0.14 | -0.001 | 8 |
| Transient Repair | De-Click | +2.6 (+0.2) | +0.27 | +0.004 | 48 |
| Transient Repair - Gentle | De-Click | +2.5 (+0.1) | +0.25 | +0.004 | 48 |
| Transient Repair - Strong | De-Click | +2.9 (+1.4) | +0.38 | +0.005 | 48 |
| Extreme Click Repair | De-Click, De-Crackle | +6.5 (+5.3) | +1.96 | +0.056 | 12 |
| Extreme Click Repair - Gentle | De-Click, De-Crackle | +6.5 (+5.4) | +1.95 | +0.056 | 12 |
| Extreme Click Repair - Strong | De-Click, De-Crackle | +6.5 (+5.4) | +1.95 | +0.056 | 12 |

## Breath

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Natural Breath | De-Breath | +12.4 (+7.7) | +0.26 | +0.012 | 51 |
| Natural Breath - Gentle | De-Breath | +10.4 (+8.3) | +0.21 | +0.012 | 51 |
| Natural Breath - Strong | De-Breath | +7.2 (+5.3) | +0.19 | +0.001 | 51 |
| Soft Breath | De-Breath | +6.7 (+3.7) | -0.02 | +0.004 | 51 |
| Soft Breath - Gentle | De-Breath | +6.8 (+3.7) | -0.00 | +0.004 | 51 |
| Soft Breath - Strong | De-Breath | +4.7 (+3.7) | -0.06 | +0.004 | 51 |
| Strong Breath | De-Breath | +10.3 (+6.8) | +0.17 | +0.014 | 51 |
| Strong Breath - Gentle | De-Breath | +7.5 (+5.2) | +0.18 | +0.013 | 51 |
| Strong Breath - Strong | De-Breath | +9.8 (+7.3) | +0.21 | +0.004 | 51 |
| Loud Inhalation | De-Breath | +12.7 (+10.5) | +0.19 | +0.009 | 51 |
| Loud Inhalation - Gentle | De-Breath | +8.5 (+7.3) | +0.19 | +0.011 | 51 |
| Loud Inhalation - Strong | De-Breath | +12.1 (+10.3) | +0.01 | -0.004 | 51 |
| Long Exhalation | De-Breath | +13.5 (+9.7) | +0.03 | +0.018 | 51 |
| Long Exhalation - Gentle | De-Breath | +9.0 (+7.3) | +0.03 | +0.015 | 51 |
| Long Exhalation - Strong | De-Breath | +13.7 (+9.8) | +0.03 | +0.018 | 51 |
| Podcast Breath | De-Breath, De-Noise | +7.1 (+2.5) | +0.75 | +0.009 | 51 |
| Podcast Breath - Gentle | De-Breath, De-Noise | +6.7 (+2.8) | +0.69 | +0.009 | 51 |
| Podcast Breath - Strong | De-Breath, De-Noise | +7.1 (+2.6) | +0.75 | +0.009 | 51 |
| Audiobook Breath | De-Breath, De-Noise | +8.0 (+5.3) | +0.30 | -0.004 | 51 |
| Audiobook Breath - Gentle | De-Breath, De-Noise | +8.0 (+5.4) | +0.31 | -0.003 | 51 |
| Audiobook Breath - Strong | De-Breath, De-Noise | +8.0 (+5.2) | +0.30 | -0.004 | 51 |
| Singing Breath | De-Breath | +12.5 (+10.8) | +0.22 | +0.027 | 51 |
| Singing Breath - Gentle | De-Breath | +7.9 (+7.3) | +0.17 | +0.022 | 51 |
| Singing Breath - Strong | De-Breath | +10.9 (+8.8) | +0.18 | +0.022 | 51 |
| Breath Control | De-Breath | +11.9 (+3.3) | -0.00 | +0.017 | 51 |
| Breath Control - Gentle | De-Breath | +7.6 (+3.1) | +0.00 | +0.014 | 51 |
| Breath Control - Strong | De-Breath | +8.8 (+2.8) | -0.11 | +0.010 | 51 |
| Breath Removal | De-Breath | +4.8 (+0.3) | -0.25 | -0.004 | 51 |
| Breath Removal - Gentle | De-Breath | +4.8 (+0.3) | -0.25 | -0.004 | 51 |
| Breath Removal - Strong | De-Breath | +4.8 (+0.3) | -0.25 | -0.004 | 51 |

## De-Ess

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Natural Sibilance - Strong | De-Ess | +0.6 (-0.4) | -0.01 | -0.000 | 5 |
| Aggressive S | De-Ess | +3.4 (+0.1) | +0.04 | -0.001 | 5 |
| Aggressive S - Gentle | De-Ess | +2.2 (+0.0) | +0.04 | -0.001 | 5 |
| Aggressive S - Strong | De-Ess | +5.1 (+1.1) | +0.06 | -0.004 | 5 |
| Bright Female S | De-Ess | +2.4 (+0.1) | -0.16 | -0.005 | 5 |
| Bright Female S - Gentle | De-Ess | +2.3 (+0.0) | -0.05 | -0.003 | 5 |
| Bright Female S - Strong | De-Ess | +2.3 (+0.8) | -0.43 | -0.009 | 5 |
| Bright Male S | De-Ess | +1.1 (-0.1) | -0.07 | -0.006 | 5 |
| Bright Male S - Gentle | De-Ess | +0.7 (-0.1) | -0.03 | -0.003 | 5 |
| Bright Male S - Strong | De-Ess | +1.7 (+0.0) | -0.18 | -0.012 | 5 |
| Long Sibilance | De-Ess | +1.2 (-0.2) | -0.01 | -0.002 | 5 |
| Long Sibilance - Gentle | De-Ess | +0.6 (-0.0) | -0.00 | -0.001 | 5 |
| Long Sibilance - Strong | De-Ess | +1.5 (-1.4) | -0.04 | -0.005 | 5 |
| Short Sibilance | De-Ess | +3.0 (+0.0) | -0.18 | -0.006 | 5 |
| Short Sibilance - Gentle | De-Ess | +2.1 (-0.0) | -0.09 | -0.004 | 5 |
| Short Sibilance - Strong | De-Ess | +3.7 (+1.2) | -0.29 | -0.009 | 5 |
| Singing Sibilance | De-Ess | +3.2 (+0.1) | -0.01 | -0.001 | 5 |
| Singing Sibilance - Gentle | De-Ess | +2.5 (+0.0) | -0.01 | -0.000 | 5 |
| Singing Sibilance - Strong | De-Ess | +3.8 (+1.0) | -0.04 | -0.001 | 5 |
| Podcast De-Ess | De-Ess, De-Noise | +0.7 (+0.1) | +0.13 | -0.002 | 37 |
| Podcast De-Ess - Gentle | De-Ess, De-Noise | +0.2 (+0.1) | +0.15 | -0.000 | 37 |
| Podcast De-Ess - Strong | De-Ess, De-Noise | +1.7 (-0.6) | +0.07 | -0.004 | 37 |
| Extreme Sibilance | De-Ess | +5.3 (+3.0) | +0.48 | -0.004 | 5 |
| Extreme Sibilance - Gentle | De-Ess | +3.5 (+1.3) | +0.42 | -0.001 | 5 |
| Extreme Sibilance - Strong | De-Ess | +7.2 (+4.6) | +0.44 | -0.008 | 5 |

## De-Clip

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Soft Clipping | De-Clip | +6.5 (+0.7) | +0.63 | +0.027 | 0 |
| Soft Clipping - Gentle | De-Clip | +4.2 (+0.1) | +0.52 | +0.021 | 0 |
| Soft Clipping - Strong | De-Clip | +10.3 (+2.3) | +0.74 | +0.032 | 0 |
| Hard Clipping | De-Clip | +15.6 (+8.8) | +1.17 | +0.034 | 45 |
| Hard Clipping - Low Latency | De-Clip | +11.3 (+5.8) | +0.84 | +0.031 | 4 |
| Hard Clipping - Best Quality | De-Clip | +16.3 (+8.9) | +1.19 | +0.034 | 56 |
| ADC Clipping | De-Clip | +17.9 (+15.1) | +0.69 | +0.012 | 45 |
| ADC Clipping - Low Latency | De-Clip | +14.7 (+13.6) | +0.65 | +0.011 | 4 |
| ADC Clipping - Best Quality | De-Clip | +18.7 (+15.6) | +0.70 | +0.012 | 56 |
| Digital Distortion | De-Clip | +11.7 (+8.4) | +1.52 | +0.050 | 45 |
| Digital Distortion - Low Latency | De-Clip | +8.1 (+4.3) | +1.07 | +0.037 | 4 |
| Digital Distortion - Best Quality | De-Clip | +11.5 (+8.2) | +1.52 | +0.049 | 56 |
| Vocal Clipping | De-Clip | +19.4 (+11.2) | +1.00 | +0.049 | 45 |
| Vocal Clipping - Low Latency | De-Clip | +16.6 (+5.7) | +0.79 | +0.037 | 4 |
| Vocal Clipping - Best Quality | De-Clip | +19.3 (+7.7) | +0.98 | +0.049 | 56 |
| Music Clipping | De-Clip | +9.7 (+6.4) | +0.73 | +0.016 | 107 |
| Music Clipping - Low Latency | De-Clip | +8.2 (+4.1) | +0.61 | +0.014 | 4 |
| Music Clipping - Best Quality | De-Clip | +10.0 (+6.3) | +0.72 | +0.016 | 171 |
| Extreme Clipping | De-Clip | +8.2 (+7.0) | +1.63 | +0.107 | 107 |
| Extreme Clipping - Low Latency | De-Clip | +7.4 (+6.1) | +1.28 | +0.098 | 4 |
| Extreme Clipping - Best Quality | De-Clip | +8.3 (+6.8) | +1.64 | +0.104 | 171 |

## De-Bleed

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Drum Bleed | De-Bleed | +19.3 (+15.2) | +2.61 | +0.133 | 32 |
| Drum Bleed - Gentle | De-Bleed | +20.0 (+15.7) | +2.63 | +0.137 | 32 |
| Drum Bleed - Strong | De-Bleed | +18.6 (+14.6) | +2.60 | +0.130 | 32 |
| Snare Bleed | De-Bleed | +19.9 (+13.8) | +2.22 | +0.086 | 32 |
| Snare Bleed - Gentle | De-Bleed | +20.3 (+13.6) | +2.21 | +0.087 | 32 |
| Snare Bleed - Strong | De-Bleed | +19.4 (+13.8) | +2.21 | +0.084 | 32 |
| Cymbal Bleed | De-Bleed | +24.7 (+18.8) | +2.88 | +0.037 | 32 |
| Cymbal Bleed - Gentle | De-Bleed | +24.6 (+17.8) | +2.89 | +0.037 | 32 |
| Cymbal Bleed - Strong | De-Bleed | +24.3 (+18.6) | +2.87 | +0.036 | 32 |
| Vocal Bleed | De-Bleed | +15.8 (+13.5) | +2.23 | +0.154 | 32 |
| Vocal Bleed - Gentle | De-Bleed | +16.8 (+14.7) | +2.18 | +0.155 | 32 |
| Vocal Bleed - Strong | De-Bleed | +15.0 (+12.4) | +2.23 | +0.152 | 32 |
| Guitar Bleed | De-Bleed | +23.7 (+18.2) | +2.84 | +0.272 | 32 |
| Guitar Bleed - Gentle | De-Bleed | +24.4 (+19.3) | +2.81 | +0.273 | 32 |
| Guitar Bleed - Strong | De-Bleed | +22.9 (+17.1) | +2.85 | +0.270 | 32 |
| Room Microphone Bleed | De-Bleed, De-Reverb | +6.5 (+4.8) | +1.16 | +0.335 | 43 |
| Room Microphone Bleed - Gentle | De-Bleed, De-Reverb | +6.5 (+4.8) | +1.12 | +0.336 | 43 |
| Room Microphone Bleed - Strong | De-Bleed, De-Reverb | +6.5 (+4.7) | +1.15 | +0.333 | 43 |
| Instrument Bleed | De-Bleed | +21.0 (+20.2) | +2.52 | +0.294 | 32 |
| Instrument Bleed - Gentle | De-Bleed | +21.6 (+20.6) | +2.47 | +0.295 | 32 |
| Instrument Bleed - Strong | De-Bleed | +20.2 (+19.3) | +2.55 | +0.293 | 32 |
| Dialogue Bleed | De-Bleed, De-Noise | +16.2 (+11.7) | +2.13 | +0.188 | 32 |
| Dialogue Bleed - Gentle | De-Bleed, De-Noise | +17.2 (+13.1) | +2.16 | +0.194 | 32 |
| Dialogue Bleed - Strong | De-Bleed, De-Noise | +15.3 (+10.5) | +2.06 | +0.184 | 32 |
| Drums Behind Voice | De-Bleed | +12.7 (+10.9) | +1.96 | +0.082 | 32 |
| Drums Behind Voice - Gentle | De-Bleed | +12.3 (+10.5) | +1.53 | +0.081 | 32 |
| Drums Behind Voice - Strong | De-Bleed | +12.8 (+10.9) | +2.00 | +0.081 | 32 |
| Band Behind Voice | De-Bleed | +9.2 (+8.0) | +1.30 | +0.214 | 32 |
| Band Behind Voice - Gentle | De-Bleed | +8.9 (+7.9) | +1.08 | +0.210 | 32 |
| Band Behind Voice - Strong | De-Bleed | +9.2 (+8.0) | +1.32 | +0.214 | 32 |
| Guitar Behind Voice | De-Bleed | +7.6 (+6.2) | +1.35 | +0.194 | 32 |
| Guitar Behind Voice - Gentle | De-Bleed | +7.4 (+6.0) | +1.15 | +0.189 | 32 |
| Guitar Behind Voice - Strong | De-Bleed | +7.6 (+6.2) | +1.37 | +0.194 | 32 |
| Speaker Behind Voice | De-Bleed | +4.2 (+1.6) | +0.86 | +0.065 | 32 |
| Speaker Behind Voice - Gentle | De-Bleed | +4.1 (+1.6) | +0.84 | +0.064 | 32 |
| Speaker Behind Voice - Strong | De-Bleed | +4.2 (+1.6) | +0.85 | +0.065 | 32 |

## Wind & Plosive

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Light Wind | De-Wind | +12.3 (+7.8) | +1.08 | +0.012 | 32 |
| Light Wind - Gentle | De-Wind | +12.0 (+7.8) | +1.05 | +0.012 | 32 |
| Heavy Wind | De-Wind | +13.6 (+11.7) | +1.58 | +0.136 | 32 |
| Heavy Wind - Gentle | De-Wind | +12.9 (+11.2) | +1.30 | +0.130 | 32 |
| Low-Frequency Wind | De-Wind | +18.2 (+12.4) | +1.73 | +0.014 | 32 |
| Low-Frequency Wind - Gentle | De-Wind | +17.1 (+12.1) | +1.60 | +0.014 | 32 |
| Outdoor Dialogue | De-Wind, De-Noise | +14.1 (+11.0) | +1.25 | +0.016 | 43 |
| Outdoor Dialogue - Gentle | De-Wind, De-Noise | +13.7 (+10.8) | +1.19 | +0.016 | 43 |
| Outdoor Dialogue - Strong | De-Wind, De-Noise | +14.1 (+11.0) | +1.30 | +0.016 | 43 |
| Microphone Wind | De-Wind, De-Plosive | +18.2 (+14.2) | +1.73 | +0.047 | 32 |
| Microphone Wind - Gentle | De-Wind, De-Plosive | +16.6 (+13.7) | +1.46 | +0.045 | 32 |
| Microphone Wind - Strong | De-Wind, De-Plosive | +18.2 (+14.2) | +1.73 | +0.047 | 32 |
| Soft Plosives | De-Plosive | +18.9 (+15.9) | +1.51 | +0.038 | 32 |
| Soft Plosives - Gentle | De-Plosive | +17.3 (+15.2) | +1.36 | +0.036 | 32 |
| Soft Plosives - Strong | De-Plosive | +18.9 (+15.9) | +1.51 | +0.038 | 32 |
| Heavy Plosives | De-Plosive | +25.2 (+19.9) | +1.95 | +0.026 | 32 |
| Heavy Plosives - Gentle | De-Plosive | +19.1 (+18.1) | +1.30 | +0.023 | 32 |
| Heavy Plosives - Strong | De-Plosive | +25.3 (+19.9) | +1.95 | +0.026 | 32 |
| P and B Repair | De-Plosive | +20.9 (+18.6) | +2.10 | +0.039 | 32 |
| P and B Repair - Gentle | De-Plosive | +18.4 (+17.5) | +1.78 | +0.037 | 32 |
| P and B Repair - Strong | De-Plosive | +20.9 (+18.6) | +2.09 | +0.039 | 32 |
| Vocal Pop | De-Plosive | +28.8 (+24.1) | +1.66 | +0.036 | 32 |
| Vocal Pop - Gentle | De-Plosive | +21.8 (+20.8) | +1.12 | +0.024 | 32 |
| Vocal Pop - Strong | De-Plosive | +28.8 (+24.2) | +1.66 | +0.037 | 32 |
| Extreme Plosive Repair | De-Plosive | +20.7 (+18.5) | +2.12 | +0.027 | 32 |
| Extreme Plosive Repair - Gentle | De-Plosive | +17.3 (+15.4) | +1.68 | +0.026 | 32 |
| Extreme Plosive Repair - Strong | De-Plosive | +20.8 (+18.5) | +2.12 | +0.027 | 32 |

## Combined

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms |
|---|---|---|---|---|---|
| Full Podcast Repair | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +5.3 (+4.2) | +0.93 | +0.154 | 90 |
| Full Podcast Repair - Gentle | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +5.2 (+4.1) | +0.89 | +0.153 | 90 |
| Full Podcast Repair - Strong | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +5.3 (+4.2) | +0.92 | +0.153 | 90 |
| Full Voiceover Repair | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +11.2 (+7.9) | +1.77 | +0.025 | 80 |
| Full Voiceover Repair - Gentle | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +10.6 (+7.9) | +1.74 | +0.027 | 80 |
| Full Voiceover Repair - Strong | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +11.5 (+7.7) | +1.72 | +0.022 | 80 |
| Full Audiobook Repair | De-Hum, De-Noise, Mouth De-Click, De-Breath | +5.2 (+2.2) | +0.72 | +0.007 | 64 |
| Full Audiobook Repair - Gentle | De-Hum, De-Noise, Mouth De-Click, De-Breath | +5.2 (+2.3) | +0.67 | +0.009 | 64 |
| Full Audiobook Repair - Strong | De-Hum, De-Noise, Mouth De-Click, De-Breath | +5.2 (+2.2) | +0.72 | +0.006 | 64 |
| Outdoor Interview Repair | De-Wind, De-Plosive, De-Noise | +15.9 (+14.6) | +1.69 | +0.044 | 53 |
| Outdoor Interview Repair - Gentle | De-Wind, De-Plosive, De-Noise | +15.5 (+14.4) | +1.56 | +0.044 | 53 |
| Outdoor Interview Repair - Strong | De-Wind, De-Plosive, De-Noise | +15.9 (+14.6) | +1.69 | +0.044 | 53 |
| Home Studio Repair | De-Hum, De-Noise, De-Reverb, De-Ess | +4.2 (+3.1) | +1.18 | +0.113 | 48 |
| Home Studio Repair - Gentle | De-Hum, De-Noise, De-Reverb, De-Ess | +4.2 (+2.9) | +1.15 | +0.114 | 48 |
| Home Studio Repair - Strong | De-Hum, De-Noise, De-Reverb, De-Ess | +4.2 (+3.2) | +1.15 | +0.111 | 48 |
| Professional Dialogue Repair | De-Click, De-Noise, De-Reverb | +3.8 (+3.4) | +1.04 | +0.159 | 40 |
| Professional Dialogue Repair - Gentle | De-Click, De-Noise, De-Reverb | +3.8 (+3.3) | +1.02 | +0.158 | 40 |
| Professional Dialogue Repair - Strong | De-Click, De-Noise, De-Reverb | +3.8 (+3.4) | +1.05 | +0.158 | 40 |
| Noisy Singing Voice | De-Noise, De-Breath | +8.1 (+7.5) | +1.67 | +0.075 | 51 |
| Noisy Singing Voice - Gentle | De-Noise, De-Breath | +7.9 (+7.2) | +1.50 | +0.067 | 51 |
| Noisy Singing Voice - Strong | De-Noise, De-Breath | +8.1 (+7.4) | +1.68 | +0.075 | 51 |
| Damaged Vocal Recording | De-Clip, De-Click, De-Noise | +12.4 (+10.9) | +1.15 | +0.023 | 85 |
| Damaged Vocal Recording - Gentle | De-Clip, De-Click, De-Noise | +12.2 (+11.1) | +1.19 | +0.023 | 85 |
| Damaged Vocal Recording - Strong | De-Clip, De-Click, De-Noise | +12.4 (+10.9) | +1.14 | +0.023 | 85 |
| Vintage Voice | De-Crackle, De-Noise | +4.1 (+3.8) | +1.39 | +0.004 | 37 |
| Vintage Voice - Gentle | De-Crackle, De-Noise | +4.1 (+3.8) | +1.35 | +0.004 | 37 |
| Vintage Voice - Strong | De-Crackle, De-Noise | +4.1 (+3.8) | +1.37 | +0.004 | 37 |
| Archival Dialogue | De-Click, De-Hum, De-Noise | +3.5 (+2.2) | +1.40 | +0.009 | 40 |
| Archival Dialogue - Gentle | De-Click, De-Hum, De-Noise | +3.5 (+2.3) | +1.30 | +0.009 | 40 |
| Archival Dialogue - Strong | De-Click, De-Hum, De-Noise | +3.4 (+2.1) | +1.38 | +0.009 | 40 |
| Extreme Restoration | De-Clip, De-Click, De-Noise, De-Reverb | +5.7 (+5.0) | +0.82 | +0.201 | 58 |
| Extreme Restoration - Gentle | De-Clip, De-Click, De-Noise, De-Reverb | +5.5 (+4.9) | +0.72 | +0.202 | 58 |
| Extreme Restoration - Strong | De-Clip, De-Click, De-Noise, De-Reverb | +5.7 (+5.0) | +0.79 | +0.201 | 58 |
