# Preset di fabbrica: misure

386 preset. Per ogni situazione le impostazioni sono cercate su quattro registrazioni e misurate su altre quattro, con voci, rumori e stanze diversi
(`Analysis/Python/presets.py`). Errore: quanto si riduce la distanza dalla voce pulita (dB, positivo è meglio); PESQ ed ESTOI: variazione rispetto all'ingresso.
Sono misure automatiche: dicono che un preset fa il suo lavoro, non che suoni bene a tutti. Un preset che non aiuta non viene scritto.

## Voice Restoration

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Clean Studio Voice | De-Noise, De-Breath, De-Ess | +1.7 (+0.2) | +0.10 | +0.001 | 56 | 10.7 |
| Clean Studio Voice - Gentle | De-Noise, De-Breath, De-Ess | +1.2 (-0.1) | +0.10 | +0.002 | 56 | 10.9 |
| Clean Studio Voice - Strong | De-Noise, De-Breath, De-Ess | +1.4 (+0.2) | +0.08 | -0.001 | 56 | 10.6 |
| Noisy Home Recording | De-Hum, De-Noise, De-Reverb | +4.6 (+3.7) | +1.21 | +0.126 | 43 | 17.2 |
| Noisy Home Recording - Gentle | De-Hum, De-Noise, De-Reverb | +4.5 (+3.7) | +1.15 | +0.126 | 43 | 17.8 |
| Noisy Home Recording - Strong | De-Hum, De-Noise, De-Reverb | +4.6 (+3.7) | +1.17 | +0.124 | 43 | 18.5 |
| Bedroom Recording | De-Noise, De-Reverb, Mouth De-Click | +4.1 (+3.1) | +0.95 | +0.108 | 58 | 18.3 |
| Bedroom Recording - Gentle | De-Noise, De-Reverb, Mouth De-Click | +4.0 (+3.1) | +0.88 | +0.106 | 58 | 16.3 |
| Bedroom Recording - Strong | De-Noise, De-Reverb, Mouth De-Click | +4.1 (+3.1) | +0.95 | +0.108 | 58 | 17.3 |
| Laptop Microphone | De-Noise, De-Reverb | +4.0 (+3.3) | +0.95 | +0.142 | 43 | 14.4 |
| Laptop Microphone - Gentle | De-Noise, De-Reverb | +3.9 (+3.3) | +0.85 | +0.141 | 43 | 15.1 |
| Laptop Microphone - Strong | De-Noise, De-Reverb | +4.0 (+3.2) | +0.90 | +0.141 | 43 | 19.7 |
| USB Microphone | De-Noise, De-Plosive | +18.4 (+12.7) | +1.16 | +0.005 | 43 | 10.6 |
| USB Microphone - Gentle | De-Noise, De-Plosive | +17.4 (+12.1) | +1.05 | +0.005 | 43 | 10.2 |
| USB Microphone - Strong | De-Noise, De-Plosive | +18.5 (+12.8) | +1.17 | +0.005 | 43 | 10.1 |
| Dynamic Microphone | De-Plosive, De-Noise | +17.7 (+15.4) | +1.61 | +0.016 | 43 | 12.7 |
| Dynamic Microphone - Gentle | De-Plosive, De-Noise | +15.8 (+13.8) | +1.49 | +0.015 | 43 | 12.6 |
| Dynamic Microphone - Strong | De-Plosive, De-Noise | +17.7 (+15.4) | +1.58 | +0.016 | 43 | 12.3 |
| Condenser Microphone | De-Noise, Mouth De-Click, De-Breath, De-Ess | +2.2 (+0.9) | +0.52 | +0.007 | 56 | 9.7 |
| Condenser Microphone - Gentle | De-Noise, Mouth De-Click, De-Breath, De-Ess | +2.6 (+0.2) | +0.49 | +0.009 | 56 | 10.3 |
| Condenser Microphone - Strong | De-Noise, Mouth De-Click, De-Breath, De-Ess | +1.7 (+1.0) | +0.43 | +0.002 | 56 | 10.6 |
| Broadcast Voice | De-Plosive, De-Noise, De-Breath, De-Ess | +14.5 (+10.4) | +1.10 | +0.026 | 56 | 13.4 |
| Broadcast Voice - Gentle | De-Plosive, De-Noise, De-Breath, De-Ess | +13.6 (+9.3) | +1.04 | +0.026 | 56 | 14.2 |
| Broadcast Voice - Strong | De-Plosive, De-Noise, De-Breath, De-Ess | +14.3 (+10.1) | +1.01 | +0.025 | 56 | 13.7 |
| Podcast Voice | De-Plosive, De-Noise, De-Reverb, De-Breath | +7.5 (+5.9) | +1.24 | +0.155 | 53 | 23.0 |
| Podcast Voice - Gentle | De-Plosive, De-Noise, De-Reverb, De-Breath | +7.5 (+6.0) | +1.15 | +0.149 | 53 | 23.1 |
| Podcast Voice - Strong | De-Plosive, De-Noise, De-Reverb, De-Breath | +7.4 (+5.8) | +1.24 | +0.156 | 53 | 23.1 |
| Audiobook Voice | De-Noise, Mouth De-Click, De-Breath | +3.4 (+2.9) | +0.55 | +0.009 | 51 | 8.4 |
| Audiobook Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | +3.6 (+3.0) | +0.45 | +0.010 | 51 | 9.1 |
| Audiobook Voice - Strong | De-Noise, Mouth De-Click, De-Breath | +2.8 (+2.6) | +0.54 | +0.006 | 51 | 8.7 |
| Streaming Voice | De-Noise | +2.0 (+0.8) | +0.10 | +0.002 | 5 | 11.4 |
| Streaming Voice - Gentle | De-Noise | +1.9 (+0.9) | +0.18 | +0.003 | 5 | 11.4 |
| Streaming Voice - Strong | De-Noise | +2.0 (+0.8) | +0.03 | +0.002 | 5 | 11.1 |
| Interview Voice | De-Noise, De-Reverb | +3.9 (+2.7) | +0.79 | +0.173 | 43 | 20.3 |
| Interview Voice - Gentle | De-Noise, De-Reverb | +3.9 (+2.6) | +0.77 | +0.169 | 43 | 21.9 |
| Interview Voice - Strong | De-Noise, De-Reverb | +3.9 (+2.7) | +0.76 | +0.174 | 43 | 18.4 |
| Telephone Voice | De-Noise | +2.6 (+1.2) | +0.89 | +0.001 | 32 | 6.8 |
| Telephone Voice - Gentle | De-Noise | +2.5 (+1.2) | +0.69 | +0.001 | 32 | 6.9 |
| Telephone Voice - Strong | De-Noise | +2.6 (+1.2) | +0.88 | +0.001 | 32 | 6.7 |
| Video Call Voice | De-Noise, De-Reverb | +2.8 (+1.7) | +0.26 | +0.050 | 5 | 23.3 |
| Video Call Voice - Gentle | De-Noise, De-Reverb | +2.7 (+1.7) | +0.28 | +0.048 | 5 | 24.1 |
| Video Call Voice - Strong | De-Noise, De-Reverb | +2.8 (+1.8) | +0.23 | +0.050 | 5 | 24.1 |
| Outdoor Voice | De-Wind, De-Noise | +4.8 (-1.2) | +0.41 | -0.012 | 32 | 7.2 |
| Outdoor Voice - Gentle | De-Wind, De-Noise | +5.6 (+0.3) | +0.51 | -0.005 | 32 | 7.4 |
| Outdoor Voice - Strong | De-Wind, De-Noise | +4.1 (-2.2) | +0.07 | -0.019 | 32 | 7.7 |
| Whisper Recording | De-Noise | +6.0 (+4.8) | +0.70 | +0.006 | 32 | 8.4 |
| Whisper Recording - Gentle | De-Noise | +5.5 (+4.6) | +0.64 | +0.006 | 32 | 8.2 |
| Whisper Recording - Strong | De-Noise | +6.2 (+4.7) | +0.76 | +0.006 | 32 | 8.9 |
| Spoken Word | De-Noise, De-Reverb, De-Breath | +4.4 (+3.1) | +1.03 | +0.149 | 51 | 13.6 |
| Spoken Word - Gentle | De-Noise, De-Reverb, De-Breath | +4.4 (+3.2) | +0.92 | +0.144 | 51 | 13.3 |
| Spoken Word - Strong | De-Noise, De-Reverb, De-Breath | +4.4 (+3.1) | +1.05 | +0.149 | 51 | 13.2 |
| Male Voice | De-Hum, De-Plosive, De-Noise | +17.6 (+13.7) | +1.21 | +0.012 | 43 | 13.1 |
| Male Voice - Gentle | De-Hum, De-Plosive, De-Noise | +15.5 (+12.9) | +1.07 | +0.012 | 43 | 13.3 |
| Male Voice - Strong | De-Hum, De-Plosive, De-Noise | +17.6 (+13.7) | +1.20 | +0.012 | 43 | 12.9 |
| Female Voice | De-Noise, De-Ess | +1.8 (+0.5) | +0.18 | -0.006 | 37 | 7.5 |
| Female Voice - Gentle | De-Noise, De-Ess | +1.8 (+0.5) | +0.28 | -0.004 | 37 | 6.9 |
| Female Voice - Strong | De-Noise, De-Ess | +1.7 (+0.4) | +0.07 | -0.010 | 37 | 7.5 |
| Bright Voice | De-Noise, Mouth De-Click, De-Ess | +2.1 (-0.7) | +0.10 | -0.009 | 52 | 9.4 |
| Bright Voice - Gentle | De-Noise, Mouth De-Click, De-Ess | +1.7 (-0.3) | +0.20 | -0.005 | 52 | 9.3 |
| Bright Voice - Strong | De-Noise, Mouth De-Click, De-Ess | +2.2 (-1.0) | -0.07 | -0.014 | 52 | 9.0 |
| Dark Voice | De-Noise, De-Reverb | +4.5 (+2.5) | +0.76 | +0.140 | 43 | 18.4 |
| Dark Voice - Gentle | De-Noise, De-Reverb | +4.4 (+2.4) | +0.68 | +0.133 | 43 | 19.9 |
| Dark Voice - Strong | De-Noise, De-Reverb | +4.5 (+2.5) | +0.76 | +0.140 | 43 | 18.6 |
| Intimate Voice | De-Noise, Mouth De-Click, De-Breath | +1.5 (+0.5) | +0.79 | +0.035 | 51 | 10.1 |
| Intimate Voice - Gentle | De-Noise, Mouth De-Click, De-Breath | +1.6 (+0.7) | +0.57 | +0.031 | 51 | 9.4 |
| Intimate Voice - Strong | De-Noise, Mouth De-Click, De-Breath | +1.2 (+0.3) | +0.93 | +0.036 | 51 | 10.0 |
| Aggressive Voice | De-Clip, De-Plosive, De-Ess | +10.4 (+9.1) | +1.34 | +0.025 | 37 | 8.0 |
| Aggressive Voice - Gentle | De-Clip, De-Plosive, De-Ess | +9.2 (+7.1) | +1.21 | +0.026 | 37 | 8.7 |
| Aggressive Voice - Strong | De-Clip, De-Plosive, De-Ess | +11.0 (+9.9) | +1.33 | +0.022 | 37 | 8.7 |
| Soft Voice | De-Noise | +6.1 (+5.7) | +0.82 | +0.009 | 32 | 6.5 |
| Soft Voice - Gentle | De-Noise | +5.4 (+5.1) | +0.72 | +0.009 | 32 | 6.6 |
| Soft Voice - Strong | De-Noise | +6.4 (+5.9) | +0.81 | +0.009 | 32 | 6.6 |
| Compressed Voice | De-Noise, De-Breath | +1.6 (+0.8) | +0.61 | +0.002 | 51 | 8.2 |
| Compressed Voice - Gentle | De-Noise, De-Breath | +1.5 (+0.7) | +0.54 | +0.004 | 51 | 8.5 |
| Compressed Voice - Strong | De-Noise, De-Breath | +1.6 (+0.8) | +0.64 | +0.001 | 51 | 7.8 |

