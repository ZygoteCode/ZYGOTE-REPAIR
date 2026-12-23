# Inferenza neurale nel plug-in (ZAME)

## Dove sta la rete

Una rete non è un effetto a parte: è un modo in cui un modulo spettrale calcola il suo risultato. De-Noise, De-Reverb, De-Wind,
De-Plosive e De-Bleed hanno un motore DSP e, se il modello c'è, uno neurale e uno ibrido. La rete vive **dentro lo stadio spettrale
comune**, quindi usa la stessa trasformata degli altri moduli: niente seconda analisi, niente latenza in più oltre al suo anticipo.

```
finestra 1024, passo 256 -> [vento] -> [esplosive] -> [riverbero] -> [rumore] -> uscita
                              rete o DSP, frame per frame
```

Un modulo con rete chiede la finestra Balanced e il passo di 256 campioni: su quelli è addestrata.

## Un frame

1. 40 bande di potenza; volume corrente e pavimento corrente per banda; quanto ogni banda conserva la fase da una finestra all'altra;
2. i 128 bin più bassi divisi per il loro livello recente;
3. la rete avanza di un passo e aggiorna la sua memoria;
4. guadagni per banda sul frame da restituire, e sotto 6 kHz un filtro complesso sugli ultimi cinque frame;
5. la riduzione massima e le altre manopole del modulo valgono anche qui.

In *Balanced* l'uscita appartiene al frame di due passi prima (10,7 ms): la rete sente già un po' di ciò che segue. In *Live* appartiene al
frame più nuovo. La latenza dichiarata all'host comprende tutto: 256 campioni in Live, 1536 in Balanced (1024 della trasformata più due passi).

## Motore

`Network` contiene i pesi (condivisi fra tutte le istanze del plug-in), `NeuralStage` la memoria di un'istanza. Pesi a 8 bit, somme intere,
nuclei SSE2 e AVX2 scelti all'avvio, risultati identici. Nessuna allocazione dopo `prepare()`. Una rete costa circa il 5 % di un core.

## Se qualcosa manca

| Situazione | Che cosa succede |
|---|---|
| modello assente o corrotto | il modulo usa il DSP, la vista Models dice perché |
| processore senza AVX2 | versione SSE2, stesso risultato, più lenta |
| frequenza diversa da 48 kHz | le bande si ricalcolano in hertz sulla trasformata attuale |
| cambio di motore durante l'ascolto | dissolvenza verso l'originale, nuovo piano, ritorno |
| taglio, gate, silenzio digitale | la rete aspetta: pavimento e memoria restano quelli di prima, e ripartono con il suono |

L'ultima riga vale mezzo decibel: senza, dopo ogni silenzio il pavimento di rumore restava per molti secondi quello degli zeri, e ogni riproduzione comincia da un silenzio.

Il caricamento avviene nel thread dei messaggi, prima dell'uso: il callback vede un modello completo o nessuno.

## Accanto, non al posto

Rete e DSP sbagliano in modo diverso. Il DSP non inventa e non rovina una voce che conosce male, ma non riconosce i rumori che cambiano; la
rete il contrario. Nelle modalità *Hybrid* i due risultati si combinano nello stesso frame.

**Quando la rete da sola.** Una rete ben addestrata sbaglia meno della media con il DSP. In De-Noise, su quattordici tipi di rumore quasi tutti mai sentiti in
addestramento, *Neural* porta il PESQ a +1,17, *Hybrid* a +1,03, il DSP a +0,63: per questo *Neural* è la scelta di fabbrica. *Hybrid* è la mano prudente: ciò che non è né voce né
rumore stazionario (risate, effetti, musica di fondo) scende al massimo di pochi dB, perché lì il DSP non toglie nulla e il suo voto conta di più.

**Quando una sopra l'altro.** De-Reverb è l'eccezione. La predizione lineare toglie parte della stanza *con la sua fase*, cosa che una rete di guadagni non può fare: qui le due risposte non si mediano, si
moltiplicano ([formulazione, 9.4](../mathematics/dsp_formulation.md)). Su 18 scene: DSP +2,3 dB, rete +3,1, insieme **+3,9** (PESQ +0,44, +0,77, +0,93). È la scelta di fabbrica.

