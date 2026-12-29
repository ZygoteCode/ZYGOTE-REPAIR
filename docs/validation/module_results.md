# Ogni modulo da solo: misure

Otto registrazioni per modulo con il suo difetto, impostazioni di fabbrica (De-Noise con il solo DSP: riduzione 24 dB); voci PTDB-TUG, rumori e stanze mai usati né per la taratura né per
l'addestramento (`Analysis/Python/modules.py`). *Errore*: di quanto ci si avvicina alla voce pulita, fra parentesi la peggiore delle otto. *Dentro* e *pause*: quanto resta del difetto dove c'è, e nelle
pause. *Pulita*: quanto sta sotto la voce il cambiamento di una voce senza difetto (140 = intatta). *Voto*: stima di quello che darebbero degli ascoltatori, da 1 a 5, prima e dopo (media di NISQA 2.0 e UTMOS).
Sono misure automatiche: non sostituiscono l'ascolto. Per De-Reverb il riferimento è la voce in una stanza che muore di 60 dB in 50 ms. Il carico si legge nel plug-in: qui non è stato misurato.

| Modulo | Motore | Errore dB | PESQ | ESTOI | Dentro dB | Pause dB | Pulita dB | Latenza ms | Voto |
|---|---|---|---|---|---|---|---|---|---|
| De-Clip | Autoregressive | +9.2 (+3.0) | +1.40 | +0.081 | -10.2 | – | 140 | 8.0 | 2.96 → 4.00 |
| De-Clip | Hybrid | +9.8 (+3.6) | +1.51 | +0.081 | -10.8 | – | 140 | 106.7 | 2.96 → 4.02 |
| De-Clip | Neural | +11.5 (+4.6) | +1.63 | +0.089 | -12.5 | – | 140 | 45.3 | 2.96 → 4.12 |
| De-Clip | Neural, Live | +9.7 (+3.8) | +1.52 | +0.084 | -10.7 | – | 140 | 13.3 | 2.96 → 4.07 |
| De-Click |  | +13.9 (+4.0) | +1.06 | +0.008 | -22.5 | -41.1 | 140 | 7.7 | 3.72 → 4.25 |
| De-Crackle |  | +9.5 (+7.9) | +1.68 | +0.015 | -9.9 | -20.1 | 44 | 4.6 | 2.93 → 4.09 |
| De-Hum |  | +30.8 (+23.9) | +1.95 | +0.037 | -31.1 | -35.5 | 140 | 0.0 | 3.83 → 4.24 |
| De-Wind | DSP | +9.7 (+2.0) | +0.27 | -0.002 | -14.3 | -30.1 | 140 | 21.3 | 3.15 → 3.29 |
| De-Wind | Neural | +13.6 (+8.9) | +0.94 | +0.056 | -18.2 | -36.5 | 50 | 32.0 | 3.15 → 4.18 |
| De-Wind | Neural, Studio | +14.2 (+9.8) | +1.01 | +0.060 | -18.8 | -38.5 | 45 | 85.3 | 3.15 → 4.24 |
| De-Wind | Neural, Live | +12.4 (+7.6) | +1.18 | +0.045 | -17.0 | -30.2 | 60 | 5.3 | 3.15 → 3.82 |
| De-Wind | Hybrid | +13.8 (+9.2) | +0.99 | +0.056 | -18.4 | -36.3 | 50 | 32.0 | 3.15 → 4.15 |
| De-Plosive | Spectral | +17.1 (+8.6) | +1.02 | +0.009 | -20.0 | -28.7 | 140 | 21.3 | 3.70 → 3.96 |
| De-Plosive | Filter | +14.6 (+8.8) | +0.92 | -0.000 | -18.1 | -23.8 | 140 | 12.0 | 3.70 → 3.78 |
| De-Plosive | Neural | +25.9 (+20.6) | +1.79 | +0.025 | -28.1 | -37.8 | 140 | 32.0 | 3.70 → 4.20 |
| De-Bleed | Reference | +14.8 (+9.6) | +1.70 | +0.148 | -16.0 | -25.3 | 64 | 21.3 | 2.66 → 4.13 |
| De-Bleed | Reference + Neural | +15.3 (+9.5) | +1.88 | +0.149 | -16.5 | -29.8 | 64 | 32.0 | 2.66 → 4.30 |
| De-Bleed | Neural, no side-chain | +2.3 (+0.0) | +0.51 | +0.034 | -3.8 | -8.8 | 51 | 32.0 | 2.66 → 3.15 |
| De-Noise | DSP | +8.2 (+2.9) | +0.59 | +0.022 | -9.3 | -17.6 | 46 | 21.3 | 3.02 → 3.78 |
| De-Noise | Neural | +10.0 (+3.2) | +0.75 | +0.061 | -11.1 | -26.9 | 41 | 32.0 | 3.02 → 4.12 |
| De-Noise | Neural, Studio | +10.2 (+3.4) | +0.71 | +0.063 | -11.2 | -27.0 | 47 | 85.3 | 3.02 → 4.20 |
| De-Noise | Neural, Live | +8.0 (+2.2) | +0.56 | +0.037 | -9.0 | -25.8 | 36 | 5.3 | 3.02 → 3.98 |
| De-Noise | Hybrid | +10.2 (+3.4) | +0.95 | +0.061 | -11.3 | -26.8 | 42 | 32.0 | 3.02 → 4.15 |
| De-Reverb | DSP | +0.8 (+0.3) | +0.23 | +0.067 | -5.6 | -13.8 | 22 | 21.3 | 2.27 → 2.39 |
| De-Reverb | Neural | +2.4 (+1.0) | +0.93 | +0.194 | -7.2 | -23.2 | 49 | 32.0 | 2.27 → 2.57 |
| De-Reverb | Hybrid | +3.0 (+1.7) | +1.12 | +0.220 | -7.9 | -24.6 | 43 | 32.0 | 2.27 → 2.77 |
| De-Reverb | Hybrid, Studio | +3.2 (+1.7) | +1.18 | +0.223 | -8.0 | -24.3 | 51 | 85.3 | 2.27 → 2.97 |
| De-Reverb | Hybrid, Live | +1.5 (+1.0) | +0.59 | +0.145 | -6.4 | -21.3 | 49 | 5.3 | 2.27 → 2.39 |
| Mouth De-Click | Neural | -0.6 (-6.0) | +0.16 | -0.001 | -3.4 | -8.6 | 48 | 15.3 | 4.22 → 4.27 |
| Mouth De-Click | Neural Repair | +0.9 (-4.3) | +0.31 | -0.002 | -4.5 | -9.5 | 50 | 32.0 | 4.22 → 4.26 |
| De-Breath |  | +9.9 (+2.3) | -0.09 | -0.004 | -13.1 | -13.3 | 140 | 51.0 | 3.90 → 4.13 |
| De-Ess |  | +4.3 (+0.1) | -0.08 | -0.007 | -4.6 | – | 24 | 5.0 | 4.24 → 4.21 |

