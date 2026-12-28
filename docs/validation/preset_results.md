# Preset di fabbrica: misure

387 preset. Per ogni situazione le impostazioni sono cercate su quattro registrazioni e misurate su altre quattro, con voci, rumori e stanze diversi
(`Analysis/Python/presets.py`). Voto: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS, modelli che hanno imparato da prove d'ascolto; conoscono solo il parlato). Errore: quanto si
riduce la distanza dalla voce pulita (dB, positivo è meglio); PESQ ed ESTOI: variazione rispetto all'ingresso; voce persa: attenuazione media dove la voce è forte. Fino alla 0.2 decideva PESQ, a cui piace un resto di rumore sotto la voce.
Sono misure automatiche: dicono che un preset fa il suo lavoro, non che suoni bene a tutti. Un preset che non aiuta non viene scritto.
Il carico di ogni modulo sta in [module_results](module_results.md): quello dei preset si misurava mentre il computer faceva altro.

## Voice Restoration

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Clean Studio Voice | De-Noise, De-Breath, De-Ess | 3.96 → 4.17 | +1.5 (+0.1) | -0.02 | -0.016 | 0.5 | 56 |
| Clean Studio Voice - Gentle | De-Noise, De-Breath, De-Ess | 3.96 → 4.16 | +0.8 (-0.3) | +0.07 | -0.009 | 0.4 | 56 |
| Clean Studio Voice - Strong | De-Noise, De-Breath, De-Ess | 3.96 → 4.16 | +1.1 (+0.2) | -0.03 | -0.017 | 0.6 | 56 |
| Noisy Home Recording | De-Hum, De-Noise, De-Reverb | 2.12 → 3.61 | +4.0 (+3.0) | +0.84 | +0.162 | 1.9 | 43 |
| Noisy Home Recording - Gentle | De-Hum, De-Noise, De-Reverb | 2.12 → 3.39 | +3.5 (+2.9) | +0.75 | +0.147 | 1.5 | 43 |
| Noisy Home Recording - Strong | De-Hum, De-Noise, De-Reverb | 2.12 → 3.67 | +4.0 (+3.0) | +0.90 | +0.163 | 2.0 | 43 |
| Bedroom Recording | De-Noise, De-Reverb, Mouth De-Click | 1.98 → 3.54 | +3.7 (+2.9) | +0.99 | +0.163 | 1.7 | 75 |
| Bedroom Recording - Gentle | De-Noise, De-Reverb, Mouth De-Click | 1.98 → 3.33 | +3.3 (+2.7) | +0.66 | +0.146 | 1.3 | 75 |
| Bedroom Recording - Strong | De-Noise, De-Reverb, Mouth De-Click | 1.98 → 3.61 | +3.7 (+2.9) | +1.09 | +0.167 | 1.9 | 75 |
| Laptop Microphone | De-Noise, De-Reverb | 1.93 → 3.20 | +4.0 (+2.8) | +0.85 | +0.241 | 2.8 | 43 |
| Laptop Microphone - Gentle | De-Noise, De-Reverb | 1.93 → 3.11 | +3.3 (+2.2) | +0.52 | +0.208 | 2.1 | 43 |
| Laptop Microphone - Strong | De-Noise, De-Reverb | 1.93 → 3.08 | +4.0 (+2.8) | +0.86 | +0.241 | 2.9 | 43 |
| USB Microphone | De-Noise, De-Plosive | 3.69 → 4.31 | +18.5 (+14.7) | +1.08 | +0.008 | 0.4 | 43 |
| USB Microphone - Gentle | De-Noise, De-Plosive | 3.69 → 4.25 | +18.4 (+14.9) | +1.37 | +0.008 | 0.3 | 43 |
| USB Microphone - Strong | De-Noise, De-Plosive | 3.69 → 4.31 | +18.5 (+14.7) | +1.09 | +0.008 | 0.4 | 43 |
| Dynamic Microphone | De-Plosive, De-Noise | 3.58 → 4.30 | +17.0 (+14.5) | +1.35 | +0.010 | 0.4 | 43 |
| Dynamic Microphone - Gentle | De-Plosive, De-Noise | 3.58 → 4.26 | +16.9 (+14.2) | +1.56 | +0.010 | 0.3 | 43 |
| Dynamic Microphone - Strong | De-Plosive, De-Noise | 3.58 → 4.30 | +17.0 (+14.5) | +1.36 | +0.010 | 0.4 | 43 |
| Condenser Microphone | De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.66 → 3.99 | +2.3 (+0.5) | +0.35 | -0.001 | 1.4 | 56 |
| Condenser Microphone - Gentle | De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.66 → 3.93 | +2.1 (+0.2) | +0.31 | +0.014 | 0.7 | 56 |
| Condenser Microphone - Strong | De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.66 → 3.99 | +2.0 (+0.7) | +0.22 | -0.007 | 1.6 | 56 |
| Broadcast Voice | De-Plosive, De-Noise, De-Breath, De-Ess | 3.27 → 3.92 | +11.2 (+7.4) | +1.54 | +0.019 | 1.0 | 56 |
| Broadcast Voice - Gentle | De-Plosive, De-Noise, De-Breath, De-Ess | 3.27 → 3.84 | +8.6 (+6.0) | +1.24 | +0.018 | 0.7 | 56 |
| Broadcast Voice - Strong | De-Plosive, De-Noise, De-Breath, De-Ess | 3.27 → 3.93 | +11.5 (+7.9) | +1.54 | +0.016 | 1.3 | 56 |
| Podcast Voice | De-Plosive, De-Noise, De-Reverb, De-Breath | 2.41 → 3.64 | +5.4 (+3.8) | +1.39 | +0.183 | 2.1 | 51 |
| Podcast Voice - Gentle | De-Plosive, De-Noise, De-Reverb, De-Breath | 2.41 → 3.45 | +4.7 (+3.5) | +0.88 | +0.169 | 1.4 | 51 |
| Podcast Voice - Strong | De-Plosive, De-Noise, De-Reverb, De-Breath | 2.41 → 3.65 | +5.4 (+3.9) | +1.41 | +0.183 | 2.1 | 51 |
| Audiobook Voice | De-Noise, Mouth De-Click, De-Breath | 3.62 → 3.99 | +3.5 (+2.2) | +0.44 | +0.011 | 0.7 | 53 |
| Audiobook Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | 3.62 → 3.95 | +3.6 (+2.3) | +0.37 | +0.010 | 0.6 | 53 |
| Audiobook Voice - Strong | De-Noise, Mouth De-Click, De-Breath | 3.62 → 4.02 | +3.3 (+2.2) | +0.43 | +0.010 | 0.8 | 53 |
| Streaming Voice | De-Noise | 3.55 → 4.22 | +4.1 (+1.1) | +0.29 | +0.005 | 0.7 | 5 |
| Streaming Voice - Gentle | De-Noise | 3.55 → 4.04 | +4.1 (+1.4) | +0.55 | +0.007 | 0.6 | 5 |
| Interview Voice | De-Noise, De-Reverb | 1.64 → 3.34 | +4.0 (+3.5) | +0.70 | +0.205 | 2.7 | 43 |
| Interview Voice - Gentle | De-Noise, De-Reverb | 1.64 → 3.09 | +3.6 (+3.4) | +0.59 | +0.187 | 2.5 | 43 |
| Interview Voice - Strong | De-Noise, De-Reverb | 1.64 → 3.37 | +4.0 (+3.5) | +0.72 | +0.209 | 2.7 | 43 |
| Telephone Voice | De-Noise | 3.23 → 4.06 | +1.0 (-3.9) | +0.57 | -0.001 | 0.1 | 32 |
| Telephone Voice - Gentle | De-Noise | 3.23 → 3.93 | +1.4 (-3.1) | +0.85 | -0.000 | 0.1 | 32 |
| Telephone Voice - Best Quality | De-Noise | 3.23 → 4.09 | +2.1 (+0.7) | +0.61 | -0.001 | 0.1 | 85 |
| Video Call Voice | De-Noise, De-Reverb | 1.59 → 2.56 | +1.6 (+1.4) | +0.36 | +0.053 | 2.8 | 5 |
| Video Call Voice - Gentle | De-Noise, De-Reverb | 1.59 → 2.45 | +1.6 (+1.5) | +0.32 | +0.052 | 2.4 | 5 |
| Video Call Voice - Strong | De-Noise, De-Reverb | 1.59 → 2.57 | +1.6 (+1.2) | +0.34 | +0.051 | 3.2 | 5 |
| Outdoor Voice | De-Wind, De-Noise | 3.29 → 4.27 | +10.9 (+9.0) | +0.60 | +0.007 | 0.2 | 43 |
| Outdoor Voice - Gentle | De-Wind, De-Noise | 3.29 → 4.07 | +10.3 (+8.7) | +0.86 | +0.007 | 0.2 | 43 |
| Outdoor Voice - Best Quality | De-Wind, De-Noise | 3.29 → 4.41 | +10.9 (+9.0) | +0.64 | +0.007 | 0.2 | 149 |
| Whisper Recording | De-Noise | - | +3.7 (-4.3) | +0.71 | -0.001 | 0.6 | 32 |
| Whisper Recording - Gentle | De-Noise | - | +3.8 (-2.4) | +0.60 | +0.002 | 0.4 | 32 |
| Whisper Recording - Strong | De-Noise | - | +3.6 (-4.5) | +0.69 | -0.001 | 0.6 | 32 |
| Spoken Word | De-Noise, De-Reverb, De-Breath | 1.70 → 3.38 | +4.1 (+3.9) | +1.08 | +0.191 | 2.4 | 51 |
| Spoken Word - Gentle | De-Noise, De-Reverb, De-Breath | 1.70 → 3.22 | +3.9 (+3.5) | +0.66 | +0.177 | 2.0 | 51 |
| Spoken Word - Strong | De-Noise, De-Reverb, De-Breath | 1.70 → 3.30 | +4.0 (+3.9) | +1.09 | +0.188 | 2.6 | 51 |
| Male Voice | De-Hum, De-Plosive, De-Noise | 3.65 → 4.47 | +20.9 (+18.0) | +1.40 | +0.007 | 0.2 | 43 |
| Male Voice - Gentle | De-Hum, De-Plosive, De-Noise | 3.65 → 4.29 | +20.1 (+17.5) | +1.39 | +0.007 | 0.2 | 43 |
| Male Voice - Strong | De-Hum, De-Plosive, De-Noise | 3.65 → 4.48 | +20.8 (+18.0) | +1.25 | +0.007 | 0.2 | 43 |
| Female Voice | De-Noise, De-Ess | 3.66 → 4.38 | +0.8 (-1.7) | +0.10 | +0.001 | 0.3 | 37 |
| Female Voice - Gentle | De-Noise, De-Ess | 3.66 → 4.30 | +0.2 (-1.6) | +0.45 | +0.003 | 0.2 | 37 |
| Female Voice - Strong | De-Noise, De-Ess | 3.66 → 4.38 | +1.9 (-2.2) | +0.04 | -0.003 | 0.4 | 37 |
| Bright Voice | De-Noise, Mouth De-Click, De-Ess | 4.06 → 4.42 | +3.6 (+1.8) | +0.16 | -0.008 | 0.6 | 69 |
| Bright Voice - Gentle | De-Noise, Mouth De-Click, De-Ess | 4.06 → 4.38 | +3.4 (+1.7) | +0.37 | -0.005 | 0.4 | 69 |
| Bright Voice - Strong | De-Noise, Mouth De-Click, De-Ess | 4.06 → 4.40 | +3.4 (+1.4) | +0.10 | -0.012 | 0.8 | 69 |
| Dark Voice | De-Noise, De-Reverb | 1.93 → 3.32 | +3.8 (+3.1) | +0.91 | +0.195 | 1.8 | 32 |
| Dark Voice - Gentle | De-Noise, De-Reverb | 1.93 → 3.08 | +3.4 (+2.7) | +0.64 | +0.177 | 1.5 | 32 |
| Dark Voice - Strong | De-Noise, De-Reverb | 1.93 → 3.32 | +3.8 (+3.1) | +0.89 | +0.195 | 1.8 | 32 |
| Intimate Voice | De-Noise, Mouth De-Click, De-Breath | 3.35 → 3.80 | +2.8 (+1.8) | +0.70 | +0.011 | 1.4 | 64 |
| Intimate Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | 3.35 → 3.61 | +3.1 (+2.1) | +0.53 | +0.013 | 1.0 | 64 |
| Intimate Voice - Strong | De-Noise, Mouth De-Click, De-Breath | 3.35 → 3.83 | +2.7 (+1.7) | +0.64 | +0.009 | 1.6 | 64 |
| Aggressive Voice | De-Clip, De-Plosive, De-Ess | 3.69 → 4.27 | +10.2 (+7.0) | +1.88 | +0.026 | 0.2 | 37 |
| Aggressive Voice - Gentle | De-Clip, De-Plosive, De-Ess | 3.69 → 4.22 | +9.2 (+5.9) | +1.75 | +0.026 | 0.1 | 37 |
| Aggressive Voice - Strong | De-Clip, De-Plosive, De-Ess | 3.69 → 4.26 | +11.1 (+8.8) | +1.86 | +0.024 | 0.3 | 37 |
| Soft Voice | De-Noise | 3.19 → 4.48 | +8.9 (+8.4) | +1.05 | +0.010 | 0.5 | 32 |
| Soft Voice - Gentle | De-Noise | 3.19 → 4.18 | +8.9 (+8.4) | +1.19 | +0.011 | 0.4 | 32 |
| Soft Voice - Best Quality | De-Noise | 3.19 → 4.52 | +8.8 (+8.4) | +1.03 | +0.011 | 0.4 | 85 |
| Compressed Voice | De-Noise, De-Breath | 3.18 → 3.80 | +5.9 (+3.4) | +0.05 | +0.003 | 2.5 | 51 |
| Compressed Voice - Gentle | De-Noise, De-Breath | 3.18 → 3.54 | +5.0 (+2.3) | +0.29 | +0.009 | 1.3 | 51 |
| Compressed Voice - Best Quality | De-Noise, De-Breath | 3.18 → 3.91 | +5.6 (+3.0) | -0.04 | -0.001 | 2.8 | 126 |