## Noise

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Broadband Hiss | De-Noise | +11.6 (+10.1) | +1.27 | +0.000 | 32 | 8.3 |
| Broadband Hiss - Gentle | De-Noise | +10.1 (+8.9) | +0.86 | +0.001 | 32 | 8.9 |
| Broadband Hiss - Strong | De-Noise | +11.9 (+10.3) | +1.35 | +0.000 | 32 | 8.7 |
| Fan Noise | De-Noise | +6.4 (+3.1) | +1.03 | +0.048 | 32 | 8.0 |
| Fan Noise - Gentle | De-Noise | +5.7 (+2.9) | +0.81 | +0.044 | 32 | 6.9 |
| Fan Noise - Strong | De-Noise | +6.6 (+3.2) | +1.05 | +0.048 | 32 | 6.6 |
| Air Conditioning | De-Noise | +7.5 (+4.2) | +1.12 | +0.016 | 32 | 8.5 |
| Air Conditioning - Gentle | De-Noise | +6.3 (+3.7) | +0.97 | +0.016 | 32 | 8.3 |
| Air Conditioning - Strong | De-Noise | +7.9 (+4.3) | +1.12 | +0.016 | 32 | 8.2 |
| Computer Noise | De-Noise | +4.4 (+3.4) | +0.94 | +0.013 | 32 | 9.0 |
| Computer Noise - Gentle | De-Noise | +4.2 (+3.3) | +0.82 | +0.013 | 32 | 8.6 |
| Computer Noise - Strong | De-Noise | +4.5 (+3.5) | +0.97 | +0.013 | 32 | 8.8 |
| Street Noise | De-Wind, De-Noise | +7.5 (+5.7) | +1.14 | +0.006 | 43 | 16.5 |
| Street Noise - Gentle | De-Wind, De-Noise | +7.0 (+5.3) | +0.98 | +0.007 | 43 | 15.4 |
| Street Noise - Strong | De-Wind, De-Noise | +7.6 (+5.7) | +1.18 | +0.004 | 43 | 14.7 |
| Traffic Noise | De-Wind, De-Noise | +13.9 (+10.7) | +1.07 | +0.012 | 43 | 16.5 |
| Traffic Noise - Gentle | De-Wind, De-Noise | +13.5 (+10.6) | +1.09 | +0.012 | 43 | 17.1 |
| Traffic Noise - Strong | De-Wind, De-Noise | +14.0 (+10.6) | +1.03 | +0.012 | 43 | 17.1 |
| Room Noise | De-Noise | +3.3 (+2.7) | +0.60 | +0.003 | 32 | 6.6 |
| Room Noise - Gentle | De-Noise | +3.0 (+2.5) | +0.53 | +0.003 | 32 | 6.5 |
| Room Noise - Strong | De-Noise | +3.4 (+2.7) | +0.61 | +0.003 | 32 | 7.0 |
| Static Noise | De-Crackle, De-Noise | +8.8 (+7.8) | +1.26 | +0.024 | 37 | 10.1 |
| Static Noise - Gentle | De-Crackle, De-Noise | +7.8 (+7.0) | +1.01 | +0.023 | 37 | 10.5 |
| Static Noise - Strong | De-Crackle, De-Noise | +9.1 (+8.0) | +1.33 | +0.023 | 37 | 11.2 |
| Electrical Noise | De-Hum, De-Noise | +10.3 (+6.3) | +0.94 | +0.018 | 32 | 6.2 |
| Electrical Noise - Gentle | De-Hum, De-Noise | +9.0 (+6.0) | +0.73 | +0.018 | 32 | 6.5 |
| Electrical Noise - Strong | De-Hum, De-Noise | +10.6 (+6.3) | +1.07 | +0.017 | 32 | 6.3 |
| Background Crowd | De-Noise | +3.6 (+2.1) | +0.53 | +0.077 | 32 | 7.7 |
| Background Crowd - Gentle | De-Noise | +3.3 (+2.1) | +0.46 | +0.070 | 32 | 7.3 |
| Background Crowd - Strong | De-Noise | +3.7 (+2.1) | +0.53 | +0.079 | 32 | 7.5 |
| Outdoor Noise | De-Wind, De-Noise | +6.5 (+3.9) | +0.92 | +0.019 | 43 | 12.8 |
| Outdoor Noise - Gentle | De-Wind, De-Noise | +6.4 (+4.2) | +0.83 | +0.019 | 43 | 13.3 |
| Outdoor Noise - Strong | De-Wind, De-Noise | +6.5 (+3.9) | +0.93 | +0.018 | 43 | 13.7 |
| Windy Recording | De-Wind, De-Noise | +12.9 (+10.9) | +1.17 | +0.043 | 43 | 14.0 |
| Windy Recording - Gentle | De-Wind, De-Noise | +10.7 (+9.5) | +0.98 | +0.041 | 43 | 15.9 |
| Windy Recording - Strong | De-Wind, De-Noise | +13.5 (+11.2) | +1.21 | +0.043 | 43 | 14.6 |
| Hum 50 Hz | De-Hum | +9.1 (+1.8) | +0.54 | -0.005 | 0 | 1.1 |
| Hum 50 Hz - Gentle | De-Hum | +8.9 (+2.0) | +0.52 | -0.004 | 0 | 1.1 |
| Hum 50 Hz - Strong | De-Hum | +9.8 (+1.7) | +0.56 | -0.005 | 0 | 1.5 |
| Hum 60 Hz | De-Hum | +7.8 (+0.4) | +0.65 | +0.001 | 0 | 1.0 |
| Hum 60 Hz - Gentle | De-Hum | +7.6 (+0.7) | +0.59 | +0.002 | 0 | 1.4 |
| Hum 60 Hz - Strong | De-Hum | +7.7 (+0.4) | +0.65 | +0.001 | 0 | 1.2 |
| Harmonic Hum | De-Hum | +17.9 (+11.8) | +1.25 | +0.026 | 0 | 1.0 |
| Harmonic Hum - Gentle | De-Hum | +16.6 (+11.8) | +1.22 | +0.026 | 0 | 1.1 |
| Harmonic Hum - Strong | De-Hum | +17.9 (+11.8) | +1.25 | +0.026 | 0 | 1.2 |
| Radio Interference | De-Hum, De-Noise | +8.6 (+7.7) | +1.25 | +0.024 | 32 | 6.8 |
| Radio Interference - Gentle | De-Hum, De-Noise | +7.8 (+7.0) | +0.93 | +0.023 | 32 | 6.9 |
| Radio Interference - Strong | De-Hum, De-Noise | +8.7 (+7.8) | +1.40 | +0.024 | 32 | 6.8 |
| Recording Noise | De-Noise | +7.4 (+6.2) | +1.06 | +0.001 | 32 | 9.3 |
| Recording Noise - Gentle | De-Noise | +6.8 (+5.8) | +0.76 | +0.001 | 32 | 9.0 |
| Recording Noise - Strong | De-Noise | +7.5 (+6.2) | +1.11 | +0.001 | 32 | 7.5 |
| High Noise Floor | De-Noise | +9.9 (+9.2) | +1.41 | +0.018 | 32 | 6.5 |
| High Noise Floor - Gentle | De-Noise | +8.8 (+8.3) | +1.06 | +0.018 | 32 | 6.6 |
| High Noise Floor - Strong | De-Noise | +10.1 (+9.4) | +1.58 | +0.018 | 32 | 6.6 |
| Low SNR Recording | De-Noise | +7.8 (+6.8) | +1.01 | +0.136 | 32 | 5.6 |
| Low SNR Recording - Gentle | De-Noise | +6.9 (+6.0) | +0.61 | +0.125 | 32 | 5.6 |
| Low SNR Recording - Strong | De-Noise | +8.0 (+7.0) | +1.14 | +0.138 | 32 | 6.1 |
| Extreme Noise | De-Wind, De-Noise | +9.0 (+6.9) | +0.65 | +0.100 | 32 | 7.0 |
| Extreme Noise - Gentle | De-Wind, De-Noise | +8.6 (+7.7) | +0.47 | +0.105 | 32 | 6.3 |
| Extreme Noise - Strong | De-Wind, De-Noise | +8.3 (+6.1) | +0.49 | +0.077 | 32 | 6.5 |

