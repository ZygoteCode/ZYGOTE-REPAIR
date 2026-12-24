# Assistente: trova i difetti, e le sue proposte servono?

164 registrazioni di 9 s; un'analisi costa 8.4 s di processore.
Voci pulite: in media 0.9 moduli proposti; l'intera proposta cambia la voce di -57 dB (mediana), -13 dB al massimo.

Per ogni difetto tre gradi. *Trovato*: quante volte propone il modulo giusto. *Gravità*: letta prima e dopo la catena proposta. *Effetto*: errore contro la voce
pulita (dB) e PESQ, con la sola proposta per quel difetto. *Voci pulite* e *altri difetti*: quante volte propone il modulo senza che quel difetto sia stato aggiunto (rumore, respiri e S
le voci li hanno davvero). Generato da `Analysis/Python/assistant.py`.

| Modulo | Grado | Trovato | Gravità | Errore dB | PESQ | Voci pulite | Altri difetti |
|---|---|---|---|---|---|---|---|
| De-Clip | lieve | 3/4 | 0.24 → 0.02 | +12.9 | +0.30 | 0/20 | 0/132 |
| De-Clip | chiaro | 4/4 | 0.65 → 0.00 | +12.9 | +1.05 | 0/20 | 0/132 |
| De-Clip | forte | 4/4 | 0.94 → 0.00 | +9.0 | +1.82 | 0/20 | 0/132 |
| De-Click | lieve | 2/4 | 0.21 → 0.01 | -1.2 | +0.25 | 1/20 | 9/132 |
| De-Click | chiaro | 4/4 | 0.49 → 0.00 | +4.7 | +0.72 | 1/20 | 9/132 |
| De-Click | forte | 4/4 | 0.87 → 0.00 | +14.3 | +1.87 | 1/20 | 9/132 |
| De-Crackle | lieve | 4/4 | 0.38 → 0.00 | +3.5 | +0.77 | 0/20 | 0/132 |
| De-Crackle | chiaro | 4/4 | 0.76 → 0.07 | +8.1 | +1.41 | 0/20 | 0/132 |
| De-Crackle | forte | 4/4 | 1.00 → 0.03 | +10.8 | +1.26 | 0/20 | 0/132 |
| De-Hum | lieve | 2/4 | 0.13 → 0.00 | +5.0 | +0.04 | 0/20 | 1/132 |
| De-Hum | chiaro | 4/4 | 0.60 → 0.00 | +13.3 | +0.50 | 0/20 | 1/132 |
| De-Hum | forte | 4/4 | 0.99 → 0.00 | +23.3 | +1.36 | 0/20 | 1/132 |
| De-Wind | lieve | 4/4 | 0.24 → 0.03 | +11.5 | +0.61 | 2/20 | 4/132 |
| De-Wind | chiaro | 4/4 | 0.74 → 0.06 | +14.6 | +1.63 | 2/20 | 4/132 |
| De-Wind | forte | 4/4 | 1.00 → 0.06 | +12.8 | +1.49 | 2/20 | 4/132 |
| De-Plosive | lieve | 3/4 | 0.24 → 0.00 | +13.3 | +0.37 | 0/20 | 2/132 |
| De-Plosive | chiaro | 4/4 | 0.77 → 0.00 | +17.7 | +1.30 | 0/20 | 2/132 |
| De-Plosive | forte | 4/4 | 1.00 → 0.00 | +20.9 | +1.74 | 0/20 | 2/132 |
| De-Bleed | lieve | 4/4 | 0.41 → 0.05 | +7.9 | +1.03 | 0/20 | 0/132 |
| De-Bleed | chiaro | 4/4 | 0.68 → 0.16 | +10.8 | +1.67 | 0/20 | 0/132 |
| De-Bleed | forte | 4/4 | 0.95 → 0.16 | +14.2 | +2.05 | 0/20 | 0/132 |
| De-Noise | lieve | 4/4 | 0.44 → 0.26 | +3.7 | +0.03 | 10/20 | 76/132 |
| De-Noise | chiaro | 4/4 | 0.61 → 0.24 | +10.2 | +0.80 | 10/20 | 76/132 |
| De-Noise | forte | 4/4 | 0.66 → 0.25 | +12.1 | +1.52 | 10/20 | 76/132 |
| De-Reverb | lieve | 2/4 | 0.32 → 0.00 | +1.8 | +0.65 | 1/20 | 0/132 |
| De-Reverb | chiaro | 4/4 | 0.83 → 0.02 | +3.3 | +1.17 | 1/20 | 0/132 |
| De-Reverb | forte | 4/4 | 0.97 → 0.04 | +3.0 | +0.84 | 1/20 | 0/132 |
| Mouth De-Click | lieve | 0/4 | 0.20 → 0.20 | +0.0 | +0.00 | 0/20 | 7/132 |
| Mouth De-Click | chiaro | 4/4 | 0.59 → 0.30 | +1.5 | +0.42 | 0/20 | 7/132 |
| Mouth De-Click | forte | 4/4 | 0.98 → 0.85 | +5.2 | +0.88 | 0/20 | 7/132 |
| De-Breath | lieve | 1/4 | 0.18 → 0.08 | +1.2 | +0.00 | 1/20 | 8/132 |
| De-Breath | chiaro | 4/4 | 0.55 → 0.13 | +5.1 | +0.04 | 1/20 | 8/132 |
| De-Breath | forte | 4/4 | 0.86 → 0.32 | +6.6 | +0.08 | 1/20 | 8/132 |
| De-Ess | lieve | 0/4 | 0.07 → 0.07 | +0.0 | +0.00 | 3/20 | 13/132 |
| De-Ess | chiaro | 1/4 | 0.14 → 0.04 | +0.3 | -0.08 | 3/20 | 13/132 |
| De-Ess | forte | 3/4 | 0.51 → 0.00 | +4.3 | -0.02 | 3/20 | 13/132 |