## Noise

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Broadband Hiss | De-Noise | 3.36 → 4.20 | +10.0 (+8.8) | +1.07 | +0.001 | 0.1 | 32 |
| Broadband Hiss - Gentle | De-Noise | 3.36 → 4.16 | +10.0 (+8.8) | +1.31 | +0.001 | 0.1 | 32 |
| Broadband Hiss - Best Quality | De-Noise | 3.36 → 4.28 | +10.1 (+9.0) | +1.13 | +0.000 | 0.1 | 85 |
| Fan Noise | De-Noise | 3.15 → 4.20 | +10.4 (+6.5) | +0.94 | +0.053 | 0.9 | 32 |
| Fan Noise - Gentle | De-Noise | 3.15 → 4.08 | +10.3 (+6.5) | +1.13 | +0.053 | 0.8 | 32 |
| Fan Noise - Best Quality | De-Noise | 3.15 → 4.28 | +10.4 (+5.9) | +0.94 | +0.052 | 0.8 | 85 |
| Air Conditioning | De-Noise | 3.07 → 4.29 | +9.7 (+7.8) | +0.95 | +0.018 | 0.7 | 32 |
| Air Conditioning - Gentle | De-Noise | 3.07 → 4.04 | +9.6 (+7.9) | +1.15 | +0.019 | 0.6 | 32 |
| Air Conditioning - Best Quality | De-Noise | 3.07 → 4.39 | +9.8 (+8.4) | +0.94 | +0.019 | 0.6 | 85 |
| Computer Noise | De-Noise | 2.82 → 4.23 | +6.9 (+2.9) | +0.92 | +0.020 | 0.8 | 32 |
| Computer Noise - Gentle | De-Noise | 2.82 → 4.08 | +6.9 (+3.0) | +1.15 | +0.020 | 0.8 | 32 |
| Computer Noise - Best Quality | De-Noise | 2.82 → 4.29 | +7.5 (+4.7) | +0.93 | +0.021 | 0.7 | 85 |
| Street Noise | De-Wind, De-Noise | 3.09 → 4.28 | +9.0 (+6.7) | +0.63 | +0.012 | 0.4 | 43 |
| Street Noise - Gentle | De-Wind, De-Noise | 3.09 → 4.18 | +9.1 (+6.9) | +1.06 | +0.013 | 0.4 | 43 |
| Street Noise - Best Quality | De-Wind, De-Noise | 3.09 → 4.35 | +9.2 (+7.2) | +0.61 | +0.012 | 0.3 | 149 |
| Traffic Noise | De-Wind, De-Noise | 3.54 → 4.43 | +17.2 (+15.4) | +0.86 | +0.012 | 0.3 | 43 |
| Traffic Noise - Gentle | De-Wind, De-Noise | 3.54 → 4.31 | +14.5 (+13.5) | +1.00 | +0.012 | 0.3 | 43 |
| Traffic Noise - Best Quality | De-Wind, De-Noise | 3.54 → 4.48 | +17.2 (+15.6) | +0.84 | +0.014 | 0.3 | 149 |
| Room Noise | De-Noise | 3.59 → 4.48 | +6.1 (+4.7) | +0.47 | +0.005 | 0.3 | 32 |
| Room Noise - Gentle | De-Noise | 3.59 → 4.30 | +6.2 (+4.8) | +0.72 | +0.005 | 0.2 | 32 |
| Room Noise - Best Quality | De-Noise | 3.59 → 4.49 | +6.1 (+5.0) | +0.44 | +0.004 | 0.3 | 85 |
| Static Noise | De-Crackle, De-Noise | 2.64 → 4.11 | +9.4 (+8.6) | +1.24 | +0.035 | 1.3 | 37 |
| Static Noise - Gentle | De-Crackle, De-Noise | 2.64 → 3.95 | +9.4 (+8.6) | +1.42 | +0.035 | 1.3 | 37 |
| Static Noise - Strong | De-Crackle, De-Noise | 2.64 → 4.11 | +9.4 (+8.6) | +1.24 | +0.034 | 1.3 | 37 |
| Electrical Noise | De-Hum, De-Noise | 2.71 → 4.07 | +10.5 (+7.9) | +1.15 | +0.018 | 1.6 | 32 |
| Electrical Noise - Gentle | De-Hum, De-Noise | 2.71 → 3.78 | +10.5 (+7.9) | +1.23 | +0.019 | 1.4 | 32 |
| Electrical Noise - Best Quality | De-Hum, De-Noise | 2.71 → 4.13 | +10.6 (+7.9) | +1.12 | +0.019 | 1.6 | 85 |
| Background Crowd | De-Noise | 2.08 → 3.16 | +5.3 (+4.0) | +0.66 | +0.101 | 1.3 | 32 |
| Background Crowd - Gentle | De-Noise | 2.08 → 2.96 | +5.2 (+4.0) | +0.60 | +0.099 | 1.1 | 32 |
| Background Crowd - Strong | De-Noise | 2.08 → 3.19 | +5.3 (+3.9) | +0.63 | +0.101 | 1.4 | 32 |
| Outdoor Noise | De-Wind, De-Noise | 2.77 → 4.25 | +11.7 (+10.6) | +0.87 | +0.031 | 1.4 | 43 |
| Outdoor Noise - Gentle | De-Wind, De-Noise | 2.77 → 4.13 | +11.7 (+10.6) | +1.11 | +0.032 | 1.3 | 43 |
| Outdoor Noise - Best Quality | De-Wind, De-Noise | 2.77 → 4.46 | +11.9 (+10.7) | +1.01 | +0.034 | 1.3 | 149 |
| Windy Recording | De-Wind, De-Noise | 3.03 → 4.21 | +14.6 (+11.6) | +0.94 | +0.042 | 0.6 | 32 |
| Windy Recording - Gentle | De-Wind, De-Noise | 3.03 → 4.20 | +14.2 (+11.3) | +1.28 | +0.042 | 0.6 | 32 |
| Windy Recording - Strong | De-Wind, De-Noise | 3.03 → 4.21 | +14.6 (+11.6) | +0.93 | +0.042 | 0.6 | 32 |
| Hum 50 Hz | De-Hum | 3.90 → 4.08 | +14.8 (+14.6) | +1.52 | +0.033 | 0.0 | 0 |
| Hum 50 Hz - Gentle | De-Hum | 3.90 → 4.09 | +14.3 (+14.1) | +1.43 | +0.032 | 0.0 | 0 |
| Hum 60 Hz | De-Hum | 3.96 → 4.08 | +14.5 (+14.0) | +1.46 | +0.019 | 0.0 | 0 |
| Hum 60 Hz - Gentle | De-Hum | 3.96 → 4.13 | +14.1 (+13.6) | +1.37 | +0.019 | 0.0 | 0 |
| Hum 60 Hz - Strong | De-Hum | 3.96 → 4.08 | +14.5 (+14.0) | +1.46 | +0.019 | 0.0 | 0 |
| Harmonic Hum | De-Hum | 3.72 → 4.03 | +14.0 (+11.7) | +1.54 | +0.037 | 0.0 | 0 |
| Harmonic Hum - Gentle | De-Hum | 3.72 → 4.05 | +13.6 (+11.5) | +1.48 | +0.036 | 0.0 | 0 |
| Harmonic Hum - Strong | De-Hum | 3.72 → 4.03 | +14.0 (+11.7) | +1.54 | +0.037 | 0.0 | 0 |
| Radio Interference | De-Hum, De-Noise | 2.83 → 4.09 | +8.6 (+6.5) | +0.67 | +0.028 | 0.8 | 32 |
| Radio Interference - Gentle | De-Hum, De-Noise | 2.83 → 4.01 | +8.6 (+6.5) | +1.02 | +0.028 | 0.8 | 32 |
| Radio Interference - Best Quality | De-Hum, De-Noise | 2.83 → 4.15 | +8.6 (+6.7) | +0.73 | +0.028 | 0.8 | 85 |
| Recording Noise | De-Noise | 3.38 → 4.15 | +5.6 (+2.0) | +0.27 | -0.008 | 0.5 | 32 |
| Recording Noise - Gentle | De-Noise | 3.38 → 4.11 | +5.7 (+2.2) | +0.68 | -0.008 | 0.5 | 32 |
| High Noise Floor | De-Noise | 2.63 → 4.07 | +10.1 (+8.4) | +1.29 | +0.025 | 1.2 | 32 |
| High Noise Floor - Gentle | De-Noise | 2.63 → 3.95 | +10.2 (+8.5) | +1.66 | +0.025 | 1.2 | 32 |
| High Noise Floor - Best Quality | De-Noise | 2.63 → 4.16 | +10.1 (+8.4) | +1.22 | +0.025 | 1.1 | 85 |
| Low SNR Recording | De-Noise | 1.48 → 3.53 | +8.3 (+7.6) | +0.83 | +0.143 | 5.0 | 32 |
| Low SNR Recording - Gentle | De-Noise | 1.48 → 3.27 | +8.3 (+7.6) | +1.00 | +0.143 | 4.8 | 32 |
| Low SNR Recording - Best Quality | De-Noise | 1.48 → 3.66 | +8.5 (+7.9) | +0.86 | +0.153 | 4.6 | 85 |
| Extreme Noise | De-Wind, De-Noise | 1.23 → 3.15 | +11.0 (+9.8) | +0.45 | +0.164 | 6.3 | 32 |
| Extreme Noise - Gentle | De-Wind, De-Noise | 1.23 → 3.04 | +11.0 (+9.8) | +0.57 | +0.164 | 6.1 | 32 |
| Extreme Noise - Strong | De-Wind, De-Noise | 1.23 → 3.15 | +11.0 (+9.8) | +0.44 | +0.164 | 6.3 | 32 |