## De-Reverb

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Small Room | De-Reverb | +4.3 (+2.9) | +1.20 | +0.116 | 32 | 10.8 |
| Small Room - Gentle | De-Reverb | +4.4 (+3.1) | +1.17 | +0.115 | 32 | 9.9 |
| Small Room - Strong | De-Reverb | +4.3 (+2.9) | +1.19 | +0.115 | 32 | 9.8 |
| Bedroom | De-Reverb, De-Noise | +3.3 (+1.9) | +0.52 | +0.105 | 43 | 14.7 |
| Bedroom - Gentle | De-Reverb, De-Noise | +3.2 (+1.8) | +0.48 | +0.103 | 43 | 14.4 |
| Bedroom - Strong | De-Reverb, De-Noise | +3.4 (+1.9) | +0.51 | +0.103 | 43 | 14.8 |
| Kitchen | De-Reverb, De-Noise | +3.3 (+2.9) | +0.64 | +0.084 | 43 | 15.9 |
| Kitchen - Gentle | De-Reverb, De-Noise | +3.2 (+2.9) | +0.57 | +0.081 | 43 | 15.0 |
| Kitchen - Strong | De-Reverb, De-Noise | +3.3 (+2.8) | +0.63 | +0.084 | 43 | 16.8 |
| Bathroom | De-Reverb | +3.0 (+2.6) | +0.75 | +0.154 | 32 | 10.3 |
| Bathroom - Gentle | De-Reverb | +3.0 (+2.7) | +0.75 | +0.155 | 32 | 10.5 |
| Bathroom - Strong | De-Reverb | +3.0 (+2.6) | +0.73 | +0.153 | 32 | 10.1 |
| Hall | De-Reverb | +3.6 (+2.6) | +0.95 | +0.193 | 32 | 12.6 |
| Hall - Gentle | De-Reverb | +3.6 (+2.7) | +0.87 | +0.190 | 32 | 13.7 |
| Hall - Strong | De-Reverb | +3.6 (+2.5) | +0.94 | +0.193 | 32 | 13.7 |
| Large Room | De-Reverb | +3.5 (+3.1) | +1.02 | +0.175 | 32 | 9.7 |
| Large Room - Gentle | De-Reverb | +3.5 (+3.1) | +0.98 | +0.173 | 32 | 10.0 |
| Large Room - Strong | De-Reverb | +3.5 (+3.1) | +1.00 | +0.175 | 32 | 9.5 |
| Studio Room | De-Reverb | -0.1 (-1.0) | +0.24 | -0.001 | 21 | 6.3 |
| Studio Room - Gentle | De-Reverb | +0.3 (-0.3) | +0.21 | +0.006 | 21 | 6.6 |
| Studio Room - Strong | De-Reverb | -0.3 (-1.3) | +0.24 | -0.004 | 21 | 6.5 |
| Office | De-Reverb, De-Noise | +4.3 (+3.9) | +1.08 | +0.176 | 43 | 14.0 |
| Office - Gentle | De-Reverb, De-Noise | +4.3 (+3.9) | +1.03 | +0.173 | 43 | 14.3 |
| Office - Strong | De-Reverb, De-Noise | +4.3 (+3.8) | +1.06 | +0.177 | 43 | 13.8 |
| Church | De-Reverb | +4.6 (+3.6) | +0.91 | +0.204 | 32 | 12.6 |
| Church - Gentle | De-Reverb | +4.5 (+3.6) | +0.84 | +0.198 | 32 | 12.4 |
| Church - Strong | De-Reverb | +4.6 (+3.6) | +0.91 | +0.205 | 32 | 12.8 |
| Outdoor Reflections | De-Reverb, De-Wind, De-Noise | +4.7 (+3.0) | +1.02 | +0.082 | 53 | 29.7 |
| Outdoor Reflections - Gentle | De-Reverb, De-Wind, De-Noise | +4.7 (+3.0) | +0.88 | +0.081 | 53 | 27.0 |
| Outdoor Reflections - Strong | De-Reverb, De-Wind, De-Noise | +4.7 (+3.0) | +1.01 | +0.081 | 53 | 26.8 |
| Long Reverb | De-Reverb | +4.5 (+3.3) | +1.01 | +0.184 | 32 | 12.6 |
| Long Reverb - Gentle | De-Reverb | +4.5 (+3.3) | +0.90 | +0.181 | 32 | 12.9 |
| Long Reverb - Strong | De-Reverb | +4.5 (+3.3) | +1.02 | +0.185 | 32 | 11.6 |
| Early Reflection Control | De-Reverb | +3.2 (+2.4) | +0.62 | +0.175 | 32 | 10.8 |
| Early Reflection Control - Gentle | De-Reverb | +3.1 (+2.3) | +0.56 | +0.170 | 32 | 10.6 |
| Early Reflection Control - Strong | De-Reverb | +3.2 (+2.5) | +0.62 | +0.176 | 32 | 10.8 |
| Late Tail Reduction | De-Reverb | +3.1 (+2.8) | +0.89 | +0.090 | 32 | 5.8 |
| Late Tail Reduction - Gentle | De-Reverb | +3.1 (+2.9) | +0.79 | +0.090 | 32 | 5.6 |
| Late Tail Reduction - Strong | De-Reverb | +3.1 (+2.7) | +0.83 | +0.088 | 32 | 5.6 |
| Dialogue Dereverb | De-Reverb, De-Noise | +4.0 (+3.2) | +0.94 | +0.158 | 43 | 14.2 |
| Dialogue Dereverb - Gentle | De-Reverb, De-Noise | +3.9 (+3.2) | +0.89 | +0.156 | 43 | 14.6 |
| Dialogue Dereverb - Strong | De-Reverb, De-Noise | +4.0 (+3.2) | +0.93 | +0.158 | 43 | 14.2 |
| Vocal Dereverb | De-Reverb | +3.2 (+2.3) | +1.33 | +0.081 | 32 | 13.1 |
| Vocal Dereverb - Gentle | De-Reverb | +3.2 (+2.4) | +1.22 | +0.082 | 32 | 14.3 |
| Vocal Dereverb - Strong | De-Reverb | +3.2 (+2.3) | +1.36 | +0.081 | 32 | 13.5 |

