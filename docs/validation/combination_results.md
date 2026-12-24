# Più difetti insieme: misure

Ogni scena porta tutti i difetti della sua combinazione, 8 voci mai usate per tarare o addestrare, moduli alle impostazioni di fabbrica (`Analysis/Python/combinations.py`).
Una catena deve fare almeno quanto il migliore dei suoi moduli da solo. Errore: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore.

| Difetti | Moduli accesi | Errore dB | PESQ | ESTOI |
|---|---|---|---|---|
| rumore, stanza | De-Noise | +0.6 (+0.0) | +0.13 | +0.001 |
|  | De-Reverb | +2.2 (+1.4) | +0.63 | +0.140 |
|  | **De-Noise + De-Reverb** | +3.7 (+1.5) | +1.01 | +0.149 |
| rumore, S forti | De-Noise | +4.5 (+0.1) | +1.21 | +0.023 |
|  | De-Ess | +0.3 (-1.5) | -0.05 | -0.015 |
|  | **De-Noise + De-Ess** | +5.5 (-0.3) | +1.10 | +0.011 |
| rumore, respiri | De-Noise | +7.6 (+2.0) | +1.25 | +0.045 |
|  | De-Breath | +0.1 (+0.0) | +0.00 | +0.001 |
|  | **De-Noise + De-Breath** | +7.8 (+2.8) | +1.23 | +0.045 |
| click, bocca | De-Click | +3.6 (-6.1) | +0.74 | +0.000 |
|  | Mouth De-Click | +4.9 (+2.1) | +0.89 | +0.001 |
|  | **De-Click + Mouth De-Click** | +3.3 (-6.1) | +0.88 | -0.002 |
| taglio, click | De-Clip | +10.8 (+5.2) | +0.63 | +0.030 |
|  | De-Click | -0.1 (-2.5) | +0.35 | +0.001 |
|  | **De-Clip + De-Click** | +11.6 (+0.2) | +1.10 | +0.029 |
| vento, esplosive | De-Wind | +15.6 (+11.0) | +1.62 | +0.090 |
|  | De-Plosive | +6.4 (+3.6) | +0.73 | +0.055 |
|  | **De-Wind + De-Plosive** | +15.6 (+11.0) | +1.62 | +0.090 |
| vento, rumore | De-Wind | +11.8 (+5.5) | +1.01 | +0.068 |
|  | De-Noise | +13.6 (+8.5) | +1.37 | +0.074 |
|  | **De-Wind + De-Noise** | +13.6 (+8.5) | +1.41 | +0.077 |
| esplosive, rumore | De-Plosive | +8.4 (+0.0) | +0.60 | +0.024 |
|  | De-Noise | +16.1 (+6.5) | +1.55 | +0.033 |
|  | **De-Plosive + De-Noise** | +16.3 (+7.0) | +1.55 | +0.034 |
| rientri, stanza | De-Bleed | +1.1 (+0.2) | +0.24 | +0.080 |
|  | De-Reverb | +1.8 (+1.3) | +0.32 | +0.112 |
|  | **De-Bleed + De-Reverb** | +4.1 (+1.7) | +1.19 | +0.220 |
| rientri, rumore | De-Bleed | +7.0 (+2.9) | +1.05 | +0.176 |
|  | De-Noise | +1.2 (+0.5) | +0.14 | +0.023 |
|  | **De-Bleed + De-Noise** | +11.9 (+9.3) | +1.30 | +0.182 |
| ronzio, rumore | De-Hum | +2.3 (+0.0) | +0.30 | +0.013 |
|  | De-Noise | +11.4 (+4.5) | +1.48 | +0.029 |
|  | **De-Hum + De-Noise** | +12.5 (+7.7) | +1.51 | +0.033 |
| rumore, respiri, S forti, esplosive, bocca, click, ronzio | **tutti e sette** | +8.9 (+2.9) | +1.18 | +0.051 |
