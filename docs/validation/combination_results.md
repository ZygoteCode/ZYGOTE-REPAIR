# Più difetti insieme: misure

Ogni scena porta tutti i difetti della sua combinazione, 8 voci mai usate per tarare o addestrare, moduli alle impostazioni di fabbrica (`Analysis/Python/combinations.py`).
Una catena deve fare almeno quanto il migliore dei suoi moduli da solo. Errore: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore.

| Difetti | Moduli accesi | Errore dB | PESQ | ESTOI |
|---|---|---|---|---|
| rumore, stanza | De-Noise | +0.6 (+0.0) | +0.10 | +0.003 |
|  | De-Reverb | +2.2 (+1.1) | +0.55 | +0.127 |
|  | **De-Noise + De-Reverb** | +3.5 (+1.4) | +0.86 | +0.131 |
| rumore, S forti | De-Noise | +4.1 (+0.1) | +1.06 | +0.022 |
|  | De-Ess | +0.3 (-1.5) | -0.05 | -0.015 |
|  | **De-Noise + De-Ess** | +5.0 (-0.3) | +0.92 | +0.009 |
| rumore, respiri | De-Noise | +6.4 (+1.5) | +0.99 | +0.033 |
|  | De-Breath | -0.7 (-5.6) | -0.00 | -0.007 |
|  | **De-Noise + De-Breath** | +5.3 (-4.8) | +0.99 | +0.027 |
| click, bocca | De-Click | +5.2 (+2.9) | +0.80 | +0.002 |
|  | Mouth De-Click | +2.2 (-2.5) | +0.62 | +0.001 |
|  | **De-Click + Mouth De-Click** | +4.0 (-0.4) | +0.96 | +0.002 |
| taglio, click | De-Clip | +8.9 (+4.5) | +0.56 | +0.028 |
|  | De-Click | +0.1 (-2.0) | +0.41 | +0.003 |
|  | **De-Clip + De-Click** | +10.5 (+5.0) | +1.09 | +0.030 |
| vento, esplosive | De-Wind | +14.4 (+10.2) | +1.60 | +0.080 |
|  | De-Plosive | +4.6 (+1.1) | +0.36 | +0.034 |
|  | **De-Wind + De-Plosive** | +14.7 (+10.3) | +1.64 | +0.081 |
| rientri, stanza | De-Bleed | +1.1 (-0.5) | +0.20 | +0.039 |
|  | De-Reverb | +1.6 (+1.3) | +0.24 | +0.090 |
|  | **De-Bleed + De-Reverb** | +2.6 (+0.7) | +0.49 | +0.107 |
| rientri, rumore | De-Bleed | +6.5 (+2.9) | +1.05 | +0.171 |
|  | De-Noise | +0.8 (+0.2) | +0.10 | +0.006 |
|  | **De-Bleed + De-Noise** | +9.9 (+6.8) | +1.28 | +0.173 |
| ronzio, rumore | De-Hum | +2.3 (+0.0) | +0.26 | +0.013 |
|  | De-Noise | +9.2 (+2.8) | +1.16 | +0.025 |
|  | **De-Hum + De-Noise** | +10.7 (+7.0) | +1.30 | +0.032 |
| rumore, respiri, S forti, esplosive, bocca, click, ronzio | **tutti e sette** | +8.0 (+1.8) | +0.95 | +0.045 |