## De-Reverb

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Small Room | De-Reverb | 2.56 → 3.62 | +3.5 (+2.3) | +1.21 | +0.177 | 1.4 | 32 |
| Small Room - Gentle | De-Reverb | 2.56 → 3.54 | +3.2 (+2.2) | +0.90 | +0.164 | 1.1 | 32 |
| Small Room - Strong | De-Reverb | 2.56 → 3.63 | +3.5 (+2.3) | +1.35 | +0.181 | 1.5 | 32 |
| Bedroom | De-Reverb, De-Noise | 1.49 → 2.61 | +3.2 (+2.9) | +0.47 | +0.157 | 2.2 | 43 |
| Bedroom - Gentle | De-Reverb, De-Noise | 1.49 → 2.36 | +3.0 (+2.6) | +0.49 | +0.143 | 1.6 | 43 |
| Bedroom - Strong | De-Reverb, De-Noise | 1.49 → 2.54 | +3.2 (+2.9) | +0.41 | +0.159 | 2.3 | 43 |
| Kitchen | De-Reverb, De-Noise | 1.56 → 2.89 | +3.5 (+2.9) | +0.49 | +0.153 | 2.5 | 43 |
| Kitchen - Gentle | De-Reverb, De-Noise | 1.56 → 2.93 | +3.4 (+2.9) | +0.49 | +0.151 | 2.4 | 43 |
| Kitchen - Strong | De-Reverb, De-Noise | 1.56 → 2.84 | +3.4 (+2.8) | +0.51 | +0.152 | 2.5 | 43 |
| Bathroom | De-Reverb | 1.78 → 2.74 | +3.0 (+2.5) | +0.68 | +0.277 | 3.5 | 32 |
| Bathroom - Gentle | De-Reverb | 1.78 → 2.51 | +2.5 (+2.1) | +0.40 | +0.234 | 2.9 | 32 |
| Bathroom - Strong | De-Reverb | 1.78 → 2.80 | +3.2 (+2.5) | +0.85 | +0.290 | 3.9 | 32 |
| Hall | De-Reverb | 1.52 → 2.75 | +3.5 (+2.3) | +0.83 | +0.282 | 3.9 | 32 |
| Hall - Gentle | De-Reverb | 1.52 → 2.59 | +2.9 (+1.9) | +0.48 | +0.237 | 2.8 | 32 |
| Hall - Strong | De-Reverb | 1.52 → 2.60 | +3.5 (+2.3) | +0.81 | +0.284 | 4.2 | 32 |
| Large Room | De-Reverb | 1.97 → 3.35 | +4.3 (+3.6) | +1.12 | +0.260 | 2.9 | 32 |
| Large Room - Gentle | De-Reverb | 1.97 → 3.22 | +3.7 (+3.3) | +0.69 | +0.234 | 2.2 | 32 |
| Large Room - Strong | De-Reverb | 1.97 → 3.22 | +4.3 (+3.6) | +1.10 | +0.261 | 3.0 | 32 |
| Studio Room | De-Reverb | 2.04 → 2.75 | +2.6 (+1.3) | +0.41 | +0.082 | 0.8 | 32 |
| Studio Room - Gentle | De-Reverb | 2.04 → 2.65 | +2.4 (+1.4) | +0.32 | +0.075 | 0.6 | 32 |
| Studio Room - Strong | De-Reverb | 2.04 → 2.75 | +2.6 (+1.3) | +0.41 | +0.082 | 0.8 | 32 |
| Office | De-Reverb, De-Noise | 1.98 → 3.52 | +3.4 (+2.7) | +0.72 | +0.221 | 2.4 | 43 |
| Office - Gentle | De-Reverb, De-Noise | 1.98 → 3.46 | +3.3 (+2.6) | +0.62 | +0.211 | 2.2 | 43 |
| Office - Strong | De-Reverb, De-Noise | 1.98 → 3.46 | +3.5 (+2.8) | +0.79 | +0.227 | 2.6 | 43 |
| Church | De-Reverb | 1.73 → 2.63 | +3.4 (+2.7) | +0.74 | +0.229 | 2.7 | 32 |
| Church - Gentle | De-Reverb | 1.73 → 2.59 | +3.2 (+2.6) | +0.63 | +0.220 | 2.4 | 32 |
| Church - Strong | De-Reverb | 1.73 → 2.63 | +3.5 (+2.8) | +0.83 | +0.235 | 2.9 | 32 |
| Outdoor Reflections | De-Reverb, De-Wind, De-Noise | 2.28 → 3.54 | +3.6 (+2.5) | +0.95 | +0.097 | 1.3 | 43 |
| Outdoor Reflections - Gentle | De-Reverb, De-Wind, De-Noise | 2.28 → 3.34 | +3.3 (+2.3) | +0.76 | +0.090 | 1.1 | 43 |
| Outdoor Reflections - Strong | De-Reverb, De-Wind, De-Noise | 2.28 → 3.59 | +3.6 (+2.4) | +0.98 | +0.097 | 1.4 | 43 |
| Long Reverb | De-Reverb | 1.67 → 2.68 | +3.3 (+2.0) | +0.81 | +0.234 | 2.5 | 32 |
| Long Reverb - Gentle | De-Reverb | 1.67 → 2.48 | +2.9 (+1.8) | +0.55 | +0.211 | 2.0 | 32 |
| Long Reverb - Strong | De-Reverb | 1.67 → 2.72 | +3.4 (+2.1) | +0.97 | +0.241 | 2.7 | 32 |
| Early Reflection Control | De-Reverb | 1.52 → 2.94 | +4.2 (+3.1) | +0.73 | +0.217 | 2.8 | 32 |
| Early Reflection Control - Gentle | De-Reverb | 1.52 → 2.69 | +3.7 (+2.8) | +0.50 | +0.196 | 2.3 | 32 |
| Early Reflection Control - Strong | De-Reverb | 1.52 → 2.98 | +4.3 (+3.1) | +0.85 | +0.223 | 3.1 | 32 |
| Late Tail Reduction | De-Reverb | 2.17 → 3.67 | +0.0 (-0.5) | +0.32 | +0.033 | 3.6 | 32 |
| Late Tail Reduction - Gentle | De-Reverb | 2.17 → 3.45 | +0.9 (+0.3) | +0.46 | +0.047 | 2.8 | 32 |
| Late Tail Reduction - Strong | De-Reverb | 2.17 → 3.76 | -0.4 (-0.9) | +0.01 | +0.022 | 4.2 | 32 |
| Dialogue Dereverb | De-Reverb, De-Noise | 1.78 → 3.08 | +2.8 (+2.5) | +0.57 | +0.202 | 2.8 | 32 |
| Dialogue Dereverb - Gentle | De-Reverb, De-Noise | 1.78 → 2.83 | +2.5 (+2.2) | +0.42 | +0.170 | 2.3 | 32 |
| Dialogue Dereverb - Strong | De-Reverb, De-Noise | 1.78 → 3.04 | +2.9 (+2.6) | +0.60 | +0.211 | 3.0 | 32 |
| Vocal Dereverb | De-Reverb | - | +2.1 (+1.4) | +1.41 | +0.124 | 1.8 | 32 |
| Vocal Dereverb - Gentle | De-Reverb | - | +1.9 (+1.3) | +1.11 | +0.124 | 1.5 | 32 |

