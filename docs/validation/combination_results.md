# Più difetti insieme: misure

Ogni scena porta tutti i difetti della sua combinazione, 8 voci mai usate per tarare o addestrare, moduli alle impostazioni di fabbrica (`Analysis/Python/combinations.py`).
Una catena deve fare almeno quanto il migliore dei suoi moduli da solo. Voto: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS). Errore: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore.

| Difetti | Moduli accesi | Voto | Errore dB | PESQ | ESTOI |
|---|---|---|---|---|---|
| rumore, stanza | De-Noise | 1.81 → 1.95 | +0.3 (-0.0) | +0.00 | -0.006 |
|  | De-Reverb | 1.81 → 2.46 | +1.9 (+1.2) | +0.48 | +0.215 |
|  | **De-Noise + De-Reverb** | 1.81 → 3.03 | +3.1 (+1.6) | +0.72 | +0.226 |
| rumore, S forti | De-Noise | 3.31 → 4.06 | +4.3 (+0.1) | +0.68 | +0.018 |
|  | De-Ess | 3.31 → 3.23 | +0.3 (-1.5) | -0.05 | -0.015 |
|  | **De-Noise + De-Ess** | 3.31 → 4.02 | +5.3 (-0.6) | +0.64 | +0.006 |
| rumore, respiri | De-Noise | 2.73 → 3.65 | +6.9 (+1.8) | +0.72 | +0.040 |
|  | De-Breath | 2.73 → 2.76 | +0.3 (+0.1) | -0.08 | -0.039 |
|  | **De-Noise + De-Breath** | 2.73 → 3.74 | +6.9 (+2.6) | +0.77 | +0.036 |
| click, bocca | De-Click | 3.81 → 4.14 | +3.6 (-6.1) | +0.73 | +0.000 |
|  | Mouth De-Click | 3.81 → 4.09 | +4.7 (+1.6) | +0.91 | +0.000 |
|  | **De-Click + Mouth De-Click** | 3.81 → 4.09 | +3.3 (-6.1) | +0.82 | -0.002 |
| taglio, click | De-Clip | 3.32 → 3.81 | +10.6 (+5.3) | +0.59 | +0.029 |
|  | De-Click | 3.32 → 3.65 | -0.1 (-2.5) | +0.34 | +0.001 |
|  | **De-Clip + De-Click** | 3.32 → 4.12 | +11.7 (+0.3) | +1.10 | +0.029 |
| vento, esplosive | De-Wind | 3.01 → 4.15 | +15.3 (+10.6) | +1.06 | +0.084 |
|  | De-Plosive | 3.01 → 3.37 | +5.8 (+2.2) | +0.62 | +0.047 |
|  | **De-Wind + De-Plosive** | 3.01 → 4.15 | +15.3 (+10.6) | +1.06 | +0.084 |
| vento, rumore | De-Wind | 2.77 → 3.99 | +13.8 (+8.3) | +0.85 | +0.072 |
|  | De-Noise | 2.77 → 4.06 | +13.2 (+8.0) | +0.89 | +0.070 |
|  | **De-Wind + De-Noise** | 2.77 → 4.07 | +13.7 (+8.1) | +0.96 | +0.073 |
| esplosive, rumore | De-Plosive | 2.98 → 3.17 | +7.9 (+0.0) | +0.57 | +0.016 |
|  | De-Noise | 2.98 → 4.27 | +15.6 (+6.1) | +1.11 | +0.029 |
|  | **De-Plosive + De-Noise** | 2.98 → 4.20 | +16.0 (+6.2) | +1.21 | +0.032 |
| rientri, stanza | De-Bleed | 1.75 → 2.14 | +0.5 (+0.1) | +0.11 | +0.057 |
|  | De-Reverb | 1.75 → 2.13 | +1.8 (+1.4) | +0.26 | +0.191 |
|  | **De-Bleed + De-Reverb** | 1.75 → 3.30 | +3.3 (+1.8) | +1.08 | +0.294 |
| rientri, rumore | De-Bleed | 2.03 → 3.26 | +7.0 (+2.9) | +1.05 | +0.176 |
|  | De-Noise | 2.03 → 2.59 | +1.2 (+0.6) | +0.06 | +0.016 |
|  | **De-Bleed + De-Noise** | 2.03 → 3.94 | +11.8 (+9.3) | +1.11 | +0.180 |
| ronzio, rumore | De-Hum | 3.02 → 3.26 | +2.4 (+0.1) | +0.34 | +0.014 |
|  | De-Noise | 3.02 → 4.15 | +10.6 (+4.0) | +0.89 | +0.025 |
|  | **De-Hum + De-Noise** | 3.02 → 4.15 | +12.0 (+7.5) | +0.99 | +0.030 |
| rumore, respiri, S forti, esplosive, bocca, click, ronzio | **tutti e sette** | 2.51 → 3.54 | +8.8 (+3.2) | +0.86 | +0.054 |