## Click & Mouth

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Light Clicks | De-Click | +17.3 (-4.8) | +0.13 | +0.000 | 8 | 2.5 |
| Light Clicks - Gentle | De-Click | +17.3 (-4.8) | +0.13 | +0.000 | 8 | 2.3 |
| Heavy Clicks | De-Click | +18.2 (+8.2) | +1.42 | +0.003 | 8 | 2.4 |
| Heavy Clicks - Gentle | De-Click | +18.7 (+8.2) | +1.47 | +0.003 | 8 | 2.3 |
| Heavy Clicks - Strong | De-Click | +15.3 (+8.2) | +1.42 | +0.003 | 8 | 2.4 |
| Digital Clicks | De-Click | +37.8 (+16.5) | +1.15 | +0.003 | 8 | 2.5 |
| Digital Clicks - Gentle | De-Click | +37.4 (+10.3) | +1.12 | +0.003 | 8 | 2.2 |
| Vinyl Clicks | De-Click, De-Crackle | +4.6 (+0.8) | +1.67 | +0.014 | 46 | 6.0 |
| Vinyl Clicks - Gentle | De-Click, De-Crackle | +3.9 (+0.9) | +1.57 | +0.014 | 46 | 5.8 |
| Vinyl Clicks - Strong | De-Click, De-Crackle | +4.3 (+0.8) | +1.66 | +0.014 | 46 | 6.0 |
| Mouth Clicks | Mouth De-Click | +3.0 (+2.4) | +0.40 | +0.005 | 15 | 1.4 |
| Mouth Clicks - Gentle | Mouth De-Click | +2.7 (+2.1) | +0.33 | +0.004 | 15 | 1.3 |
| Mouth Clicks - Strong | Mouth De-Click | +2.1 (+1.3) | +0.42 | +0.004 | 15 | 1.3 |
| Lip Smacks | Mouth De-Click | -0.0 (-5.7) | +0.24 | +0.001 | 17 | 1.4 |
| Lip Smacks - Gentle | Mouth De-Click | +0.2 (-4.3) | +0.22 | +0.001 | 17 | 1.5 |
| Lip Smacks - Strong | Mouth De-Click | +0.1 (-5.9) | +0.25 | +0.001 | 17 | 1.4 |
| Tongue Clicks | Mouth De-Click | +2.6 (+0.7) | +0.35 | +0.000 | 12 | 1.2 |
| Tongue Clicks - Gentle | Mouth De-Click | +2.7 (+1.2) | +0.30 | +0.001 | 12 | 1.2 |
| Tongue Clicks - Strong | Mouth De-Click | +2.7 (+0.9) | +0.36 | +0.000 | 12 | 1.3 |
| Dry Mouth | Mouth De-Click | +0.2 (-0.7) | +0.30 | -0.001 | 15 | 1.6 |
| Dry Mouth - Gentle | Mouth De-Click | +0.8 (-0.1) | +0.29 | -0.001 | 15 | 1.7 |
| Dry Mouth - Strong | Mouth De-Click | -0.6 (-1.7) | +0.33 | -0.001 | 15 | 1.8 |
| Repeated Clicks | De-Click | +6.7 (+3.0) | +1.77 | +0.019 | 8 | 3.1 |
| Repeated Clicks - Gentle | De-Click | +6.8 (+3.0) | +1.77 | +0.019 | 8 | 3.0 |
| Repeated Clicks - Strong | De-Click | +6.8 (+3.0) | +1.80 | +0.021 | 8 | 3.4 |
| Crackle | De-Crackle | +6.1 (+2.1) | +1.15 | +0.005 | 5 | 2.7 |
| Crackle - Gentle | De-Crackle | +6.7 (+3.2) | +1.12 | +0.006 | 5 | 2.8 |
| Crackle - Strong | De-Crackle | +4.7 (+1.8) | +1.15 | +0.005 | 5 | 2.9 |
| Dense Crackle | De-Crackle | +9.8 (+6.7) | +1.61 | +0.038 | 5 | 4.4 |
| Dense Crackle - Gentle | De-Crackle | +10.8 (+7.6) | +1.59 | +0.038 | 5 | 4.4 |
| Dense Crackle - Strong | De-Crackle | +9.8 (+6.6) | +1.64 | +0.038 | 5 | 4.6 |
| Surface Noise | De-Crackle, De-Noise | +8.2 (+7.7) | +0.97 | +0.000 | 37 | 10.9 |
| Surface Noise - Gentle | De-Crackle, De-Noise | +7.5 (+7.0) | +0.79 | +0.001 | 37 | 9.0 |
| Surface Noise - Strong | De-Crackle, De-Noise | +8.3 (+7.7) | +1.03 | -0.000 | 37 | 9.6 |
| Recording Glitches | De-Click | -0.0 (-0.2) | +0.26 | +0.000 | 8 | 2.8 |
| Recording Glitches - Gentle | De-Click | -0.0 (-0.2) | +0.25 | +0.000 | 8 | 2.7 |
| Recording Glitches - Strong | De-Click | -0.2 (-0.8) | +0.20 | -0.001 | 8 | 2.9 |
| Transient Repair | De-Click | +2.3 (+0.2) | +0.18 | +0.005 | 48 | 1.8 |
| Transient Repair - Gentle | De-Click | +2.3 (+0.1) | +0.17 | +0.005 | 48 | 1.6 |
| Transient Repair - Strong | De-Click | +2.6 (+0.6) | +0.26 | +0.006 | 48 | 1.9 |
| Extreme Click Repair | De-Click, De-Crackle | +6.6 (+5.4) | +1.87 | +0.057 | 12 | 8.1 |
| Extreme Click Repair - Gentle | De-Click, De-Crackle | +6.4 (+4.8) | +1.82 | +0.057 | 12 | 8.0 |
| Extreme Click Repair - Strong | De-Click, De-Crackle | +6.5 (+5.3) | +1.89 | +0.057 | 12 | 8.8 |