## Click & Mouth

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Light Clicks | De-Click | 4.26 → 4.26 | +10.0 (+0.5) | +0.18 | +0.000 | 0.0 | 8 |
| Light Clicks - Gentle | De-Click | 4.26 → 4.26 | +8.9 (+0.5) | +0.18 | +0.000 | 0.0 | 8 |
| Light Clicks - Strong | De-Click | 4.26 → 4.26 | +9.3 (+1.7) | +0.18 | +0.000 | 0.0 | 8 |
| Heavy Clicks | De-Click | 2.93 → 4.21 | +26.8 (+15.4) | +1.91 | +0.007 | 0.1 | 8 |
| Heavy Clicks - Gentle | De-Click | 2.93 → 4.22 | +23.1 (+14.5) | +1.90 | +0.007 | 0.1 | 8 |
| Heavy Clicks - Strong | De-Click | 2.93 → 4.23 | +22.4 (+14.5) | +1.89 | +0.007 | 0.1 | 8 |
| Digital Clicks | De-Click | 3.82 → 4.50 | +12.2 (+7.7) | +0.97 | +0.002 | 0.0 | 8 |
| Digital Clicks - Gentle | De-Click | 3.82 → 4.50 | +13.1 (+7.7) | +0.97 | +0.002 | 0.0 | 8 |
| Digital Clicks - Strong | De-Click | 3.82 → 4.50 | +9.5 (+7.1) | +0.93 | +0.002 | 0.1 | 8 |
| Vinyl Clicks | De-Click, De-Crackle | 3.27 → 4.03 | +4.7 (+2.9) | +1.70 | +0.011 | 0.0 | 46 |
| Vinyl Clicks - Gentle | De-Click, De-Crackle | 3.27 → 4.04 | +4.4 (+3.1) | +1.69 | +0.011 | 0.0 | 46 |
| Vinyl Clicks - Strong | De-Click, De-Crackle | 3.27 → 3.97 | +4.1 (+2.8) | +1.66 | +0.011 | 0.1 | 46 |
| Mouth Clicks | Mouth De-Click | 4.21 → 4.25 | +4.0 (+2.9) | +0.60 | +0.003 | 0.0 | 32 |
| Mouth Clicks - Gentle | Mouth De-Click | 4.21 → 4.24 | +4.4 (+2.7) | +0.52 | +0.003 | 0.0 | 32 |
| Mouth Clicks - Strong | Mouth De-Click | 4.21 → 4.25 | +4.2 (+2.8) | +0.61 | +0.003 | 0.0 | 32 |
| Lip Smacks | Mouth De-Click | 4.40 → 4.41 | +1.3 (-0.7) | +0.30 | -0.001 | 0.2 | 32 |
| Lip Smacks - Gentle | Mouth De-Click | 4.40 → 4.40 | +2.1 (+0.5) | +0.36 | -0.001 | 0.1 | 32 |
| Lip Smacks - Strong | Mouth De-Click | 4.40 → 4.41 | +0.4 (-1.4) | +0.33 | -0.002 | 0.2 | 32 |
| Tongue Clicks | Mouth De-Click | 4.20 → 4.24 | +3.2 (+1.3) | +0.52 | +0.002 | 0.1 | 32 |
| Tongue Clicks - Gentle | Mouth De-Click | 4.20 → 4.23 | +3.4 (+1.6) | +0.47 | +0.002 | 0.1 | 32 |
| Tongue Clicks - Strong | Mouth De-Click | 4.20 → 4.24 | +3.2 (+1.2) | +0.54 | +0.002 | 0.1 | 32 |
| Dry Mouth | Mouth De-Click | 4.34 → 4.36 | +1.5 (-0.9) | +0.41 | -0.002 | 0.1 | 32 |
| Dry Mouth - Gentle | Mouth De-Click | 4.34 → 4.35 | +1.8 (-0.4) | +0.46 | -0.001 | 0.1 | 32 |
| Dry Mouth - Strong | Mouth De-Click | 4.34 → 4.36 | +1.3 (-0.8) | +0.42 | -0.002 | 0.1 | 32 |
| Repeated Clicks | De-Click | 2.58 → 4.05 | +4.8 (+3.7) | +1.77 | +0.019 | 0.1 | 8 |
| Repeated Clicks - Gentle | De-Click | 2.58 → 4.06 | +4.8 (+3.7) | +1.76 | +0.019 | 0.1 | 8 |
| Repeated Clicks - Strong | De-Click | 2.58 → 4.07 | +4.8 (+3.8) | +1.75 | +0.019 | 0.1 | 8 |
| Crackle | De-Crackle | 3.68 → 4.38 | +6.6 (+4.1) | +1.23 | +0.006 | 0.1 | 5 |
| Crackle - Gentle | De-Crackle | 3.68 → 4.38 | +8.4 (+6.1) | +1.21 | +0.006 | 0.0 | 5 |
| Crackle - Strong | De-Crackle | 3.68 → 4.38 | +5.9 (+3.1) | +1.23 | +0.005 | 0.1 | 5 |
| Dense Crackle | De-Crackle | 2.55 → 4.09 | +10.2 (+7.7) | +1.90 | +0.031 | 0.1 | 5 |
| Dense Crackle - Gentle | De-Crackle | 2.55 → 4.04 | +10.2 (+7.7) | +1.86 | +0.031 | 0.1 | 5 |
| Dense Crackle - Strong | De-Crackle | 2.55 → 4.10 | +9.6 (+7.8) | +1.91 | +0.030 | 0.1 | 5 |
| Surface Noise | De-Crackle, De-Noise | 3.30 → 4.24 | +7.9 (+5.8) | +0.99 | -0.003 | 0.6 | 37 |
| Surface Noise - Gentle | De-Crackle, De-Noise | 3.30 → 4.15 | +8.0 (+5.9) | +1.29 | -0.002 | 0.5 | 37 |
| Surface Noise - Strong | De-Crackle, De-Noise | 3.30 → 4.24 | +8.0 (+5.8) | +1.02 | -0.003 | 0.6 | 37 |
| Recording Glitches | De-Click | 3.76 → 4.04 | +0.1 (-0.1) | +0.15 | -0.001 | 0.2 | 8 |
| Recording Glitches - Gentle | De-Click | 3.76 → 4.02 | +0.1 (-0.1) | +0.22 | +0.001 | 0.0 | 8 |
| Recording Glitches - Strong | De-Click | 3.76 → 4.04 | +0.0 (-0.3) | +0.15 | -0.001 | 0.2 | 8 |
| Transient Repair | De-Click | 3.33 → 3.53 | +3.5 (+2.0) | +0.59 | +0.002 | 0.1 | 48 |
| Transient Repair - Gentle | De-Click | 3.33 → 3.54 | +3.0 (+1.4) | +0.56 | +0.001 | 0.1 | 48 |
| Transient Repair - Strong | De-Click | 3.33 → 3.60 | +3.8 (+2.1) | +0.60 | +0.001 | 0.1 | 48 |
| Extreme Click Repair | De-Click, De-Crackle | 2.14 → 3.78 | +8.2 (+5.6) | +1.71 | +0.076 | 0.1 | 12 |
| Extreme Click Repair - Gentle | De-Click, De-Crackle | 2.14 → 3.65 | +7.6 (+5.9) | +1.69 | +0.074 | 0.1 | 12 |
| Extreme Click Repair - Strong | De-Click, De-Crackle | 2.14 → 3.82 | +8.6 (+5.5) | +1.81 | +0.077 | 0.1 | 12 |

