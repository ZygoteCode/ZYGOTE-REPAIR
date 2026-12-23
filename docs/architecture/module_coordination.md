# Coordinazione dei moduli (ZMCM)

## Ordine predefinito e perché

| # | Modulo | Perché qui |
|---|---|---|
| 1 | De-Clip | gli altri stimatori assumono un segnale non troncato; un picco tagliato sembra un click |
| 2 | De-Click | un click è a banda larga: sporca ogni stima spettrale a valle |
| 3 | De-Crackle | come sopra, eventi fitti e piccoli |
| 4 | De-Hum | righe stabili: tolte prima, non entrano nel profilo di rumore |
| 5 | De-Wind | turbolenza; prima delle plosive, perché ogni raffica sembra una plosiva |
| 6 | De-Plosive | esplosioni a bassa frequenza, che ora spiccano da sole |
| 7 | De-Bleed | predizione lineare: vuole il segnale non ancora modificato da guadagni variabili |
| 8 | De-Reverb | la predizione lineare vuole il segnale com'è arrivato: un guadagno che cambia di frame in frame le nasconde la stanza |
| 9 | De-Noise | rumore che resta, insieme a ciò che della coda gli somiglia |
| 10 | Mouth De-Click | click deboli, visibili solo quando il rumore è sceso |
| 11 | De-Breath | giudica il respiro contro il tono di stanza finale |
| 12 | De-Ess | ultimo: gli altri possono cambiare la brillantezza |

Riverbero prima del rumore è una misura, non un'opinione: su 24 voci in stanze rumorose +3,8 dB e PESQ +0,67 contro +3,7 e +0,60 nell'ordine inverso, e il vantaggio resta in *Live*
(+0,37 contro +0,36) e senza reti (+0,26 contro +0,21).

L'utente può cambiare l'ordine: ogni modulo ha un parametro *Order* e la corsia (*Main*, *A*, *B*).

## Matrice $M_{ij}$

C complementari · D il secondo dipende dal primo · K in competizione sullo stesso materiale · F fusi nella stessa
trasformata. Vuoto: indipendenti.

| | Clip | Click | Crackle | Hum | Plosive | Wind | Bleed | Noise | Reverb | Mouth | Breath | Ess |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Clip** | | D | D | | | | | C | | | | |
| **Click** | | | K | | K | | | D | D | K | | |
| **Crackle** | | | | | | | | D | | K | | |
| **Hum** | | | | | | | | D | | | | |
| **Plosive** | | | | | | K | | | | | | |
| **Wind** | | | | | | | F | F K | F | | | |
| **Bleed** | | | | | | | | F | F C | | | F |
| **Noise** | | | | | | | | | F D | D | D | F |
| **Reverb** | | | | | | | | | | | | F |
| **Mouth** | | | | | | | | | | | K | |
| **Breath** | | | | | | | | | | | | K |

Regole scritte nel codice per le coppie K:

- **Plosive / Wind.** Una salita che dura più di *Event Duration* non è una plosiva: De-Plosive la lascia, De-Wind la prende.
  De-Wind crede al vento solo dopo un momento e solo se manca la memoria di fase, quindi non insegue la singola plosiva. Con l'ordine
  opposto, misurato, De-Plosive prendeva le raffiche per esplosioni e il PESQ scendeva da +0,65 a +0,31; ora insieme fanno meglio di
  ciascuno da solo (+9,9 dB contro +8,8 e +1,5).
- **Rete / DSP.** Nelle modalità *Hybrid* rispondono allo stesso frame: dove il DSP toglie quasi nulla pesa quattro quinti, dove toglie 4 dB o più
  pesa un quinto ([neural_inference.md](neural_inference.md)).
- **Click / Mouth.** Un click di bocca deve *riprendersi tutta la salita* e sta sopra 1 kHz; il click digitale si vede nel
  residuo del modello. L'evento già riparato è nel grafo dei difetti.
- **Breath / Ess.** Stessa materia rumorosa: il respiro è più lungo di una consonante, sotto la voce, senza dominio delle alte
  frequenze. La sibilanza dell'analisi condivisa abbassa l'evidenza di respiro.
- **Mouth / Breath.** I click dentro un respiro si giudicano con soglia più alta.
- **Wind / Noise.** De-Wind segue la retta dello spettro e la sua pendenza; De-Noise il minimo su secondi. La raffica è troppo
  veloce per il secondo.

## Cosa si controlla

Le combinazioni non devono essere peggiori dei moduli singoli. Le prove (`docs/validation/benchmark_strategy.md`): rumore +
riverbero, rumore + sibilanti, rumore + respiro, click + bocca, clip + click, vento + plosive, rientro + riverbero, rientro +
rumore, catena completa.