## Breath

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Natural Breath | De-Breath | +5.7 (+1.8) | -0.01 | +0.004 | 51 | 1.1 |
| Natural Breath - Gentle | De-Breath | +6.4 (+3.8) | +0.00 | +0.007 | 51 | 1.0 |
| Natural Breath - Strong | De-Breath | +3.4 (+0.0) | -0.02 | -0.003 | 51 | 1.0 |
| Soft Breath | De-Breath | +2.6 (-7.5) | -0.00 | +0.002 | 51 | 1.0 |
| Soft Breath - Gentle | De-Breath | +3.1 (-4.7) | -0.00 | +0.003 | 51 | 1.2 |
| Soft Breath - Strong | De-Breath | +1.9 (-9.7) | -0.02 | +0.000 | 51 | 1.3 |
| Strong Breath | De-Breath | +6.8 (+0.3) | +0.44 | +0.014 | 51 | 1.1 |
| Strong Breath - Gentle | De-Breath | +6.4 (+3.1) | +0.00 | +0.013 | 51 | 1.1 |
| Strong Breath - Strong | De-Breath | +6.1 (-2.8) | +0.42 | +0.013 | 51 | 1.0 |
| Loud Inhalation | De-Breath | +9.9 (+2.1) | +0.42 | +0.016 | 51 | 1.2 |
| Loud Inhalation - Gentle | De-Breath | +7.8 (+4.2) | +0.21 | +0.012 | 51 | 1.0 |
| Loud Inhalation - Strong | De-Breath | +9.3 (-0.4) | +0.36 | +0.014 | 51 | 1.2 |
| Long Exhalation | De-Breath | +7.4 (+3.9) | +0.03 | +0.006 | 51 | 1.2 |
| Long Exhalation - Gentle | De-Breath | +5.2 (+3.7) | +0.02 | +0.005 | 51 | 1.2 |
| Long Exhalation - Strong | De-Breath | +8.0 (+3.4) | +0.03 | +0.005 | 51 | 1.3 |
| Podcast Breath | De-Breath, De-Noise | +4.9 (+1.2) | +0.64 | +0.005 | 51 | 7.8 |
| Podcast Breath - Gentle | De-Breath, De-Noise | +5.2 (+1.9) | +0.52 | +0.006 | 51 | 7.7 |
| Podcast Breath - Strong | De-Breath, De-Noise | +4.8 (+1.2) | +0.61 | +0.004 | 51 | 7.9 |
| Audiobook Breath | De-Breath, De-Noise | +2.5 (-2.3) | +0.44 | +0.003 | 51 | 8.0 |
| Audiobook Breath - Gentle | De-Breath, De-Noise | +3.2 (-1.8) | +0.41 | +0.004 | 51 | 8.2 |
| Audiobook Breath - Strong | De-Breath, De-Noise | +1.8 (-3.1) | +0.39 | +0.000 | 51 | 7.8 |
| Singing Breath | De-Breath | +4.4 (-8.4) | +0.23 | +0.019 | 51 | 1.2 |
| Singing Breath - Gentle | De-Breath | +3.4 (-5.4) | +0.17 | +0.016 | 51 | 1.1 |
| Singing Breath - Strong | De-Breath | +2.6 (-10.7) | +0.22 | +0.012 | 51 | 1.2 |
| Breath Control | De-Breath | +8.8 (+1.1) | +0.01 | +0.015 | 51 | 1.3 |
| Breath Control - Gentle | De-Breath | +7.1 (+1.5) | +0.01 | +0.013 | 51 | 1.1 |
| Breath Control - Strong | De-Breath | +7.5 (+0.7) | -0.01 | +0.008 | 51 | 1.3 |
| Breath Removal | De-Breath | +6.4 (+0.9) | -0.06 | -0.025 | 51 | 1.0 |
| Breath Removal - Gentle | De-Breath | +6.4 (+0.9) | -0.06 | -0.025 | 51 | 1.0 |
| Breath Removal - Strong | De-Breath | +6.4 (+0.9) | -0.06 | -0.025 | 51 | 1.1 |