## Breath

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Natural Breath | De-Breath | 3.85 → 4.00 | +6.4 (+3.9) | +0.53 | +0.004 | 0.5 | 51 |
| Natural Breath - Gentle | De-Breath | 3.85 → 3.98 | +7.7 (+4.6) | +0.53 | +0.007 | 0.5 | 51 |
| Natural Breath - Strong | De-Breath | 3.85 → 4.04 | +3.8 (+2.3) | +0.49 | -0.009 | 0.7 | 51 |
| Soft Breath | De-Breath | 3.88 → 3.99 | +4.6 (-2.6) | -0.00 | +0.001 | 0.1 | 51 |
| Soft Breath - Gentle | De-Breath | 3.88 → 3.99 | +5.5 (-2.0) | -0.01 | +0.002 | 0.1 | 51 |
| Soft Breath - Strong | De-Breath | 3.88 → 3.98 | +3.5 (-2.9) | -0.01 | -0.000 | 0.2 | 51 |
| Strong Breath | De-Breath | 3.72 → 4.02 | +10.0 (+7.3) | +0.11 | +0.017 | 0.7 | 51 |
| Strong Breath - Gentle | De-Breath | 3.72 → 3.99 | +10.1 (+7.3) | +0.09 | +0.022 | 0.5 | 51 |
| Strong Breath - Strong | De-Breath | 3.72 → 4.02 | +9.0 (+6.9) | -0.06 | +0.002 | 1.0 | 51 |
| Loud Inhalation | De-Breath | 3.28 → 3.92 | +9.0 (+1.7) | -0.28 | +0.007 | 1.2 | 51 |
| Loud Inhalation - Gentle | De-Breath | 3.28 → 3.81 | +9.6 (+4.3) | +0.08 | +0.013 | 0.8 | 51 |
| Loud Inhalation - Strong | De-Breath | 3.28 → 3.97 | +7.5 (-1.0) | -0.52 | -0.007 | 1.7 | 51 |
| Long Exhalation | De-Breath | 3.69 → 3.93 | +8.4 (+3.5) | +0.00 | +0.013 | 0.2 | 51 |
| Long Exhalation - Gentle | De-Breath | 3.69 → 3.93 | +7.4 (+3.4) | +0.01 | +0.012 | 0.1 | 51 |
| Long Exhalation - Strong | De-Breath | 3.69 → 3.93 | +8.9 (+3.5) | -0.04 | +0.012 | 0.2 | 51 |
| Podcast Breath | De-Breath, De-Noise | 3.53 → 4.14 | +6.4 (+5.7) | +0.50 | +0.007 | 0.8 | 51 |
| Podcast Breath - Gentle | De-Breath, De-Noise | 3.53 → 4.08 | +6.8 (+6.3) | +0.50 | +0.009 | 0.6 | 51 |
| Podcast Breath - Strong | De-Breath, De-Noise | 3.53 → 4.14 | +6.4 (+5.7) | +0.50 | +0.007 | 0.8 | 51 |
| Audiobook Breath | De-Breath, De-Noise | 3.60 → 4.16 | +8.5 (+4.9) | +0.27 | -0.001 | 0.4 | 51 |
| Audiobook Breath - Gentle | De-Breath, De-Noise | 3.60 → 4.05 | +7.2 (+4.9) | +0.28 | -0.002 | 0.3 | 51 |
| Audiobook Breath - Strong | De-Breath, De-Noise | 3.60 → 4.18 | +8.2 (+4.4) | +0.28 | -0.003 | 0.5 | 51 |
| Singing Breath | De-Breath | - | +14.8 (+10.9) | +0.24 | +0.023 | 0.7 | 51 |
| Singing Breath - Gentle | De-Breath | - | +14.5 (+10.9) | +0.23 | +0.023 | 0.6 | 51 |
| Singing Breath - Strong | De-Breath | - | +10.7 (+8.9) | +0.23 | +0.015 | 0.9 | 51 |
| Breath Control | De-Breath | 3.76 → 3.95 | +8.2 (-0.9) | +0.01 | +0.012 | 0.3 | 51 |
| Breath Control - Gentle | De-Breath | 3.76 → 3.94 | +7.1 (-0.8) | +0.01 | +0.011 | 0.3 | 51 |
| Breath Control - Strong | De-Breath | 3.76 → 3.97 | +7.7 (-1.1) | -0.09 | +0.010 | 0.4 | 51 |
| Breath Removal | De-Breath | 3.54 → 3.87 | +4.4 (+0.2) | +0.03 | -0.001 | 0.2 | 51 |

