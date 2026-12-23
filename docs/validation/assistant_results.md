# Assistente: trova i difetti, e le sue proposte servono?

164 registrazioni di 9 s; un'analisi costa 7.6 s di processore.
Voci pulite: in media 1.2 moduli proposti; l'intera proposta cambia la voce di -53 dB (mediana), -12 dB al massimo.

Per ogni difetto tre gradi. *Trovato*: quante volte propone il modulo giusto. *Gravità*: letta prima e dopo la catena proposta. *Effetto*: errore contro la voce
pulita (dB) e PESQ, con la sola proposta per quel difetto. *Voci pulite* e *altri difetti*: quante volte propone il modulo senza che quel difetto sia stato aggiunto (rumore, respiri e S
le voci li hanno davvero). Generato da `Analysis/Python/assistant.py`.

| Modulo | Grado | Trovato | Gravità | Errore dB | PESQ | Voci pulite | Altri difetti |
|---|---|---|---|---|---|---|---|
| De-Clip | lieve | 4/4 | 0.36 → 0.00 | +13.0 | +0.49 | 0/20 | 0/132 |
| De-Clip | chiaro | 4/4 | 0.70 → 0.00 | +10.8 | +1.23 | 0/20 | 0/132 |
| De-Clip | forte | 4/4 | 0.94 → 0.00 | +7.6 | +1.70 | 0/20 | 0/132 |
| De-Click | lieve | 1/4 | 0.10 → 0.11 | +0.4 | +0.14 | 0/20 | 11/132 |
| De-Click | chiaro | 4/4 | 0.43 → 0.00 | +8.3 | +0.78 | 0/20 | 11/132 |
| De-Click | forte | 4/4 | 0.84 → 0.00 | +9.4 | +1.60 | 0/20 | 11/132 |
| De-Crackle | lieve | 4/4 | 0.35 → 0.00 | +2.6 | +0.64 | 0/20 | 0/132 |
| De-Crackle | chiaro | 4/4 | 0.74 → 0.00 | +6.0 | +1.13 | 0/20 | 0/132 |
| De-Crackle | forte | 4/4 | 0.99 → 0.00 | +9.0 | +1.03 | 0/20 | 0/132 |
| De-Hum | lieve | 2/4 | 0.13 → 0.00 | +5.4 | +0.04 | 0/20 | 1/132 |
| De-Hum | chiaro | 3/4 | 0.43 → 0.00 | +10.4 | +0.33 | 0/20 | 1/132 |
| De-Hum | forte | 4/4 | 0.98 → 0.16 | +22.0 | +1.33 | 0/20 | 1/132 |
| De-Wind | lieve | 4/4 | 0.29 → 0.10 | +8.1 | +0.43 | 7/20 | 36/132 |
| De-Wind | chiaro | 4/4 | 0.69 → 0.06 | +11.7 | +1.25 | 7/20 | 36/132 |
| De-Wind | forte | 4/4 | 0.99 → 0.01 | +11.3 | +1.46 | 7/20 | 36/132 |
| De-Plosive | lieve | 2/4 | 0.15 → 0.00 | +7.6 | +0.23 | 1/20 | 2/132 |
| De-Plosive | chiaro | 2/4 | 0.39 → 0.00 | +8.5 | +0.48 | 1/20 | 2/132 |
| De-Plosive | forte | 3/4 | 0.75 → 0.00 | +14.5 | +0.64 | 1/20 | 2/132 |
| De-Bleed | lieve | 4/4 | 0.41 → 0.02 | +3.2 | +0.99 | 0/20 | 0/132 |
| De-Bleed | chiaro | 4/4 | 0.67 → 0.11 | +8.7 | +1.72 | 0/20 | 0/132 |
| De-Bleed | forte | 4/4 | 0.95 → 0.20 | +11.0 | +1.79 | 0/20 | 0/132 |
| De-Noise | lieve | 2/4 | 0.53 → 0.54 | -0.5 | -0.01 | 10/20 | 70/132 |
| De-Noise | chiaro | 4/4 | 0.64 → 0.49 | +5.0 | +0.48 | 10/20 | 70/132 |
| De-Noise | forte | 4/4 | 0.92 → 0.52 | +8.5 | +1.06 | 10/20 | 70/132 |
| De-Reverb | lieve | 2/4 | 0.31 → 0.00 | +1.7 | +0.64 | 0/20 | 0/132 |
| De-Reverb | chiaro | 4/4 | 0.79 → 0.00 | +3.2 | +1.06 | 0/20 | 0/132 |
| De-Reverb | forte | 4/4 | 0.97 → 0.09 | +3.2 | +0.82 | 0/20 | 0/132 |
| Mouth De-Click | lieve | 0/4 | 0.09 → 0.09 | +0.0 | +0.00 | 0/20 | 7/132 |
| Mouth De-Click | chiaro | 4/4 | 0.62 → 0.03 | +3.0 | +0.39 | 0/20 | 7/132 |
| Mouth De-Click | forte | 4/4 | 0.97 → 0.52 | +4.4 | +0.58 | 0/20 | 7/132 |
| De-Breath | lieve | 0/4 | 0.07 → 0.07 | +0.0 | +0.00 | 2/20 | 14/132 |
| De-Breath | chiaro | 2/4 | 0.35 → 0.22 | +2.8 | +0.02 | 2/20 | 14/132 |
| De-Breath | forte | 4/4 | 0.86 → 0.24 | +9.9 | +0.09 | 2/20 | 14/132 |
| De-Ess | lieve | 1/4 | 0.20 → 0.04 | -0.9 | -0.13 | 4/20 | 35/132 |
| De-Ess | chiaro | 2/4 | 0.42 → 0.00 | +2.0 | -0.23 | 4/20 | 35/132 |
| De-Ess | forte | 3/4 | 0.61 → 0.00 | +4.6 | +0.01 | 4/20 | 35/132 |