## De-Noise per tipo di rumore

Quattro voci per tipo, riduzione 24 dB per il DSP e piena per la rete, voce sopra il rumore di quanto indicato. I rumori vengono da un generatore diverso da quello dell'addestramento, che ne conosceva pochi:
ventole, tastiere, porte, sedie, fotocopiatrici e rumori sintetici stazionari. In ogni casella: errore dB, PESQ, ESTOI.

| Rumore | Rapporto dB | DSP | Neural | Hybrid |
|---|---|---|---|---|
| fruscio | 14–22 | +12.4, +0.86, -0.007 | +13.3, +1.20, +0.002 | +13.4, +1.34, +0.003 |
| nastro | 14–22 | +9.2, +0.89, -0.008 | +9.9, +1.01, +0.008 | +10.1, +1.19, +0.009 |
| ventola | 12–20 | +4.0, +0.58, +0.015 | +9.6, +1.05, +0.033 | +9.5, +1.17, +0.034 |
| aria condizionata | 12–20 | +6.6, +0.78, +0.004 | +10.9, +0.92, +0.018 | +11.1, +1.06, +0.019 |
| computer | 12–20 | +6.5, +0.90, +0.014 | +7.5, +1.08, +0.055 | +7.7, +1.24, +0.056 |
| elettrico | 12–20 | +9.6, +0.94, -0.003 | +10.0, +1.04, +0.029 | +10.2, +1.18, +0.030 |
| interferenza radio | 12–20 | +8.6, +0.93, +0.005 | +8.9, +0.99, +0.038 | +9.1, +1.16, +0.039 |
| scariche | 12–20 | +6.8, +0.70, -0.004 | +9.1, +0.89, +0.016 | +9.2, +1.09, +0.017 |
| strada | 8–16 | +4.3, +0.45, +0.009 | +9.4, +0.95, +0.047 | +9.5, +1.04, +0.048 |
| esterno | 8–16 | +3.9, +0.32, +0.011 | +10.3, +0.93, +0.050 | +10.3, +1.02, +0.052 |
| traffico | 6–14 | +4.4, +0.38, +0.005 | +16.3, +0.79, +0.008 | +15.7, +0.87, +0.009 |
| folla | 6–14 | +2.0, +0.13, +0.013 | +5.7, +0.66, +0.086 | +5.7, +0.74, +0.087 |
| vento | 4–12 | +0.4, +0.02, +0.003 | +14.4, +1.03, +0.022 | +12.7, +0.87, +0.025 |
| rosa, molto forte | 6–12 | +6.2, +0.66, +0.022 | +8.4, +0.84, +0.121 | +8.5, +0.96, +0.120 |
| **media** | | +6.1, +0.61, +0.006 | +10.3, +0.96, +0.038 | +10.2, +1.07, +0.039 |

