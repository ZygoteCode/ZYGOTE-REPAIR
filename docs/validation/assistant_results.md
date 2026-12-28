# Assistente: trova i difetti, e le sue proposte servono?

164 registrazioni di 9 s; un'analisi costa 8.7 s di processore.
Voci pulite: in media 0.8 moduli proposti; l'intera proposta cambia la voce di -53 dB (mediana), -13 dB al massimo.

Per ogni difetto tre gradi. *Trovato*: quante volte propone il modulo giusto. *Gravità*: letta prima e dopo la catena proposta. *Effetto*: errore contro la voce
pulita (dB) e PESQ, con la sola proposta per quel difetto. *Voci pulite* e *altri difetti*: quante volte propone il modulo senza che quel difetto sia stato aggiunto (rumore, respiri e S
le voci li hanno davvero). Generato da `Analysis/Python/assistant.py`.

| Modulo | Grado | Trovato | Gravità | Errore dB | PESQ | Voci pulite | Altri difetti |
|---|---|---|---|---|---|---|---|
| De-Clip | lieve | 3/4 | 0.24 → 0.02 | +12.0 | +0.29 | 0/20 | 2/132 |
| De-Clip | chiaro | 4/4 | 0.65 → 0.00 | +11.7 | +1.08 | 0/20 | 2/132 |
| De-Clip | forte | 4/4 | 0.94 → 0.02 | +8.9 | +1.76 | 0/20 | 2/132 |
| De-Click | lieve | 1/4 | 0.11 → 0.02 | +5.8 | +0.15 | 1/20 | 5/132 |
| De-Click | chiaro | 4/4 | 0.36 → 0.00 | +5.3 | +0.71 | 1/20 | 5/132 |
| De-Click | forte | 4/4 | 0.81 → 0.00 | +9.8 | +1.79 | 1/20 | 5/132 |
| De-Crackle | lieve | 4/4 | 0.41 → 0.00 | +4.8 | +0.88 | 0/20 | 0/132 |
| De-Crackle | chiaro | 4/4 | 0.93 → 0.08 | +8.9 | +1.52 | 0/20 | 0/132 |
| De-Crackle | forte | 4/4 | 1.00 → 0.07 | +12.1 | +1.30 | 0/20 | 0/132 |
| De-Hum | lieve | 3/4 | 0.22 → 0.00 | +8.9 | +0.13 | 0/20 | 0/132 |
| De-Hum | chiaro | 4/4 | 0.62 → 0.00 | +18.6 | +0.68 | 0/20 | 0/132 |
| De-Hum | forte | 4/4 | 1.00 → 0.02 | +29.2 | +1.81 | 0/20 | 0/132 |
| De-Wind | lieve | 4/4 | 0.24 → 0.00 | +10.9 | +0.02 | 2/20 | 4/132 |
| De-Wind | chiaro | 4/4 | 0.74 → 0.00 | +14.1 | +0.97 | 2/20 | 4/132 |
| De-Wind | forte | 4/4 | 1.00 → 0.00 | +12.3 | +1.01 | 2/20 | 4/132 |
| De-Plosive | lieve | 3/4 | 0.24 → 0.00 | +13.3 | +0.37 | 0/20 | 2/132 |
| De-Plosive | chiaro | 4/4 | 0.77 → 0.00 | +17.7 | +1.30 | 0/20 | 2/132 |
| De-Plosive | forte | 4/4 | 1.00 → 0.00 | +20.9 | +1.73 | 0/20 | 2/132 |
| De-Bleed | lieve | 4/4 | 0.41 → 0.01 | +7.9 | +1.03 | 0/20 | 0/132 |
| De-Bleed | chiaro | 4/4 | 0.68 → 0.05 | +10.8 | +1.67 | 0/20 | 0/132 |
| De-Bleed | forte | 4/4 | 0.95 → 0.07 | +14.2 | +2.05 | 0/20 | 0/132 |
| De-Noise | lieve | 4/4 | 0.44 → 0.19 | +2.1 | -0.40 | 9/20 | 74/132 |
| De-Noise | chiaro | 4/4 | 0.61 → 0.09 | +9.5 | +0.37 | 9/20 | 74/132 |
| De-Noise | forte | 4/4 | 0.62 → 0.10 | +11.8 | +1.07 | 9/20 | 74/132 |
| De-Reverb | lieve | 2/4 | 0.32 → 0.00 | -1.1 | +0.22 | 1/20 | 0/132 |
| De-Reverb | chiaro | 4/4 | 0.83 → 0.00 | +0.3 | +0.46 | 1/20 | 0/132 |
| De-Reverb | forte | 4/4 | 0.97 → 0.00 | +1.4 | +0.44 | 1/20 | 0/132 |
| Mouth De-Click | lieve | 1/4 | 0.30 → 0.18 | -0.2 | +0.06 | 1/20 | 8/132 |
| Mouth De-Click | chiaro | 4/4 | 0.62 → 0.21 | +1.3 | +0.36 | 1/20 | 8/132 |
| Mouth De-Click | forte | 4/4 | 0.97 → 0.62 | +5.3 | +0.92 | 1/20 | 8/132 |
| De-Breath | lieve | 1/4 | 0.26 → 0.28 | +0.4 | -0.01 | 0/20 | 9/132 |
| De-Breath | chiaro | 4/4 | 0.58 → 0.00 | +6.9 | -0.01 | 0/20 | 9/132 |
| De-Breath | forte | 4/4 | 0.91 → 0.06 | +8.9 | +0.07 | 0/20 | 9/132 |
| De-Ess | lieve | 0/4 | 0.06 → 0.03 | +0.0 | +0.00 | 3/20 | 8/132 |
| De-Ess | chiaro | 1/4 | 0.15 → 0.05 | +0.3 | -0.08 | 3/20 | 8/132 |
| De-Ess | forte | 3/4 | 0.52 → 0.10 | +4.3 | -0.02 | 3/20 | 8/132 |