## De-Ess

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Aggressive S | De-Ess | - | +6.1 (+3.1) | -0.04 | -0.018 | 0.6 | 5 |
| Aggressive S - Gentle | De-Ess | - | +5.1 (+2.5) | +0.04 | -0.011 | 0.4 | 5 |
| Aggressive S - Strong | De-Ess | - | +6.2 (+3.4) | -0.19 | -0.027 | 0.8 | 5 |
| Bright Female S | De-Ess | - | +4.4 (+1.3) | -0.19 | -0.005 | 0.3 | 5 |
| Bright Female S - Gentle | De-Ess | - | +3.9 (+0.7) | -0.07 | -0.003 | 0.2 | 5 |
| Bright Female S - Strong | De-Ess | - | +4.5 (+2.9) | -0.38 | -0.008 | 0.5 | 5 |
| Bright Male S | De-Ess | - | +3.6 (+2.0) | -0.18 | -0.009 | 0.4 | 5 |
| Bright Male S - Gentle | De-Ess | - | +3.3 (+1.8) | -0.09 | -0.005 | 0.2 | 5 |
| Bright Male S - Strong | De-Ess | - | +3.4 (+1.8) | -0.32 | -0.016 | 0.6 | 5 |
| Long Sibilance | De-Ess | - | +2.3 (-0.7) | -0.07 | -0.003 | 0.3 | 5 |
| Long Sibilance - Gentle | De-Ess | - | +1.5 (-0.5) | -0.03 | -0.001 | 0.1 | 5 |
| Long Sibilance - Strong | De-Ess | - | +2.4 (-1.1) | -0.14 | -0.007 | 0.5 | 5 |
| Short Sibilance | De-Ess | - | +2.0 (-0.0) | -0.20 | -0.004 | 0.2 | 5 |
| Short Sibilance - Gentle | De-Ess | - | +1.6 (-0.0) | -0.10 | -0.002 | 0.1 | 5 |
| Short Sibilance - Strong | De-Ess | - | +2.9 (-0.0) | -0.29 | -0.006 | 0.2 | 5 |
| Singing Sibilance | De-Ess | - | +2.7 (+0.5) | -0.02 | -0.002 | 0.1 | 5 |
| Singing Sibilance - Gentle | De-Ess | - | +2.0 (+0.0) | -0.01 | -0.001 | 0.0 | 5 |
| Singing Sibilance - Strong | De-Ess | - | +3.3 (+0.8) | -0.06 | -0.004 | 0.1 | 5 |
| Podcast De-Ess | De-Ess, De-Noise | 4.00 → 4.46 | +1.2 (-3.7) | -0.24 | -0.005 | 0.3 | 37 |
| Podcast De-Ess - Gentle | De-Ess, De-Noise | 4.00 → 4.41 | +0.4 (-2.7) | +0.11 | -0.002 | 0.1 | 37 |
| Podcast De-Ess - Strong | De-Ess, De-Noise | 4.00 → 4.47 | +1.3 (-4.1) | -0.44 | -0.008 | 0.4 | 37 |
| Extreme Sibilance | De-Ess | - | +4.4 (+2.6) | +0.43 | -0.004 | 0.4 | 5 |
| Extreme Sibilance - Gentle | De-Ess | - | +2.8 (+1.1) | +0.37 | -0.001 | 0.2 | 5 |
| Extreme Sibilance - Strong | De-Ess | - | +6.1 (+4.1) | +0.42 | -0.010 | 0.6 | 5 |

## De-Clip

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Soft Clipping | De-Clip | 3.61 → 4.35 | +4.4 (+1.1) | +0.68 | +0.031 | 0.0 | 0 |
| Soft Clipping - Gentle | De-Clip | 3.61 → 4.37 | +4.7 (+1.0) | +0.69 | +0.030 | 0.0 | 0 |
| Soft Clipping - Strong | De-Clip | 3.61 → 4.36 | +4.0 (+1.1) | +0.66 | +0.032 | 0.0 | 0 |
| Hard Clipping | De-Clip | 3.18 → 4.11 | +10.9 (+9.1) | +0.89 | +0.041 | 0.0 | 45 |
| Hard Clipping - Low Latency | De-Clip | 3.18 → 4.09 | +8.6 (+5.8) | +0.79 | +0.038 | 0.1 | 4 |
| Hard Clipping - Best Quality | De-Clip | 3.18 → 4.11 | +11.0 (+9.2) | +0.88 | +0.041 | 0.0 | 56 |
| ADC Clipping | De-Clip | 3.64 → 4.18 | +15.1 (+8.9) | +0.73 | +0.015 | 0.0 | 45 |
| ADC Clipping - Low Latency | De-Clip | 3.64 → 4.18 | +13.6 (+6.9) | +0.68 | +0.014 | 0.0 | 4 |
| ADC Clipping - Best Quality | De-Clip | 3.64 → 4.19 | +15.8 (+8.7) | +0.74 | +0.015 | 0.0 | 56 |
| Digital Distortion | De-Clip | 3.01 → 4.26 | +9.3 (+7.0) | +1.43 | +0.063 | 0.2 | 45 |
| Digital Distortion - Low Latency | De-Clip | 3.01 → 4.14 | +7.4 (+4.6) | +0.96 | +0.053 | 0.3 | 4 |
| Digital Distortion - Best Quality | De-Clip | 3.01 → 4.26 | +9.7 (+7.0) | +1.42 | +0.063 | 0.2 | 56 |
| Vocal Clipping | De-Clip | - | +16.9 (+8.3) | +0.71 | +0.029 | 0.0 | 45 |
| Vocal Clipping - Low Latency | De-Clip | - | +14.7 (+5.6) | +0.62 | +0.025 | 0.1 | 4 |
| Vocal Clipping - Best Quality | De-Clip | - | +17.0 (+8.2) | +0.71 | +0.029 | 0.0 | 56 |
| Music Clipping | De-Clip | - | +11.0 (+6.5) | +0.69 | +0.012 | 0.0 | 107 |
| Music Clipping - Low Latency | De-Clip | - | +9.8 (+4.4) | +0.59 | +0.011 | 0.0 | 4 |
| Music Clipping - Best Quality | De-Clip | - | +11.0 (+6.5) | +0.68 | +0.012 | 0.0 | 171 |
| Extreme Clipping | De-Clip | 2.09 → 3.59 | +7.0 (+3.7) | +1.66 | +0.117 | 0.8 | 107 |
| Extreme Clipping - Low Latency | De-Clip | 2.09 → 3.51 | +5.7 (+2.0) | +1.18 | +0.107 | 0.7 | 4 |
| Extreme Clipping - Best Quality | De-Clip | 2.09 → 3.67 | +7.2 (+3.4) | +1.65 | +0.114 | 0.8 | 171 |

