# De-Noise con voci insolite

Una rete addestrata su frasi lette può scambiare un sussurro per rumore. Qui ogni tipo di voce è mescolato con quattro rumori (ventola e computer 20 dB sotto, strada 14, fruscio 26);
deve restare tutto tranne il rumore: entrambe le persone, la chiesa attorno alla voce, la distorsione del microfono. Riduzione 24 dB (`Analysis/Python/voices.py`).
In ogni casella: errore dB, fra parentesi il peggiore dei quattro, poi PESQ ed ESTOI.

| Voce | DSP | Neural | Hybrid |
|---|---|---|---|
| parlato | +5.2 (+1.6), +0.68, +0.005 | +6.7 (+3.4), +1.09, +0.020 | +6.0 (+2.2), +1.02, +0.019 |
| canto | +8.4 (+1.6), +1.17, +0.029 | +8.9 (+5.5), +1.43, +0.030 | +9.2 (+2.8), +1.33, +0.032 |
| sussurro | +5.3 (+1.4), +0.52, +0.007 | +4.2 (+0.6), +0.56, +0.006 | +4.2 (+0.6), +0.56, +0.007 |
| due persone insieme | +3.9 (+1.2), +0.54, -0.003 | +3.4 (+0.9), +0.69, -0.009 | +4.4 (+1.5), +0.78, +0.004 |
| robot, altezza fissa | +4.5 (+1.2), +0.46, +0.002 | +3.4 (-1.7), +0.62, -0.015 | +5.3 (+1.6), +0.69, +0.006 |
| microfono sovraccarico | +4.4 (+1.3), +0.58, +0.007 | +5.2 (+2.2), +0.86, +0.018 | +5.1 (+1.6), +0.85, +0.021 |
| telefono | +8.7 (+1.9), +0.83, +0.057 | +8.4 (+3.1), +0.96, +0.050 | +9.5 (+2.3), +0.98, +0.063 |
| chiesa, 2,5 s | -2.8 (-9.1), -0.36, -0.034 | +1.7 (-1.6), +0.40, -0.001 | +1.8 (-0.3), +0.48, +0.005 |
| più acuta di un terzo | +4.9 (+1.5), +0.63, +0.009 | +6.4 (+2.4), +0.97, +0.017 | +5.7 (+1.8), +0.96, +0.021 |
| più grave di un terzo | +4.5 (+1.4), +0.75, +0.009 | +6.3 (+2.3), +1.08, +0.026 | +5.5 (+2.2), +1.09, +0.025 |

## Respiri

I respiri naturali appartengono a chi parla: abbassarli è compito di De-Breath, non di De-Noise. Quanto scendono (dB, mediana di otto voci, respiri 16-26 dB sotto la voce):

| Rumore sotto la voce | DSP | Neural | Hybrid |
|---|---|---|---|
| 50 dB | -0.0 | -2.5 | -0.7 |
| 35 dB | -0.3 | -10.1 | -1.9 |
| 25 dB | -1.6 | -3.9 | -1.8 |
