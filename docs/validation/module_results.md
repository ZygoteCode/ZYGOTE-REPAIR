# Ogni modulo da solo: misure

Otto registrazioni per modulo con il suo difetto, impostazioni di fabbrica (De-Noise con il solo DSP: riduzione 24 dB); voci PTDB-TUG, rumori e stanze mai usati né per la taratura né per
l'addestramento (`Analysis/Python/modules.py`). *Errore*: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore delle otto. *Dentro* e *pause*: quanto resta del difetto dove c'è, e nelle
pause. *Pulita*: quanto sta sotto la voce il cambiamento di una voce senza difetto (140 = intatta). Sono misure automatiche: non sostituiscono l'ascolto.

| Modulo | Motore | Errore dB | PESQ | ESTOI | Dentro dB | Pause dB | Pulita dB | Latenza ms | Carico % |
|---|---|---|---|---|---|---|---|---|---|
| De-Clip | Autoregressive | +9.2 (+3.0) | +1.40 | +0.081 | -10.2 | – | 140 | 8.0 | 1.6 |
| De-Clip | Hybrid | +9.8 (+3.6) | +1.51 | +0.081 | -10.8 | – | 140 | 106.7 | 3.4 |
| De-Clip | Neural | +11.8 (+4.4) | +1.64 | +0.091 | -12.9 | – | 140 | 45.3 | 7.1 |
| De-Click |  | +13.9 (+4.0) | +1.06 | +0.008 | -22.5 | -41.1 | 140 | 7.7 | 2.4 |
| De-Crackle |  | +9.4 (+7.6) | +1.70 | +0.015 | -9.7 | -17.5 | 44 | 4.6 | 2.4 |
| De-Hum |  | +25.0 (+16.2) | +1.59 | +0.035 | -25.3 | -27.9 | 140 | 0.0 | 0.9 |
| De-Wind | DSP | +9.7 (+2.1) | +0.31 | +0.000 | -14.3 | -29.2 | 140 | 21.3 | 2.1 |
| De-Wind | Neural | +14.0 (+8.8) | +1.49 | +0.061 | -18.6 | -30.0 | 74 | 32.0 | 5.8 |
| De-Wind | Hybrid | +14.0 (+9.0) | +1.49 | +0.061 | -18.6 | -30.2 | 75 | 32.0 | 7.0 |
| De-Plosive | Spectral | +17.1 (+8.6) | +1.02 | +0.009 | -20.0 | -28.7 | 140 | 21.3 | 1.0 |
| De-Plosive | Filter | +14.6 (+8.8) | +0.92 | -0.000 | -18.1 | -23.8 | 140 | 12.0 | 1.5 |
| De-Plosive | Neural | +26.0 (+21.2) | +1.79 | +0.025 | -28.2 | -38.2 | 140 | 32.0 | 5.5 |
| De-Bleed | Reference | +14.8 (+9.6) | +1.70 | +0.148 | -16.0 | -25.3 | 64 | 21.3 | 4.1 |
| De-Bleed | Reference + Neural | +15.3 (+9.5) | +1.88 | +0.149 | -16.5 | -29.8 | 64 | 32.0 | 9.0 |
| De-Bleed | Neural, no side-chain | +2.3 (+0.0) | +0.51 | +0.034 | -3.8 | -8.8 | 51 | 32.0 | 5.7 |
| De-Noise | DSP | +8.2 (+2.9) | +0.59 | +0.022 | -9.3 | -17.6 | 46 | 21.3 | 1.6 |
| De-Noise | Neural | +10.7 (+3.7) | +1.26 | +0.066 | -11.7 | -24.7 | 49 | 32.0 | 5.6 |
| De-Noise | Neural, Studio | +10.8 (+3.7) | +1.30 | +0.070 | -11.9 | -25.3 | 50 | 85.3 | 21.2 |
| De-Noise | Hybrid | +10.7 (+3.7) | +1.26 | +0.066 | -11.7 | -24.5 | 50 | 32.0 | 6.5 |
| De-Reverb | DSP | +2.4 (+0.9) | +0.52 | +0.073 | -3.3 | -9.7 | 18 | 21.3 | 4.7 |
| De-Reverb | Neural | +2.8 (+1.3) | +1.02 | +0.104 | -3.7 | -14.8 | 35 | 32.0 | 5.7 |
| De-Reverb | Hybrid | +4.0 (+2.5) | +1.28 | +0.124 | -5.0 | -16.1 | 28 | 32.0 | 9.7 |
| De-Reverb | Hybrid, Studio | +4.3 (+2.7) | +1.24 | +0.127 | -5.2 | -16.8 | 27 | 85.3 | 26.8 |
| Mouth De-Click | Neural | -0.5 (-5.9) | +0.18 | -0.001 | -3.3 | -8.3 | 48 | 15.3 | 1.4 |
| Mouth De-Click | Neural Repair | +1.0 (-3.9) | +0.35 | -0.001 | -4.6 | -9.7 | 50 | 32.0 | 5.5 |
| De-Breath |  | -7.6 (-115.4) | +0.05 | -0.002 | -6.9 | -8.1 | 140 | 51.0 | 1.0 |
| De-Ess |  | +4.3 (+0.1) | -0.08 | -0.007 | -4.6 | – | 24 | 5.0 | 2.0 |

