# De-Noise con voci insolite

Una rete addestrata su frasi lette può scambiare un sussurro per rumore. Qui ogni tipo di voce è mescolato con quattro rumori (ventola e computer 20 dB sotto, strada 14, fruscio 26);
deve restare tutto tranne il rumore: entrambe le persone, la chiesa attorno alla voce, la distorsione del microfono. Riduzione 24 dB per il DSP, 48 dB (il valore predefinito) per la rete (`Analysis/Python/voices.py`).
In ogni casella: errore dB, fra parentesi il peggiore dei quattro, poi PESQ ed ESTOI.

| Voce | DSP | Neural | Hybrid |
|---|---|---|---|
| parlato | +5.2 (+1.6), +0.67, +0.006 | +8.3 (+4.9), +0.74, +0.024 | +8.4 (+5.1), +0.98, +0.025 |
| canto | +9.0 (+1.7), +1.18, +0.026 | +12.5 (+5.8), +1.91, +0.053 | +12.7 (+5.9), +1.93, +0.055 |
| sussurro | +5.3 (+1.4), +0.52, +0.007 | +6.7 (+4.6), +0.57, +0.012 | +6.9 (+4.6), +0.75, +0.013 |
| due persone insieme | +3.9 (+1.3), +0.54, -0.003 | +5.9 (+2.9), +0.65, -0.001 | +6.1 (+3.4), +0.79, +0.001 |
| robot, altezza fissa | +4.5 (+1.2), +0.45, +0.002 | +6.0 (+3.3), +0.26, +0.013 | +6.3 (+3.4), +0.55, +0.015 |
| microfono sovraccarico | +4.5 (+1.3), +0.57, +0.004 | +4.7 (+0.7), +0.43, +0.014 | +5.1 (+1.3), +0.65, +0.016 |
| telefono | +8.7 (+1.9), +0.83, +0.057 | +12.6 (+6.0), +1.33, +0.080 | +12.7 (+6.1), +1.43, +0.080 |
| chiesa, 2,5 s | -2.8 (-9.1), -0.35, -0.034 | +2.1 (-2.0), +0.30, +0.009 | +2.4 (-1.5), +0.42, +0.009 |
| più acuta di un terzo | +4.9 (+1.5), +0.62, +0.009 | +8.4 (+5.0), +0.80, +0.036 | +8.5 (+5.1), +0.95, +0.036 |
| più grave di un terzo | +4.5 (+1.4), +0.75, +0.009 | +6.5 (+0.5), +0.53, +0.034 | +6.8 (+0.9), +0.74, +0.034 |

## Respiri

I respiri naturali appartengono a chi parla: abbassarli è compito di De-Breath, non di De-Noise. Quanto scendono (dB, mediana di otto voci, respiri 16-26 dB sotto la voce):

| Rumore sotto la voce | DSP | Neural | Hybrid |
|---|---|---|---|
| 50 dB | -0.0 | -0.0 | -0.0 |
| 35 dB | -0.3 | -0.1 | -0.1 |
| 25 dB | -1.6 | -1.0 | -1.1 |