## Schiocchi e respiri di persone vere (dalla 0.4)

Dialoghi dell'HCRC Map Task Corpus: due persone che parlano fra loro, schiocchi e respiri segnati a mano da altri. Otto parlanti non sono serviti ad addestrare niente. *Dal 6 dB*, *dal 10 dB*: quanti sono scesi di almeno tanto.

| 183 schiocchi delle labbra | 0.3 *Balanced* | 0.3 *Live* | 0.4 *Balanced* | 0.4 *Live* |
|---|---|---|---|---|
| dal 6 dB | 34 % | – | **79 %** | 72 % |
| dal 10 dB | 21 % | 2 % | **74 %** | 66 % |
| parole toccate al minuto | 107 | – | **19** | 21 |
| schiocco sopra il tono della stanza, prima 34 dB | – | – | 11 dB | – |

| 109 respiri, riduzione fino a 40 dB | 0.3 *Balanced* | 0.4 *Balanced* | 0.4 *Studio* | 0.3 *Live* | 0.4 *Live* |
|---|---|---|---|---|---|
| dal 6 dB | 51 % | **75 %** | 80 % | 29 % | 50 % |
| ne resta sopra la stanza, prima 23 dB | 15 dB | **8 dB** | 4 dB | 19 dB | 15 dB |
| inizi di parola scesi di 6 dB | 8,6 % | **5,1 %** | – | 7,5 % | 3,9 % |

I click calcolati, su cui era tarata la 0.3, vanno come prima: nelle pause 93 % (94), 10–20 dB sotto la voce 84 % (77). Sotto una parola non si toglie niente, in nessuna versione.

## Riprese tagliate (dalla 0.4)

Le registrazioni di prova cominciano con la voce e non si fermano mai. Le tracce no: c'è silenzio davanti, pezzi tolti, un gate. Quanto resta del rientro dietro il filtro di De-Bleed (sei canzoni attraverso una stanza calcolata, 12 dB sotto la voce; mediana, dB; 0 = non ha tolto niente):

| La stessa ripresa | 0.3 | 0.4 |
|---|---|---|
| com'è, dopo 5 s | −20,4 | **−26,9** |
| dieci secondi di silenzio davanti, dopo 1 s | 0,0 | **−26,8** |
| lo stesso con dissolvenza di 80 ms, o con dither a −96 dBFS | 0,0 | **−26,8** |
| dieci secondi tagliati a metà, dopo 1 s | 0,0 | **−25,4** |
| gate davanti al plug-in, dopo 15 s | 0,0 | **−8,9** |
| la side-chain entra al decimo secondo, dopo 1 s | −20,2 | **−25,8** |

Otto secondi di fruscio davanti alla ripresa; errore contro la voce pulita nel sesto secondo (dB, più basso è meglio; otto registrazioni):

| Rete, *Balanced* | niente davanti | −96 dBFS: 0.3 | −96 dBFS: 0.4 |
|---|---|---|---|
| De-Wind, raffiche vere | −22,3 | −12,5 | **−22,3** |
| De-Noise | −32,3 | −30,1 | **−32,3** |

De-Reverb, De-Clip e De-Plosive dietro un silenzio, un taglio o un gate fanno quello che fanno senza, entro 1 dB nella media (dove il taglio cade dentro una parola il bordo passa per una P); Mouth De-Click entro 3 dB, su errori che stanno 40 dB sotto la voce. De-Breath in una traccia con le pause a silenzio abbassa di 10 dB il 60 % dei respiri veri (51 % prima della regola, 48 % sulla ripresa intera).
