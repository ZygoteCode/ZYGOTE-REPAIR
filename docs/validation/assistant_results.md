# Assistente: trova i difetti, e le sue proposte servono?

164 registrazioni di 9 s; un'analisi costa 6.7 s di processore.
Voci pulite: in media 1.1 moduli proposti; l'intera proposta cambia la voce di -45 dB (mediana), -14 dB al massimo.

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
| De-Crackle | chiaro | 4/4 | 0.93 → 0.09 | +8.9 | +1.52 | 0/20 | 0/132 |
| De-Crackle | forte | 4/4 | 1.00 → 0.07 | +12.1 | +1.30 | 0/20 | 0/132 |
| De-Hum | lieve | 3/4 | 0.22 → 0.00 | +8.9 | +0.13 | 0/20 | 0/132 |
| De-Hum | chiaro | 4/4 | 0.62 → 0.00 | +18.6 | +0.68 | 0/20 | 0/132 |
| De-Hum | forte | 4/4 | 1.00 → 0.02 | +29.2 | +1.81 | 0/20 | 0/132 |
| De-Wind | lieve | 4/4 | 0.24 → 0.00 | +11.1 | +0.06 | 2/20 | 4/132 |
| De-Wind | chiaro | 4/4 | 0.74 → 0.00 | +14.2 | +0.98 | 2/20 | 4/132 |
| De-Wind | forte | 4/4 | 1.00 → 0.00 | +12.5 | +1.02 | 2/20 | 4/132 |
| De-Plosive | lieve | 3/4 | 0.24 → 0.00 | +13.3 | +0.37 | 0/20 | 2/132 |
| De-Plosive | chiaro | 4/4 | 0.77 → 0.00 | +17.7 | +1.30 | 0/20 | 2/132 |
| De-Plosive | forte | 4/4 | 1.00 → 0.00 | +20.9 | +1.73 | 0/20 | 2/132 |
| De-Bleed | lieve | 4/4 | 0.40 → 0.00 | +9.8 | +1.18 | 0/20 | 0/132 |
| De-Bleed | chiaro | 4/4 | 0.68 → 0.00 | +14.5 | +1.74 | 0/20 | 0/132 |
| De-Bleed | forte | 4/4 | 0.95 → 0.00 | +18.1 | +2.05 | 0/20 | 0/132 |
| De-Noise | lieve | 4/4 | 0.44 → 0.19 | +1.9 | -0.45 | 10/20 | 72/132 |
| De-Noise | chiaro | 4/4 | 0.61 → 0.08 | +9.6 | +0.34 | 10/20 | 72/132 |
| De-Noise | forte | 4/4 | 0.62 → 0.11 | +11.8 | +1.04 | 10/20 | 72/132 |
| De-Reverb | lieve | 2/4 | 0.29 → 0.00 | -1.2 | +0.20 | 0/20 | 0/132 |
| De-Reverb | chiaro | 4/4 | 0.80 → 0.00 | +0.1 | +0.39 | 0/20 | 0/132 |
| De-Reverb | forte | 4/4 | 0.95 → 0.00 | +1.1 | +0.37 | 0/20 | 0/132 |
| Mouth De-Click | lieve | 3/4 | 0.53 → 0.06 | -4.4 | -0.02 | 3/20 | 15/132 |
| Mouth De-Click | chiaro | 3/4 | 0.64 → 0.11 | +0.6 | +0.28 | 3/20 | 15/132 |
| Mouth De-Click | forte | 4/4 | 0.97 → 0.16 | -0.2 | +0.32 | 3/20 | 15/132 |
| De-Breath | lieve | 1/4 | 0.24 → 0.34 | -1.1 | -0.03 | 2/20 | 16/132 |
| De-Breath | chiaro | 4/4 | 0.59 → 0.24 | +6.7 | +0.08 | 2/20 | 16/132 |
| De-Breath | forte | 4/4 | 0.97 → 0.24 | +9.9 | +0.10 | 2/20 | 16/132 |
| De-Ess | lieve | 0/4 | 0.00 → 0.03 | +0.0 | +0.00 | 4/20 | 1/132 |
| De-Ess | chiaro | 0/4 | 0.01 → 0.07 | +0.0 | +0.00 | 4/20 | 1/132 |
| De-Ess | forte | 2/4 | 0.35 → 0.21 | +2.5 | -0.03 | 4/20 | 1/132 |