Le due righe *Studio* sono della 0.2.1. Il loro carico è misurato con un lavoro alla volta: nelle stesse condizioni *Balanced* sta a 6,1 e 11,3 %, tanto nella 0.2.0 quanto nella 0.2.1.

**De-Reverb, Studio: PESQ +1,24 contro +1,28 è un salto della misura.** Viene da una registrazione sola delle otto. Lì PESQ vale +0,57 o +0,95 a seconda di quanti millisecondi di silenzio si mettono davanti a tutti i segnali, a parità di suono: è il suo
allineamento interno. Le altre sette migliorano tutte. Su 40 registrazioni dello stesso tipo, Studio meno Balanced: +0,15 ± 0,02 dB, PESQ +0,057 ± 0,014, ESTOI +0,0033 ± 0,0005, migliori 35, 35 e 37 su 40.

## De-Noise per tipo di rumore

Quattro voci per tipo, riduzione 24 dB per il DSP e 40 dB per la rete, voce sopra il rumore di quanto indicato. I rumori vengono da un generatore diverso da quello dell'addestramento, che ne conosceva pochi:
ventole, tastiere, porte, sedie, fotocopiatrici e rumori sintetici stazionari. In ogni casella: errore dB, PESQ, ESTOI.

| Rumore | Rapporto dB | DSP | Neural | Hybrid |
|---|---|---|---|---|
| fruscio | 14–22 | +12.4, +0.86, -0.007 | +13.7, +1.68, +0.006 | +13.7, +1.66, +0.006 |
| nastro | 14–22 | +9.2, +0.89, -0.008 | +10.6, +1.53, +0.014 | +10.6, +1.61, +0.014 |
| ventola | 12–20 | +4.0, +0.58, +0.015 | +10.2, +1.50, +0.040 | +9.8, +1.41, +0.039 |
| aria condizionata | 12–20 | +6.6, +0.78, +0.004 | +11.7, +1.37, +0.022 | +11.6, +1.33, +0.022 |
| computer | 12–20 | +6.5, +0.90, +0.014 | +8.2, +1.75, +0.061 | +8.2, +1.72, +0.061 |
| elettrico | 12–20 | +9.6, +0.94, -0.003 | +10.7, +1.77, +0.036 | +10.7, +1.77, +0.036 |
| interferenza radio | 12–20 | +8.6, +0.93, +0.005 | +9.6, +1.67, +0.046 | +9.6, +1.66, +0.046 |
| scariche | 12–20 | +6.8, +0.70, -0.004 | +9.5, +1.50, +0.022 | +9.5, +1.45, +0.022 |
| strada | 8–16 | +4.3, +0.45, +0.009 | +10.1, +1.37, +0.057 | +10.0, +1.31, +0.057 |
| esterno | 8–16 | +3.9, +0.32, +0.011 | +11.0, +1.39, +0.062 | +10.8, +1.30, +0.061 |
| traffico | 6–14 | +4.4, +0.38, +0.005 | +16.7, +1.15, +0.010 | +15.7, +1.05, +0.010 |
| folla | 6–14 | +2.0, +0.13, +0.013 | +6.5, +1.12, +0.105 | +6.4, +0.96, +0.100 |
| vento | 4–12 | +0.4, +0.02, +0.003 | +14.4, +1.23, +0.025 | +12.3, +0.92, +0.026 |
| rosa, molto forte | 6–12 | +6.2, +0.66, +0.022 | +9.1, +1.49, +0.135 | +9.0, +1.48, +0.133 |
| **media** | | +6.1, +0.61, +0.006 | +10.9, +1.47, +0.046 | +10.6, +1.40, +0.045 |