## De-Bleed

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Drum Bleed | De-Bleed | 2.26 → 3.87 | +10.7 (+8.9) | +1.88 | +0.151 | 1.0 | 32 |
| Drum Bleed - Gentle | De-Bleed | 2.26 → 3.85 | +10.7 (+8.9) | +1.87 | +0.153 | 0.8 | 32 |
| Drum Bleed - Strong | De-Bleed | 2.26 → 3.89 | +10.6 (+8.9) | +1.86 | +0.148 | 1.1 | 32 |
| Snare Bleed | De-Bleed | 2.65 → 3.88 | +7.7 (+7.2) | +1.29 | +0.084 | 0.6 | 32 |
| Snare Bleed - Gentle | De-Bleed | 2.65 → 3.80 | +7.6 (+7.1) | +1.26 | +0.086 | 0.5 | 32 |
| Snare Bleed - Strong | De-Bleed | 2.65 → 3.89 | +7.7 (+7.1) | +1.29 | +0.083 | 0.7 | 32 |
| Cymbal Bleed | De-Bleed | 3.05 → 4.18 | +13.1 (+11.8) | +2.60 | +0.024 | 0.3 | 32 |
| Cymbal Bleed - Gentle | De-Bleed | 3.05 → 4.14 | +13.0 (+11.7) | +2.61 | +0.024 | 0.3 | 32 |
| Cymbal Bleed - Strong | De-Bleed | 3.05 → 4.19 | +13.1 (+11.8) | +2.59 | +0.024 | 0.4 | 32 |
| Vocal Bleed | De-Bleed | 2.47 → 3.75 | +8.9 (+7.0) | +1.73 | +0.161 | 0.8 | 32 |
| Vocal Bleed - Gentle | De-Bleed | 2.47 → 3.70 | +8.9 (+7.1) | +1.71 | +0.161 | 0.7 | 32 |
| Vocal Bleed - Strong | De-Bleed | 2.47 → 3.75 | +8.8 (+6.8) | +1.73 | +0.159 | 0.9 | 32 |
| Guitar Bleed | De-Bleed | 1.77 → 4.04 | +14.1 (+10.6) | +2.44 | +0.333 | 1.0 | 32 |
| Guitar Bleed - Gentle | De-Bleed | 1.77 → 4.03 | +14.4 (+11.1) | +2.41 | +0.335 | 0.9 | 32 |
| Guitar Bleed - Strong | De-Bleed | 1.77 → 4.04 | +13.8 (+10.1) | +2.43 | +0.331 | 1.1 | 32 |
| Room Microphone Bleed | De-Bleed, De-Reverb | 1.28 → 2.81 | +4.4 (+3.7) | +0.97 | +0.304 | 3.4 | 43 |
| Room Microphone Bleed - Gentle | De-Bleed, De-Reverb | 1.28 → 2.51 | +4.1 (+3.5) | +0.61 | +0.278 | 2.3 | 43 |
| Room Microphone Bleed - Strong | De-Bleed, De-Reverb | 1.28 → 2.78 | +4.4 (+3.6) | +0.91 | +0.303 | 3.7 | 43 |
| Instrument Bleed | De-Bleed | 1.97 → 4.00 | +16.1 (+14.4) | +2.25 | +0.170 | 0.6 | 32 |
| Instrument Bleed - Gentle | De-Bleed | 1.97 → 3.99 | +16.4 (+14.7) | +2.24 | +0.171 | 0.5 | 32 |
| Instrument Bleed - Strong | De-Bleed | 1.97 → 4.00 | +15.6 (+13.9) | +2.25 | +0.169 | 0.6 | 32 |
| Dialogue Bleed | De-Bleed, De-Noise | 2.34 → 3.96 | +8.4 (+7.0) | +1.12 | +0.147 | 0.9 | 43 |
| Dialogue Bleed - Gentle | De-Bleed, De-Noise | 2.34 → 3.92 | +8.5 (+7.1) | +1.40 | +0.150 | 0.7 | 43 |
| Dialogue Bleed - Strong | De-Bleed, De-Noise | 2.34 → 3.98 | +8.3 (+6.9) | +1.09 | +0.144 | 1.0 | 43 |
| Drums Behind Voice | De-Bleed | 2.37 → 3.46 | +8.4 (+5.8) | +1.65 | +0.113 | 1.4 | 32 |
| Drums Behind Voice - Gentle | De-Bleed | 2.37 → 3.32 | +8.2 (+5.7) | +1.34 | +0.110 | 1.2 | 32 |
| Band Behind Voice | De-Bleed | 1.43 → 3.35 | +7.4 (+7.0) | +1.19 | +0.191 | 1.9 | 32 |
| Band Behind Voice - Gentle | De-Bleed | 1.43 → 3.27 | +7.4 (+7.0) | +1.16 | +0.190 | 1.8 | 32 |
| Guitar Behind Voice | De-Bleed | 1.56 → 3.11 | +5.9 (+4.9) | +0.74 | +0.197 | 2.7 | 32 |
| Guitar Behind Voice - Gentle | De-Bleed | 1.56 → 3.02 | +5.9 (+5.0) | +0.72 | +0.196 | 2.6 | 32 |
| Speaker Behind Voice | De-Bleed | 2.89 → 3.32 | +2.2 (+1.3) | +0.61 | +0.046 | 0.5 | 32 |
| Speaker Behind Voice - Gentle | De-Bleed | 2.89 → 3.20 | +2.2 (+1.3) | +0.56 | +0.044 | 0.5 | 32 |

## Wind & Plosive

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Light Wind | De-Wind | 3.82 → 4.52 | +13.0 (+10.5) | +0.53 | +0.010 | 0.2 | 32 |
| Light Wind - Gentle | De-Wind | 3.82 → 4.43 | +12.4 (+10.1) | +0.94 | +0.010 | 0.1 | 32 |
| Light Wind - Best Quality | De-Wind | 3.82 → 4.53 | +13.2 (+10.9) | +0.48 | +0.010 | 0.2 | 85 |
| Heavy Wind | De-Wind | 3.35 → 4.11 | +17.3 (+13.4) | +1.10 | +0.053 | 0.6 | 32 |
| Heavy Wind - Gentle | De-Wind | 3.35 → 4.08 | +13.9 (+11.9) | +1.15 | +0.053 | 0.5 | 32 |
| Heavy Wind - Best Quality | De-Wind | 3.35 → 4.20 | +17.8 (+13.4) | +1.13 | +0.058 | 0.8 | 85 |
| Low-Frequency Wind | De-Wind | 3.38 → 4.30 | +17.1 (+12.9) | +1.37 | +0.029 | 0.4 | 32 |
| Low-Frequency Wind - Gentle | De-Wind | 3.38 → 4.23 | +14.6 (+12.2) | +1.31 | +0.029 | 0.3 | 32 |
| Low-Frequency Wind - Best Quality | De-Wind | 3.38 → 4.37 | +17.3 (+13.3) | +1.38 | +0.029 | 0.5 | 85 |
| Outdoor Dialogue | De-Wind, De-Noise | 2.93 → 4.36 | +13.7 (+11.5) | +0.91 | +0.022 | 0.8 | 43 |
| Outdoor Dialogue - Gentle | De-Wind, De-Noise | 2.93 → 4.13 | +13.2 (+11.2) | +1.17 | +0.023 | 0.8 | 43 |
| Outdoor Dialogue - Best Quality | De-Wind, De-Noise | 2.93 → 4.41 | +13.8 (+12.1) | +0.93 | +0.027 | 0.7 | 149 |
| Microphone Wind | De-Wind, De-Plosive | 3.12 → 4.15 | +14.6 (+11.5) | +0.87 | +0.026 | 0.6 | 43 |
| Microphone Wind - Gentle | De-Wind, De-Plosive | 3.12 → 4.16 | +14.0 (+11.2) | +1.07 | +0.025 | 0.5 | 43 |
| Soft Plosives | De-Plosive | 4.18 → 4.41 | +19.5 (+15.4) | +1.42 | +0.021 | 0.2 | 32 |
| Soft Plosives - Gentle | De-Plosive | 4.18 → 4.38 | +17.7 (+14.7) | +1.33 | +0.021 | 0.1 | 32 |
| Soft Plosives - Strong | De-Plosive | 4.18 → 4.41 | +19.5 (+15.4) | +1.42 | +0.021 | 0.2 | 32 |
| Heavy Plosives | De-Plosive | 3.55 → 4.15 | +21.8 (+18.1) | +1.73 | +0.035 | 0.4 | 32 |
| Heavy Plosives - Gentle | De-Plosive | 3.55 → 4.11 | +17.9 (+16.5) | +1.26 | +0.033 | 0.4 | 32 |
| Heavy Plosives - Strong | De-Plosive | 3.55 → 4.15 | +21.8 (+18.1) | +1.74 | +0.035 | 0.4 | 32 |
| P and B Repair | De-Plosive | 3.72 → 4.07 | +22.1 (+18.3) | +1.73 | +0.016 | 0.1 | 32 |
| P and B Repair - Gentle | De-Plosive | 3.72 → 4.03 | +19.3 (+17.3) | +1.52 | +0.015 | 0.1 | 32 |
| P and B Repair - Strong | De-Plosive | 3.72 → 4.07 | +22.1 (+18.3) | +1.73 | +0.016 | 0.1 | 32 |
| Vocal Pop | De-Plosive | - | +29.1 (+26.5) | +1.38 | +0.023 | 0.1 | 32 |
| Vocal Pop - Gentle | De-Plosive | - | +21.8 (+20.5) | +1.00 | +0.018 | 0.1 | 32 |
| Vocal Pop - Strong | De-Plosive | - | +29.2 (+26.5) | +1.38 | +0.024 | 0.1 | 32 |
| Extreme Plosive Repair | De-Plosive | 3.65 → 4.33 | +19.2 (+13.5) | +1.83 | +0.039 | 0.6 | 32 |
| Extreme Plosive Repair - Gentle | De-Plosive | 3.65 → 4.26 | +16.1 (+12.7) | +1.26 | +0.038 | 0.5 | 32 |
| Extreme Plosive Repair - Strong | De-Plosive | 3.65 → 4.33 | +19.2 (+13.5) | +1.83 | +0.039 | 0.6 | 32 |