**Vento ed esplosive.** Qui la rete vince da sola. Su 20 scene di taratura (12 di vento, 8 di esplosive): DSP +9,6 dB e PESQ +0,52, rete **+15,6 e +1,30**, insieme +13,8 e +1,19: il DSP porta via con il
vento anche una parte della voce, e la media glielo lascia fare. La rete sa anche scendere di più senza danni, quindi la riduzione di fabbrica è 30 dB invece di 20: il vento non è un tono di stanza che
conviene lasciare. Su voci senza vento, anche sussurrate, robotiche o al telefono, il cambiamento sta a −73 dB o meno. Il vento di addestramento e scene è sintetico; con un vento sintetico di tutt'altra fattura (turbolenza di von Kármán, raffiche a code pesanti,
capsula sovraccarica, vibrazioni del supporto) su 12 voci: DSP +8,0 dB e +0,45, rete +11,1 e +1,12. Una registrazione di vento vero non è ancora stata provata. In *Live* il DSP torna accanto: +8,9 dB invece di +7,2.

**Rientri.** Questa rete ha avuto solo mezz'ora di addestramento, e ha imparato una scorciatoia: tiene la sorgente vicina e chiara. Senza side-chain, su 20 scene, dà +7,2 dB e PESQ +0,92 dove il gate cieco non dà
nulla; ma anche la voce di chi parla in una stanza, o al telefono, non è né vicina né chiara, e ne toglieva una parte (−8 e −16 dB di cambiamento). Perciò da sola lavora soltanto se la si sceglie (*Neural*).
La scelta di fabbrica è *Reference + Neural* **[originale]**: il filtro sul side-chain sa quanta parte di ogni banda veniva dall'altra sorgente, $\lambda=1-P_{dopo}/P_{prima}$ (tenuta per 0,2 s), e la
rete ha voce in capitolo solo lì, da niente sotto $\lambda=0{,}02$ a tutto sopra 0,2. Su 16 scene con side-chain: riferimento solo +17,4 dB e PESQ +2,34, insieme +18,2 e +2,63; una voce al telefono con il
side-chain collegato ma senza rientri cambia di −60 dB, una in stanza di −71.

**In Live.** La finestra asimmetrica che permette 5 ms di latenza mostra alla rete uno spettro che non ha mai visto: da sola peggiorava una scena su otto di 7 dB. In Live
quindi il gruppo le dà ogni 256 campioni un secondo spettro dello stesso segnale, attraverso la finestra dell'addestramento, e della risposta si usano solo i guadagni (il filtro
complesso vale solo per la sua finestra). Il centro di quella finestra è 8 ms più vecchio dei campioni in uscita: tardi per l'inizio di un suono. Per questo in Live il DSP lavora
sempre accanto, con la regola di *Hybrid*. Su 24 registrazioni: insieme +5,4 dB e PESQ +0,66; rete sola +4,9 e +0,66 (peggiore −2,3 dB); DSP solo +4,9 e +0,52.

**Due microfoni in un file.** Con i canali *Linked* la rete ascolta la media e risponde per entrambi: l'immagine stereo resta ferma. In *Dual Mono* e *Mid/Side* ogni canale ha
la propria memoria e la propria risposta, identica bit per bit a quella che avrebbe da solo: è il caso di due persone, ciascuna sul suo canale. Costa una rete in più.

**Contenuto.** Le reti conoscono solo voci, parlate e cantate. Con *Content* su Music o Mixed lavora il DSP al loro posto, con la sua latenza, e il pannello lo dice.

**Chi decide, bin per bin.** Il DSP dice da solo quanto è sicuro: dove toglie molto ha riconosciuto rumore stazionario, e lì la rete sa
fare di più (tiene la voce che il DSP coprirebbe); dove non toglie niente c'è una voce chiara oppure qualcosa che non conosce, e la mano più prudente è la sua. Con $R$ rapporto fra potenza dopo e
prima del DSP, mediato su sette bin e sui frame passati, la quota del DSP è

$$ w=0{,}2+0{,}6\;\min\!\left(1,\max\!\left(0,\;1+\frac{10\log_{10}R}{4}\right)\right),\qquad \hat X=w\,X_{DSP}+(1-w)\,X_{rete}. $$

Le due stime condividono frame, finestra e latenza, quindi si sommano con la loro fase.