## De-Ess

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Natural Sibilance - Strong | De-Ess | +0.6 (-0.4) | -0.01 | -0.000 | 5 | 3.1 |
| Aggressive S | De-Ess | +3.4 (+0.0) | +0.04 | -0.001 | 5 | 2.3 |
| Aggressive S - Gentle | De-Ess | +2.2 (+0.0) | +0.04 | -0.001 | 5 | 2.1 |
| Aggressive S - Strong | De-Ess | +5.0 (+0.9) | +0.06 | -0.004 | 5 | 2.1 |
| Bright Female S | De-Ess | +2.4 (+0.1) | -0.16 | -0.005 | 5 | 2.1 |
| Bright Female S - Gentle | De-Ess | +2.3 (+0.0) | -0.05 | -0.003 | 5 | 2.2 |
| Bright Female S - Strong | De-Ess | +2.3 (+0.8) | -0.42 | -0.008 | 5 | 2.3 |
| Bright Male S | De-Ess | +1.1 (-0.1) | -0.07 | -0.006 | 5 | 2.4 |
| Bright Male S - Gentle | De-Ess | +0.7 (-0.1) | -0.03 | -0.003 | 5 | 2.3 |
| Bright Male S - Strong | De-Ess | +1.7 (+0.0) | -0.18 | -0.012 | 5 | 2.6 |
| Long Sibilance | De-Ess | +1.2 (-0.2) | -0.01 | -0.002 | 5 | 2.3 |
| Long Sibilance - Gentle | De-Ess | +0.6 (-0.0) | -0.00 | -0.001 | 5 | 2.4 |
| Long Sibilance - Strong | De-Ess | +1.6 (-1.3) | -0.04 | -0.005 | 5 | 2.3 |
| Short Sibilance | De-Ess | +3.0 (+0.0) | -0.18 | -0.006 | 5 | 2.5 |
| Short Sibilance - Gentle | De-Ess | +2.1 (-0.0) | -0.09 | -0.004 | 5 | 2.8 |
| Short Sibilance - Strong | De-Ess | +3.7 (+1.1) | -0.29 | -0.009 | 5 | 2.5 |
| Singing Sibilance | De-Ess | +3.2 (+0.1) | -0.01 | -0.001 | 5 | 2.1 |
| Singing Sibilance - Gentle | De-Ess | +2.4 (+0.0) | -0.01 | -0.000 | 5 | 2.1 |
| Singing Sibilance - Strong | De-Ess | +3.8 (+1.0) | -0.04 | -0.001 | 5 | 2.2 |
| Podcast De-Ess | De-Ess, De-Noise | +0.6 (+0.1) | +0.14 | -0.001 | 37 | 8.1 |
| Podcast De-Ess - Gentle | De-Ess, De-Noise | +0.1 (+0.0) | +0.16 | -0.000 | 37 | 8.1 |
| Podcast De-Ess - Strong | De-Ess, De-Noise | +1.6 (-0.4) | +0.07 | -0.003 | 37 | 7.9 |
| Extreme Sibilance | De-Ess | +5.3 (+2.8) | +0.48 | -0.003 | 5 | 2.5 |
| Extreme Sibilance - Gentle | De-Ess | +3.4 (+1.2) | +0.42 | -0.001 | 5 | 2.5 |
| Extreme Sibilance - Strong | De-Ess | +7.2 (+4.5) | +0.44 | -0.008 | 5 | 2.5 |

## De-Clip

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Soft Clipping | De-Clip | +6.9 (+1.0) | +0.61 | +0.025 | 0 | 0.7 |
| Soft Clipping - Gentle | De-Clip | +4.5 (+0.2) | +0.51 | +0.020 | 0 | 0.9 |
| Soft Clipping - Strong | De-Clip | +10.9 (+2.6) | +0.71 | +0.029 | 0 | 0.7 |
| Hard Clipping | De-Clip | +11.7 (+7.4) | +1.11 | +0.032 | 107 | 1.6 |
| Hard Clipping - Low Latency | De-Clip | +11.3 (+6.0) | +0.99 | +0.031 | 4 | 0.9 |
| Hard Clipping - Best Quality | De-Clip | +12.2 (+7.4) | +1.13 | +0.032 | 171 | 2.2 |
| ADC Clipping | De-Clip | +14.5 (+13.2) | +0.66 | +0.010 | 107 | 1.5 |
| ADC Clipping - Low Latency | De-Clip | +14.4 (+12.8) | +0.63 | +0.010 | 4 | 1.1 |
| ADC Clipping - Best Quality | De-Clip | +14.7 (+13.2) | +0.67 | +0.011 | 171 | 1.7 |
| Digital Distortion | De-Clip | +8.1 (+4.9) | +1.35 | +0.037 | 107 | 1.8 |
| Digital Distortion - Low Latency | De-Clip | +8.2 (+4.5) | +1.04 | +0.036 | 4 | 1.0 |
| Digital Distortion - Best Quality | De-Clip | +8.2 (+5.1) | +1.39 | +0.038 | 171 | 2.2 |
| Vocal Clipping | De-Clip | +16.6 (+7.0) | +0.86 | +0.045 | 107 | 7.2 |
| Vocal Clipping - Low Latency | De-Clip | +17.4 (+8.7) | +0.82 | +0.041 | 4 | 2.7 |
| Vocal Clipping - Best Quality | De-Clip | +17.1 (+6.6) | +0.88 | +0.046 | 171 | 8.0 |
| Music Clipping | De-Clip | +9.7 (+6.3) | +0.72 | +0.017 | 107 | 6.0 |
| Music Clipping - Low Latency | De-Clip | +8.2 (+4.1) | +0.61 | +0.015 | 4 | 2.2 |
| Music Clipping - Best Quality | De-Clip | +10.0 (+6.4) | +0.73 | +0.018 | 171 | 7.5 |
| Extreme Clipping | De-Clip | +8.2 (+6.9) | +1.62 | +0.103 | 107 | 7.3 |
| Extreme Clipping - Low Latency | De-Clip | +7.3 (+5.8) | +1.26 | +0.095 | 4 | 3.1 |
| Extreme Clipping - Best Quality | De-Clip | +8.3 (+6.8) | +1.64 | +0.102 | 171 | 9.4 |

