# Ogni modulo da solo: misure

Otto registrazioni per modulo con il suo difetto, impostazioni di fabbrica (De-Noise: riduzione 24 dB); voci PTDB-TUG, rumori e stanze mai usati né per la taratura né per
l'addestramento (`Analysis/Python/modules.py`). *Errore*: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore delle otto. *Dentro* e *pause*: quanto resta del difetto dove c'è, e nelle
pause. *Pulita*: quanto sta sotto la voce il cambiamento di una voce senza difetto (140 = intatta). Sono misure automatiche: non sostituiscono l'ascolto.

| Modulo | Motore | Errore dB | PESQ | ESTOI | Dentro dB | Pause dB | Pulita dB | Latenza ms | Carico % |
|---|---|---|---|---|---|---|---|---|---|
| De-Clip | Autoregressive | +9.1 (+3.0) | +1.40 | +0.081 | -10.2 | – | 140 | 8.0 | 1.8 |
| De-Clip | Hybrid | +9.7 (+3.7) | +1.50 | +0.081 | -10.8 | – | 140 | 106.7 | 3.8 |
| De-Click |  | +13.9 (+4.0) | +1.05 | +0.008 | -22.5 | -39.8 | 140 | 7.7 | 2.7 |
| De-Crackle |  | +9.4 (+7.6) | +1.68 | +0.016 | -9.7 | -17.4 | 44 | 4.6 | 2.6 |
| De-Hum |  | +25.2 (+16.2) | +1.59 | +0.035 | -25.6 | -28.0 | 140 | 0.0 | 1.0 |
| De-Wind | DSP | +9.6 (+2.3) | +0.42 | +0.004 | -14.2 | -27.3 | 46 | 21.3 | 2.3 |
| De-Wind | Neural | +12.6 (+8.6) | +1.30 | +0.057 | -17.2 | -25.6 | 67 | 32.0 | 5.7 |
| De-Wind | Hybrid | +12.2 (+7.2) | +1.32 | +0.055 | -16.8 | -26.2 | 51 | 32.0 | 7.7 |
| De-Plosive | Spectral | +16.7 (+8.7) | +1.07 | +0.009 | -19.7 | -26.2 | 140 | 21.3 | 1.1 |
| De-Plosive | Filter | +14.7 (+8.9) | +0.95 | +0.000 | -18.2 | -23.2 | 140 | 12.0 | 1.7 |
| De-Plosive | Neural | +22.8 (+19.2) | +1.62 | +0.023 | -25.1 | -32.1 | 140 | 32.0 | 5.6 |
| De-Bleed | Reference | +14.7 (+9.6) | +1.70 | +0.150 | -15.9 | -25.2 | 64 | 21.3 | 4.9 |
| De-Bleed | Reference + Neural | +14.8 (+9.4) | +1.94 | +0.149 | -16.0 | -31.0 | 64 | 32.0 | 9.7 |
| De-Bleed | Neural, no side-chain | +3.2 (+1.4) | +0.62 | +0.043 | -4.8 | -12.8 | 40 | 32.0 | 5.8 |
| De-Noise | DSP | +8.0 (+2.8) | +0.59 | +0.022 | -9.0 | -17.2 | 45 | 21.3 | 1.8 |
| De-Noise | Neural | +8.6 (+2.7) | +1.01 | +0.050 | -9.6 | -18.4 | 35 | 32.0 | 5.7 |
| De-Noise | Hybrid | +8.8 (+2.9) | +0.93 | +0.053 | -9.8 | -18.2 | 44 | 32.0 | 7.1 |
| De-Reverb | DSP | +2.4 (+0.9) | +0.52 | +0.073 | -3.3 | -9.7 | 18 | 21.3 | 5.6 |
| De-Reverb | Neural | +2.6 (+1.2) | +0.73 | +0.094 | -3.5 | -12.9 | 28 | 32.0 | 6.1 |
| De-Reverb | Hybrid | +3.3 (+1.9) | +0.96 | +0.108 | -4.3 | -15.5 | 21 | 32.0 | 10.3 |
| Mouth De-Click |  | -0.4 (-5.9) | +0.19 | -0.001 | -3.4 | -8.5 | 48 | 15.3 | 1.6 |
| De-Breath |  | -9.8 (-128.9) | +0.05 | -0.002 | -7.9 | -9.1 | 100 | 51.0 | 1.2 |
| De-Ess |  | +4.2 (+0.0) | -0.08 | -0.007 | -4.6 | – | 24 | 5.0 | 2.6 |

## De-Noise per tipo di rumore

Quattro voci per tipo, riduzione 24 dB, voce sopra il rumore di quanto indicato. I rumori vengono da un generatore diverso da quello dell'addestramento, che ne conosceva pochi:
ventole, tastiere, porte, sedie, fotocopiatrici e rumori sintetici stazionari. In ogni casella: errore dB, PESQ, ESTOI.

| Rumore | Rapporto dB | DSP | Neural | Hybrid |
|---|---|---|---|---|
| fruscio | 14–22 | +12.4, +0.86, -0.007 | +12.9, +1.34, +0.003 | +13.1, +1.21, +0.004 |
| nastro | 14–22 | +9.1, +0.89, -0.009 | +7.7, +1.30, +0.009 | +8.5, +1.39, +0.011 |
| ventola | 12–20 | +4.0, +0.58, +0.015 | +7.8, +1.28, +0.025 | +5.3, +0.95, +0.028 |
| aria condizionata | 12–20 | +6.6, +0.78, +0.004 | +6.3, +1.18, +0.017 | +6.6, +1.10, +0.017 |
| computer | 12–20 | +6.5, +0.90, +0.014 | +7.1, +1.39, +0.051 | +7.0, +1.39, +0.049 |
| elettrico | 12–20 | +9.6, +0.94, -0.003 | +10.0, +1.45, +0.027 | +10.2, +1.46, +0.028 |
| interferenza radio | 12–20 | +8.6, +0.93, +0.005 | +8.9, +1.42, +0.036 | +9.1, +1.42, +0.038 |
| scariche | 12–20 | +6.8, +0.70, -0.004 | +8.9, +1.12, +0.010 | +8.8, +1.10, +0.013 |
| strada | 8–16 | +4.2, +0.45, +0.009 | +7.0, +1.14, +0.036 | +5.6, +0.82, +0.034 |
| esterno | 8–16 | +3.9, +0.32, +0.011 | +8.6, +1.14, +0.038 | +6.2, +0.74, +0.037 |
| traffico | 6–14 | +4.4, +0.39, +0.005 | +13.3, +0.90, +0.007 | +7.8, +0.58, +0.008 |
| folla | 6–14 | +2.0, +0.13, +0.014 | +3.4, +0.39, +0.032 | +2.7, +0.26, +0.027 |
| vento | 4–12 | +0.4, +0.01, +0.003 | +12.0, +0.93, +0.022 | +1.9, +0.17, +0.011 |
| rosa, molto forte | 6–12 | +6.2, +0.65, +0.022 | +7.7, +1.14, +0.107 | +7.5, +1.16, +0.103 |
| **media** | | +6.1, +0.61, +0.006 | +8.7, +1.15, +0.030 | +7.2, +0.98, +0.029 |
