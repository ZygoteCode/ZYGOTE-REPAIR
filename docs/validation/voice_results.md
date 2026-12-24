# De-Noise con voci insolite

Una rete addestrata su frasi lette può scambiare un sussurro per rumore. Qui ogni tipo di voce è mescolato con quattro rumori (ventola e computer 20 dB sotto, strada 14, fruscio 26);
deve restare tutto tranne il rumore: entrambe le persone, la chiesa attorno alla voce, la distorsione del microfono. Riduzione 24 dB per il DSP, 40 dB (il valore predefinito) per la rete (`Analysis/Python/voices.py`).
In ogni casella: errore dB, fra parentesi il peggiore dei quattro, poi PESQ ed ESTOI.

| Voce | DSP | Neural | Hybrid |
|---|---|---|---|
| parlato | +5.2 (+1.6), +0.67, +0.006 | +8.6 (+5.6), +1.21, +0.028 | +8.6 (+5.6), +1.22, +0.027 |
| canto | +9.0 (+1.7), +1.18, +0.026 | +13.6 (+6.6), +1.97, +0.073 | +13.5 (+6.5), +1.94, +0.071 |
| sussurro | +5.3 (+1.4), +0.52, +0.007 | +7.0 (+4.1), +1.07, +0.015 | +7.1 (+4.1), +1.05, +0.015 |
| due persone insieme | +3.9 (+1.3), +0.54, -0.003 | +5.4 (+2.6), +1.02, -0.001 | +5.6 (+3.1), +1.05, +0.001 |
| robot, altezza fissa | +4.5 (+1.2), +0.45, +0.002 | +6.7 (+3.5), +0.92, +0.019 | +6.8 (+3.5), +0.96, +0.019 |
| microfono sovraccarico | +4.5 (+1.3), +0.57, +0.004 | +6.0 (+1.4), +0.99, +0.017 | +6.2 (+1.8), +1.02, +0.017 |
| telefono | +8.7 (+1.9), +0.83, +0.057 | +12.6 (+6.5), +1.72, +0.084 | +12.6 (+6.4), +1.69, +0.084 |
| chiesa, 2,5 s | -2.8 (-9.1), -0.35, -0.034 | +3.0 (-0.4), +0.63, +0.014 | +3.1 (-0.0), +0.67, +0.015 |
| più acuta di un terzo | +4.9 (+1.5), +0.62, +0.009 | +8.8 (+5.3), +1.34, +0.042 | +8.7 (+5.2), +1.30, +0.040 |
| più grave di un terzo | +4.5 (+1.4), +0.75, +0.009 | +7.7 (+2.7), +1.22, +0.042 | +7.7 (+2.8), +1.22, +0.041 |

## Respiri

I respiri naturali appartengono a chi parla: abbassarli è compito di De-Breath, non di De-Noise. Quanto scendono (dB, mediana di otto voci, respiri 16-26 dB sotto la voce):

| Rumore sotto la voce | DSP | Neural | Hybrid |
|---|---|---|---|
| 50 dB | -0.0 | -0.1 | -0.1 |
| 35 dB | -0.3 | -0.5 | -0.5 |
| 25 dB | -1.6 | -1.9 | -1.9 |