## De-Bleed

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Drum Bleed | De-Bleed | +18.9 (+15.2) | +2.53 | +0.132 | 32 | 8.6 |
| Drum Bleed - Gentle | De-Bleed | +19.6 (+16.1) | +2.53 | +0.138 | 32 | 10.6 |
| Drum Bleed - Strong | De-Bleed | +18.2 (+14.6) | +2.47 | +0.128 | 32 | 8.6 |
| Snare Bleed | De-Bleed | +18.6 (+11.4) | +2.07 | +0.087 | 32 | 9.5 |
| Snare Bleed - Gentle | De-Bleed | +18.6 (+10.5) | +2.06 | +0.088 | 32 | 9.9 |
| Snare Bleed - Strong | De-Bleed | +18.3 (+11.8) | +2.03 | +0.086 | 32 | 9.2 |
| Cymbal Bleed | De-Bleed | +24.7 (+21.5) | +2.70 | +0.036 | 32 | 11.2 |
| Cymbal Bleed - Gentle | De-Bleed | +24.2 (+18.5) | +2.80 | +0.037 | 32 | 9.7 |
| Cymbal Bleed - Strong | De-Bleed | +24.5 (+22.3) | +2.63 | +0.036 | 32 | 10.8 |
| Vocal Bleed | De-Bleed | +15.6 (+13.0) | +2.23 | +0.153 | 32 | 8.9 |
| Vocal Bleed - Gentle | De-Bleed | +16.5 (+14.3) | +2.17 | +0.154 | 32 | 8.4 |
| Vocal Bleed - Strong | De-Bleed | +14.7 (+11.9) | +2.21 | +0.150 | 32 | 8.5 |
| Guitar Bleed | De-Bleed | +22.4 (+17.7) | +2.82 | +0.272 | 32 | 10.7 |
| Guitar Bleed - Gentle | De-Bleed | +23.0 (+18.8) | +2.78 | +0.273 | 32 | 11.3 |
| Guitar Bleed - Strong | De-Bleed | +21.7 (+16.6) | +2.84 | +0.271 | 32 | 11.3 |
| Room Microphone Bleed | De-Bleed | +3.8 (+2.2) | +0.40 | +0.210 | 32 | 9.9 |
| Room Microphone Bleed - Gentle | De-Bleed | +3.8 (+2.2) | +0.40 | +0.211 | 32 | 10.3 |
| Room Microphone Bleed - Strong | De-Bleed | +3.7 (+2.2) | +0.38 | +0.205 | 32 | 9.3 |
| Instrument Bleed | De-Bleed | +18.1 (+16.6) | +2.52 | +0.290 | 32 | 10.3 |
| Instrument Bleed - Gentle | De-Bleed | +18.9 (+16.9) | +2.51 | +0.291 | 32 | 11.1 |
| Instrument Bleed - Strong | De-Bleed | +17.2 (+16.6) | +2.50 | +0.289 | 32 | 10.1 |
| Dialogue Bleed | De-Bleed, De-Noise | +15.5 (+11.4) | +2.08 | +0.190 | 43 | 18.3 |
| Dialogue Bleed - Gentle | De-Bleed, De-Noise | +16.4 (+12.7) | +2.12 | +0.195 | 43 | 18.2 |
| Dialogue Bleed - Strong | De-Bleed, De-Noise | +14.7 (+10.3) | +2.04 | +0.185 | 43 | 13.6 |

## Wind & Plosive

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Light Wind | De-Wind | +10.5 (+6.1) | +1.06 | +0.011 | 32 | 8.2 |
| Light Wind - Gentle | De-Wind | +9.5 (+5.7) | +0.97 | +0.011 | 32 | 8.8 |
| Light Wind - Strong | De-Wind | +10.7 (+6.2) | +1.09 | +0.011 | 32 | 7.8 |
| Heavy Wind | De-Wind | +12.4 (+11.1) | +1.29 | +0.116 | 32 | 6.2 |
| Heavy Wind - Gentle | De-Wind | +10.1 (+9.2) | +0.82 | +0.104 | 32 | 6.1 |
| Heavy Wind - Strong | De-Wind | +12.9 (+11.4) | +1.45 | +0.119 | 32 | 6.2 |
| Low-Frequency Wind | De-Wind | +15.8 (+11.5) | +1.55 | +0.012 | 32 | 6.6 |
| Low-Frequency Wind - Gentle | De-Wind | +13.2 (+10.3) | +1.34 | +0.012 | 32 | 6.5 |
| Low-Frequency Wind - Strong | De-Wind | +16.6 (+11.8) | +1.61 | +0.012 | 32 | 6.1 |
| Outdoor Dialogue | De-Wind, De-Noise | +11.8 (+9.9) | +1.23 | +0.013 | 43 | 16.1 |
| Outdoor Dialogue - Gentle | De-Wind, De-Noise | +11.2 (+9.7) | +1.18 | +0.014 | 43 | 15.6 |
| Outdoor Dialogue - Strong | De-Wind, De-Noise | +11.9 (+9.8) | +1.15 | +0.012 | 43 | 14.7 |
| Microphone Wind | De-Wind, De-Plosive | +16.4 (+12.8) | +1.52 | +0.044 | 32 | 7.9 |
| Microphone Wind - Gentle | De-Wind, De-Plosive | +12.9 (+11.3) | +1.05 | +0.041 | 32 | 7.5 |
| Microphone Wind - Strong | De-Wind, De-Plosive | +17.4 (+13.1) | +1.69 | +0.046 | 32 | 7.3 |
| Soft Plosives | De-Plosive | +16.3 (+11.3) | +1.20 | +0.030 | 32 | 6.7 |
| Soft Plosives - Gentle | De-Plosive | +14.5 (+11.1) | +1.11 | +0.028 | 32 | 7.0 |
| Soft Plosives - Strong | De-Plosive | +16.4 (+11.3) | +1.21 | +0.030 | 32 | 6.2 |
| Heavy Plosives | De-Plosive | +22.2 (+18.6) | +1.56 | +0.025 | 32 | 6.9 |
| Heavy Plosives - Gentle | De-Plosive | +16.3 (+14.6) | +0.98 | +0.021 | 32 | 7.3 |
| Heavy Plosives - Strong | De-Plosive | +22.3 (+18.9) | +1.56 | +0.025 | 32 | 6.9 |
| P and B Repair | De-Plosive | +18.4 (+17.3) | +1.70 | +0.036 | 32 | 7.4 |
| P and B Repair - Gentle | De-Plosive | +15.7 (+15.2) | +1.50 | +0.033 | 32 | 7.1 |
| P and B Repair - Strong | De-Plosive | +18.4 (+17.3) | +1.70 | +0.037 | 32 | 7.4 |
| Vocal Pop | De-Plosive | +24.0 (+22.7) | +1.09 | +0.023 | 32 | 7.1 |
| Vocal Pop - Gentle | De-Plosive | +18.1 (+17.6) | +0.70 | +0.015 | 32 | 7.0 |
| Vocal Pop - Strong | De-Plosive | +24.3 (+22.7) | +1.10 | +0.023 | 32 | 7.3 |
| Extreme Plosive Repair | De-Plosive | +19.1 (+17.3) | +1.71 | +0.027 | 32 | 6.7 |
| Extreme Plosive Repair - Gentle | De-Plosive | +14.7 (+13.1) | +1.31 | +0.025 | 32 | 6.6 |
| Extreme Plosive Repair - Strong | De-Plosive | +19.1 (+17.3) | +1.71 | +0.027 | 32 | 5.8 |

