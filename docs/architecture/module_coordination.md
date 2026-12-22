# Coordinazione dei moduli (ZMCM)

## Ordine predefinito e perché

| # | Modulo | Perché qui |
|---|---|---|
| 1 | De-Clip | gli altri stimatori assumono un segnale non troncato; un picco tagliato sembra un click |
| 2 | De-Click | un click è a banda larga: sporca ogni stima spettrale a valle |
| 3 | De-Crackle | come sopra, eventi fitti e piccoli |
| 4 | De-Hum | righe stabili: tolte prima, non entrano nel profilo di rumore |
| 5 | De-Plosive | esplosioni a bassa frequenza, prima che De-Wind le scambi per raffiche |
| 6 | De-Wind | turbolenza, prima del rumore stazionario |
| 7 | De-Bleed | predizione lineare: vuole il segnale non ancora modificato da guadagni variabili |
| 8 | De-Noise | rumore stazionario che resta |
| 9 | De-Reverb | la coda si stima meglio senza rumore sotto |
| 10 | Mouth De-Click | click deboli, visibili solo quando il rumore è sceso |
| 11 | De-Breath | giudica il respiro contro il tono di stanza finale |
| 12 | De-Ess | ultimo: gli altri possono cambiare la brillantezza |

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
  De-Wind crede al vento solo dopo un momento e solo se manca la memoria di fase, quindi non insegue la singola plosiva.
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