## Combined

| Preset | Moduli | Voto | Errore dB (peggiore) | PESQ | ESTOI | Voce persa dB | Latenza ms |
|---|---|---|---|---|---|---|---|
| Full Podcast Repair | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | 2.14 → 3.30 | +4.2 (+3.4) | +0.90 | +0.205 | 3.0 | 90 |
| Full Podcast Repair - Gentle | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | 2.14 → 3.24 | +4.0 (+3.1) | +0.70 | +0.186 | 2.1 | 90 |
| Full Podcast Repair - Strong | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | 2.14 → 3.24 | +4.1 (+3.4) | +0.84 | +0.202 | 3.3 | 90 |
| Full Voiceover Repair | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.17 → 3.85 | +10.7 (+9.0) | +1.27 | +0.017 | 1.6 | 80 |
| Full Voiceover Repair - Gentle | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.17 → 3.66 | +10.2 (+8.8) | +1.25 | +0.019 | 1.0 | 80 |
| Full Voiceover Repair - Strong | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | 3.17 → 3.84 | +10.8 (+8.9) | +1.18 | +0.011 | 1.9 | 80 |
| Full Audiobook Repair | De-Hum, De-Noise, Mouth De-Click, De-Breath | 3.54 → 4.11 | +2.3 (-3.9) | +0.38 | +0.011 | 0.8 | 64 |
| Full Audiobook Repair - Gentle | De-Hum, De-Noise, Mouth De-Click, De-Breath | 3.54 → 3.93 | +2.6 (+1.7) | +0.38 | +0.008 | 0.5 | 64 |
| Full Audiobook Repair - Strong | De-Hum, De-Noise, Mouth De-Click, De-Breath | 3.54 → 4.14 | +2.1 (-3.9) | +0.39 | +0.009 | 0.9 | 64 |
| Outdoor Interview Repair | De-Wind, De-Plosive, De-Noise | 2.76 → 4.18 | +13.1 (+10.4) | +0.98 | +0.057 | 1.1 | 53 |
| Outdoor Interview Repair - Gentle | De-Wind, De-Plosive, De-Noise | 2.76 → 4.03 | +13.1 (+10.4) | +1.25 | +0.058 | 1.0 | 53 |
| Home Studio Repair | De-Hum, De-Noise, De-Reverb, De-Ess | 2.21 → 3.73 | +3.5 (+2.9) | +1.05 | +0.141 | 1.7 | 48 |
| Home Studio Repair - Gentle | De-Hum, De-Noise, De-Reverb, De-Ess | 2.21 → 3.64 | +3.5 (+3.2) | +1.13 | +0.141 | 1.5 | 48 |
| Home Studio Repair - Strong | De-Hum, De-Noise, De-Reverb, De-Ess | 2.21 → 3.66 | +3.3 (+2.5) | +1.01 | +0.139 | 1.9 | 48 |
| Professional Dialogue Repair | De-Click, De-Noise, De-Reverb | 1.91 → 3.00 | +3.4 (+1.6) | +0.81 | +0.157 | 2.0 | 50 |
| Professional Dialogue Repair - Gentle | De-Click, De-Noise, De-Reverb | 1.91 → 2.77 | +3.0 (+1.6) | +0.56 | +0.140 | 1.6 | 50 |
| Professional Dialogue Repair - Strong | De-Click, De-Noise, De-Reverb | 1.91 → 3.01 | +3.4 (+1.5) | +0.81 | +0.158 | 2.2 | 50 |
| Noisy Singing Voice | De-Noise, De-Breath | - | +7.2 (+4.1) | +1.75 | +0.075 | 0.5 | 51 |
| Noisy Singing Voice - Gentle | De-Noise, De-Breath | - | +6.0 (+4.2) | +1.20 | +0.048 | 0.1 | 51 |
| Noisy Singing Voice - Strong | De-Noise, De-Breath | - | +7.1 (+3.9) | +1.78 | +0.079 | 0.5 | 51 |
| Damaged Vocal Recording | De-Clip, De-Click, De-Noise | 3.07 → 4.19 | +10.8 (+9.1) | +1.02 | +0.022 | 0.4 | 85 |
| Damaged Vocal Recording - Gentle | De-Clip, De-Click, De-Noise | 3.07 → 3.99 | +10.8 (+9.3) | +1.00 | +0.025 | 0.3 | 85 |
| Damaged Vocal Recording - Strong | De-Clip, De-Click, De-Noise | 3.07 → 4.22 | +10.7 (+8.8) | +0.80 | +0.021 | 0.4 | 85 |
| Vintage Voice | De-Crackle, De-Noise | 3.23 → 4.08 | +4.1 (+2.9) | +0.81 | +0.003 | 0.2 | 37 |
| Vintage Voice - Gentle | De-Crackle, De-Noise | 3.23 → 3.93 | +3.8 (+1.5) | +1.07 | +0.004 | 0.2 | 37 |
| Vintage Voice - Strong | De-Crackle, De-Noise | 3.23 → 4.08 | +4.2 (+3.3) | +0.81 | +0.004 | 0.2 | 37 |
| Archival Dialogue | De-Click, De-Hum, De-Noise | 2.91 → 4.08 | +3.5 (+2.4) | +0.63 | -0.000 | 1.1 | 40 |
| Archival Dialogue - Gentle | De-Click, De-Hum, De-Noise | 2.91 → 3.94 | +3.5 (+2.5) | +1.06 | +0.001 | 1.1 | 40 |
| Archival Dialogue - Strong | De-Click, De-Hum, De-Noise | 2.91 → 4.08 | +3.5 (+2.4) | +0.63 | -0.000 | 1.1 | 40 |
| Extreme Restoration | De-Clip, De-Click, De-Noise, De-Reverb | 1.11 → 2.53 | +4.4 (+4.0) | +0.48 | +0.221 | 3.2 | 96 |
| Extreme Restoration - Gentle | De-Clip, De-Click, De-Noise, De-Reverb | 1.11 → 2.31 | +4.1 (+3.8) | +0.38 | +0.206 | 2.7 | 96 |
| Extreme Restoration - Strong | De-Clip, De-Click, De-Noise, De-Reverb | 1.11 → 2.69 | +4.5 (+4.1) | +0.52 | +0.224 | 3.4 | 96 |