## Combined

| Preset | Moduli | Errore dB (peggiore) | PESQ | ESTOI | Latenza ms | Carico % |
|---|---|---|---|---|---|---|
| Full Podcast Repair | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +4.6 (+2.9) | +0.89 | +0.102 | 74 | 37.8 |
| Full Podcast Repair - Gentle | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +4.7 (+3.0) | +0.85 | +0.102 | 74 | 36.8 |
| Full Podcast Repair - Strong | De-Plosive, De-Noise, De-Reverb, Mouth De-Click, De-Breath, De-Ess | +4.6 (+2.8) | +0.89 | +0.099 | 74 | 33.5 |
| Full Voiceover Repair | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +11.1 (+7.5) | +1.04 | +0.012 | 63 | 13.2 |
| Full Voiceover Repair - Gentle | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +10.5 (+7.3) | +0.97 | +0.020 | 63 | 13.1 |
| Full Voiceover Repair - Strong | De-Plosive, De-Noise, Mouth De-Click, De-Breath, De-Ess | +11.5 (+7.9) | +1.00 | +0.006 | 63 | 13.4 |
| Full Audiobook Repair | De-Hum, De-Noise, Mouth De-Click, De-Breath | +2.3 (+1.3) | +0.47 | +0.015 | 51 | 11.3 |
| Full Audiobook Repair - Gentle | De-Hum, De-Noise, Mouth De-Click, De-Breath | +2.5 (+1.4) | +0.40 | +0.014 | 51 | 11.8 |
| Full Audiobook Repair - Strong | De-Hum, De-Noise, Mouth De-Click, De-Breath | +2.1 (+0.5) | +0.50 | +0.013 | 51 | 11.1 |
| Outdoor Interview Repair | De-Wind, De-Plosive, De-Noise | +13.5 (+12.5) | +1.60 | +0.035 | 53 | 16.8 |
| Outdoor Interview Repair - Gentle | De-Wind, De-Plosive, De-Noise | +12.8 (+11.8) | +1.50 | +0.037 | 53 | 16.7 |
| Outdoor Interview Repair - Strong | De-Wind, De-Plosive, De-Noise | +13.6 (+12.8) | +1.57 | +0.035 | 53 | 16.4 |
| Home Studio Repair | De-Hum, De-Noise, De-Reverb, De-Ess | +4.0 (+2.9) | +1.11 | +0.102 | 48 | 18.4 |
| Home Studio Repair - Gentle | De-Hum, De-Noise, De-Reverb, De-Ess | +3.9 (+2.6) | +0.98 | +0.099 | 48 | 18.3 |
| Home Studio Repair - Strong | De-Hum, De-Noise, De-Reverb, De-Ess | +4.0 (+3.0) | +1.10 | +0.100 | 48 | 21.1 |
| Professional Dialogue Repair | De-Click, De-Noise, De-Reverb | +4.3 (+3.9) | +0.97 | +0.141 | 50 | 20.6 |
| Professional Dialogue Repair - Gentle | De-Click, De-Noise, De-Reverb | +4.2 (+3.8) | +0.91 | +0.140 | 50 | 21.4 |
| Professional Dialogue Repair - Strong | De-Click, De-Noise, De-Reverb | +4.3 (+3.8) | +0.91 | +0.139 | 50 | 22.2 |
| Noisy Singing Voice | De-Noise, De-Breath | +6.4 (+3.5) | +1.16 | +0.045 | 51 | 8.9 |
| Noisy Singing Voice - Gentle | De-Noise, De-Breath | +5.8 (+3.2) | +0.94 | +0.039 | 51 | 9.4 |
| Noisy Singing Voice - Strong | De-Noise, De-Breath | +6.6 (+3.6) | +1.25 | +0.048 | 51 | 10.3 |
| Damaged Vocal Recording | De-Clip, De-Click, De-Noise | +9.9 (+9.1) | +1.10 | +0.023 | 146 | 13.8 |
| Damaged Vocal Recording - Gentle | De-Clip, De-Click, De-Noise | +9.5 (+8.5) | +1.01 | +0.022 | 146 | 13.9 |
| Damaged Vocal Recording - Strong | De-Clip, De-Click, De-Noise | +10.0 (+9.2) | +1.10 | +0.023 | 146 | 13.5 |
| Vintage Voice | De-Crackle, De-Noise | +3.6 (+2.8) | +1.11 | +0.001 | 37 | 11.3 |
| Vintage Voice - Gentle | De-Crackle, De-Noise | +3.7 (+3.0) | +0.89 | +0.002 | 37 | 11.7 |
| Vintage Voice - Strong | De-Crackle, De-Noise | +3.6 (+2.7) | +1.13 | +0.000 | 37 | 11.8 |
| Archival Dialogue | De-Click, De-Hum, De-Noise | +3.7 (+3.2) | +1.07 | +0.001 | 40 | 11.0 |
| Archival Dialogue - Gentle | De-Click, De-Hum, De-Noise | +3.6 (+3.1) | +0.94 | +0.004 | 40 | 10.7 |
| Archival Dialogue - Strong | De-Click, De-Hum, De-Noise | +3.6 (+3.1) | +1.09 | -0.000 | 40 | 11.6 |
| Extreme Restoration | De-Clip, De-Click, De-Noise, De-Reverb | +4.6 (+3.9) | +0.54 | +0.146 | 58 | 17.8 |
| Extreme Restoration - Gentle | De-Clip, De-Click, De-Noise, De-Reverb | +4.3 (+3.4) | +0.44 | +0.134 | 58 | 19.6 |
| Extreme Restoration - Strong | De-Clip, De-Click, De-Noise, De-Reverb | +4.7 (+4.0) | +0.56 | +0.149 | 58 | 18.7 |
