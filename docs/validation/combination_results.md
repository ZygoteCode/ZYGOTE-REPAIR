# Più difetti insieme: misure

Ogni scena porta tutti i difetti della sua combinazione, 8 voci mai usate per tarare o addestrare, moduli alle impostazioni di fabbrica (`Analysis/Python/combinations.py`).
Una catena deve fare almeno quanto il migliore dei suoi moduli da solo. Voto: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS). Errore: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore.

| Difetti | Moduli accesi | Voto | Errore dB | PESQ | ESTOI |
|---|---|---|---|---|---|
| rumore, stanza | De-Noise | 1.81 → 1.96 | +0.3 (-0.0) | +0.00 | -0.005 |
|  | De-Reverb | 1.81 → 2.46 | +2.0 (+1.1) | +0.47 | +0.219 |
|  | **De-Noise + De-Reverb** | 1.81 → 3.01 | +3.3 (+1.8) | +0.70 | +0.230 |
| rumore, S forti | De-Noise | 3.31 → 4.06 | +4.3 (+0.1) | +0.70 | +0.019 |
|  | De-Ess | 3.31 → 3.24 | +0.3 (-1.8) | -0.02 | -0.016 |
|  | **De-Noise + De-Ess** | 3.31 → 4.01 | +5.4 (-0.5) | +0.64 | +0.006 |
| rumore, respiri | De-Noise | 2.73 → 3.63 | +6.8 (+1.7) | +0.68 | +0.039 |
|  | De-Breath | 2.73 → 2.73 | +0.2 (-0.2) | -0.10 | -0.047 |
|  | **De-Noise + De-Breath** | 2.73 → 3.73 | +6.4 (+2.7) | +0.74 | +0.032 |
| click, bocca | De-Click | 3.81 → 4.14 | +3.6 (-6.1) | +0.73 | +0.000 |
|  | Mouth De-Click | 3.81 → 4.11 | +2.6 (-6.0) | +0.66 | -0.001 |
|  | **De-Click + Mouth De-Click** | 3.81 → 4.12 | +3.1 (-6.2) | +0.77 | -0.000 |
| taglio, click | De-Clip | 3.32 → 3.81 | +10.6 (+5.3) | +0.59 | +0.029 |
|  | De-Click | 3.32 → 3.65 | -0.1 (-2.5) | +0.34 | +0.001 |
|  | **De-Clip + De-Click** | 3.32 → 4.12 | +11.7 (+0.3) | +1.10 | +0.029 |
| vento, esplosive | De-Wind | 3.01 → 4.15 | +15.4 (+10.9) | +1.13 | +0.085 |
|  | De-Plosive | 3.01 → 3.37 | +5.8 (+2.2) | +0.62 | +0.047 |
|  | **De-Wind + De-Plosive** | 3.01 → 4.15 | +15.4 (+10.9) | +1.13 | +0.085 |
| vento, rumore | De-Wind | 2.77 → 3.99 | +13.8 (+8.3) | +0.88 | +0.073 |
|  | De-Noise | 2.77 → 4.05 | +13.2 (+8.0) | +0.93 | +0.071 |
|  | **De-Wind + De-Noise** | 2.77 → 4.00 | +13.8 (+8.3) | +0.77 | +0.073 |
| esplosive, rumore | De-Plosive | 2.98 → 3.17 | +7.9 (+0.0) | +0.57 | +0.016 |
|  | De-Noise | 2.98 → 4.27 | +15.6 (+6.0) | +1.10 | +0.029 |
|  | **De-Plosive + De-Noise** | 2.98 → 4.21 | +15.9 (+6.0) | +1.20 | +0.032 |
| rientri, stanza | De-Bleed | 1.75 → 2.12 | +0.5 (+0.1) | +0.11 | +0.069 |
|  | De-Reverb | 1.75 → 2.16 | +2.0 (+1.5) | +0.25 | +0.198 |
|  | **De-Bleed + De-Reverb** | 1.75 → 3.18 | +3.6 (+2.0) | +1.00 | +0.305 |
| rientri, rumore | De-Bleed | 2.03 → 3.35 | +12.0 (+5.1) | +1.24 | +0.190 |
|  | De-Noise | 2.03 → 2.53 | +1.2 (+0.6) | +0.06 | +0.021 |
|  | **De-Bleed + De-Noise** | 2.03 → 3.81 | +13.6 (+10.0) | +1.15 | +0.192 |
| ronzio, rumore | De-Hum | 3.02 → 3.26 | +2.4 (+0.1) | +0.34 | +0.014 |
|  | De-Noise | 3.02 → 4.12 | +10.6 (+4.0) | +0.90 | +0.025 |
|  | **De-Hum + De-Noise** | 3.02 → 4.15 | +11.6 (+7.3) | +0.94 | +0.029 |
| rumore, respiri, S forti, esplosive, bocca, click, ronzio | **tutti e sette** | 2.51 → 3.58 | +8.9 (+3.7) | +0.88 | +0.055 |
